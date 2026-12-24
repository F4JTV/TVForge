// SPDX-License-Identifier: GPL-3.0-or-later
#include "MediaPipeline.h"
#include "../core/FileIo.h"
#include "../core/ThreadUtil.h"
#include "../core/AvFifo.h"
#include "../core/TsFifo.h"
#include "FfmpegUtil.h"
#include "FrameProviders.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <cstdlib>
#include <fstream>
#include <future>

namespace tvforge {

// ---------------------------------------------------------------------------
// bitrate helpers

int maxVideoBitrate(double muxrate, int audioBitrate)
{
    // TS/PES overhead ~4 %, PSI/SI ~60 kbit/s, PCR and stuffing margin.
    // TS/PES overhead ~6 %, plus PSI/SI, PCR and stuffing margin: ~90 kbit/s
    // normally. Low-rate (DATV) multiplexes send their SI tables at the slower
    // TR 101 290 repetition rates (see SiInjector), but still pay ~25-50 kbit/s
    // of per-picture PES header and packet stuffing.
    // The encoders also overshoot more at very low rates: keep more headroom.
    const double reserve = std::min(90000.0, 65000.0 + 0.03 * muxrate);
    const double avail = (muxrate - 1.06 * audioBitrate - reserve) * (muxrate < kLowRateMux ? 0.85 : 0.94);
    return int(std::max(0.0, avail));
}

int recommendedVideoBitrate(VideoCodec codec, int width, int height)
{
    const int px = width * height;
    const bool hd1080 = px >= 1920 * 1080;
    const bool hd720 = px >= 1280 * 720;
    switch (codec) {
    case VideoCodec::Mpeg2:
        return hd1080 ? 15000000 : (hd720 ? 12000000 : 6000000);
    case VideoCodec::H264:
        return hd1080 ? 8000000 : (hd720 ? 5000000 : 2500000);
    case VideoCodec::Hevc:
        return hd1080 ? 5000000 : (hd720 ? 3000000 : 1500000);
    }
    return 4000000;
}

int MediaPipeline::effectiveVideoBitrate(const MediaConfig& cfg)
{
    const int maxBr = maxVideoBitrate(cfg.muxrate, cfg.audioBitrate);
    int br = cfg.videoBitrate > 0 ? cfg.videoBitrate
                                  : recommendedVideoBitrate(cfg.videoCodec, cfg.width, cfg.height);
    if (cfg.videoCodec == VideoCodec::Mpeg2)
        br = std::min(br, cfg.width * cfg.height > 720 * 576 ? 80000000 : 15000000);
    return std::min(br, maxBr);
}

// ---------------------------------------------------------------------------

struct MediaPipeline::Impl {
    std::unique_ptr<FrameProvider> provider;
    AVCodecContext* venc = nullptr;
    AVCodecContext* aenc = nullptr;
    AVFormatContext* oc = nullptr;
    AVStream* vst = nullptr;
    AVStream* ast = nullptr;
    AVIOContext* avio = nullptr;
    std::unique_ptr<SiInjector> si;
    std::vector<uint8_t> carry;
    std::vector<uint8_t> batch;
    TsFifo* fifo = nullptr;
    bool lowLatency = false; // video encoder without look-ahead / B-frames
    bool writeFailed = false;
    uint64_t packets = 0;
    SwsContext* previewSws = nullptr;
    AVPacket* pkt = nullptr;

    ~Impl()
    {
        if (oc) {
            avio_context_free(&oc->pb);
            avformat_free_context(oc);
        }
        avcodec_free_context(&venc);
        avcodec_free_context(&aenc);
        av_packet_free(&pkt);
        if (previewSws)
            sws_freeContext(previewSws);
        if (provider)
            provider->close();
    }

