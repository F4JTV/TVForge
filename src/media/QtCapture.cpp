// SPDX-License-Identifier: GPL-3.0-or-later
#include "QtCapture.h"
#include "FfmpegUtil.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QCamera>
#include <QCameraDevice>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QVariantMap>
#include <QVideoFrame>
#include <QVideoSink>
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QPermissions>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace tvforge {

// Sink pointer shared between the capture callbacks (Qt threads) and the
// owner, which clears it before going away.
struct CaptureSinkRef {
    std::mutex mutex;
    CaptureSink* sink = nullptr;
};

namespace {

// Rotation (clockwise, degrees) to apply to a picture to see it upright: on a
// phone, sensor mounting + screen orientation.
int frameRotation(const QVideoFrame& f)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    return (int(f.surfaceFormat().rotation()) + int(f.rotation())) % 360;
#else
    return int(f.rotationAngle()) % 360;
#endif
}

// Copies one 8-bit plane of w x h samples, turned clockwise by rot degrees.
// step: distance between two samples in the source (2 in interleaved chroma).
// Done in small blocks, to stay in the CPU cache.
void rotatePlane(const uint8_t* src, int stride, int step, int w, int h, uint8_t* dst, int dstStride, int rot)
{
    constexpr int kBlock = 32;
    for (int by = 0; by < h; by += kBlock) {
        for (int bx = 0; bx < w; bx += kBlock) {
            const int ey = std::min(by + kBlock, h), ex = std::min(bx + kBlock, w);
            for (int y = by; y < ey; y++) {
                const uint8_t* s = src + ptrdiff_t(y) * stride + ptrdiff_t(bx) * step;
                uint8_t* d;
                ptrdiff_t inc;
                if (rot == 90) {
                    d = dst + ptrdiff_t(bx) * dstStride + (h - 1 - y);
                    inc = dstStride;
                } else if (rot == 270) {
                    d = dst + ptrdiff_t(w - 1 - bx) * dstStride + y;
                    inc = -ptrdiff_t(dstStride);
                } else { // 180
                    d = dst + ptrdiff_t(h - 1 - y) * dstStride + (w - 1 - bx);
                    inc = -1;
                }
                for (int x = bx; x < ex; x++, s += step, d += inc)
                    *d = *s;
            }
        }
    }
}

// Copy of a YUV picture into a new AVFrame, turned upright, or nullptr for
// the formats left to QVideoFrame::toImage().
AVFrame* copyYuv(QVideoFrame& f)
{
    AVPixelFormat fmt = AV_PIX_FMT_NONE;
    bool swapUv = false;
    switch (f.pixelFormat()) {
    case QVideoFrameFormat::Format_NV12: fmt = AV_PIX_FMT_NV12; break;
    case QVideoFrameFormat::Format_NV21: fmt = AV_PIX_FMT_NV21; break;
    case QVideoFrameFormat::Format_YUV420P: fmt = AV_PIX_FMT_YUV420P; break;
    case QVideoFrameFormat::Format_YV12: fmt = AV_PIX_FMT_YUV420P; swapUv = true; break;
    case QVideoFrameFormat::Format_YUV422P: fmt = AV_PIX_FMT_YUV422P; break;
    case QVideoFrameFormat::Format_YUYV: fmt = AV_PIX_FMT_YUYV422; break;
    case QVideoFrameFormat::Format_UYVY: fmt = AV_PIX_FMT_UYVY422; break;
    default: return nullptr;
    }
    const int rot = frameRotation(f);
    const bool is420 = fmt == AV_PIX_FMT_NV12 || fmt == AV_PIX_FMT_NV21 || fmt == AV_PIX_FMT_YUV420P;
    if (rot != 0 && !is420)
        return nullptr;
    if (!f.map(QVideoFrame::ReadOnly))
        return nullptr;

    const int w = f.width(), h = f.height();
    const AVPixFmtDescriptor* d = av_pix_fmt_desc_get(fmt);
    const int planes = av_pix_fmt_count_planes(fmt);
    bool ok = f.planeCount() >= planes;
    for (int p = 0; ok && p < planes; p++) {
        const int rows = p == 0 ? h : AV_CEIL_RSHIFT(h, d->log2_chroma_h);
        const int bytes = av_image_get_linesize(fmt, w, p);
        ok = f.bits(p) && f.bytesPerLine(p) >= bytes &&
             size_t(f.mappedBytes(p)) >= size_t(f.bytesPerLine(p)) * size_t(rows - 1) + size_t(bytes);
    }

    AVFrame* out = av_frame_alloc();
    out->format = rot != 0 ? AV_PIX_FMT_YUV420P : fmt;
    out->width = rot == 90 || rot == 270 ? h : w;
    out->height = rot == 90 || rot == 270 ? w : h;
    if (!ok || av_frame_get_buffer(out, 32) < 0) {
        av_frame_free(&out);
        f.unmap();
        return nullptr;
    }
    if (rot != 0) {
        const int cw = (w + 1) / 2, ch = (h + 1) / 2;
        rotatePlane(f.bits(0), f.bytesPerLine(0), 1, w, h, out->data[0], out->linesize[0], rot);
        for (int c = 0; c < 2; c++) { // U, then V
            const uint8_t* src;
            int stride, step;
            if (fmt == AV_PIX_FMT_YUV420P) {
                const int p = swapUv ? 2 - c : 1 + c;
                src = f.bits(p);
                stride = f.bytesPerLine(p);
                step = 1;
            } else {
                src = f.bits(1) + (fmt == AV_PIX_FMT_NV12 ? c : 1 - c);
                stride = f.bytesPerLine(1);
                step = 2;
            }
            rotatePlane(src, stride, step, cw, ch, out->data[1 + c], out->linesize[1 + c], rot);
        }
    } else {
        for (int p = 0; p < planes; p++) {
            const int src = swapUv && p > 0 ? 3 - p : p;
            const int rows = p == 0 ? h : AV_CEIL_RSHIFT(h, d->log2_chroma_h);
            av_image_copy_plane(out->data[p], out->linesize[p], f.bits(src), f.bytesPerLine(src),
                                av_image_get_linesize(fmt, w, p), rows);
        }
    }
    f.unmap();
    return out;
}

} // namespace

