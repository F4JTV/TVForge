// SPDX-License-Identifier: GPL-3.0-or-later
//
// Produces the constant-bitrate MPEG-TS that feeds the modulator: either by
// encoding a FrameProvider (webcam, file, test pattern, network) with FFmpeg
// and muxing it at exactly the channel bitrate, or by replaying an existing
// .ts file with PCR-based rate adaptation.
#pragma once

#include "MediaConfig.h"
#include "PreviewPicture.h"


#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct AVFrame;
struct AVCodecContext;

namespace tvforge {

class TsFifo;
class AvFifo;

struct MediaStats {
    double encodedFps = 0.0;
    double videoBitrate = 0.0;   // configured encoder bitrate (bit/s)
    double inputBitrate = 0.0;   // TS replay: measured source bitrate
    uint64_t packets = 0;
    std::string status;
    std::string error;
    bool overload = false;       // source bitrate above channel capacity
    uint64_t skippedFrames = 0;  // frames not encoded to keep up with real time
};

class MediaPipeline
{
public:
    MediaPipeline();
    ~MediaPipeline();

    // Starts the producer thread. Returns false with an error message if the
    // source cannot be opened.
    bool start(const MediaConfig& cfg, TsFifo* fifo, std::string& error);
    // Analogue modes: raw pictures and sound for the analogue modulator
    bool startAnalog(const MediaConfig& cfg, AvFifo* fifo, std::string& error);
    void stop();
    bool running() const { return m_running; }

    MediaStats stats() const;
    // Small RGB pictures of what is being encoded (none for TS replay), about
    // 25 per second while wanted. takePreviews() returns the new ones.
    void setPreviewWanted(bool wanted) { m_previewWanted = wanted; }
    std::vector<PreviewPicture> takePreviews();

    // Effective video bitrate chosen for this configuration.
    static int effectiveVideoBitrate(const MediaConfig& cfg);

private:
    bool openEncoding(std::string& error);
    AVCodecContext* openVideoEncoder(bool lowLatency, std::string& error);
    void encodeThread();
    void replayThread();
    void analogThread();
    void setError(const std::string& e);
    void setStatus(const std::string& s);
    void updatePreview(const ::AVFrame* f, double time, bool busy);

    struct Impl;
    std::unique_ptr<Impl> d;
    MediaConfig m_cfg;
    TsFifo* m_fifo = nullptr;
    AvFifo* m_av = nullptr;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false };
    std::atomic<bool> m_running{ false };
    mutable std::mutex m_statsMutex;
    MediaStats m_stats;
    mutable std::mutex m_previewMutex;
    std::vector<PreviewPicture> m_previews;
    std::atomic<bool> m_previewWanted{ false };
    double m_previewNext = 0.0;
};

} // namespace tvforge
