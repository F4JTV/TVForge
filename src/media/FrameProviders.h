// SPDX-License-Identifier: GPL-3.0-or-later
//
// Sources of raw pictures and sound for the encoder. The encoder pulls one
// video frame per output frame period and a fixed number of audio samples
// per audio frame; the output timeline is clocked by the HackRF through the
// TS FIFO back-pressure, so sources never need their own pacing.
#pragma once

#include "FfmpegUtil.h"
#include "MediaConfig.h"
#include "QtCapture.h"

#include <QImage>

#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tvforge {

constexpr int kAudioRate = 48000;
constexpr int kAudioChannels = 2;

// Converts any decoded picture into the encoder format (W x H, YUV 4:2:0),
// letterboxing/pillarboxing to keep the source display aspect ratio.
class VideoConverter
{
public:
    VideoConverter(int width, int height, AVRational targetSar, int swsFlags = SWS_BILINEAR);
    ~VideoConverter();
    // Writes into dst (allocated by the converter if needed).
    void convert(const AVFrame* src, AVFrame* dst);
    AVFrame* allocTarget() const;
    void fillBlack(AVFrame* f) const;

private:
    int m_w, m_h;
    AVRational m_sar;
    int m_swsFlags;
    SwsContext* m_sws = nullptr;
    int m_srcW = 0, m_srcH = 0, m_srcFmt = -1;
    int m_lastRw = 0, m_lastRh = 0;
};

// Converts any decoded audio into interleaved float stereo at 48 kHz.
class AudioResampler
{
public:
    ~AudioResampler();
    void convert(const AVFrame* src, std::vector<float>& out);

private:
    SwrContext* m_swr = nullptr;
    int m_inRate = 0, m_inFmt = -1;
    AVChannelLayout m_inLayout{};
    bool m_hasLayout = false;
};

// Thread-safe interleaved stereo sample FIFO.
class AudioFifo
{
public:
    void push(const float* s, size_t frames);
    // Pops exactly n frames, padding with silence; returns frames really read.
    size_t pop(float* dst, size_t n);
    size_t frames() const;
    void dropOldest(size_t keepFrames);
    void clear();
    void padSilence(size_t frames);
    void trimNewest(size_t frames);

private:
    mutable std::mutex m_mutex;
    std::deque<float> m_data;
};

class FrameProvider
{
public:
    virtual ~FrameProvider() = default;
    virtual bool open(std::string& error) = 0;
    // Picture for output frame index n (time n * fpsDen / fpsNum). Never null.
    virtual const AVFrame* videoFrame(int64_t n) = 0;
    // Output frame n will not be encoded (encoder too slow): advance the
    // source as cheaply as possible.
    virtual void skipVideoFrame(int64_t n) { videoFrame(n); }
    // Fills n interleaved stereo frames (48 kHz).
    virtual void audioSamples(float* dst, int n) = 0;
    virtual std::string status() const { return {}; }
    virtual void close() {}
};

std::unique_ptr<FrameProvider> createFrameProvider(const MediaConfig& cfg);

// ---------------------------------------------------------------------------

class TestPatternProvider : public FrameProvider
{
public:
    explicit TestPatternProvider(const MediaConfig& cfg);
    ~TestPatternProvider() override;
    bool open(std::string& error) override;
    const AVFrame* videoFrame(int64_t n) override;
    void skipVideoFrame(int64_t) override {}
    void audioSamples(float* dst, int n) override;
    std::string status() const override { return "Test pattern"; }

private:
    void drawBackground();
    MediaConfig m_cfg;
    QImage m_background;
    QImage m_canvas;
    AVFrame* m_frame = nullptr;
    SwsContext* m_sws = nullptr;
    int64_t m_audioPos = 0;
    double m_phase = 0.0;
};

