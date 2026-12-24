// SPDX-License-Identifier: GPL-3.0-or-later
#include "SiTables.h"

#include <chrono>
#include <cstring>

namespace tvforge {

namespace {

void put16(std::vector<uint8_t>& v, unsigned x)
{
    v.push_back(uint8_t(x >> 8));
    v.push_back(uint8_t(x));
}
void put32(std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back(uint8_t(x >> 24));
    v.push_back(uint8_t(x >> 16));
    v.push_back(uint8_t(x >> 8));
    v.push_back(uint8_t(x));
}
uint8_t bcd(int v) { return uint8_t(((v / 10) << 4) | (v % 10)); }

// 40-bit MJD + BCD UTC time
void putUtc(std::vector<uint8_t>& v, int64_t t)
{
    const int64_t days = t >= 0 ? t / 86400 : (t - 86399) / 86400;
    const int mjd = int(40587 + days);
    int sod = int(t - days * 86400);
    put16(v, unsigned(mjd));
    v.push_back(bcd(sod / 3600));
    v.push_back(bcd((sod / 60) % 60));
    v.push_back(bcd(sod % 60));
}
void putDuration(std::vector<uint8_t>& v, int s)
{
    v.push_back(bcd(s / 3600));
    v.push_back(bcd((s / 60) % 60));
    v.push_back(bcd(s % 60));
}

// Completes a long section: fills section_length and appends CRC.
std::vector<uint8_t> finish(std::vector<uint8_t> s)
{
    const size_t len = s.size() - 3 + 4;
    s[1] = uint8_t((s[1] & 0xF0) | ((len >> 8) & 0x0F));
    s[2] = uint8_t(len & 0xFF);
    put32(s, crc32Mpeg(s.data(), s.size()));
    return s;
}

std::vector<uint8_t> header(uint8_t tableId, bool dvbReservedBit, uint16_t ext, uint8_t version,
                            uint8_t secNum = 0, uint8_t lastSec = 0)
{
    std::vector<uint8_t> s;
    s.push_back(tableId);
    s.push_back(uint8_t(0x80 | (dvbReservedBit ? 0x40 : 0x00) | 0x30));
    s.push_back(0);
    put16(s, ext);
    s.push_back(uint8_t(0xC0 | ((version & 0x1F) << 1) | 0x01));
    s.push_back(secNum);
    s.push_back(lastSec);
    return s;
}

void putDescriptor(std::vector<uint8_t>& v, uint8_t tag, const std::vector<uint8_t>& body)
{
    v.push_back(tag);
    v.push_back(uint8_t(body.size()));
    v.insert(v.end(), body.begin(), body.end());
}

std::vector<uint8_t> serviceDescriptor(const ServiceInfo& si)
{
    std::vector<uint8_t> b;
    b.push_back(si.serviceType);
    auto prov = dvbText(si.providerName);
    auto name = dvbText(si.serviceName);
    b.push_back(uint8_t(prov.size()));
    b.insert(b.end(), prov.begin(), prov.end());
    b.push_back(uint8_t(name.size()));
    b.insert(b.end(), name.begin(), name.end());
    return b;
}

// n decimal digits of v as BCD, most significant first, packed in nibbles
void putBcd(std::vector<uint8_t>& b, uint64_t v, int digits, unsigned lowNibble = 0, bool withLow = false)
{
    std::vector<unsigned> d(static_cast<size_t>(digits));
    for (int i = digits - 1; i >= 0; i--) {
        d[size_t(i)] = unsigned(v % 10);
        v /= 10;
    }
    if (withLow)
        d.push_back(lowNibble & 0xF);
    for (size_t i = 0; i + 1 < d.size(); i += 2)
        b.push_back(uint8_t((d[i] << 4) | d[i + 1]));
}

std::vector<uint8_t> deliveryDescriptor(const ServiceInfo& si, uint8_t& tag)
{
    std::vector<uint8_t> b;
    const uint32_t f10 = si.frequencyHz / 10;
    if (si.satellite) {
        // EN 300 468 satellite_delivery_system_descriptor
        tag = 0x43;
        putBcd(b, si.satFrequencyKHz / 10, 8);       // GHz, 3.5 digits: 011.75725
        putBcd(b, si.orbitalPosition, 4);             // degrees, 3.1 digits: 019.2
        b.push_back(uint8_t(((si.orbitalEast ? 1 : 0) << 7) | ((si.polarization & 3) << 5) |
                            ((si.s2 ? (si.satRollOff & 3) : 0) << 3) | ((si.s2 ? 1 : 0) << 2) |
                            (si.satModulationType & 3)));
        putBcd(b, si.symbolRate / 100, 7, unsigned(si.satFecInner), true); // Msym/s 3.4 digits + FEC
        return b;
    }
    if (!si.t2) {
        tag = 0x5A;
        put32(b, f10);
        int bw = 0; // 8 MHz
        if (si.bandwidthHz < 5.5e6)
            bw = 3;
        else if (si.bandwidthHz < 6.5e6)
            bw = 2;
        else if (si.bandwidthHz < 7.5e6)
            bw = 1;
        b.push_back(uint8_t((bw << 5) | 0x1F)); // priority=1, no time slicing, no MPE-FEC
        b.push_back(uint8_t(((si.dvbtConstellation & 3) << 6) | (0 << 3) | (si.dvbtCodeRate & 7)));
        b.push_back(uint8_t(((si.dvbtCodeRate & 7) << 5) | ((si.dvbtGuard & 3) << 3) |
                            ((si.dvbtMode & 3) << 1) | 0));
        put32(b, 0xFFFFFFFF);
    } else {
        tag = 0x7F;
        b.push_back(0x04); // T2_delivery_system_descriptor
        b.push_back(0x00); // plp_id
        put16(b, si.t2SystemId);
        int bw = 0;
        if (si.bandwidthHz < 2e6)
            bw = 5;
        else if (si.bandwidthHz < 5.5e6)
            bw = 3;
        else if (si.bandwidthHz < 6.5e6)
            bw = 2;
        else if (si.bandwidthHz < 7.5e6)
            bw = 1;
        else if (si.bandwidthHz > 9e6)
            bw = 4;
        // guard: TVForge order -> descriptor code
        static const int gi[7] = { 4, 0, 1, 6, 2, 5, 3 };
        // FFT: 1K,2K,4K,8K,16K,32K -> 011,000,010,001,100,101
        static const int tm[6] = { 3, 0, 2, 1, 4, 5 };
        b.push_back(uint8_t((0 << 6) | (bw << 2) | 0x03)); // SISO
        b.push_back(uint8_t((gi[si.t2Guard % 7] << 5) | (tm[si.t2Fft % 6] << 2) | 0x00));
        put16(b, si.cellId);
        put32(b, f10);
        b.push_back(0x00); // subcell_info_loop_length
    }
    return b;
}

} // namespace

uint32_t crc32Mpeg(const uint8_t* data, size_t len)
{
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= uint32_t(data[i]) << 24;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x80000000) ? (crc << 1) ^ 0x04C11DB7 : (crc << 1);
    }
    return crc;
}

