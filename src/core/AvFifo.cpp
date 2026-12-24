// SPDX-License-Identifier: GPL-3.0-or-later
#include "AvFifo.h"

#include <algorithm>
#include <chrono>

namespace tvforge {

namespace {
// Sound handed out per request: 20 ms at 32 kHz
constexpr size_t kAudioChunk = 640;

int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

AvFifo::AvFifo(size_t frameCapacity, double audioSeconds, int width, int height)
    : m_frameCap(std::max<size_t>(2, frameCapacity)),
      m_audioCap(size_t(audioSeconds * AnalogModulator::kAudioRate)),
      m_pixels(size_t(width) * size_t(height))
{
    m_current.pixels.assign(m_pixels, 0x000000);
    m_current.ratio = 4.0f / 3.0f;
    m_chunk.resize(kAudioChunk * 2);
}

std::vector<uint32_t> AvFifo::takeBuffer()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (!m_pool.empty()) {
        std::vector<uint32_t> b = std::move(m_pool.back());
        m_pool.pop_back();
        return b;
    }
    return std::vector<uint32_t>(m_pixels, 0);
}

bool AvFifo::pushFrame(std::vector<uint32_t>&& pixels, float ratio)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    if (m_frames.size() >= m_frameCap && !m_closed) {
        const int64_t t0 = nowNs();
        m_cv.wait(lk, [&] { return m_closed || m_frames.size() < m_frameCap; });
        m_pushWaitNs += nowNs() - t0;
    }
    if (m_closed)
        return false;
    pixels.resize(m_pixels, 0);
    m_frames.push_back(Frame{ std::move(pixels), ratio });
    m_cv.notify_all();
    return true;
}

bool AvFifo::pushAudio(const int16_t* stereo, size_t frames)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    if (m_audio.size() / 2 + frames > m_audioCap && !m_closed) {
        const int64_t t0 = nowNs();
        m_cv.wait(lk, [&] { return m_closed || m_audio.size() / 2 + frames <= m_audioCap; });
        m_pushWaitNs += nowNs() - t0;
    }
    if (m_closed)
        return false;
    m_audio.insert(m_audio.end(), stereo, stereo + 2 * frames);
    m_cv.notify_all();
    return true;
}

void AvFifo::close()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_closed = true;
    m_cv.notify_all();
}

void AvFifo::setWaitForData(bool wait)
{
    m_waitForData = wait;
    std::lock_guard<std::mutex> lk(m_mutex);
    m_cv.notify_all();
}

size_t AvFifo::size() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_frames.size();
}

const uint32_t* AvFifo::nextFrame(float* ratio)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    if (m_waitForData)
        m_cv.wait(lk, [&] { return m_closed || !m_frames.empty() || !m_waitForData; });
    if (!m_frames.empty()) {
        if (m_hasCurrent && m_current.pixels.size() == m_pixels)
            m_pool.push_back(std::move(m_current.pixels));
        m_current = std::move(m_frames.front());
        m_frames.pop_front();
        m_hasCurrent = true;
        m_cv.notify_all();
    } else if (!m_closed && m_hasCurrent) {
        m_frameUnderflows++; // the previous picture is shown again
    }
    if (ratio)
        *ratio = m_current.ratio;
    return m_current.pixels.data();
}

const int16_t* AvFifo::nextAudio(size_t* frames)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    if (m_waitForData)
        m_cv.wait(lk, [&] { return m_closed || m_audio.size() >= 2 * kAudioChunk || !m_waitForData; });
    const size_t have = std::min(m_audio.size(), 2 * kAudioChunk);
    std::copy(m_audio.begin(), m_audio.begin() + long(have), m_chunk.begin());
    m_audio.erase(m_audio.begin(), m_audio.begin() + long(have));
    if (have < 2 * kAudioChunk) {
        std::fill(m_chunk.begin() + long(have), m_chunk.end(), int16_t(0));
        if (!m_closed && m_hasCurrent)
            m_audioUnderflows++;
    }
    if (have)
        m_cv.notify_all();
    *frames = kAudioChunk;
    return m_chunk.data();
}

} // namespace tvforge
