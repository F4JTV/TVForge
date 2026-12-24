// SPDX-License-Identifier: GPL-3.0-or-later
#include "FrameProviders.h"
#include "../core/FileIo.h"
#include "../core/ThreadUtil.h"

#include <QDateTime>
#include <QFont>
#include <QPainter>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace tvforge {

namespace {

AVFrame* wrapImage(const QImage& img)
{
    AVFrame* f = av_frame_alloc();
    f->format = AV_PIX_FMT_BGRA;
    f->width = img.width();
    f->height = img.height();
    f->data[0] = const_cast<uint8_t*>(img.constBits());
    f->linesize[0] = int(img.bytesPerLine());
    f->sample_aspect_ratio = AVRational{ 1, 1 };
    return f;
}

void releaseWrapped(AVFrame* f)
{
    f->data[0] = nullptr;
    av_frame_free(&f);
}

QImage messageImage(int w, int h, const QString& title, const QString& subtitle)
{
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(QColor(24, 26, 32));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    QFont f("Sans");
    f.setPixelSize(std::max(16, h / 10));
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(230, 230, 230));
    p.drawText(QRect(0, 0, w, h * 55 / 100), Qt::AlignHCenter | Qt::AlignBottom, title);
    QFont s("Sans");
    s.setPixelSize(std::max(12, h / 24));
    p.setFont(s);
    p.setPen(QColor(150, 155, 165));
    p.drawText(QRect(w / 20, h * 60 / 100, w * 18 / 20, h * 30 / 100),
               Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, subtitle);
    return img;
}

} // namespace

// ---------------------------------------------------------------------------
// VideoConverter

VideoConverter::VideoConverter(int width, int height, AVRational targetSar, int swsFlags)
    : m_w(width), m_h(height), m_sar(targetSar), m_swsFlags(swsFlags)
{
}

VideoConverter::~VideoConverter()
{
    if (m_sws)
        sws_freeContext(m_sws);
}

AVFrame* VideoConverter::allocTarget() const
{
    AVFrame* f = av_frame_alloc();
    f->format = AV_PIX_FMT_YUV420P;
    f->width = m_w;
    f->height = m_h;
    f->sample_aspect_ratio = m_sar;
    av_frame_get_buffer(f, 0);
    fillBlack(f);
    return f;
}

void VideoConverter::fillBlack(AVFrame* f) const
{
    for (int y = 0; y < m_h; y++)
        std::memset(f->data[0] + size_t(y) * f->linesize[0], 16, size_t(m_w));
    for (int y = 0; y < m_h / 2; y++) {
        std::memset(f->data[1] + size_t(y) * f->linesize[1], 128, size_t(m_w / 2));
        std::memset(f->data[2] + size_t(y) * f->linesize[2], 128, size_t(m_w / 2));
    }
}

void VideoConverter::convert(const AVFrame* src, AVFrame* dst)
{
    // A buffer still referenced by the encoder is replaced by a fresh one
    // (av_frame_make_writable would copy the whole picture for nothing).
    if (dst->data[0] && !av_frame_is_writable(dst))
        av_frame_unref(dst);
    bool fresh = false;
    if (!dst->data[0]) {
        dst->format = AV_PIX_FMT_YUV420P;
        dst->width = m_w;
        dst->height = m_h;
        av_frame_get_buffer(dst, 0);
        fresh = true;
    }
    dst->sample_aspect_ratio = m_sar;

    AVRational ssar = src->sample_aspect_ratio;
    if (ssar.num <= 0 || ssar.den <= 0)
        ssar = AVRational{ 1, 1 };
    const double srcDar = double(src->width) * ssar.num / ssar.den / double(src->height);
    const double dstDar = double(m_w) * m_sar.num / m_sar.den / double(m_h);
    int rw = m_w, rh = m_h;
    if (srcDar > dstDar * 1.01)
        rh = int(std::lround(m_h * dstDar / srcDar)) & ~1;
    else if (srcDar < dstDar * 0.99)
        rw = int(std::lround(m_w * srcDar / dstDar)) & ~1;
    rw = std::max(2, rw);
    rh = std::max(2, rh);
    const int x = ((m_w - rw) / 2) & ~1;
    const int y = ((m_h - rh) / 2) & ~1;

    m_sws = sws_getCachedContext(m_sws, src->width, src->height, AVPixelFormat(src->format), rw,
                                 rh, AV_PIX_FMT_YUV420P, m_swsFlags, nullptr, nullptr, nullptr);
    if (!m_sws)
        return;
    const bool boxed = rw != m_w || rh != m_h;
    if (boxed && (fresh || rw != m_lastRw || rh != m_lastRh))
        fillBlack(dst);
    m_lastRw = rw;
    m_lastRh = rh;
    uint8_t* planes[4] = { dst->data[0] + size_t(y) * dst->linesize[0] + x,
                           dst->data[1] + size_t(y / 2) * dst->linesize[1] + x / 2,
                           dst->data[2] + size_t(y / 2) * dst->linesize[2] + x / 2, nullptr };
    sws_scale(m_sws, src->data, src->linesize, 0, src->height, planes, dst->linesize);
}