std::vector<uint8_t> dvbText(const std::string& utf8)
{
    // Decode UTF-8 to code points
    std::vector<uint32_t> cps;
    for (size_t i = 0; i < utf8.size();) {
        uint8_t c = uint8_t(utf8[i]);
        uint32_t cp;
        int n;
        if (c < 0x80) {
            cp = c;
            n = 1;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            n = 2;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            n = 3;
        } else {
            cp = c & 0x07;
            n = 4;
        }
        for (int k = 1; k < n && i + k < utf8.size(); k++)
            cp = (cp << 6) | (uint8_t(utf8[i + k]) & 0x3F);
        cps.push_back(cp);
        i += n;
    }
    bool ascii = true;
    for (auto cp : cps)
        if (cp >= 0x80)
            ascii = false;
    std::vector<uint8_t> out;
    if (!ascii) {
        // ISO/IEC 8859-15 (Latin-9), widely supported by receivers
        out = { 0x10, 0x00, 0x0F };
    }
    for (auto cp : cps) {
        uint8_t b;
        if (cp < 0x80)
            b = uint8_t(cp);
        else if (cp == 0x20AC)
            b = 0xA4; // euro
        else if (cp == 0x152)
            b = 0xBC;
        else if (cp == 0x153)
            b = 0xBD;
        else if (cp == 0x178)
            b = 0xBE;
        else if (cp >= 0xA0 && cp <= 0xFF && cp != 0xA4 && cp != 0xBC && cp != 0xBD && cp != 0xBE)
            b = uint8_t(cp);
        else
            b = '?';
        out.push_back(b);
        if (out.size() >= 250)
            break;
    }
    return out;
}