    bool flushBatch()
    {
        if (batch.empty())
            return true;
        const bool ok = fifo->push(batch.data(), batch.size() / 188);
        batch.clear();
        return ok;
    }

#if LIBAVFORMAT_VERSION_MAJOR >= 61
    static int writeCb(void* opaque, const uint8_t* buf, int size)
#else
    static int writeCb(void* opaque, uint8_t* buf, int size)
#endif
    {
        Impl* d = static_cast<Impl*>(opaque);
        d->carry.insert(d->carry.end(), buf, buf + size);
        size_t pos = 0;
        while (d->carry.size() - pos >= 188) {
            uint8_t* p = d->carry.data() + pos;
            if (p[0] != 0x47) { // resync (should not happen with mpegts muxer)
                pos++;
                continue;
            }
            d->si->process(p);
            d->batch.insert(d->batch.end(), p, p + 188);
            d->packets++;
            pos += 188;
            if (d->batch.size() >= 188 * 64 && !d->flushBatch()) {
                d->writeFailed = true;
                return AVERROR_EXIT;
            }
        }
        d->carry.erase(d->carry.begin(), d->carry.begin() + long(pos));
        if (!d->flushBatch()) {
            d->writeFailed = true;
            return AVERROR_EXIT;
        }
        return size;
    }
};

MediaPipeline::MediaPipeline() = default;

MediaPipeline::~MediaPipeline() { stop(); }

void MediaPipeline::setError(const std::string& e)
{
    std::lock_guard<std::mutex> lk(m_statsMutex);
    m_stats.error = e;
}

void MediaPipeline::setStatus(const std::string& s)
{
    std::lock_guard<std::mutex> lk(m_statsMutex);
    m_stats.status = s;
}

MediaStats MediaPipeline::stats() const
{
    std::lock_guard<std::mutex> lk(m_statsMutex);
    MediaStats s = m_stats;
    if (d && d->provider && m_cfg.source != SourceType::TsFile)
        s.status = d->provider->status();
    return s;
}

std::vector<PreviewPicture> MediaPipeline::takePreviews()
{
    std::vector<PreviewPicture> out;
    std::lock_guard<std::mutex> lk(m_previewMutex);
    out.swap(m_previews);
    return out;
}

// time: place of the picture in the programme (s). busy: the encoder is too
// slow for real time, keep the CPU for it.
void MediaPipeline::updatePreview(const AVFrame* f, double time, bool busy)
{
    if (!m_previewWanted) {
        m_previewNext = 0.0;
        return;
    }
    if (time + 0.005 < m_previewNext)
        return; // 50 pictures/s: one in two
    m_previewNext = std::max(m_previewNext + 0.04, time + 0.02);
    if (busy)
        m_previewNext = time + 0.2;
    const double dar = double(f->width) * std::max(1, f->sample_aspect_ratio.num) /
                       std::max(1, f->sample_aspect_ratio.den) / f->height;
    const int pw = 480;
    const int ph = std::max(2, int(std::lround(pw / dar)) & ~1);
    d->previewSws = sws_getCachedContext(d->previewSws, f->width, f->height,
                                         AVPixelFormat(f->format), pw, ph, AV_PIX_FMT_BGRA,
                                         SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!d->previewSws)
        return;
    QImage img(pw, ph, QImage::Format_RGB32);
    uint8_t* dst[4] = { img.bits(), nullptr, nullptr, nullptr };
    int dstStride[4] = { int(img.bytesPerLine()), 0, 0, 0 };
    sws_scale(d->previewSws, f->data, f->linesize, 0, f->height, dst, dstStride);
    {
        std::lock_guard<std::mutex> lk(m_previewMutex);
        if (m_previews.size() >= 64) // nobody takes them
            m_previews.erase(m_previews.begin(), m_previews.begin() + 32);
        m_previews.push_back({ img, time });
    }
}

static const AVCodec* findVideoEncoder(VideoCodec c)
{
    switch (c) {
    case VideoCodec::Mpeg2:
        return avcodec_find_encoder_by_name("mpeg2video");
    case VideoCodec::H264:
        return avcodec_find_encoder_by_name("libx264");
    case VideoCodec::Hevc:
        return avcodec_find_encoder_by_name("libx265");
    }
    return nullptr;
}

static const char* audioEncoderName(AudioCodec c)
{
    switch (c) {
    case AudioCodec::Mp2:
        return "mp2";
    case AudioCodec::Aac:
        return "aac";
    case AudioCodec::Ac3:
        return "ac3";
    case AudioCodec::Eac3:
        return "eac3";
    }
    return "mp2";
}

bool MediaPipeline::start(const MediaConfig& cfg, TsFifo* fifo, std::string& error)
{
    stop();
    m_cfg = cfg;
    m_fifo = fifo;
    m_av = nullptr;
    m_stop = false;
    m_previewNext = 0.0;
    {
        std::lock_guard<std::mutex> lk(m_statsMutex);
        m_stats = MediaStats();
    }
    d = std::make_unique<Impl>();
    d->fifo = fifo;
    if (cfg.muxrate < 100000) {
        error = "Invalid multiplex bitrate";
        return false;
    }
    if (cfg.source != SourceType::TsFile && maxVideoBitrate(cfg.muxrate, cfg.audioBitrate) < kMinVideoBitrate) {
        error = "Not enough bitrate left for the video (" +
                std::to_string(maxVideoBitrate(cfg.muxrate, cfg.audioBitrate) / 1000) +
                " kbit/s): lower the audio bitrate or use a higher symbol rate / code rate";
        return false;
    }

    if (cfg.source == SourceType::TsFile) {
        File f;
        if (!f.open(cfg.tsPath, "rb")) {
            error = "Cannot open TS file " + cfg.tsPath;
            return false;
        }
        m_running = true;
        m_thread = std::thread(&MediaPipeline::replayThread, this);
        return true;
    }

    // The source, the decoders and the encoders are opened from the encoder
    // thread itself, after it has lowered its priority, so that every codec
    // and capture thread they create inherits the lower priority.
    std::promise<std::string> opened;
    std::future<std::string> result = opened.get_future();
    m_running = true;
    m_thread = std::thread([this, &opened]() {
        setThreadName("dvb-encoder");
        lowerThreadPriority();
        std::string err;
        const bool ok = openEncoding(err);
        opened.set_value(ok ? std::string() : (err.empty() ? std::string("Cannot open the source") : err));
        if (ok)
            encodeThread();
        else
            m_running = false;
    });
    error = result.get();
    if (!error.empty()) {
        m_thread.join();
        d.reset();
        return false;
    }
    return true;
}

bool MediaPipeline::startAnalog(const MediaConfig& cfg, AvFifo* fifo, std::string& error)
{
    stop();
    m_cfg = cfg;
    m_fifo = nullptr;
    m_av = fifo;
    m_stop = false;
    m_previewNext = 0.0;
    {
        std::lock_guard<std::mutex> lk(m_statsMutex);
        m_stats = MediaStats();
    }
    d = std::make_unique<Impl>();
    if (cfg.source == SourceType::TsFile) {
        error = "The TS source cannot be used in the analogue modes: play the file as a video file";
        return false;
    }
    std::promise<std::string> opened;
    std::future<std::string> result = opened.get_future();
    m_running = true;
    m_thread = std::thread([this, &opened]() {
        setThreadName("dvb-avsource");
        lowerThreadPriority();
        std::string err;
        d->provider = createFrameProvider(m_cfg);
        bool ok = d->provider != nullptr;
        if (!ok)
            err = "Unsupported source";
        else
            ok = d->provider->open(err);
        opened.set_value(ok ? std::string() : (err.empty() ? std::string("Cannot open the source") : err));
        if (ok)
            analogThread();
        else
            m_running = false;
    });
    error = result.get();
    if (!error.empty()) {
        m_thread.join();
        d.reset();
        return false;
    }
    return true;
}

// Analogue modes: the pictures (scaled to the active raster) and the sound
// (resampled to 32 kHz) go to the analogue modulator without encoding. The
// queue back-pressure paces the source, as the TS FIFO does for encoding.
void MediaPipeline::analogThread()
{
    const double fps = double(m_cfg.fpsNum) / m_cfg.fpsDen;
    const int w = m_cfg.width, h = m_cfg.height;
    constexpr int kChunk = 1536; // 32 ms at 48 kHz = 1024 samples at 32 kHz
    std::vector<float> abuf(size_t(kChunk) * kAudioChannels);
    std::vector<int16_t> obuf(size_t(kChunk) * kAudioChannels);
    SwrContext* swr = nullptr;
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    bool ok = swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_S16, int(AnalogModulator::kAudioRate),
                                  &stereo, AV_SAMPLE_FMT_FLT, kAudioRate, 0, nullptr) >= 0 &&
              swr_init(swr) >= 0;
    SwsContext* sws = nullptr;
    int64_t vN = 0, aN = 0, vStat = 0;
    auto tStat = std::chrono::steady_clock::now();
    while (ok && !m_stop) {
        const double vt = double(vN) / fps;
        const double at = double(aN) / kAudioRate;
        if (vt <= at) {
            const AVFrame* f = d->provider->videoFrame(vN);
            sws = sws_getCachedContext(sws, f->width, f->height, AVPixelFormat(f->format), w, h,
                                       AV_PIX_FMT_BGR0, SWS_BICUBIC, nullptr, nullptr, nullptr);
            std::vector<uint32_t> pix = m_av->takeBuffer();
            uint8_t* dst[4] = { reinterpret_cast<uint8_t*>(pix.data()), nullptr, nullptr, nullptr };
            const int dstStride[4] = { w * 4, 0, 0, 0 };
            if (sws)
                sws_scale(sws, f->data, f->linesize, 0, f->height, dst, dstStride);
            if (!m_av->pushFrame(std::move(pix), m_cfg.aspect))
                break;
            updatePreview(f, vt, false);
            vN++;
        } else {
            d->provider->audioSamples(abuf.data(), kChunk);
            const uint8_t* in[1] = { reinterpret_cast<const uint8_t*>(abuf.data()) };
            uint8_t* out[1] = { reinterpret_cast<uint8_t*>(obuf.data()) };
            const int n = swr_convert(swr, out, kChunk, in, kChunk);
            if (n > 0 && !m_av->pushAudio(obuf.data(), size_t(n)))
                break;
            aN += kChunk;
        }
        const auto now = std::chrono::steady_clock::now();
        const double el = std::chrono::duration<double>(now - tStat).count();
        if (el >= 1.0) {
            std::lock_guard<std::mutex> lk(m_statsMutex);
            m_stats.encodedFps = double(vN - vStat) / el;
            vStat = vN;
            tStat = now;
        }
    }
    if (!ok && !m_stop)
        setError("Cannot set up the sound resampler");
    sws_freeContext(sws);
    swr_free(&swr);
    m_running = false;
}