class QtCaptureWorker : public QObject
{
public:
    QtCaptureWorker(const MediaConfig& cfg, std::shared_ptr<CaptureSinkRef> ref, bool audio)
        : m_cfg(cfg), m_ref(std::move(ref)), m_wantAudio(audio)
    {
    }

    ~QtCaptureWorker() override
    {
        if (m_camera)
            m_camera->stop();
        if (m_audio)
            m_audio->stop();
    }

    // GUI thread
    void begin()
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        // one permission dialog at a time: camera, then microphone
        withPermission(QCameraPermission{}, [this](bool granted) {
            if (granted)
                startCamera();
            else
                status("Camera permission refused (Android settings > Apps > TVForge)");
            if (m_wantAudio)
                withPermission(QMicrophonePermission{}, [this](bool ok) {
                    if (ok)
                        startAudio();
                });
        });
#else
        startCamera();
        if (m_wantAudio)
            startAudio();
#endif
    }

private:
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    template <typename Permission, typename Done>
    void withPermission(const Permission& perm, Done done)
    {
        switch (qApp->checkPermission(perm)) {
        case Qt::PermissionStatus::Granted:
            done(true);
            break;
        case Qt::PermissionStatus::Denied:
            done(false);
            break;
        case Qt::PermissionStatus::Undetermined:
            status("Waiting for the permission");
            qApp->requestPermission(perm, this, [done](const QPermission& p) {
                done(p.status() == Qt::PermissionStatus::Granted);
            });
            break;
        }
    }