std::vector<uint8_t> buildPat(const ServiceInfo& si, uint8_t version)
{
    auto s = header(0x00, false, si.transportStreamId, version);
    put16(s, 0x0000);
    put16(s, 0xE000 | 0x0010); // network PID
    put16(s, si.serviceId);
    put16(s, 0xE000 | (si.pmtPid & 0x1FFF));
    return finish(std::move(s));
}

std::vector<uint8_t> buildSdt(const ServiceInfo& si, uint8_t version)
{
    auto s = header(0x42, true, si.transportStreamId, version);
    put16(s, si.originalNetworkId);
    s.push_back(0xFF);
    std::vector<uint8_t> desc;
    putDescriptor(desc, 0x48, serviceDescriptor(si));
    put16(s, si.serviceId);
    s.push_back(0xFC | 0x01); // EIT schedule 0, EIT p/f 1
    // running_status = 4 (running), free_CA = 0
    put16(s, unsigned((4 << 13) | (0 << 12) | (desc.size() & 0x0FFF)));
    s.insert(s.end(), desc.begin(), desc.end());
    return finish(std::move(s));
}

std::vector<uint8_t> buildNit(const ServiceInfo& si, uint8_t version)
{
    auto s = header(0x40, true, si.networkId, version);
    std::vector<uint8_t> nd;
    putDescriptor(nd, 0x40, dvbText(si.networkName));
    put16(s, unsigned(0xF000 | (nd.size() & 0x0FFF)));
    s.insert(s.end(), nd.begin(), nd.end());

    std::vector<uint8_t> td;
    uint8_t dtag = 0;
    auto dd = deliveryDescriptor(si, dtag);
    putDescriptor(td, dtag, dd);
    std::vector<uint8_t> sl;
    put16(sl, si.serviceId);
    sl.push_back(si.serviceType);
    putDescriptor(td, 0x41, sl);
    std::vector<uint8_t> pds;
    put32(pds, 0x00000028); // EACEM
    putDescriptor(td, 0x5F, pds);
    std::vector<uint8_t> lcn;
    put16(lcn, si.serviceId);
    put16(lcn, unsigned(0x8000 | 0x7C00 | (si.lcn & 0x03FF)));
    putDescriptor(td, 0x83, lcn);

    std::vector<uint8_t> ts;
    put16(ts, si.transportStreamId);
    put16(ts, si.originalNetworkId);
    put16(ts, unsigned(0xF000 | (td.size() & 0x0FFF)));
    ts.insert(ts.end(), td.begin(), td.end());

    put16(s, unsigned(0xF000 | (ts.size() & 0x0FFF)));
    s.insert(s.end(), ts.begin(), ts.end());
    return finish(std::move(s));
}

std::vector<uint8_t> buildTdt(int64_t utc)
{
    std::vector<uint8_t> s;
    s.push_back(0x70);
    s.push_back(0x70); // syntax 0, reserved_future_use 1, reserved 11, length hi = 0
    s.push_back(0x05);
    putUtc(s, utc);
    return s;
}