AVCodecContext* MediaPipeline::openVideoEncoder(bool lowLatency, std::string& error)
{
    const MediaConfig& cfg = m_cfg;
    const AVCodec* vc = findVideoEncoder(cfg.videoCodec);
    if (!vc) {
        error = "Video encoder not available in this FFmpeg build";
        return nullptr;
    }
    const int vbr = effectiveVideoBitrate(cfg);
    const double fps = double(cfg.fpsNum) / cfg.fpsDen;
    const int gop = cfg.gopFrames > 0 ? cfg.gopFrames : std::max(1, int(std::lround(fps)));
    AVCodecContext* v = avcodec_alloc_context3(vc);
    v->width = cfg.width;
    v->height = cfg.height;
    v->pix_fmt = AV_PIX_FMT_YUV420P;
    v->time_base = AVRational{ cfg.fpsDen, cfg.fpsNum };
    v->framerate = AVRational{ cfg.fpsNum, cfg.fpsDen };
    if (cfg.width == 720 && (cfg.height == 576 || cfg.height == 480))
        v->sample_aspect_ratio = cfg.sdWide ? AVRational{ 64, 45 } : AVRational{ 16, 15 };
    else
        v->sample_aspect_ratio = AVRational{ 1, 1 };
    v->bit_rate = vbr;
    v->rc_max_rate = vbr;
    v->gop_size = gop;
    v->thread_count = 0;
    v->color_range = AVCOL_RANGE_MPEG;
    AVDictionary* vopts = nullptr;
    char params[512];
    // lowLatency: no look-ahead and no B-frames, so that what goes into the
    // encoder comes out at once (live sources, and the real-time fallback).
    switch (cfg.videoCodec) {
    case VideoCodec::Mpeg2: {
        const int vbv = cfg.width * cfg.height > 720 * 576 ? 9781248 : 1835008;
        v->rc_min_rate = vbr;
        v->rc_buffer_size = vbv;
        v->rc_initial_buffer_occupancy = vbv * 3 / 4;
        v->max_b_frames = lowLatency ? 0 : 2;
        v->gop_size = std::min(gop, 15);
        break;
    }
    case VideoCodec::H264:
        v->rc_buffer_size = vbr;
        v->max_b_frames = lowLatency ? 0 : 2;
        av_dict_set(&vopts, "preset", cfg.preset.c_str(), 0);
        if (lowLatency)
            av_dict_set(&vopts, "tune", "zerolatency", 0);
        av_dict_set(&vopts, "profile", "high", 0);
        std::snprintf(params, sizeof(params),
                      "nal-hrd=cbr:force-cfr=1:aud=1:keyint=%d:min-keyint=%d:scenecut=0", gop, gop);
        av_dict_set(&vopts, "x264-params", params, 0);
        break;
    case VideoCodec::Hevc:
        v->rc_buffer_size = vbr;
        av_dict_set(&vopts, "preset", cfg.preset.c_str(), 0);
        if (lowLatency)
            av_dict_set(&vopts, "tune", "zerolatency", 0);
        std::snprintf(params, sizeof(params),
                      "repeat-headers=1:aud=1:hrd=1:keyint=%d:min-keyint=%d:open-gop=0:"
                      "scenecut=0:log-level=warning",
                      gop, gop);
        av_dict_set(&vopts, "x265-params", params, 0);
        break;
    }
    int r = avcodec_open2(v, vc, &vopts);
    av_dict_free(&vopts);
    if (r < 0) {
        error = "Cannot open video encoder: " + averr(r);
        avcodec_free_context(&v);
        return nullptr;
    }
    return v;
}