// ---------------------------------------------------------------------------
// AudioResampler

AudioResampler::~AudioResampler()
{
    if (m_swr)
        swr_free(&m_swr);
    if (m_hasLayout)
        av_channel_layout_uninit(&m_inLayout);
}

void AudioResampler::convert(const AVFrame* src, std::vector<float>& out)
{
    out.clear();
    if (!src || src->nb_samples <= 0)
        return;
    AVChannelLayout inLayout;
    if (src->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC || src->ch_layout.nb_channels == 0)
        av_channel_layout_default(&inLayout, std::max(1, src->ch_layout.nb_channels));
    else
        av_channel_layout_copy(&inLayout, &src->ch_layout);

    const bool changed = !m_swr || m_inRate != src->sample_rate || m_inFmt != src->format ||
                         !m_hasLayout || av_channel_layout_compare(&m_inLayout, &inLayout) != 0;
    if (changed) {
        if (m_swr)
            swr_free(&m_swr);
        if (m_hasLayout)
            av_channel_layout_uninit(&m_inLayout);
        av_channel_layout_copy(&m_inLayout, &inLayout);
        m_hasLayout = true;
        m_inRate = src->sample_rate;
        m_inFmt = src->format;
        AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
        if (swr_alloc_set_opts2(&m_swr, &outLayout, AV_SAMPLE_FMT_FLT, kAudioRate, &m_inLayout,
                                AVSampleFormat(src->format), src->sample_rate, 0, nullptr) < 0 ||
            swr_init(m_swr) < 0) {
            if (m_swr)
                swr_free(&m_swr);
            av_channel_layout_uninit(&inLayout);
            return;
        }
    }
    av_channel_layout_uninit(&inLayout);
    const int maxOut = int(av_rescale_rnd(swr_get_delay(m_swr, src->sample_rate) + src->nb_samples,
                                          kAudioRate, src->sample_rate, AV_ROUND_UP)) + 32;
    out.resize(size_t(maxOut) * kAudioChannels);
    uint8_t* o = reinterpret_cast<uint8_t*>(out.data());
    const int n = swr_convert(m_swr, &o, maxOut, const_cast<const uint8_t**>(src->extended_data),
                              src->nb_samples);
    out.resize(n > 0 ? size_t(n) * kAudioChannels : 0);
}

// ---------------------------------------------------------------------------
// AudioFifo

void AudioFifo::push(const float* s, size_t frames)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_data.insert(m_data.end(), s, s + frames * kAudioChannels);
}

size_t AudioFifo::pop(float* dst, size_t n)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const size_t avail = m_data.size() / kAudioChannels;
    const size_t got = std::min(avail, n);
    const size_t cnt = got * kAudioChannels;
    std::copy(m_data.begin(), m_data.begin() + long(cnt), dst);
    m_data.erase(m_data.begin(), m_data.begin() + long(cnt));
    std::fill(dst + cnt, dst + n * kAudioChannels, 0.0f);
    return got;
}

size_t AudioFifo::frames() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_data.size() / kAudioChannels;
}

void AudioFifo::dropOldest(size_t keepFrames)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const size_t keep = keepFrames * kAudioChannels;
    if (m_data.size() > keep)
        m_data.erase(m_data.begin(), m_data.end() - long(keep));
}

void AudioFifo::clear()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_data.clear();
}

void AudioFifo::padSilence(size_t frames)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_data.insert(m_data.end(), frames * kAudioChannels, 0.0f);
}

void AudioFifo::trimNewest(size_t frames)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const size_t n = std::min(m_data.size(), frames * kAudioChannels);
    m_data.erase(m_data.end() - long(n), m_data.end());
}

// ---------------------------------------------------------------------------

static AVRational targetSar(const MediaConfig& cfg)
{
    if (cfg.sarNum > 0 && cfg.sarDen > 0)
        return AVRational{ cfg.sarNum, cfg.sarDen };
    if (cfg.width == 720 && (cfg.height == 576 || cfg.height == 480))
        return cfg.sdWide ? AVRational{ 64, 45 } : AVRational{ 16, 15 };
    return AVRational{ 1, 1 };
}