std::vector<uint8_t> buildTot(const ServiceInfo& si, int64_t utc)
{
    std::vector<uint8_t> s;
    s.push_back(0x73);
    s.push_back(0x70);
    s.push_back(0x00);
    putUtc(s, utc);
    std::vector<uint8_t> lto;
    std::string cc = si.countryCode;
    cc.resize(3, ' ');
    lto.insert(lto.end(), cc.begin(), cc.end());
    const bool neg = si.utcOffsetMinutes < 0;
    const int off = neg ? -si.utcOffsetMinutes : si.utcOffsetMinutes;
    lto.push_back(uint8_t((0 << 2) | 0x02 | (neg ? 1 : 0))); // region 0, reserved 1, polarity
    lto.push_back(bcd(off / 60));
    lto.push_back(bcd(off % 60));
    putUtc(lto, si.nextOffsetChangeUtc > 0 ? si.nextOffsetChangeUtc : utc);
    const int noff = si.nextUtcOffsetMinutes < 0 ? -si.nextUtcOffsetMinutes : si.nextUtcOffsetMinutes;
    lto.push_back(bcd(noff / 60));
    lto.push_back(bcd(noff % 60));
    std::vector<uint8_t> desc;
    putDescriptor(desc, 0x58, lto);
    put16(s, unsigned(0xF000 | (desc.size() & 0x0FFF)));
    s.insert(s.end(), desc.begin(), desc.end());
    // section_length + CRC
    const size_t len = s.size() - 3 + 4;
    s[1] = uint8_t(0x70 | ((len >> 8) & 0x0F));
    s[2] = uint8_t(len & 0xFF);
    put32(s, crc32Mpeg(s.data(), s.size()));
    return s;
}

std::vector<uint8_t> buildEitPf(const ServiceInfo& si, uint8_t version, int sectionNumber,
                                int64_t eventStartUtc, int durationSeconds, uint16_t eventId)
{
    auto s = header(0x4E, true, si.serviceId, version, uint8_t(sectionNumber), 1);
    put16(s, si.transportStreamId);
    put16(s, si.originalNetworkId);
    s.push_back(1);    // segment_last_section_number
    s.push_back(0x4E); // last_table_id
    std::vector<uint8_t> ev;
    put16(ev, eventId);
    putUtc(ev, eventStartUtc);
    putDuration(ev, durationSeconds);
    std::vector<uint8_t> sed;
    std::string lang = si.language;
    lang.resize(3, ' ');
    sed.insert(sed.end(), lang.begin(), lang.end());
    auto name = dvbText(sectionNumber == 0 ? si.eventName : si.eventName);
    auto text = dvbText(si.eventText);
    if (name.size() > 120)
        name.resize(120);
    if (text.size() > 120)
        text.resize(120);
    sed.push_back(uint8_t(name.size()));
    sed.insert(sed.end(), name.begin(), name.end());
    sed.push_back(uint8_t(text.size()));
    sed.insert(sed.end(), text.begin(), text.end());
    std::vector<uint8_t> desc;
    putDescriptor(desc, 0x4D, sed);
    const int running = sectionNumber == 0 ? 4 : 1; // running / not running
    put16(ev, unsigned((running << 13) | (desc.size() & 0x0FFF)));
    ev.insert(ev.end(), desc.begin(), desc.end());
    s.insert(s.end(), ev.begin(), ev.end());
    return finish(std::move(s));
}

void SectionPacketizer::packetize(const std::vector<uint8_t>& section, std::vector<uint8_t>& out)
{
    size_t pos = 0;
    bool first = true;
    while (pos < section.size()) {
        uint8_t pkt[188];
        std::memset(pkt, 0xFF, sizeof(pkt));
        pkt[0] = 0x47;
        pkt[1] = uint8_t((first ? 0x40 : 0x00) | ((m_pid >> 8) & 0x1F));
        pkt[2] = uint8_t(m_pid & 0xFF);
        pkt[3] = uint8_t(0x10 | (m_cc & 0x0F));
        m_cc = (m_cc + 1) & 0x0F;
        size_t off = 4;
        if (first) {
            pkt[off++] = 0x00; // pointer_field
            first = false;
        }
        const size_t n = std::min(section.size() - pos, sizeof(pkt) - off);
        std::memcpy(pkt + off, section.data() + pos, n);
        pos += n;
        out.insert(out.end(), pkt, pkt + 188);
    }
}