bool MediaPipeline::openEncoding(std::string& error)
{
    const MediaConfig& cfg = m_cfg;
    d->provider = createFrameProvider(cfg);
    if (!d->provider) {
        error = "Unsupported source";
        return false;
    }
    if (!d->provider->open(error))
        return false;

    // ---- video encoder
    const int vbr = effectiveVideoBitrate(cfg);
    const bool live = cfg.source == SourceType::Webcam || cfg.source == SourceType::Network;
    d->venc = openVideoEncoder(live, error);
    if (!d->venc)
        return false;
    d->lowLatency = live;
    AVCodecContext* v = d->venc;

    // ---- audio encoder
    const AVCodec* ac = avcodec_find_encoder_by_name(audioEncoderName(cfg.audioCodec));
    if (!ac) {
        error = std::string("Audio encoder ") + audioEncoderName(cfg.audioCodec) + " not available";
        return false;
    }
    AVCodecContext* a = avcodec_alloc_context3(ac);
    d->aenc = a;
    a->sample_rate = kAudioRate;
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    av_channel_layout_copy(&a->ch_layout, &stereo);
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100) // FFmpeg 7.1
    const void* fmts = nullptr;
    int nfmts = 0;
    a->sample_fmt = avcodec_get_supported_config(nullptr, ac, AV_CODEC_CONFIG_SAMPLE_FORMAT, 0, &fmts,
                                                 &nfmts) >= 0 && fmts && nfmts > 0
                        ? static_cast<const AVSampleFormat*>(fmts)[0]
                        : AV_SAMPLE_FMT_FLTP;
#else
    a->sample_fmt = ac->sample_fmts ? ac->sample_fmts[0] : AV_SAMPLE_FMT_FLTP;
#endif
    a->bit_rate = cfg.audioBitrate;
    a->time_base = AVRational{ 1, kAudioRate };
    if (cfg.audioCodec == AudioCodec::Aac)
        a->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    int r = avcodec_open2(a, ac, nullptr);
    if (r < 0) {
        error = "Cannot open audio encoder: " + averr(r);
        return false;
    }

    // ---- muxer
    avformat_alloc_output_context2(&d->oc, nullptr, "mpegts", nullptr);
    if (!d->oc) {
        error = "Cannot create MPEG-TS muxer";
        return false;
    }
    const int ioSize = 188 * 64;
    uint8_t* ioBuf = static_cast<uint8_t*>(av_malloc(ioSize));
    d->avio = avio_alloc_context(ioBuf, ioSize, 1, d.get(), nullptr, &Impl::writeCb, nullptr);
    d->oc->pb = d->avio;
    d->oc->flags |= AVFMT_FLAG_CUSTOM_IO;
    d->oc->max_delay = 700000;

    const ServiceInfo& si = cfg.service;
    d->vst = avformat_new_stream(d->oc, nullptr);
    d->vst->id = si.pmtPid + 1;
    avcodec_parameters_from_context(d->vst->codecpar, v);
    d->vst->time_base = v->time_base;
    d->ast = avformat_new_stream(d->oc, nullptr);
    d->ast->id = si.pmtPid + 2;
    avcodec_parameters_from_context(d->ast->codecpar, a);
    d->ast->time_base = a->time_base;
    av_dict_set(&d->ast->metadata, "language", cfg.audioLanguage.c_str(), 0);
    av_dict_set(&d->oc->metadata, "service_name", si.serviceName.c_str(), 0);
    av_dict_set(&d->oc->metadata, "service_provider", si.providerName.c_str(), 0);

    AVDictionary* mopts = nullptr;
    av_dict_set_int(&mopts, "muxrate", int64_t(std::floor(cfg.muxrate)), 0);
    av_dict_set_int(&mopts, "mpegts_transport_stream_id", si.transportStreamId, 0);
    av_dict_set_int(&mopts, "mpegts_original_network_id", si.originalNetworkId, 0);
    av_dict_set_int(&mopts, "mpegts_service_id", si.serviceId, 0);
    av_dict_set_int(&mopts, "mpegts_pmt_start_pid", si.pmtPid, 0);
    av_dict_set_int(&mopts, "mpegts_start_pid", si.pmtPid + 1, 0);
    av_dict_set(&mopts, "mpegts_flags", "+system_b", 0);
    av_dict_set(&mopts, "pcr_period", "30", 0);
    av_dict_set(&mopts, "pat_period", std::to_string(patPeriodFor(cfg.muxrate)).c_str(), 0);
    av_dict_set(&mopts, "sdt_period", "1", 0);
    d->si = std::make_unique<SiInjector>(si, std::floor(cfg.muxrate), 1.0);
    r = avformat_write_header(d->oc, &mopts);
    av_dict_free(&mopts);
    if (r < 0) {
        error = "Cannot start MPEG-TS muxer: " + averr(r);
        return false;
    }
    d->pkt = av_packet_alloc();
    {
        std::lock_guard<std::mutex> lk(m_statsMutex);
        m_stats.videoBitrate = vbr;
    }
    return true;
}

