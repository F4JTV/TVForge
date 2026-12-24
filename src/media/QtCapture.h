// SPDX-License-Identifier: GPL-3.0-or-later
//
// Camera and microphone capture with Qt Multimedia (used on Android, where
// FFmpeg has no capture device). The Qt objects live in the GUI thread; the
// pictures and the sound are handed to a CaptureSink from Qt's threads.
#pragma once

#include "MediaConfig.h"

#include <QImage>
#include <QVariantList>

#include <functional>
#include <memory>
#include <string>

struct AVFrame;
struct SwsContext;

namespace tvforge {

class CaptureSink
{
public:
    virtual ~CaptureSink() = default;
    virtual void captureVideo(const AVFrame* frame) = 0; // any picture format
    virtual void captureAudio(const AVFrame* frame) = 0; // any sample format / rate
    virtual void captureStatus(const std::string& status) = 0;
};

class QtCaptureWorker;
struct CaptureSinkRef;

class QtCapture
{
public:
    // Never blocks: the camera is opened later in the GUI thread.
    QtCapture(const MediaConfig& cfg, CaptureSink* sink, bool withAudio);
    // Detaches the sink at once; the Qt objects are deleted in the GUI thread.
    ~QtCapture();

private:
    std::shared_ptr<CaptureSinkRef> m_ref;
    QtCaptureWorker* m_worker = nullptr; // lives in the GUI thread
};

// Shows the camera while nothing is transmitted (GUI thread only).
class CameraPreview : public CaptureSink
{
public:
    explicit CameraPreview(std::function<void()> changed);
    ~CameraPreview() override;
    void start(const MediaConfig& cfg);
    void stop(); // the camera is released when this returns
    QImage image() const { return m_image; }
    std::string status() const { return m_status; }

    void captureVideo(const AVFrame* frame) override;
    void captureAudio(const AVFrame*) override {}
    void captureStatus(const std::string& status) override;

private:
    std::function<void()> m_changed;
    std::unique_ptr<QtCapture> m_capture;
    SwsContext* m_sws = nullptr;
    QImage m_image;
    std::string m_status;
};

// Cameras and microphones seen by Qt Multimedia: [{ path / id, name }]
struct QtCaptureDevices {
    static QVariantList cameras();
    static QVariantList audioInputs();
};

} // namespace tvforge