// ---------------------------------------------------------------------------

SiInjector::SiInjector(const ServiceInfo& si, double muxrate, double latencySeconds)
    : m_si(si), m_muxrate(muxrate), m_latency(latencySeconds)
{
    m_wallStart = int64_t(std::time(nullptr));
    if (muxrate < kLowRateMux) {
        m_nitPeriod = 5.0;
        m_eitPeriod = 1.5;
    }
}

double patPeriodFor(double muxrate)
{
    return muxrate < kLowRateMux ? 0.4 : 0.1;
}

void SiInjector::enqueue(SectionPacketizer& p, const std::vector<uint8_t>& sec)
{
    if (m_pendingHead > 0 && m_pendingHead == m_pending.size()) {
        m_pending.clear();
        m_pendingHead = 0;
    }
    p.packetize(sec, m_pending);
    m_sent++;
}

void SiInjector::schedule()
{
    // The PAT and the SDT replace FFmpeg's own ones, in the slots the muxer
    // reserves for them at its pat_period / sdt_period (see process()): they
    // keep their repetition rate even on a nearly full low-rate multiplex.
    const double t = now();
    if (t >= m_nextNit) {
        enqueue(m_nitP, buildNit(m_si, 0));
        m_nextNit = t + m_nitPeriod;
    }
    const int64_t wall = m_wallStart + int64_t(t + m_latency);
    if (t >= m_nextEit) {
        const int64_t start = wall - (wall % 3600);
        if (start != m_eventStart) {
            if (m_eventStart >= 0) {
                m_eitVersion = (m_eitVersion + 1) & 0x1F;
                m_eventId++;
            }
            m_eventStart = start;
        }
        enqueue(m_eitP, buildEitPf(m_si, m_eitVersion, 0, m_eventStart, 3600, m_eventId));
        enqueue(m_eitP,
                buildEitPf(m_si, m_eitVersion, 1, m_eventStart + 3600, 3600, uint16_t(m_eventId + 1)));
        m_nextEit = t + m_eitPeriod;
    }
    if (t >= m_nextTdt) {
        enqueue(m_tdtP, buildTdt(wall));
        enqueue(m_tdtP, buildTot(m_si, wall));
        m_nextTdt = t + 5.0;
    }
}

void SiInjector::process(uint8_t* pkt)
{
    if ((m_packets & 7) == 0)
        schedule();
    m_packets++;
    const uint16_t pid = uint16_t(((pkt[1] & 0x1F) << 8) | pkt[2]);
    if (pid == 0x0000 || pid == 0x0011) {
        std::vector<uint8_t> pk;
        if (pid == 0x0000)
            m_patP.packetize(buildPat(m_si, 0), pk);
        else
            m_sdtP.packetize(buildSdt(m_si, 0), pk);
        m_sent++;
        if (pk.size() == 188) {
            std::memcpy(pkt, pk.data(), 188);
            return;
        }
        // A long SDT spans several packets: send it through the free slots.
        if (m_pendingHead > 0 && m_pendingHead == m_pending.size()) {
            m_pending.clear();
            m_pendingHead = 0;
        }
        m_pending.insert(m_pending.end(), pk.begin(), pk.end());
    } else if (pid != 0x1FFF) {
        return;
    }
    if (m_pendingHead < m_pending.size()) {
        std::memcpy(pkt, &m_pending[m_pendingHead], 188);
        m_pendingHead += 188;
    } else if (pid != 0x1FFF) {
        // turn FFmpeg's own PAT/SDT into a null packet
        pkt[1] = 0x1F;
        pkt[2] = 0xFF;
        pkt[3] = 0x10;
        std::memset(pkt + 4, 0xFF, 184);
    }
}

} // namespace tvforge
