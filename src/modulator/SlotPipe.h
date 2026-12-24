// SPDX-License-Identifier: GPL-3.0-or-later
//
// Two-stage pipeline helper for the modulators: a producer thread fills
// fixed-size slots ahead of the consumer (the caller of generate()), so the
// front end (FEC) and the back end (OFDM) of a modulator run on different
// CPU cores. Busy and wait times are measured for the load display.
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tvforge {

class SlotPipe
{
public:
    SlotPipe(size_t slots, size_t slotBytes);
    ~SlotPipe();
    SlotPipe(const SlotPipe&) = delete;
    SlotPipe& operator=(const SlotPipe&) = delete;

    // Starts the producer. produce() fills one slot; it runs in the worker
    // thread only.
    void start(std::function<void(uint8_t* slot)> produce, const char* threadName);
    bool started() const { return m_thread.joinable(); }
    void stop();

    // Consumer side: acquire() waits for the oldest filled slot (nullptr once
    // stopped); release() hands it back to the producer.
    uint8_t* acquire();
    void release();

    // Seconds spent producing / waiting in acquire() since the previous call
    double takeProducerBusy() { return takeSeconds(m_busyNs); }
    double takeConsumerWait() { return takeSeconds(m_waitNs); }

private:
    void run();
    static double takeSeconds(std::atomic<int64_t>& ns)
    {
        return double(ns.exchange(0)) * 1e-9;
    }

    std::vector<std::vector<uint8_t>> m_slots;
    std::function<void(uint8_t*)> m_produce;
    std::string m_name;
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_filledCv, m_freeCv;
    size_t m_readIdx = 0, m_writeIdx = 0, m_filled = 0;
    bool m_stop = false;
    std::atomic<int64_t> m_busyNs{ 0 };
    std::atomic<int64_t> m_waitNs{ 0 };
};

} // namespace tvforge
