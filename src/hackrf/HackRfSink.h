// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

struct hackrf_device;

namespace tvforge {

class IqRing;

struct HackRfDeviceInfo {
    std::string serial;
    std::string board;
};

class HackRfSink
{
public:
    HackRfSink();
    ~HackRfSink();

    static std::vector<HackRfDeviceInfo> listDevices(std::string* error = nullptr);

    bool open(const std::string& serial, std::string& error);
    void close();
    bool isOpen() const { return m_dev != nullptr; }

    bool configure(uint64_t frequencyHz, double sampleRate, double basebandFilterHz,
                   int txVgaGainDb, bool ampEnabled, std::string& error);
    bool setTxGain(int db);
    bool setAmp(bool on);
    bool setFrequency(uint64_t hz);

    bool startTx(IqRing* ring, std::string& error);
    void stopTx();
    bool streaming() const;

    uint64_t underruns() const { return m_underruns.load(); }
    uint64_t bytesSent() const { return m_bytes.load(); }

private:
    friend struct HackRfCallbacks;

    hackrf_device* m_dev = nullptr;
    IqRing* m_ring = nullptr;
    std::atomic<uint64_t> m_underruns{ 0 };
    std::atomic<uint64_t> m_bytes{ 0 };
    std::atomic<bool> m_tx{ false };
};

} // namespace tvforge