std::unique_ptr<FrameProvider> createFrameProvider(const MediaConfig& cfg)
{
    switch (cfg.source) {
    case SourceType::TestPattern:
        return std::make_unique<TestPatternProvider>(cfg);
    case SourceType::File:
        return std::make_unique<FileProvider>(cfg);
    case SourceType::Webcam:
        return std::make_unique<LiveProvider>(cfg, false);
    case SourceType::Network:
        return std::make_unique<LiveProvider>(cfg, true);
    default:
        return nullptr;
    }
}

// ---------------------------------------------------------------------------
// Test pattern

TestPatternProvider::TestPatternProvider(const MediaConfig& cfg) : m_cfg(cfg) {}

TestPatternProvider::~TestPatternProvider()
{
    if (m_sws)
        sws_freeContext(m_sws);
    av_frame_free(&m_frame);
}

bool TestPatternProvider::open(std::string&)
{
    drawBackground();
    m_frame = av_frame_alloc();
    m_frame->format = AV_PIX_FMT_YUV420P;
    m_frame->width = m_cfg.width;
    m_frame->height = m_cfg.height;
    m_frame->sample_aspect_ratio = targetSar(m_cfg);
    av_frame_get_buffer(m_frame, 0);
    m_sws = sws_getContext(m_cfg.width, m_cfg.height, AV_PIX_FMT_BGRA, m_cfg.width,
                           m_cfg.height, AV_PIX_FMT_YUV420P, SWS_BICUBIC, nullptr, nullptr,
                           nullptr);
    return m_sws != nullptr;
}

void TestPatternProvider::drawBackground()
{
    const int w = m_cfg.width, h = m_cfg.height;
    m_background = QImage(w, h, QImage::Format_RGB32);
    m_background.fill(Qt::black);
    QPainter p(&m_background);
    // EBU 75 % colour bars
    const QColor bars[8] = { QColor(191, 191, 191), QColor(191, 191, 0), QColor(0, 191, 191),
                             QColor(0, 191, 0),     QColor(191, 0, 191), QColor(191, 0, 0),
                             QColor(0, 0, 191),     QColor(0, 0, 0) };
    const int barH = h * 58 / 100;
    for (int i = 0; i < 8; i++) {
        const int x0 = w * i / 8, x1 = w * (i + 1) / 8;
        p.fillRect(QRect(x0, 0, x1 - x0, barH), bars[i]);
    }
    // grey scale steps
    const int stepY = barH, stepH = h * 10 / 100;
    for (int i = 0; i < 11; i++) {
        const int v = 16 + (235 - 16) * i / 10;
        const int x0 = w * i / 11, x1 = w * (i + 1) / 11;
        p.fillRect(QRect(x0, stepY, x1 - x0, stepH), QColor(v, v, v));
    }
    // lower info area
    p.fillRect(QRect(0, stepY + stepH, w, h - stepY - stepH), QColor(20, 22, 28));
    // frame border markers (overscan check)
    p.setPen(QPen(QColor(235, 235, 235), std::max(1, h / 288)));
    p.drawRect(QRect(w / 20, h / 20, w - w / 10, h - h / 10));
}

const AVFrame* TestPatternProvider::videoFrame(int64_t n)
{
    const int w = m_cfg.width, h = m_cfg.height;
    const int fps = std::max(1, int(std::lround(double(m_cfg.fpsNum) / m_cfg.fpsDen)));
    m_canvas = m_background.copy();
    QPainter p(&m_canvas);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const int infoY = h * 68 / 100;
    const int infoH = h - infoY;
    // moving bar (motion / freeze detector)
    const int period = 4 * fps;
    const int bx = int((n % period) * (w - w / 40) / period);
    p.fillRect(QRect(bx, infoY, w / 40, infoH / 8), QColor(255, 255, 255));

    // A/V sync flash, aligned with the 1 kHz beep (first 200 ms of each second)
    const bool flash = (n % fps) < std::max(1, fps / 5);
    const QRect flashRect(w - w / 6, infoY + infoH / 4, w / 8, infoH / 2);
    p.fillRect(flashRect, flash ? QColor(255, 255, 255) : QColor(60, 60, 60));

    QFont title("Sans");
    title.setBold(true);
    title.setPixelSize(std::max(14, infoH / 4));
    p.setFont(title);
    p.setPen(QColor(240, 240, 240));
    p.drawText(QRect(w / 20, infoY + infoH / 6, w * 3 / 4, infoH / 3), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromStdString(m_cfg.patternTitle));

    QFont mono("Monospace");
    mono.setStyleHint(QFont::Monospace);
    mono.setPixelSize(std::max(12, infoH / 6));
    p.setFont(mono);
    p.setPen(QColor(120, 220, 255));
    const QString clock = QDateTime::currentDateTime().toString("HH:mm:ss");
    const int64_t secs = n / fps;
    p.drawText(QRect(w / 20, infoY + infoH / 2, w * 3 / 4, infoH / 3), Qt::AlignLeft | Qt::AlignVCenter,
               QString("%1   frame %2   +%3:%4")
                   .arg(clock)
                   .arg(n % fps, 2, 10, QChar('0'))
                   .arg(secs / 60)
                   .arg(secs % 60, 2, 10, QChar('0')));
    p.end();

    av_frame_make_writable(m_frame);
    const uint8_t* src[4] = { m_canvas.constBits(), nullptr, nullptr, nullptr };
    const int srcStride[4] = { int(m_canvas.bytesPerLine()), 0, 0, 0 };
    sws_scale(m_sws, src, srcStride, 0, h, m_frame->data, m_frame->linesize);
    return m_frame;
}