void MediaPipeline::stop()
{
    m_stop = true;
    if (m_fifo)
        m_fifo->close();
    if (m_av)
        m_av->close();
    if (m_thread.joinable())
        m_thread.join();
    d.reset();
    m_running = false;
}

void MediaPipeline::encodeThread()
{
    AVCodecContext* v = d->venc;
    AVCodecContext* a = d->aenc;
    const double fps = double(m_cfg.fpsNum) / m_cfg.fpsDen;
    const int aFrame = a->frame_size > 0 ? a->frame_size : 1152;
    AVFrame* af = av_frame_alloc();
    af->nb_samples = aFrame;
    af->format = a->sample_fmt;
    av_channel_layout_copy(&af->ch_layout, &a->ch_layout);
    af->sample_rate = kAudioRate;
    av_frame_get_buffer(af, 0);
    std::vector<float> abuf(size_t(aFrame) * kAudioChannels);

    double videoOutT = 0.0; // programme time of the last video packet out of the encoder
    auto encodeWrite = [&](AVCodecContext* enc, AVFrame* frame, AVStream* st) -> bool {
        int r = avcodec_send_frame(enc, frame);
        if (r < 0 && r != AVERROR(EAGAIN))
            return false;
        while ((r = avcodec_receive_packet(enc, d->pkt)) >= 0) {
            if (enc == v && d->pkt->dts != AV_NOPTS_VALUE)
                videoOutT = std::max(videoOutT, double(d->pkt->dts) * av_q2d(enc->time_base));
            d->pkt->stream_index = st->index;
            av_packet_rescale_ts(d->pkt, enc->time_base, st->time_base);
            r = av_interleaved_write_frame(d->oc, d->pkt);
            if (r < 0)
                return false;
        }
        return r == AVERROR(EAGAIN) || r == AVERROR_EOF;
    };

    int64_t vN = 0, aN = 0, vEncoded = 0;
    auto tStat = std::chrono::steady_clock::now();
    int64_t vStat = 0;
    uint64_t skipped = 0;

    // Real-time guard. Once on air the encoder must deliver programme time at
    // least as fast as the transmitter consumes it, otherwise the TS FIFO
    // runs empty. Its speed is measured on what comes out of the encoder
    // (codecs such as x265 work asynchronously), over the time it was not
    // waiting for room in the FIFO. When it is too slow, only a fraction
    // (encodeRatio) of the video frames is encoded: the receiver shows each
    // picture a little longer, the transport stream stays continuous.
    double encodeRatio = 1.0;
    bool wasOnAir = false;
    auto tWin = std::chrono::steady_clock::now();
    int64_t waitWin = 0;
    double outWin = 0.0;
    static const bool debugGuard = std::getenv("TVFORGE_DEBUG") != nullptr;
    // Developer aid: TVFORGE_SKIPTEST=N skips one frame in N (tests frame skipping)
    const int skipTest = std::max(0, std::getenv("TVFORGE_SKIPTEST")
                                         ? std::atoi(std::getenv("TVFORGE_SKIPTEST"))
                                         : 0);
    bool ok = true;
    while (!m_stop && ok) {
        const double vt = double(vN) / fps;
        const double at = double(aN) / kAudioRate;
        if (vt <= at) {
            const bool onAir = !d->fifo->waitingForData();
            const auto now = std::chrono::steady_clock::now();
            if (onAir != wasOnAir || vEncoded == 0) {
                wasOnAir = onAir;
                tWin = now + (vEncoded == 0 ? std::chrono::milliseconds(1500)
                                             : std::chrono::milliseconds(0)); // codec start-up
                waitWin = d->fifo->pushWaitNs();
                outWin = videoOutT;
            }
            // Evaluated before going on air too, so that a too slow encoder is
            // adapted while the buffers are still being filled.
            if (now - tWin >= std::chrono::milliseconds(500)) {
                const double wall = std::chrono::duration<double>(now - tWin).count();
                const int64_t w = d->fifo->pushWaitNs();
                const double active = std::max(1e-3, wall - double(w - waitWin) * 1e-9);
                const double speed = (videoOutT - outWin) / active; // programme s per CPU s
                const double fill = double(d->fifo->size()) / double(d->fifo->capacity());
                const double before = encodeRatio;
                if (fill < 0.9 && speed < 1.15 && !d->lowLatency) {
                    // Too slow, with look-ahead: skipping frames would only make
                    // the look-ahead span longer. Restart the video encoder
                    // without look-ahead (the frames it still holds are
                    // dropped; the new one starts with a key frame) and skip
                    // frames from there.
                    std::string err;
                    if (AVCodecContext* nv = openVideoEncoder(true, err)) {
                        avcodec_free_context(&d->venc);
                        d->venc = v = nv;
                        d->lowLatency = true;
                        encodeRatio = std::clamp(speed / 1.25, 0.02, 1.0);
                    }
                } else if (fill < 0.9 && speed < 1.15) {
                    // too slow: scale the encoded frame rate to the measured speed
                    encodeRatio = std::clamp(std::min(encodeRatio * speed / 1.25, encodeRatio * 0.95),
                                             0.02, 1.0);
                    if (onAir && fill < 0.3)
                        encodeRatio = std::max(0.02, encodeRatio * 0.7);
                } else if (encodeRatio < 1.0 && fill > 0.85 && active < 0.6 * wall) {
                    // well ahead again: try a higher frame rate
                    encodeRatio = std::min(1.0, encodeRatio * 1.1);
                }
                if (debugGuard && (encodeRatio < 1.0 || before < 1.0))
                    std::fprintf(stderr,
                                 "guard: fill=%.0f%% speed=%.2f active=%.2f ratio %.2f->%.2f%s\n",
                                 fill * 100, speed, active / wall, before, encodeRatio,
                                 d->lowLatency ? " (low latency)" : "");
                tWin = now;
                waitWin = w;
                outWin = videoOutT;
            }
            // Encode frame n when the running count n * ratio steps up
            bool skip = vEncoded > 0 && encodeRatio < 1.0 &&
                        std::floor(double(vN + 1) * encodeRatio) ==
                            std::floor(double(vN) * encodeRatio);
            if (onAir && skipTest > 1 && vEncoded > 0 && vN % skipTest == 0)
                skip = true;
            if (skip) {
                d->provider->skipVideoFrame(vN);
                skipped++;
                vN++;
                continue;
            }
            const AVFrame* src = d->provider->videoFrame(vN);
            AVFrame* f = av_frame_clone(src);
            if (!f) {
                ok = false;
                break;
            }
            f->pts = vN;
            f->pict_type = AV_PICTURE_TYPE_NONE;
            f->sample_aspect_ratio = v->sample_aspect_ratio;
            ok = encodeWrite(v, f, d->vst);
            updatePreview(f, vt, encodeRatio < 1.0);
            av_frame_free(&f);
            vN++;
            vEncoded++;
        } else {
            d->provider->audioSamples(abuf.data(), aFrame);
            av_frame_make_writable(af);
            if (af->format == AV_SAMPLE_FMT_S16) {
                int16_t* o = reinterpret_cast<int16_t*>(af->data[0]);
                for (size_t i = 0; i < abuf.size(); i++)
                    o[i] = int16_t(std::clamp(abuf[i], -1.0f, 1.0f) * 32767.0f);
            } else if (af->format == AV_SAMPLE_FMT_FLTP) {
                float* l = reinterpret_cast<float*>(af->data[0]);
                float* rch = reinterpret_cast<float*>(af->data[1]);
                for (int i = 0; i < aFrame; i++) {
                    l[i] = abuf[size_t(2 * i)];
                    rch[i] = abuf[size_t(2 * i + 1)];
                }
            } else if (af->format == AV_SAMPLE_FMT_S16P) {
                int16_t* l = reinterpret_cast<int16_t*>(af->data[0]);
                int16_t* rch = reinterpret_cast<int16_t*>(af->data[1]);
                for (int i = 0; i < aFrame; i++) {
                    l[i] = int16_t(std::clamp(abuf[size_t(2 * i)], -1.0f, 1.0f) * 32767.0f);
                    rch[i] = int16_t(std::clamp(abuf[size_t(2 * i + 1)], -1.0f, 1.0f) * 32767.0f);
                }
            } else if (af->format == AV_SAMPLE_FMT_FLT) {
                std::memcpy(af->data[0], abuf.data(), abuf.size() * sizeof(float));
            }
            af->pts = aN;
            ok = encodeWrite(a, af, d->ast);
            aN += aFrame;
        }
        const auto now = std::chrono::steady_clock::now();
        const double el = std::chrono::duration<double>(now - tStat).count();
        if (el >= 1.0) {
            std::lock_guard<std::mutex> lk(m_statsMutex);
            m_stats.encodedFps = double(vEncoded - vStat) / el;
            m_stats.packets = d->packets;
            m_stats.skippedFrames = skipped;
            vStat = vEncoded;
            tStat = now;
        }
    }
    if (!ok && !m_stop && !d->writeFailed)
        setError("Encoding error");
    av_frame_free(&af);
    m_running = false;
}