class FileProvider : public FrameProvider
{
public:
    explicit FileProvider(const MediaConfig& cfg);
    ~FileProvider() override;
    bool open(std::string& error) override;
    const AVFrame* videoFrame(int64_t n) override;
    void skipVideoFrame(int64_t n) override { advance(n, false); }
    void audioSamples(float* dst, int n) override;
    std::string status() const override;
    void close() override;

private:
    const AVFrame* advance(int64_t n, bool convert);
    struct QueuedFrame {
        double t;
        AVFrame* f;
    };
    bool openFile(std::string& error);
    bool decodeMore(); // false at EOF (after flushing)
    void handleDecodedVideo(AVFrame* f);
    void handleDecodedAudio(AVFrame* f);
    void maybeLoop(double now);
    void restart();

    MediaConfig m_cfg;
    AVFormatContext* m_fmt = nullptr;
    AVCodecContext* m_vdec = nullptr;
    AVCodecContext* m_adec = nullptr;
    int m_vIndex = -1, m_aIndex = -1;
    std::unique_ptr<VideoConverter> m_conv;
    AudioResampler m_resampler;
    AudioFifo m_audio;
    std::deque<QueuedFrame> m_queue; // decoded pictures (references)
    AVFrame* m_currentRaw = nullptr; // decoded picture shown now
    AVFrame* m_current = nullptr;    // m_currentRaw in the encoder format
    bool m_convertPending = false;
    AVFrame* m_black = nullptr;
    AVFrame* m_tmp = nullptr;
    AVPacket* m_pkt = nullptr;
    bool m_eof = false;
    double m_loopBase = 0.0;    // output time at which the current pass started
    double m_videoEnd = 0.0;    // end time (file timeline) of the last video frame
    double m_startTime = 0.0;   // file timeline origin
    int64_t m_audioOut = 0;     // audio frames delivered
    int64_t m_audioPassStart = 0;
    int64_t m_audioDecodedPass = 0;
    double m_lastVideoReq = 0.0;
    int m_loops = 0;
    bool m_ended = false;
    std::vector<float> m_tmpAudio;
    std::string m_error;
};

#if defined(TVFORGE_QT_CAPTURE)
class QtCapture;
#endif

// Camera + microphone, or a network URL (UDP, SRT, ...). Capture devices:
// V4L2 + PulseAudio/ALSA on Linux, DirectShow on Windows (both through
// FFmpeg), Qt Multimedia when built with TVFORGE_QT_CAPTURE (Android).
class LiveProvider : public FrameProvider, public CaptureSink
{
public:
    LiveProvider(const MediaConfig& cfg, bool network);
    ~LiveProvider() override;
    bool open(std::string& error) override;
    const AVFrame* videoFrame(int64_t n) override;
    void skipVideoFrame(int64_t) override {}
    void audioSamples(float* dst, int n) override;
    std::string status() const override;
    void close() override;

    // CaptureSink (Qt Multimedia capture)
    void captureVideo(const AVFrame* frame) override { publishVideo(frame); }
    void captureAudio(const AVFrame* frame) override;
    void captureStatus(const std::string& s) override { setStatus(s); }

private:
    void videoThread();
    void audioThread();
    void networkThread();
    bool decodeLoop(AVFormatContext* fmt, int vIndex, int aIndex, AVCodecContext* vdec,
                    AVCodecContext* adec);
    static int interruptCb(void* opaque);
    void publishVideo(const AVFrame* f);
    void setStatus(const std::string& s);

    MediaConfig m_cfg;
    bool m_network;
    std::atomic<bool> m_stop{ false };
    std::thread m_vThread, m_aThread;
    std::unique_ptr<VideoConverter> m_conv;
    std::mutex m_frameMutex;
    AVFrame* m_latest = nullptr;  // last decoded picture (reference), capture thread
    AVFrame* m_output = nullptr;  // converted picture handed to the encoder
    bool m_newFrame = false;
    AVFrame* m_noSignal = nullptr;
    bool m_haveFrame = false;
    AudioResampler m_resampler;
    AudioFifo m_audio;
    bool m_audioStarted = false;
    std::atomic<uint64_t> m_videoFrames{ 0 };
    mutable std::mutex m_statusMutex;
    std::string m_status;
    QImage m_noSignalImage;
    std::vector<float> m_captureSamples;
#if defined(TVFORGE_QT_CAPTURE)
    std::unique_ptr<QtCapture> m_qtCapture;
#endif
};

} // namespace tvforge