void TestPatternProvider::audioSamples(float* dst, int n)
{
    const double amp = std::pow(10.0, -18.0 / 20.0); // -18 dBFS
    const double w = 2.0 * M_PI * 1000.0 / kAudioRate;
    for (int i = 0; i < n; i++) {
        const int64_t s = m_audioPos + i;
        const bool on = m_cfg.continuousTone || (s % kAudioRate) < kAudioRate / 5;
        const float v = on ? float(amp * std::sin(m_phase)) : 0.0f;
        m_phase += w;
        if (m_phase > 2.0 * M_PI)
            m_phase -= 2.0 * M_PI;
        dst[2 * i] = v;
        dst[2 * i + 1] = v;
    }
    m_audioPos += n;
}

// ---------------------------------------------------------------------------
// File source

FileProvider::FileProvider(const MediaConfig& cfg) : m_cfg(cfg) {}

FileProvider::~FileProvider() { close(); }

void FileProvider::close()
{
    for (auto& q : m_queue)
        av_frame_free(&q.f);
    m_queue.clear();
    av_frame_free(&m_current);
    av_frame_free(&m_currentRaw);
    av_frame_free(&m_black);
    av_frame_free(&m_tmp);
    av_packet_free(&m_pkt);
    avcodec_free_context(&m_vdec);
    avcodec_free_context(&m_adec);
    if (m_fmt)
        avformat_close_input(&m_fmt);
}

bool FileProvider::open(std::string& error)
{
    m_conv = std::make_unique<VideoConverter>(m_cfg.width, m_cfg.height, targetSar(m_cfg));
    m_black = m_conv->allocTarget();
    m_tmp = av_frame_alloc();
    m_pkt = av_packet_alloc();
    return openFile(error);
}