#endif

    void status(const std::string& s)
    {
        std::lock_guard<std::mutex> lk(m_ref->mutex);
        if (m_ref->sink)
            m_ref->sink->captureStatus(s);
    }

    void startCamera()
    {
        QCameraDevice dev = QMediaDevices::defaultVideoInput();
        const QByteArray want = QByteArray::fromStdString(m_cfg.videoDevice);
        for (const QCameraDevice& d : QMediaDevices::videoInputs()) {
            if (!want.isEmpty() && d.id() == want)
                dev = d;
        }
        if (dev.isNull()) {
            status("No camera found");
            return;
        }
        m_camera = new QCamera(dev, this);
        // closest mode to the requested size and rate, preferring YUV
        QCameraFormat best;
        double bestScore = 1e18;
        for (const QCameraFormat& f : dev.videoFormats()) {
            const QSize r = f.resolution();
            double score = std::abs(r.width() * r.height() - m_cfg.captureWidth * m_cfg.captureHeight) / 1000.0;
            if (f.maxFrameRate() + 0.5 < m_cfg.captureFps)
                score += 1e6;
            if (f.pixelFormat() == QVideoFrameFormat::Format_Jpeg)
                score += 1e5; // would need decoding
            if (score < bestScore) {
                bestScore = score;
                best = f;
            }
        }
        if (!best.isNull())
            m_camera->setCameraFormat(best);
        connect(m_camera, &QCamera::errorOccurred, this, [this](QCamera::Error, const QString& e) {
            status("Camera: " + e.toStdString());
        });
        // The session and the sink are created here, in the GUI thread. The
        // camera delivers its pictures from a thread of its own, and Qt then
        // queues them to the thread that owns the sink: that thread must run
        // an event loop, or no picture ever comes out.
        createSink();
        m_session = new QMediaCaptureSession(this);
        m_session->setCamera(m_camera);
        m_session->setVideoSink(m_videoSink);
        m_camera->start();
        const QSize r = best.isNull() ? QSize() : best.resolution();
        status("Camera " + dev.description().toStdString() +
               (r.isValid() ? " " + std::to_string(r.width()) + "x" + std::to_string(r.height()) : ""));
        qInfo("TVForge: camera \"%s\" started, %dx%d %g-%g fps", qPrintable(dev.description()), r.width(),
              r.height(), best.minFrameRate(), best.maxFrameRate());
        QTimer::singleShot(5000, this, [this] {
            if (m_frames == 0) {
                qWarning("TVForge: no picture from the camera (active=%d error=\"%s\")", m_camera->isActive(),
                         qPrintable(m_camera->errorString()));
                status("The camera is open but sends no picture: try another capture size, "
                       "or close the other apps that use the camera");
            }
        });
    }

    void createSink()
    {
        m_videoSink = new QVideoSink(this);
        connect(m_videoSink, &QVideoSink::videoFrameChanged, this,
                [this](const QVideoFrame& frame) { videoFrame(frame); });
    }

    // GUI thread
    void videoFrame(const QVideoFrame& frame)
    {
        QVideoFrame f(frame);
        if (!f.isValid())
            return;
        // phones may run the camera at 60 pictures/s: keep what is needed
        const qint64 now = m_clock.isValid() ? m_clock.nsecsElapsed() : (m_clock.start(), 0);
        if (m_frames > 0 && double(now - m_lastFrame) < 0.6e9 / std::max(1, m_cfg.captureFps))
            return;
        m_lastFrame = now;
        if (m_frames++ == 0)
            qInfo("TVForge: first camera picture, %dx%d, format %d, rotation %d", f.width(), f.height(),
                  int(f.pixelFormat()), frameRotation(f));

        AVFrame* av = copyYuv(f);
        QImage img;
        if (!av) {
            img = f.toImage().convertToFormat(QImage::Format_RGB32);
            if (img.isNull())
                return;
            av = av_frame_alloc();
            av->format = AV_PIX_FMT_BGR0; // QImage::Format_RGB32 in memory (little endian)
            av->width = img.width();
            av->height = img.height();
            av->data[0] = img.bits();
            av->linesize[0] = int(img.bytesPerLine());
        }
        av->sample_aspect_ratio = AVRational{ 1, 1 };
        {
            std::lock_guard<std::mutex> lk(m_ref->mutex);
            if (m_ref->sink)
                m_ref->sink->captureVideo(av); // copies or references the picture
        }
        av_frame_free(&av);
    }

    void startAudio()
    {
        QAudioDevice dev = QMediaDevices::defaultAudioInput();
        const QByteArray want = QByteArray::fromStdString(m_cfg.audioDevice);
        for (const QAudioDevice& d : QMediaDevices::audioInputs()) {
            if (want != "default" && d.id() == want)
                dev = d;
        }
        if (dev.isNull())
            return;
        QAudioFormat fmt;
        fmt.setSampleRate(48000);
        fmt.setChannelCount(2);
        fmt.setSampleFormat(QAudioFormat::Int16);
        if (!dev.isFormatSupported(fmt)) {
            fmt.setChannelCount(1);
            if (!dev.isFormatSupported(fmt))
                fmt = dev.preferredFormat();
        }
        m_format = fmt;
        m_audio = new QAudioSource(dev, fmt, this);
        m_audio->setBufferSize(fmt.bytesForDuration(100000));
        m_audioIo = m_audio->start();
        if (!m_audioIo)
            return;
        connect(m_audioIo, &QIODevice::readyRead, this, [this] { readAudio(); });
    }

    // GUI thread
    void readAudio()
    {
        const QByteArray data = m_audioIo->readAll();
        const int bpf = m_format.bytesPerFrame();
        if (bpf <= 0 || data.size() < bpf)
            return;
        AVSampleFormat sf;
        switch (m_format.sampleFormat()) {
        case QAudioFormat::UInt8: sf = AV_SAMPLE_FMT_U8; break;
        case QAudioFormat::Int16: sf = AV_SAMPLE_FMT_S16; break;
        case QAudioFormat::Int32: sf = AV_SAMPLE_FMT_S32; break;
        case QAudioFormat::Float: sf = AV_SAMPLE_FMT_FLT; break;
        default: return;
        }
        AVFrame* f = av_frame_alloc();
        f->format = sf;
        f->sample_rate = m_format.sampleRate();
        av_channel_layout_default(&f->ch_layout, m_format.channelCount());
        f->nb_samples = int(data.size() / bpf);
        f->data[0] = reinterpret_cast<uint8_t*>(const_cast<char*>(data.constData()));
        f->linesize[0] = f->nb_samples * bpf;
        f->extended_data = f->data;
        {
            std::lock_guard<std::mutex> lk(m_ref->mutex);
            if (m_ref->sink)
                m_ref->sink->captureAudio(f);
        }
        f->extended_data = nullptr;
        f->data[0] = nullptr;
        av_channel_layout_uninit(&f->ch_layout);
        av_frame_free(&f);
    }

    MediaConfig m_cfg;
    std::shared_ptr<CaptureSinkRef> m_ref;
    bool m_wantAudio;
    // created in the GUI thread, children of this object
    QMediaCaptureSession* m_session = nullptr;
    QVideoSink* m_videoSink = nullptr;
    QCamera* m_camera = nullptr;
    QElapsedTimer m_clock;
    qint64 m_lastFrame = 0;
    uint64_t m_frames = 0;
    QAudioSource* m_audio = nullptr;
    QIODevice* m_audioIo = nullptr;
    QAudioFormat m_format;
};

