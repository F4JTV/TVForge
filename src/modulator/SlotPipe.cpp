// SPDX-License-Identifier: GPL-3.0-or-later
#include "SlotPipe.h"
#include "../core/ThreadUtil.h"

namespace tvforge {

namespace {
int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

SlotPipe::SlotPipe(size_t slots, size_t slotBytes)
    : m_slots(slots < 2 ? 2 : slots, std::vector<uint8_t>(slotBytes))
{
}

SlotPipe::~SlotPipe() { stop(); }

void SlotPipe::start(std::function<void(uint8_t*)> produce, const char* threadName)
{
    if (m_thread.joinable())
        return;
    m_produce = std::move(produce);
    m_name = threadName ? threadName : "";
    m_stop = false;
    m_thread = std::thread(&SlotPipe::run, this);
}

void SlotPipe::stop()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_stop = true;
    }
    m_filledCv.notify_all();
    m_freeCv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void SlotPipe::run()
{
    if (!m_name.empty())
        setThreadName(m_name.c_str());
    raiseThreadPriority();
    for (;;) {
        size_t idx;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_freeCv.wait(lk, [this] { return m_stop || m_filled < m_slots.size(); });
            if (m_stop)
                return;
            idx = m_writeIdx;
        }
        const int64_t t0 = nowNs();
        m_produce(m_slots[idx].data());
        m_busyNs += nowNs() - t0;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_stop)
                return;
            m_writeIdx = (m_writeIdx + 1) % m_slots.size();
            m_filled++;
        }
        m_filledCv.notify_one();
    }
}

uint8_t* SlotPipe::acquire()
{
    const int64_t t0 = nowNs();
    std::unique_lock<std::mutex> lk(m_mutex);
    m_filledCv.wait(lk, [this] { return m_stop || m_filled > 0; });
    m_waitNs += nowNs() - t0;
    if (m_stop && m_filled == 0)
        return nullptr;
    return m_slots[m_readIdx].data();
}

void SlotPipe::release()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_filled == 0)
            return;
        m_readIdx = (m_readIdx + 1) % m_slots.size();
        m_filled--;
    }
    m_freeCv.notify_one();
}

} // namespace tvforge