// ---------------------------------------------------------------------------
// TS file replay with PCR-locked rate adaptation

namespace {

inline uint16_t pidOf(const uint8_t* p) { return uint16_t(((p[1] & 0x1F) << 8) | p[2]); }

inline bool readPcr(const uint8_t* p, int64_t& pcr)
{
    const int afc = (p[3] >> 4) & 3;
    if (afc < 2 || p[4] == 0 || !(p[5] & 0x10))
        return false;
    const int64_t base = (int64_t(p[6]) << 25) | (int64_t(p[7]) << 17) | (int64_t(p[8]) << 9) |
                         (int64_t(p[9]) << 1) | (p[10] >> 7);
    const int64_t ext = (int64_t(p[10] & 1) << 8) | p[11];
    pcr = base * 300 + ext;
    return true;
}

inline void writePcr(uint8_t* p, int64_t pcr)
{
    const int64_t kWrap = (int64_t(1) << 33) * 300;
    pcr %= kWrap;
    if (pcr < 0)
        pcr += kWrap;
    const int64_t base = pcr / 300;
    const int64_t ext = pcr % 300;
    p[6] = uint8_t(base >> 25);
    p[7] = uint8_t(base >> 17);
    p[8] = uint8_t(base >> 9);
    p[9] = uint8_t(base >> 1);
    p[10] = uint8_t(((base & 1) << 7) | 0x7E | ((ext >> 8) & 1));
    p[11] = uint8_t(ext & 0xFF);
}

inline int64_t readTs(const uint8_t* q)
{
    return (int64_t((q[0] >> 1) & 7) << 30) | (int64_t(q[1]) << 22) | (int64_t(q[2] >> 1) << 15) |
           (int64_t(q[3]) << 7) | (q[4] >> 1);
}

inline void writeTs(uint8_t* q, int64_t v)
{
    v &= (int64_t(1) << 33) - 1;
    q[0] = uint8_t((q[0] & 0xF0) | ((v >> 29) & 0x0E) | 1);
    q[1] = uint8_t(v >> 22);
    q[2] = uint8_t(((v >> 14) & 0xFE) | 1);
    q[3] = uint8_t(v >> 7);
    q[4] = uint8_t(((v << 1) & 0xFE) | 1);
}

bool readPesPts(const uint8_t* p, int64_t& pts)
{
    const int afc = (p[3] >> 4) & 3;
    if (!(afc & 1))
        return false;
    int off = 4;
    if (afc & 2)
        off += 1 + p[4];
    if (off + 14 > 188)
        return false;
    const uint8_t* q = p + off;
    if (q[0] != 0 || q[1] != 0 || q[2] != 1 || !((q[7] >> 6) & 2))
        return false;
    pts = readTs(q + 9);
    return true;
}

void shiftPesTimestamps(uint8_t* p, int64_t offset90k)
{
    if (!(p[1] & 0x40))
        return;
    const int afc = (p[3] >> 4) & 3;
    if (!(afc & 1))
        return;
    int off = 4;
    if (afc & 2)
        off += 1 + p[4];
    if (off + 19 > 188)
        return;
    uint8_t* q = p + off;
    if (q[0] != 0 || q[1] != 0 || q[2] != 1)
        return;
    const uint8_t sid = q[3];
    if (sid == 0xBC || sid == 0xBE || sid == 0xBF || sid == 0xF0 || sid == 0xF1 || sid == 0xFF ||
        sid == 0xF2 || sid == 0xF8)
        return;
    const int flags = (q[7] >> 6) & 3;
    if (flags & 2)
        writeTs(q + 9, readTs(q + 9) + offset90k);
    if (flags == 3)
        writeTs(q + 14, readTs(q + 14) + offset90k);
}

struct InPacket {
    uint8_t data[188];
    int64_t index;       // packet index in the file (incl. null packets)
    double t;            // presentation time in seconds on the output timeline
    int64_t ptsOffset90k; // PTS/DTS shift of the pass this packet belongs to
};

} // namespace