bool FileProvider::openFile(std::string& error)
{
    int r = openMediaInput(&m_fmt, m_cfg.filePath, nullptr, nullptr);
    if (r < 0) {
        error = "Cannot open " + m_cfg.filePath + ": " + averr(r);
        return false;
    }
    avformat_find_stream_info(m_fmt, nullptr);
    m_vIndex = av_find_best_stream(m_fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (m_vIndex >= 0 && (m_fmt->streams[m_vIndex]->disposition & AV_DISPOSITION_ATTACHED_PIC))
        m_vIndex = -1;
    m_aIndex = av_find_best_stream(m_fmt, AVMEDIA_TYPE_AUDIO, -1, m_vIndex, nullptr, 0);
    if (m_vIndex < 0 && m_aIndex < 0) {
        error = "No audio or video stream in " + m_cfg.filePath;
        return false;
    }
    auto openDec = [&](int idx, AVCodecContext*& ctx) -> bool {
        if (idx < 0)
            return true;
        const AVStream* st = m_fmt->streams[idx];
        const AVCodec* dec = avcodec_find_decoder(st->codecpar->codec_id);
        if (!dec)
            return false;
        ctx = avcodec_alloc_context3(dec);
        avcodec_parameters_to_context(ctx, st->codecpar);
        ctx->pkt_timebase = st->time_base;
        ctx->thread_count = 0;
        return avcodec_open2(ctx, dec, nullptr) >= 0;
    };
    if (!openDec(m_vIndex, m_vdec)) {
        error = "Unsupported video codec";
        m_vIndex = -1;
    }
    if (!openDec(m_aIndex, m_adec))
        m_aIndex = -1;
    m_startTime = m_fmt->start_time != AV_NOPTS_VALUE ? double(m_fmt->start_time) / AV_TIME_BASE : 0.0;
    return m_vIndex >= 0 || m_aIndex >= 0;
}

void FileProvider::handleDecodedVideo(AVFrame* f)
{
    const AVStream* st = m_fmt->streams[m_vIndex];
    int64_t ts = f->best_effort_timestamp;
    double t = ts != AV_NOPTS_VALUE ? ts * av_q2d(st->time_base) - m_startTime
                                    : (m_queue.empty() ? m_videoEnd : m_queue.back().t + 0.04);
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(58, 2, 100) // FFmpeg 6.0
    const int64_t fdur = f->duration;
#else
    const int64_t fdur = f->pkt_duration;
#endif
    double dur = fdur > 0 ? fdur * av_q2d(st->time_base) : 0.0;
    if (dur <= 0.0) {
        AVRational fr = st->avg_frame_rate.num > 0 ? st->avg_frame_rate : AVRational{ 25, 1 };
        dur = av_q2d(av_inv_q(fr));
    }
    if (t < 0)
        t = 0;
    // Keep a reference to the decoded picture only: it is converted when it
    // is actually used (a 50/60 fps or 4K file costs no scaling for the
    // pictures that are dropped). The queue only holds the few frames decoded
    // ahead of the output time.
    AVFrame* ref = av_frame_clone(f);
    if (!ref)
        return;
    m_queue.push_back({ t, ref });
    if (m_queue.size() > 32) {
        av_frame_free(&m_queue.front().f);
        m_queue.pop_front();
    }
    m_videoEnd = std::max(m_videoEnd, t + dur);
}

void FileProvider::handleDecodedAudio(AVFrame* f)
{
    m_resampler.convert(f, m_tmpAudio);
    const size_t frames = m_tmpAudio.size() / kAudioChannels;
    if (frames)
        m_audio.push(m_tmpAudio.data(), frames);
    m_audioDecodedPass += int64_t(frames);
}

bool FileProvider::decodeMore()
{
    if (m_eof)
        return false;
    auto drain = [&](AVCodecContext* ctx, bool video) {
        while (avcodec_receive_frame(ctx, m_tmp) >= 0) {
            if (video)
                handleDecodedVideo(m_tmp);
            else
                handleDecodedAudio(m_tmp);
            av_frame_unref(m_tmp);
        }
    };
    const int r = av_read_frame(m_fmt, m_pkt);
    if (r < 0) {
        if (m_vdec) {
            avcodec_send_packet(m_vdec, nullptr);
            drain(m_vdec, true);
        }
        if (m_adec) {
            avcodec_send_packet(m_adec, nullptr);
            drain(m_adec, false);
        }
        m_eof = true;
        return false;
    }
    if (m_pkt->stream_index == m_vIndex && m_vdec) {
        if (avcodec_send_packet(m_vdec, m_pkt) >= 0)
            drain(m_vdec, true);
    } else if (m_pkt->stream_index == m_aIndex && m_adec) {
        if (avcodec_send_packet(m_adec, m_pkt) >= 0)
            drain(m_adec, false);
    }
    av_packet_unref(m_pkt);
    return true;
}

void FileProvider::restart()
{
    const int64_t ts = m_fmt->start_time != AV_NOPTS_VALUE ? m_fmt->start_time : 0;
    if (av_seek_frame(m_fmt, -1, ts, AVSEEK_FLAG_BACKWARD) < 0) {
        // not seekable: reopen
        avcodec_free_context(&m_vdec);
        avcodec_free_context(&m_adec);
        avformat_close_input(&m_fmt);
        std::string err;
        if (!openFile(err)) {
            m_error = err;
            m_ended = true;
            return;
        }
    } else {
        if (m_vdec)
            avcodec_flush_buffers(m_vdec);
        if (m_adec)
            avcodec_flush_buffers(m_adec);
    }
    m_eof = false;
    m_videoEnd = 0.0;
    m_audioDecodedPass = 0;
    m_loops++;
}

void FileProvider::maybeLoop(double now)
{
    if (!m_eof || m_ended)
        return;
    const bool videoDone = m_vIndex < 0 || (m_queue.empty() && now - m_loopBase >= m_videoEnd);
    const bool audioDone = m_aIndex < 0 || m_audio.frames() == 0;
    if (!videoDone || !audioDone)
        return;
    if (!m_cfg.loop) {
        m_ended = true;
        return;
    }
    m_loopBase = now;
    m_audioPassStart = m_audioOut;
    restart();
}

const AVFrame* FileProvider::videoFrame(int64_t n) { return advance(n, true); }

const AVFrame* FileProvider::advance(int64_t n, bool convert)
{
    const double tOut = double(n) * m_cfg.fpsDen / m_cfg.fpsNum;
    m_lastVideoReq = tOut;
    if (m_vIndex < 0) {
        maybeLoop(tOut);
        return m_black;
    }
    double t = tOut - m_loopBase;
    if (!m_ended) {
        int guard = 0;
        while (!m_eof && (m_queue.empty() || m_queue.back().t <= t) && guard++ < 5000)
            decodeMore();
    }
    bool changed = false;
    while (!m_queue.empty() && m_queue.front().t <= t + 1e-6) {
        av_frame_free(&m_currentRaw);
        m_currentRaw = m_queue.front().f;
        m_queue.pop_front();
        changed = true;
    }
    if (changed)
        m_convertPending = true;
    if (convert && m_convertPending && m_currentRaw) {
        if (!m_current)
            m_current = m_conv->allocTarget();
        m_conv->convert(m_currentRaw, m_current);
        m_convertPending = false;
    }
    if (m_eof && m_queue.empty())
        maybeLoop(tOut);
    return m_current ? m_current : m_black;
}

void FileProvider::audioSamples(float* dst, int n)
{
    const double tOut = double(m_audioOut) / kAudioRate;
    if (m_aIndex < 0 || m_ended) {
        std::fill(dst, dst + size_t(n) * kAudioChannels, 0.0f);
        m_audioOut += n;
        if (m_aIndex < 0)
            maybeLoop(tOut);
        return;
    }
    int guard = 0;
    while (!m_eof && m_audio.frames() < size_t(n) && guard++ < 5000)
        decodeMore();
    m_audio.pop(dst, size_t(n));
    m_audioOut += n;
    if (m_eof && m_audio.frames() == 0)
        maybeLoop(double(m_audioOut) / kAudioRate);
}

std::string FileProvider::status() const
{
    if (!m_error.empty())
        return m_error;
    std::string s = m_ended ? "End of file" : "Playing";
    if (m_loops > 0)
        s += " (loop " + std::to_string(m_loops) + ")";
    return s;
}

// ---------------------------------------------------------------------------
// Live sources

LiveProvider::LiveProvider(const MediaConfig& cfg, bool network) : m_cfg(cfg), m_network(network) {}

LiveProvider::~LiveProvider() { close(); }

void LiveProvider::close()
{
#if defined(TVFORGE_QT_CAPTURE)
    m_qtCapture.reset(); // no callback after this
#endif
    m_stop = true;
    if (m_vThread.joinable())
        m_vThread.join();
    if (m_aThread.joinable())
        m_aThread.join();
    av_frame_free(&m_latest);
    av_frame_free(&m_output);
    av_frame_free(&m_noSignal);
}

void LiveProvider::setStatus(const std::string& s)
{
    std::lock_guard<std::mutex> lk(m_statusMutex);
    m_status = s;
}

std::string LiveProvider::status() const
{
    std::lock_guard<std::mutex> lk(m_statusMutex);
    return m_status;
}

bool LiveProvider::open(std::string&)
{
    m_conv = std::make_unique<VideoConverter>(m_cfg.width, m_cfg.height, targetSar(m_cfg));
    m_latest = av_frame_alloc();
    m_output = av_frame_alloc();
    m_noSignal = m_conv->allocTarget();
    {
        QImage img = messageImage(m_cfg.width, m_cfg.height, "No signal",
                                  QString::fromStdString(m_network ? m_cfg.url : m_cfg.videoDevice));
        AVFrame* w = wrapImage(img);
        VideoConverter conv(m_cfg.width, m_cfg.height, AVRational{ 1, 1 });
        conv.convert(w, m_noSignal);
        m_noSignal->sample_aspect_ratio = targetSar(m_cfg);
        releaseWrapped(w);
    }
    m_stop = false;
    if (m_network) {
        setStatus("Connecting to " + m_cfg.url);
        m_vThread = std::thread(&LiveProvider::networkThread, this);
    } else {
        setStatus("Opening " + m_cfg.videoDevice);
#if defined(TVFORGE_QT_CAPTURE)
        m_qtCapture = std::make_unique<QtCapture>(m_cfg, this, !m_cfg.audioDevice.empty());
#else
        m_vThread = std::thread(&LiveProvider::videoThread, this);
        if (!m_cfg.audioDevice.empty())
            m_aThread = std::thread(&LiveProvider::audioThread, this);
#endif
    }
    return true;
}

void LiveProvider::captureAudio(const AVFrame* frame)
{
    m_resampler.convert(frame, m_captureSamples);
    m_audio.push(m_captureSamples.data(), m_captureSamples.size() / kAudioChannels);
    if (m_audio.frames() > size_t(kAudioRate) / 2)
        m_audio.dropOldest(size_t(kAudioRate) / 10);
}



int LiveProvider::interruptCb(void* opaque)
{
    return static_cast<LiveProvider*>(opaque)->m_stop.load() ? 1 : 0;
}

void LiveProvider::publishVideo(const AVFrame* f)
{
    // Keep a reference to the decoded picture only (no copy, no scaling here):
    // the encoder converts the frames it actually uses, at its own rate.
    std::lock_guard<std::mutex> lk(m_frameMutex);
    av_frame_unref(m_latest);
    if (av_frame_ref(m_latest, f) < 0)
        return;
    m_haveFrame = true;
    m_newFrame = true;
    m_videoFrames++;
}

bool LiveProvider::decodeLoop(AVFormatContext* fmt, int vIndex, int aIndex, AVCodecContext* vdec,
                              AVCodecContext* adec)
{
    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    std::vector<float> samples;
    bool ok = true;
    while (!m_stop) {
        const int r = av_read_frame(fmt, pkt);
        if (r == AVERROR(EAGAIN)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        if (r < 0) {
            ok = false;
            break;
        }
        if (pkt->stream_index == vIndex && vdec) {
            if (avcodec_send_packet(vdec, pkt) >= 0) {
                while (avcodec_receive_frame(vdec, frame) >= 0) {
                    publishVideo(frame);
                    av_frame_unref(frame);
                }
            }
        } else if (pkt->stream_index == aIndex && adec) {
            if (avcodec_send_packet(adec, pkt) >= 0) {
                while (avcodec_receive_frame(adec, frame) >= 0) {
                    m_resampler.convert(frame, samples);
                    m_audio.push(samples.data(), samples.size() / kAudioChannels);
                    if (m_audio.frames() > size_t(kAudioRate) / 2)
                        m_audio.dropOldest(size_t(kAudioRate) / 10);
                    av_frame_unref(frame);
                }
            }
        }
        av_packet_unref(pkt);
    }
    av_frame_free(&frame);
    av_packet_free(&pkt);
    return ok;
}

static AVCodecContext* openStreamDecoder(AVFormatContext* fmt, int idx, int threads = 0)
{
    if (idx < 0)
        return nullptr;
    const AVStream* st = fmt->streams[idx];
    const AVCodec* dec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!dec)
        return nullptr;
    AVCodecContext* ctx = avcodec_alloc_context3(dec);
    avcodec_parameters_to_context(ctx, st->codecpar);
    ctx->pkt_timebase = st->time_base;
    ctx->thread_count = threads;
    ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    if (avcodec_open2(ctx, dec, nullptr) < 0) {
        avcodec_free_context(&ctx);
        return nullptr;
    }
    return ctx;
}

void LiveProvider::videoThread()
{
    setThreadName("dvb-cam-video");
#if defined(_WIN32)
    const AVInputFormat* ifmt = av_find_input_format("dshow");
    std::string device = m_cfg.videoDevice;
    if (device.empty()) {
        const auto list = dshowDevices(AVMEDIA_TYPE_VIDEO);
        device = list.empty() ? std::string() : list.front().first;
    }
    const std::string url = "video=" + device;
#else
    const AVInputFormat* ifmt = av_find_input_format("video4linux2");
    const std::string url = m_cfg.videoDevice;
#endif
    while (!m_stop) {
        AVFormatContext* fmt = avformat_alloc_context();
        fmt->interrupt_callback = { &LiveProvider::interruptCb, this };
        AVDictionary* opts = nullptr;
        const std::string size =
            std::to_string(m_cfg.captureWidth) + "x" + std::to_string(m_cfg.captureHeight);
        av_dict_set(&opts, "video_size", size.c_str(), 0);
        av_dict_set(&opts, "framerate", std::to_string(m_cfg.captureFps).c_str(), 0);
#if defined(_WIN32)
        // DirectShow: compressed (MJPEG) or raw pixel format
        if (m_cfg.videoInputFormat == "mjpeg")
            av_dict_set(&opts, "vcodec", "mjpeg", 0);
        else if (!m_cfg.videoInputFormat.empty())
            av_dict_set(&opts, "pixel_format", m_cfg.videoInputFormat.c_str(), 0);
        av_dict_set(&opts, "rtbufsize", "128M", 0);
#else
        if (!m_cfg.videoInputFormat.empty())
            av_dict_set(&opts, "input_format", m_cfg.videoInputFormat.c_str(), 0);
#endif
        int r = avformat_open_input(&fmt, url.c_str(), ifmt, &opts);
        av_dict_free(&opts);
        if (r < 0) {
            setStatus("Camera " + m_cfg.videoDevice + ": " + averr(r));
            for (int i = 0; i < 20 && !m_stop; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        avformat_find_stream_info(fmt, nullptr);
        const int vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        AVCodecContext* dec = openStreamDecoder(fmt, vi, 2);
        if (!dec) {
            setStatus("Camera " + m_cfg.videoDevice + ": unsupported format");
        } else {
            setStatus("Camera " + m_cfg.videoDevice + " " + std::to_string(dec->width) + "x" +
                      std::to_string(dec->height));
            decodeLoop(fmt, vi, -1, dec, nullptr);
            if (!m_stop)
                setStatus("Camera " + m_cfg.videoDevice + " lost, retrying");
        }
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
    }
}

void LiveProvider::audioThread()
{
    setThreadName("dvb-cam-audio");
#if defined(_WIN32)
    const AVInputFormat* ifmt = av_find_input_format("dshow");
    std::string device = m_cfg.audioDevice;
    if (device == "default") {
        const auto list = dshowDevices(AVMEDIA_TYPE_AUDIO);
        if (list.empty())
            return;
        device = list.front().first;
    }
    const std::string url = "audio=" + device;
#else
    const AVInputFormat* ifmt = av_find_input_format("pulse");
    if (!ifmt)
        ifmt = av_find_input_format("alsa");
    const std::string url = m_cfg.audioDevice;
#endif
    while (!m_stop) {
        AVFormatContext* fmt = avformat_alloc_context();
        fmt->interrupt_callback = { &LiveProvider::interruptCb, this };
        AVDictionary* opts = nullptr;
        av_dict_set(&opts, "sample_rate", "48000", 0);
        av_dict_set(&opts, "channels", "2", 0);
#if defined(_WIN32)
        av_dict_set(&opts, "audio_buffer_size", "40", 0); // ms
#else
        av_dict_set(&opts, "fragment_size", "3840", 0);
#endif
        int r = avformat_open_input(&fmt, url.c_str(), ifmt, &opts);
        av_dict_free(&opts);
        if (r < 0) {
            for (int i = 0; i < 20 && !m_stop; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        const int ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        AVCodecContext* dec = openStreamDecoder(fmt, ai);
        if (dec)
            decodeLoop(fmt, -1, ai, nullptr, dec);
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
    }
}

void LiveProvider::networkThread()
{
    setThreadName("dvb-network");
    while (!m_stop) {
        AVFormatContext* fmt = avformat_alloc_context();
        fmt->interrupt_callback = { &LiveProvider::interruptCb, this };
        AVDictionary* opts = nullptr;
        av_dict_set(&opts, "probesize", "4000000", 0);
        av_dict_set(&opts, "analyzeduration", "3000000", 0);
        if (m_cfg.url.rfind("udp:", 0) == 0) {
            av_dict_set(&opts, "overrun_nonfatal", "1", 0);
            av_dict_set(&opts, "fifo_size", "500000", 0);
            av_dict_set(&opts, "timeout", "5000000", 0);
        } else {
            av_dict_set(&opts, "rw_timeout", "5000000", 0);
        }
        setStatus("Waiting for " + m_cfg.url);
        int r = avformat_open_input(&fmt, m_cfg.url.c_str(), nullptr, &opts);
        av_dict_free(&opts);
        if (r < 0) {
            setStatus("Waiting for " + m_cfg.url + " (" + averr(r) + ")");
            for (int i = 0; i < 10 && !m_stop; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        avformat_find_stream_info(fmt, nullptr);
        const int vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        const int ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, vi, nullptr, 0);
        AVCodecContext* vdec = openStreamDecoder(fmt, vi);
        AVCodecContext* adec = openStreamDecoder(fmt, ai);
        std::string st = "Receiving " + m_cfg.url;
        if (vdec)
            st += " " + std::to_string(vdec->width) + "x" + std::to_string(vdec->height);
        if (!adec)
            st += " (no audio)";
        setStatus(st);
        decodeLoop(fmt, vdec ? vi : -1, adec ? ai : -1, vdec, adec);
        avcodec_free_context(&vdec);
        avcodec_free_context(&adec);
        avformat_close_input(&fmt);
        if (!m_stop)
            setStatus("Stream interrupted, reconnecting");
    }
}

const AVFrame* LiveProvider::videoFrame(int64_t)
{
    AVFrame* raw = nullptr;
    {
        std::lock_guard<std::mutex> lk(m_frameMutex);
        if (!m_haveFrame)
            return m_noSignal;
        if (m_newFrame) {
            raw = av_frame_clone(m_latest);
            m_newFrame = false;
        }
    }
    if (raw) {
        m_conv->convert(raw, m_output);
        av_frame_free(&raw);
    }
    return m_output;
}

void LiveProvider::audioSamples(float* dst, int n)
{
    if (!m_audioStarted) {
        // wait for a small cushion before consuming, to avoid choppy start
        if (m_audio.frames() < size_t(kAudioRate) / 20) {
            std::fill(dst, dst + size_t(n) * kAudioChannels, 0.0f);
            return;
        }
        m_audioStarted = true;
    }
    if (m_audio.frames() > size_t(kAudioRate) / 4)
        m_audio.dropOldest(size_t(kAudioRate) / 10);
    if (m_audio.pop(dst, size_t(n)) < size_t(n) && m_audio.frames() == 0)
        m_audioStarted = false;
}

} // namespace tvforge