QtCapture::QtCapture(const MediaConfig& cfg, CaptureSink* sink, bool withAudio)
    : m_ref(std::make_shared<CaptureSinkRef>())
{
    m_ref->sink = sink;
    auto* w = new QtCaptureWorker(cfg, m_ref, withAudio);
    w->moveToThread(qApp->thread());
    m_worker = w;
    QMetaObject::invokeMethod(w, [w] { w->begin(); }, Qt::QueuedConnection);
}

QtCapture::~QtCapture()
{
    {
        std::lock_guard<std::mutex> lk(m_ref->mutex);
        m_ref->sink = nullptr;
    }
    if (!m_worker)
        return;
    if (QThread::currentThread() == m_worker->thread())
        delete m_worker; // the camera is free again when this returns
    else
        m_worker->deleteLater();
}

// --- preview without transmitting --------------------------------------------

CameraPreview::CameraPreview(std::function<void()> changed) : m_changed(std::move(changed)) {}

CameraPreview::~CameraPreview()
{
    stop();
    sws_freeContext(m_sws);
}

void CameraPreview::start(const MediaConfig& cfg)
{
    stop();
    m_capture = std::make_unique<QtCapture>(cfg, this, false);
}

void CameraPreview::stop()
{
    m_capture.reset();
    m_image = QImage();
    m_status.clear();
}

void CameraPreview::captureVideo(const AVFrame* f)
{
    // fitted into 480 x 270, as during transmission
    const double k = std::min(480.0 / f->width, 270.0 / f->height);
    const QSize size(std::max(16, int(f->width * k) & ~1), std::max(16, int(f->height * k) & ~1));
    m_sws = sws_getCachedContext(m_sws, f->width, f->height, AVPixelFormat(f->format), size.width(), size.height(),
                                 AV_PIX_FMT_BGR0, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
    if (!m_sws)
        return;
    QImage img(size, QImage::Format_RGB32);
    uint8_t* dst[4] = { img.bits(), nullptr, nullptr, nullptr };
    int stride[4] = { int(img.bytesPerLine()), 0, 0, 0 };
    sws_scale(m_sws, f->data, f->linesize, 0, f->height, dst, stride);
    m_image = img;
    if (m_changed)
        m_changed();
}

void CameraPreview::captureStatus(const std::string& s)
{
    m_status = s;
    if (m_changed)
        m_changed();
}

QVariantList QtCaptureDevices::cameras()
{
    QVariantList out;
    for (const QCameraDevice& d : QMediaDevices::videoInputs()) {
        QString pos;
        if (d.position() == QCameraDevice::FrontFace)
            pos = QObject::tr(" (front)");
        else if (d.position() == QCameraDevice::BackFace)
            pos = QObject::tr(" (back)");
        QVariantMap m;
        m["path"] = QString::fromUtf8(d.id());
        m["name"] = d.description() + pos;
        out.push_back(m);
    }
    return out;
}

QVariantList QtCaptureDevices::audioInputs()
{
    QVariantList out;
    QVariantMap none;
    none["id"] = QString();
    none["name"] = QObject::tr("No audio (silence)");
    out.push_back(none);
    QVariantMap def;
    def["id"] = QString("default");
    def["name"] = QObject::tr("Default microphone");
    out.push_back(def);
    for (const QAudioDevice& d : QMediaDevices::audioInputs()) {
        QVariantMap m;
        m["id"] = QString::fromUtf8(d.id());
        m["name"] = d.description();
        out.push_back(m);
    }
    return out;
}

} // namespace tvforge
