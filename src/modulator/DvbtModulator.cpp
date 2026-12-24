// SPDX-License-Identifier: GPL-3.0-or-later
#include "DvbtModulator.h"
#include "GrMapping.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace tvforge {

using namespace gr::dtv;

namespace {
const int kPacketsPerGroup = 8;
const int kGroupBytes = kPacketsPerGroup * 188;   // 1504
const int kCodedGroupBytes = kPacketsPerGroup * 204; // 1632

gr_vector_int g_dummyCounts(1, 0);

int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

DvbtModulator::DvbtModulator(const ModulatorConfig& cfg, const ModulatorInfo&)
{
    const DvbtConfig& t = cfg.dvbt;
    const dvbt_transmission_mode_t mode = t.fft == 0 ? T2k : T8k;
    const dvb_constellation_t cons = grConstellation(t.constellation);
    const dvb_code_rate_t rate = grDvbtCodeRate(t.codeRate);
    const dvb_guardinterval_t gi = grDvbtGuard(t.guard);

    m_fftLen = t.fft == 0 ? 2048 : 8192;
    m_payload = t.fft == 0 ? 1512 : 6048;
    static const int giDiv[] = { 32, 16, 8, 4 };
    m_cpLen = m_fftLen / giDiv[t.guard];

    static const int k[] = { 1, 2, 3, 5, 7 };
    static const int n[] = { 2, 3, 4, 6, 8 };
    const int m = 2 * (t.constellation + 1);
    // inner coder: input bytes for 4 output symbols
    m_bytesPer4 = 4 * m_payload * k[t.codeRate] * m / (8 * n[t.codeRate]);

    m_dispersal = dvbt_energy_dispersal::make(1);
    m_rs = dvbt_reed_solomon_enc::make(2, 8, 0x11d, 255, 239, 8, 51, kPacketsPerGroup);
    m_outer = dvbt_convolutional_interleaver::make(kCodedGroupBytes / 12, 12, 17);
    m_inner = dvbt_inner_coder::make(1, m_payload, cons, NH, rate);
    m_bitIl = dvbt_bit_inner_interleaver::make(m_payload, cons, NH, mode);
    m_symIl = dvbt_symbol_inner_interleaver::make(m_payload, mode, 1);
    m_map = dvbt_map::make(m_payload, cons, NH, mode, 1.0f);
    m_ref = dvbt_reference_signals::make(sizeof(gr_complex), m_payload, m_fftLen, cons, NH,
                                         rate, rate, gi, mode, t.includeCellId ? 1 : 0,
                                         t.cellId);

    m_tsBuf.assign(kGroupBytes + kPacketsPerGroup, 0); // +slack for sync search
    m_dispBuf.resize(kGroupBytes);
    m_rsBuf.resize(kCodedGroupBytes);
    m_outerBuf.resize(kCodedGroupBytes);
    m_coded.reserve(size_t(m_bytesPer4) + 2 * kCodedGroupBytes);
    m_bitOut.resize(m_payload);
    m_symOut.resize(m_payload);
    m_cells.resize(m_payload);
    m_time.resize(m_fftLen);
    // Three slots of 4 symbols: the front end can work up to two blocks ahead
    m_pipe = std::make_unique<SlotPipe>(3, size_t(4) * m_payload);
}

DvbtModulator::~DvbtModulator() { stop(); }

void DvbtModulator::stop()
{
    if (m_pipe)
        m_pipe->stop();
}

std::vector<double> DvbtModulator::takeStageBusy()
{
    return { m_pipe ? m_pipe->takeProducerBusy() : 0.0,
             double(m_backBusyNs.exchange(0)) * 1e-9 };
}

void DvbtModulator::refill(TsPacketSource& src)
{
    for (int p = 0; p < kPacketsPerGroup; p++) {
        src.readPacket(&m_tsBuf[size_t(p) * 188]);
        m_tsBuf[size_t(p) * 188] = 0x47; // the scrambler relies on aligned packets
    }
    {
        gr_vector_const_void_star in{ m_tsBuf.data() };
        gr_vector_void_star out{ m_dispBuf.data() };
        m_dispersal->general_work(1, g_dummyCounts, in, out);
    }
    {
        gr_vector_const_void_star in{ m_dispBuf.data() };
        gr_vector_void_star out{ m_rsBuf.data() };
        m_rs->general_work(1, g_dummyCounts, in, out);
    }
    {
        gr_vector_const_void_star in{ m_rsBuf.data() };
        gr_vector_void_star out{ m_outerBuf.data() };
        m_outer->general_work(kCodedGroupBytes, g_dummyCounts, in, out);
    }
    // compact the FIFO, then append
    if (m_codedHead > 0) {
        m_coded.erase(m_coded.begin(), m_coded.begin() + long(m_codedHead));
        m_codedHead = 0;
    }
    m_coded.insert(m_coded.end(), m_outerBuf.begin(), m_outerBuf.end());
}

void DvbtModulator::produce(TsPacketSource& src, uint8_t* innerOut)
{
    while (m_coded.size() - m_codedHead < size_t(m_bytesPer4))
        refill(src);
    gr_vector_const_void_star in{ m_coded.data() + m_codedHead };
    gr_vector_void_star o{ innerOut };
    m_inner->general_work(4, g_dummyCounts, in, o);
    m_codedHead += size_t(m_bytesPer4);
}

void DvbtModulator::generate(TsPacketSource& src, std::vector<cfloat>& out)
{
    if (!m_pipe->started()) {
        TsPacketSource* s = &src;
        m_pipe->start([this, s](uint8_t* slot) { produce(*s, slot); }, "dvb-fec");
    }
    const uint8_t* innerOut = m_pipe->acquire();
    const int64_t t0 = nowNs();
    const size_t start = out.size();
    out.resize(start + samplesPerBlock());
    if (!innerOut) { // stopped
        std::fill(out.begin() + long(start), out.end(), cfloat(0.0f, 0.0f));
        return;
    }
    cfloat* dst = out.data() + start;

    for (int s = 0; s < 4; s++) {
        {
            gr_vector_const_void_star in{ innerOut + size_t(s) * m_payload };
            gr_vector_void_star o{ m_bitOut.data() };
            m_bitIl->general_work(1, g_dummyCounts, in, o);
        }
        {
            gr_vector_const_void_star in{ m_bitOut.data() };
            gr_vector_void_star o{ m_symOut.data() };
            m_symIl->general_work(1, g_dummyCounts, in, o);
        }
        {
            gr_vector_const_void_star in{ m_symOut.data() };
            gr_vector_void_star o{ m_cells.data() };
            m_map->general_work(1, g_dummyCounts, in, o);
        }
        {
            gr_vector_const_void_star in{ m_cells.data() };
            gr_vector_void_star o{ m_time.data() };
            m_ref->general_work(1, g_dummyCounts, in, o);
        }
        // cyclic prefix
        std::memcpy(dst, m_time.data() + (m_fftLen - m_cpLen), sizeof(cfloat) * m_cpLen);
        std::memcpy(dst + m_cpLen, m_time.data(), sizeof(cfloat) * m_fftLen);
        dst += m_fftLen + m_cpLen;
    }
    m_pipe->release();

    if (!m_gainSet) {
        double p = 0.0;
        for (size_t i = start; i < out.size(); i++)
            p += std::norm(out[i]);
        p /= double(out.size() - start);
        m_gain = p > 0 ? float(1.0 / std::sqrt(p)) : 1.0f;
        m_gainSet = true;
    }
    for (size_t i = start; i < out.size(); i++)
        out[i] *= m_gain;
    m_backBusyNs += nowNs() - t0;
}

} // namespace tvforge