void MediaPipeline::replayThread()
{
    setThreadName("dvb-tsreplay");
    lowerThreadPriority();
    File f;
    f.open(m_cfg.tsPath, "rb");
    // detect packet size
    std::vector<uint8_t> probe(204 * 8);
    const size_t got = f.read(probe.data(), probe.size());
    int psize = 188, skip = 0;
    for (int cand : { 188, 192, 204 }) {
        for (int pre : { 0, 4 }) {
            if (cand != 192 && pre)
                continue;
            bool ok = got >= size_t(cand * 5);
            for (int k = 0; ok && k < 5; k++)
                ok = probe[size_t(k * cand + pre)] == 0x47;
            if (ok) {
                psize = cand;
                skip = pre;
                goto found;
            }
        }
    }
found:
    f.rewind();

    const double rOut = std::floor(m_cfg.muxrate);
    const double slotDur = 1504.0 / rOut;
    std::deque<InPacket> unresolved, ready;
    std::vector<uint8_t> raw(static_cast<size_t>(psize));
    int pcrPid = -1;
    bool haveAnchor = false;
    int64_t anchorIndex = 0;
    double anchorT = 0.0;
    double perPacket = 1504.0 / rOut; // estimate of input packet duration
    int64_t pcr0 = 0, lastPcr = 0;
    bool havePcr0 = false;
    int64_t fileIndex = 0;
    double loopOffset = 0.0, segOffset = 0.0;
    double lastT = 0.0;
    int64_t ptsOffset90k = 0;
    int64_t firstPts = -1, lastPts = -1, ptsStep = -1, prevPts = 0; // PCR stream PTS in this pass
    int loops = 0;
    uint8_t cc[8192];
    std::memset(cc, 0xFF, sizeof(cc));
    std::vector<uint8_t> batch;
    batch.reserve(188 * 128);
    uint64_t slot = 0;
    uint64_t dataPackets = 0;
    double rateWindowStart = -1.0;
    uint64_t rateWindowPackets = 0;
    auto statT = std::chrono::steady_clock::now();

    auto resolve = [&](int64_t uptoIndex, double uptoT) {
        // assign times by linear interpolation between anchors
        const double span = double(uptoIndex - anchorIndex);
        for (auto& p : unresolved) {
            if (span > 0)
                p.t = anchorT + (uptoT - anchorT) * double(p.index - anchorIndex) / span;
            else
                p.t = uptoT;
            ready.push_back(p);
        }
        unresolved.clear();
    };

    auto readOne = [&](InPacket& ip) -> bool {
        if (!f.readAll(raw.data(), size_t(psize)))
            return false;
        std::memcpy(ip.data, raw.data() + skip, 188);
        ip.index = fileIndex++;
        ip.ptsOffset90k = ptsOffset90k;
        return true;
    };

    auto emitPacket = [&](const uint8_t* p) -> bool {
        batch.insert(batch.end(), p, p + 188);
        slot++;
        if (batch.size() >= 188 * 128) {
            const bool ok = m_fifo->push(batch.data(), batch.size() / 188);
            batch.clear();
            return ok;
        }
        return true;
    };

    uint8_t nullPkt[188];
    std::memset(nullPkt, 0xFF, sizeof(nullPkt));
    nullPkt[0] = 0x47;
    nullPkt[1] = 0x1F;
    nullPkt[2] = 0xFF;
    nullPkt[3] = 0x10;

    setStatus("Replaying " + m_cfg.tsPath);
    bool eof = false;
    while (!m_stop) {
        // keep enough resolved input ahead of the output clock
        while (!eof && (ready.empty() || ready.back().t < double(slot) * slotDur + 0.2)) {
            InPacket ip;
            if (!readOne(ip)) {
                // end of file: extrapolate remaining packets, then loop
                double t = haveAnchor ? anchorT : 0.0;
                for (auto& p : unresolved) {
                    p.t = t + double(p.index - anchorIndex) * perPacket;
                    ready.push_back(p);
                }
                unresolved.clear();
                double endT = ready.empty() ? lastT : ready.back().t + perPacket;
                if (!m_cfg.loop || fileIndex == 0) {
                    eof = true;
                    break;
                }
                // Next pass: PCR_out = pcr0 + t * 27 MHz, so PTS/DTS are shifted by the
                // start time of the pass. The pass length comes from the PTS of the PCR
                // stream (exact frame cadence), falling back to the PCR timeline.
                double passDur = endT - loopOffset;
                if (firstPts >= 0 && lastPts > firstPts && ptsStep > 0) {
                    const double d = double(lastPts - firstPts + ptsStep) / 90000.0;
                    if (d > 0.5 * passDur && d < 1.5 * passDur)
                        passDur = d;
                }
                firstPts = lastPts = ptsStep = -1;
                endT = loopOffset + passDur;
                loopOffset = endT;
                segOffset = 0.0;
                ptsOffset90k = int64_t(std::llround(endT * 90000.0));
                f.rewind();
                fileIndex = 0;
                haveAnchor = false;
                havePcr0 = false;
                loops++;
                setStatus("Replaying " + m_cfg.tsPath + " (loop " + std::to_string(loops) + ")");
                continue;
            }
            const uint16_t pid = pidOf(ip.data);
            if (pcrPid < 0) {
                int64_t pcr;
                if (readPcr(ip.data, pcr))
                    pcrPid = pid;
            }
            if (pid == pcrPid && (ip.data[1] & 0x40)) {
                int64_t pts;
                if (readPesPts(ip.data, pts)) {
                    // min/max PTS of the pass and the smallest positive step (frame
                    // duration), robust to B-frame reordering
                    if (lastPts >= 0) {
                        const int64_t step = pts > prevPts ? pts - prevPts : prevPts - pts;
                        if (step > 0 && step < 90000 && (ptsStep < 0 || step < ptsStep))
                            ptsStep = step;
                    }
                    prevPts = pts;
                    if (firstPts < 0 || pts < firstPts)
                        firstPts = pts;
                    if (pts > lastPts)
                        lastPts = pts;
                }
            }
            int64_t pcr;
            if (pid == pcrPid && readPcr(ip.data, pcr)) {
                if (!havePcr0) {
                    pcr0 = pcr;
                    lastPcr = pcr;
                    havePcr0 = true;
                }
                int64_t delta = pcr - lastPcr;
                const int64_t kWrap = (int64_t(1) << 33) * 300;
                if (delta < -kWrap / 2)
                    delta += kWrap;
                double t = haveAnchor ? anchorT + double(delta) / 27e6 : loopOffset + segOffset;
                const double expected =
                    haveAnchor ? anchorT + double(ip.index - anchorIndex) * perPacket : t;
                if (haveAnchor && (delta < 0 || delta > 27000000LL)) {
                    // PCR discontinuity: continue the timeline at the nominal rate
                    t = expected;
                    const double jump = double(delta) / 27e6 - (expected - anchorT);
                    segOffset -= jump;
                    ptsOffset90k -= int64_t(std::llround(jump * 90000.0));
                    ip.ptsOffset90k = ptsOffset90k;
                }
                if (haveAnchor && ip.index > anchorIndex && t > anchorT)
                    perPacket = (t - anchorT) / double(ip.index - anchorIndex);
                unresolved.push_back(ip);
                resolve(ip.index, t);
                haveAnchor = true;
                anchorIndex = ip.index;
                anchorT = t;
                lastPcr = pcr;
            } else {
                if (pid == 0x1FFF)
                    continue; // drop input stuffing
                if (!haveAnchor) {
                    ip.t = loopOffset + segOffset;
                    ready.push_back(ip);
                } else {
                    unresolved.push_back(ip);
                }
            }
        }

        const double slotT = double(slot) * slotDur;
        if (!ready.empty() && ready.front().t <= slotT + slotDur * 0.5) {
            InPacket& p = ready.front();
            const uint16_t pid = pidOf(p.data);
            // continuity counter rewrite (keeps CC continuous across loops)
            const int afc = (p.data[3] >> 4) & 3;
            uint8_t c = cc[pid];
            if (afc & 1)
                c = uint8_t((c + 1) & 0x0F);
            else if (c == 0xFF)
                c = 0;
            cc[pid] = c;
            p.data[3] = uint8_t((p.data[3] & 0xF0) | (c & 0x0F));
            int64_t pcr;
            if (readPcr(p.data, pcr)) {
                if (pid == pcrPid) {
                    writePcr(p.data, pcr0 + int64_t(std::llround(slotT * 27e6)));
                } else {
                    // Other programmes of a multiplex have their own clock: keep it,
                    // shifted like their PTS/DTS (loops) and by the re-timing of
                    // this packet (sent at slotT instead of its original time p.t).
                    writePcr(p.data, pcr + p.ptsOffset90k * 300 +
                                         int64_t(std::llround((slotT - p.t) * 27e6)));
                }
            }
            if (p.ptsOffset90k != 0)
                shiftPesTimestamps(p.data, p.ptsOffset90k);
            lastT = p.t;
            const double late = slotT - p.t;
            if (!emitPacket(p.data))
                break;
            ready.pop_front();
            dataPackets++;
            if (rateWindowStart < 0)
                rateWindowStart = p.t;
            rateWindowPackets++;
            {
                std::lock_guard<std::mutex> lk(m_statsMutex);
                m_stats.overload = late > 0.5;
            }
        } else {
            if (eof && ready.empty() && unresolved.empty()) {
                setStatus("End of TS file");
            }
            if (!emitPacket(nullPkt))
                break;
        }

        const auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration<double>(now - statT).count() >= 1.0) {
            statT = now;
            std::lock_guard<std::mutex> lk(m_statsMutex);
            const double span = lastT - rateWindowStart;
            if (span > 0.5)
                m_stats.inputBitrate = double(rateWindowPackets) * 1504.0 / span;
            if (span > 5.0) {
                rateWindowStart = -1;
                rateWindowPackets = 0;
            }
            m_stats.packets = slot;
        }
    }
    if (!batch.empty())
        m_fifo->push(batch.data(), batch.size() / 188);
    m_running = false;
}

} // namespace tvforge
