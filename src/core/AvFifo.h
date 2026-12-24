// SPDX-License-Identifier: GPL-3.0-or-later
//
// Raw picture and sound queue for the analogue modes, between the media
// pipeline (producer, blocking when full -> real-time pacing, like the TS
// FIFO of the digital modes) and the analogue modulator (two consumers: the
// picture thread and the sound thread).
#pragma once

#include "../modulator/AnalogModulator.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace tvforge {

class AvFifo : public AnalogSource
{
public:
    AvFifo(size_t frameCapacity, double audioSeconds, int width, int height);

    // ---- producer
    // An empty picture buffer to fill (width * height pixels, 0x00RRGGBB)
    std::vector<uint32_t> takeBuffer();
    // Queues a picture; blocks while the queue is full. False once closed.
    bool pushFrame(std::vector<uint32_t>&& pixels, float ratio);
    // Queues interleaved stereo samples at 32 kHz; blocks while full.
    bool pushAudio(const int16_t* stereo, size_t frames);
    void close();

    // ---- consumers (AnalogSource)
    const uint32_t* nextFrame(float* ratio) override;
    const int16_t* nextAudio(size_t* frames) override;

    // ---- status
    size_t size() const; // queued pictures
    size_t capacity() const { return m_frameCap; }
    uint64_t underflows() const { return m_frameUnderflows.load(); }
    uint64_t audioUnderflows() const { return m_audioUnderflows.load(); }
    int64_t pushWaitNs() const { return m_pushWaitNs.load(); }
    // Before transmission the consumers wait for data; afterwards a missing
    // picture repeats the previous one and missing sound is silence.
    void setWaitForData(bool wait);
    bool waitingForData() const { return m_waitForData.load(); }

private:
    struct Frame {
        std::vector<uint32_t> pixels;
        float ratio;
    };
    const size_t m_frameCap;
    const size_t m_audioCap; // frames
    const size_t m_pixels;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<Frame> m_frames;
    std::vector<std::vector<uint32_t>> m_pool;
    std::deque<int16_t> m_audio; // interleaved
    Frame m_current;
    bool m_hasCurrent = false;
    std::vector<int16_t> m_chunk;
    bool m_closed = false;
    std::atomic<bool> m_waitForData{ true };
    std::atomic<uint64_t> m_frameUnderflows{ 0 };
    std::atomic<uint64_t> m_audioUnderflows{ 0 };
    std::atomic<int64_t> m_pushWaitNs{ 0 };
};

} // namespace tvforge
