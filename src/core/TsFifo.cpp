// SPDX-License-Identifier: GPL-3.0-or-later
#include "TsFifo.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>

namespace tvforge {

TsFifo::TsFifo(size_t capacityPackets) : m_buf(capacityPackets * 188), m_capacity(capacityPackets) {}

bool TsFifo::push(const uint8_t* packets, size_t count)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    for (size_t i = 0; i < count; i++) {
        if (!m_closed && m_count >= m_capacity) {
            const auto t0 = std::chrono::steady_clock::now();
            m_notFull.wait(lk, [this] { return m_closed || m_count < m_capacity; });
            m_pushWaitNs += std::chrono::duration_cast<std::chrono::nanoseconds>(
                                std::chrono::steady_clock::now() - t0)
                                .count();
        }
        if (m_closed)
            return false;
        const size_t tail = (m_head + m_count) % m_capacity;
        std::memcpy(&m_buf[tail * 188], packets + i * 188, 188);
        m_count++;
        m_armed = true;
        if (m_waitForData.load(std::memory_order_relaxed))
            m_notEmpty.notify_one();
    }
    return true;
}

void TsFifo::setWaitForData(bool wait)
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_waitForData = wait;
    }
    m_notEmpty.notify_all();
}

void TsFifo::close()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_closed = true;
    }
    m_notFull.notify_all();
    m_notEmpty.notify_all();
}

void TsFifo::reopen()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_closed = false;
    m_head = m_count = 0;
    m_armed = false;
    m_underflows = 0;
    m_out = 0;
}

void TsFifo::readPacket(uint8_t* p)
{
    bool got = false;
    bool wake = false;
    {
        std::unique_lock<std::mutex> lk(m_mutex);
        if (m_count == 0 && m_waitForData) {
            m_notFull.notify_one();
            m_notEmpty.wait(lk, [this] { return m_count > 0 || m_closed || !m_waitForData; });
        }
        if (m_count > 0) {
            std::memcpy(p, &m_buf[m_head * 188], 188);
            m_head = (m_head + 1) % m_capacity;
            m_count--;
            got = true;
            // The producer only waits when the FIFO is full: wake it once a
            // batch of space is free rather than after every packet, which
            // would cost one context switch per packet in the modulator.
            const size_t batch = std::min<size_t>(256, m_capacity / 4);
            wake = m_count == m_capacity - batch || m_count == 0;
        }
    }
    if (got) {
        if (wake)
            m_notFull.notify_one();
    } else {
        // null packet (PID 0x1FFF)
        p[0] = 0x47;
        p[1] = 0x1F;
        p[2] = 0xFF;
        p[3] = 0x10 | (m_nullCc++ & 0x0F);
        std::memset(p + 4, 0xFF, 184);
        if (m_armed)
            m_underflows++;
    }
    m_out++;
}

size_t TsFifo::size() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_count;
}

// ---------------------------------------------------------------------------

IqRing::IqRing(size_t capacityBytes) : m_buf(capacityBytes), m_cap(capacityBytes) {}

bool IqRing::write(const int8_t* data, size_t n)
{
    size_t done = 0;
    while (done < n) {
        if (m_closed)
            return false;
        const size_t r = m_r.load(std::memory_order_acquire);
        const size_t w = m_w.load(std::memory_order_relaxed);
        const size_t free = m_cap - (w - r);
        if (free == 0) {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_cv.wait_for(lk, std::chrono::milliseconds(5));
            continue;
        }
        const size_t chunk = std::min(free, n - done);
        const size_t pos = w % m_cap;
        const size_t first = std::min(chunk, m_cap - pos);
        std::memcpy(&m_buf[pos], data + done, first);
        if (chunk > first)
            std::memcpy(&m_buf[0], data + done + first, chunk - first);
        m_w.store(w + chunk, std::memory_order_release);
        done += chunk;
    }
    return true;
}

size_t IqRing::read(int8_t* dst, size_t n)
{
    const size_t w = m_w.load(std::memory_order_acquire);
    const size_t r = m_r.load(std::memory_order_relaxed);
    const size_t avail = w - r;
    const size_t chunk = std::min(avail, n);
    const size_t pos = r % m_cap;
    const size_t first = std::min(chunk, m_cap - pos);
    std::memcpy(dst, &m_buf[pos], first);
    if (chunk > first)
        std::memcpy(dst + first, &m_buf[0], chunk - first);
    m_r.store(r + chunk, std::memory_order_release);
    m_cv.notify_one();
    return chunk;
}

size_t IqRing::size() const { return m_w.load() - m_r.load(); }

void IqRing::close()
{
    m_closed = true;
    m_cv.notify_all();
}

void IqRing::waitForLevel(size_t bytes, const std::atomic<bool>& abort)
{
    while (!abort && !m_closed && size() < std::min(bytes, m_cap))
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

} // namespace tvforge
