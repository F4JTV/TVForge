// SPDX-License-Identifier: GPL-3.0-or-later
//
// DVB PSI/SI section builders (EN 300 468) and a CBR-friendly injector that
// places the tables into the null packets of a constant-bitrate TS.
#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace tvforge {

// Below this multiplex rate the PSI/SI tables are repeated at the slower
// TR 101 290 limits instead of the fast-zapping rates.
constexpr double kLowRateMux = 2e6;

struct ServiceInfo {
    uint16_t transportStreamId = 1;
    uint16_t originalNetworkId = 0x20FA;
    uint16_t networkId = 0x20FA;
    uint16_t serviceId = 1;
    uint16_t pmtPid = 0x0100;
    uint16_t lcn = 1;
    uint8_t serviceType = 0x19; // 0x01 MPEG-2 SD, 0x16 AVC SD, 0x19 AVC HD, 0x1F HEVC
    std::string networkName = "TVForge";
    std::string providerName = "TVForge";
    std::string serviceName = "TVForge Test";
    std::string eventName = "TVForge test transmission";
    std::string eventText = "Test signal for DVB-T/T2 receivers";
    std::string language = "fra";
    std::string countryCode = "FRA";

    // Delivery system (NIT)
    bool t2 = false;
    bool satellite = false;    // DVB-S / DVB-S2: satellite_delivery_system_descriptor
    bool s2 = false;
    uint32_t satFrequencyKHz = 11000000; // downlink frequency (IF + LNB LO)
    uint16_t orbitalPosition = 192;      // tenths of a degree
    bool orbitalEast = true;
    int polarization = 0;      // 0 H, 1 V, 2 left, 3 right
    int satRollOff = 0;        // 0 0.35, 1 0.25, 2 0.20
    int satModulationType = 1; // descriptor code: 0 auto, 1 QPSK, 2 8PSK
    uint32_t symbolRate = 5000000;
    int satFecInner = 3;       // descriptor code (1 1/2, 2 2/3, 3 3/4, 4 5/6, 5 7/8, 6 8/9, 7 3/5, 8 4/5, 9 9/10)
    uint32_t frequencyHz = 474000000;
    double bandwidthHz = 8e6;
    int dvbtConstellation = 2; // 0 QPSK, 1 16-QAM, 2 64-QAM
    int dvbtCodeRate = 1;      // 0 1/2 .. 4 7/8
    int dvbtGuard = 0;         // 0 1/32 .. 3 1/4
    int dvbtMode = 1;          // 0 2K, 1 8K
    int t2Fft = 5;             // 0 1K .. 5 32K
    int t2Guard = 0;           // TVForge order (1/128, 1/32, 1/16, 19/256, 1/8, 19/128, 1/4)
    uint16_t t2SystemId = 0x8001; // must match L1-pre (gr-dtv default)
    uint16_t cellId = 0;

    // Time (TOT)
    int utcOffsetMinutes = 60;
    int nextUtcOffsetMinutes = 120;
    int64_t nextOffsetChangeUtc = 0; // unix seconds
};

std::vector<uint8_t> buildPat(const ServiceInfo& si, uint8_t version);
std::vector<uint8_t> buildSdt(const ServiceInfo& si, uint8_t version);
std::vector<uint8_t> buildNit(const ServiceInfo& si, uint8_t version);
std::vector<uint8_t> buildTdt(int64_t utc);
std::vector<uint8_t> buildTot(const ServiceInfo& si, int64_t utc);
std::vector<uint8_t> buildEitPf(const ServiceInfo& si, uint8_t version, int sectionNumber,
                                int64_t eventStartUtc, int durationSeconds, uint16_t eventId);

uint32_t crc32Mpeg(const uint8_t* data, size_t len);
std::vector<uint8_t> dvbText(const std::string& utf8);

// Splits a section into TS packets on the given PID (continuity counter kept).
class SectionPacketizer
{
public:
    explicit SectionPacketizer(uint16_t pid) : m_pid(pid) {}
    void packetize(const std::vector<uint8_t>& section, std::vector<uint8_t>& packets);

private:
    uint16_t m_pid;
    uint8_t m_cc = 0;
};

// Replaces FFmpeg's PAT/SDT and null packets with TVForge's PSI/SI tables.
// PAT/PMT repetition period used for a multiplex of this rate (seconds).
double patPeriodFor(double muxrate);

class SiInjector
{
public:
    SiInjector(const ServiceInfo& si, double muxrate, double latencySeconds);
    // Processes one 188-byte packet in place.
    void process(uint8_t* pkt);
    uint64_t sectionsSent() const { return m_sent; }

private:
    void schedule();
    void enqueue(SectionPacketizer& p, const std::vector<uint8_t>& sec);
    double now() const { return double(m_packets) * 1504.0 / m_muxrate; }

    ServiceInfo m_si;
    double m_muxrate;
    double m_latency;
    int64_t m_wallStart;
    uint64_t m_packets = 0;
    uint64_t m_sent = 0;
    double m_nextNit = 0, m_nextTdt = 0, m_nextEit = 0;
    // Repetition periods (s): fast zapping normally, closer to the TR 101 290
    // limits on low-rate (DATV) multiplexes where every packet counts. The
    // PAT/PMT and SDT periods are the muxer's (patPeriodFor(), 1 s).
    double m_nitPeriod = 0.5, m_eitPeriod = 0.5;
    std::vector<uint8_t> m_pending; // ready-to-send packets
    size_t m_pendingHead = 0;
    SectionPacketizer m_patP{ 0x0000 }, m_sdtP{ 0x0011 }, m_nitP{ 0x0010 }, m_tdtP{ 0x0014 },
        m_eitP{ 0x0012 };
    uint8_t m_eitVersion = 0;
    int64_t m_eventStart = -1;
    uint16_t m_eventId = 1;
};

} // namespace tvforge
