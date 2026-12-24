// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../modulator/Modulator.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <vector>

namespace tvforge {

// Bounded FIFO of 188-byte TS packets between the media pipeline (producer,
// blocking when full -> real-time pacing) and the modulator (consumer, never
// blocks: inserts null packets when empty and counts the underflow).
class TsFifo : public TsPacketSource
{
public:
    explicit TsFifo(size_t capacityPackets);

    // Producer side. Returns false if the FIFO was closed.
    bool push(const uint8_t* packets, size_t count);
    void close();
    void reopen();

    // Consumer side (TsPacketSource)
    void readPacket(uint8_t* packet188) override;

    size_t size() const;
    size_t capacity() const { return m_capacity; }
    uint64_t underflows() const { return m_underflows.load(); }
    uint64_t packetsOut() const { return m_out.load(); }
    // Total time the producer spent waiting for room (FIFO full), in ns
    int64_t pushWaitNs() const { return m_pushWaitNs.load(); }
    // Only count underflows after the first packet arrived
    void setArmed(bool armed) { m_armed = armed; }
    // Before transmission starts nothing runs in real time: the modulator
    // then waits for data instead of inserting null packets.
    void setWaitForData(bool wait);
    bool waitingForData() const { return m_waitForData.load(); }

private:
    std::vector<uint8_t> m_buf;
    size_t m_capacity;
    size_t m_head = 0, m_count = 0;
    mutable std::mutex m_mutex;
    std::condition_variable m_notFull;
    std::condition_variable m_notEmpty;
    std::atomic<bool> m_waitForData{ false };
    bool m_closed = false;
    std::atomic<bool> m_armed{ false };
    std::atomic<uint64_t> m_underflows{ 0 };
    std::atomic<uint64_t> m_out{ 0 };
    std::atomic<int64_t> m_pushWaitNs{ 0 };
    uint8_t m_nullCc = 0;
};

// Single-producer/single-consumer ring of interleaved int8 I/Q bytes for the
// HackRF. The producer blocks when full; the consumer (USB callback) never
// blocks and pads with zeros on underrun.
class IqRing
{
public:
    explicit IqRing(size_t capacityBytes);
    bool write(const int8_t* data, size_t n); // blocks; false when closed
    size_t read(int8_t* dst, size_t n);       // non-blocking
    size_t size() const;
    size_t capacity() const { return m_cap; }
    void close();
    uint64_t underruns() const { return m_underruns.load(); }
    void countUnderrun() { m_underruns++; }
    void waitForLevel(size_t bytes, const std::atomic<bool>& abort);

private:
    std::vector<int8_t> m_buf;
    size_t m_cap;
    std::atomic<size_t> m_r{ 0 }, m_w{ 0 }; // monotonically increasing
    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::atomic<bool> m_closed{ false };
    std::atomic<uint64_t> m_underruns{ 0 };
};

} // namespace tvforge
