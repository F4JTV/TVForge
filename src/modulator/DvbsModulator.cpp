// SPDX-License-Identifier: GPL-3.0-or-later
#include "DvbsModulator.h"
#include "GrMapping.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace tvforge {

using namespace gr::dtv;

namespace {
const int kPacketsPerGroup = 8;
const int kGroupBytes = kPacketsPerGroup * 188;      // 1504
const int kCodedGroupBytes = kPacketsPerGroup * 204; // 1632
const int kSymbolsPerItem = 1512;                    // inner coder output vector
const int kSymbolsPerCall = 4 * kSymbolsPerItem;     // the inner coder works on 4 items

gr_vector_int g_counts(1, 0);

int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

DvbsModulator::DvbsModulator(const ModulatorConfig& cfg, const ModulatorInfo&)
{
    const DvbsConfig& s = cfg.dvbs;
    static const int k[] = { 1, 2, 3, 5, 7 };
    static const int n[] = { 2, 3, 4, 6, 8 };
    // 2 coded bits per QPSK symbol
    m_bytesPerCall = kSymbolsPerCall * 2 * k[s.codeRate] / (8 * n[s.codeRate]);
    // Blocks of about 10 ms (whole inner coder calls)
    const int calls = std::max(1, int(std::lround(s.symbolRate * 0.010 / kSymbolsPerCall)));
    m_symbolsPerBlock = calls * kSymbolsPerCall;

    m_dispersal = dvbt_energy_dispersal::make(1);
    m_rs = dvbt_reed_solomon_enc::make(2, 8, 0x11d, 255, 239, 8, 51, kPacketsPerGroup);
    m_outer = dvbt_convolutional_interleaver::make(kCodedGroupBytes / 12, 12, 17);
    m_inner = dvbt_inner_coder::make(1, kSymbolsPerItem, MOD_QPSK, NH, grDvbtCodeRate(s.codeRate));
    m_map = dvbs2_modulator_bc::make(FECFRAME_NORMAL, C1_2, MOD_QPSK, INTERPOLATION_OFF);

    m_tsBuf.assign(kGroupBytes, 0);
    m_dispBuf.resize(kGroupBytes);
    m_rsBuf.resize(kCodedGroupBytes);
    m_outerBuf.resize(kCodedGroupBytes);
    m_coded.reserve(size_t(m_bytesPerCall) + 2 * kCodedGroupBytes);
    m_pipe = std::make_unique<SlotPipe>(3, size_t(m_symbolsPerBlock));
}

DvbsModulator::~DvbsModulator() { stop(); }

void DvbsModulator::stop()
{
    if (m_pipe)
        m_pipe->stop();
}

std::vector<double> DvbsModulator::takeStageBusy()
{
    return { m_pipe ? m_pipe->takeProducerBusy() : 0.0,
             double(m_backBusyNs.exchange(0)) * 1e-9 };
}

void DvbsModulator::refill(TsPacketSource& src)
{
    for (int p = 0; p < kPacketsPerGroup; p++) {
        src.readPacket(&m_tsBuf[size_t(p) * 188]);
        m_tsBuf[size_t(p) * 188] = 0x47;
    }
    {
        gr_vector_const_void_star in{ m_tsBuf.data() };
        gr_vector_void_star out{ m_dispBuf.data() };
        m_dispersal->general_work(1, g_counts, in, out);
    }
    {
        gr_vector_const_void_star in{ m_dispBuf.data() };
        gr_vector_void_star out{ m_rsBuf.data() };
        m_rs->general_work(1, g_counts, in, out);
    }
    {
        gr_vector_const_void_star in{ m_rsBuf.data() };
        gr_vector_void_star out{ m_outerBuf.data() };
        m_outer->general_work(kCodedGroupBytes, g_counts, in, out);
    }
    if (m_codedHead > 0) {
        m_coded.erase(m_coded.begin(), m_coded.begin() + long(m_codedHead));
        m_codedHead = 0;
    }
    m_coded.insert(m_coded.end(), m_outerBuf.begin(), m_outerBuf.end());
}

void DvbsModulator::produce(TsPacketSource& src, uint8_t* symbols)
{
    // Front end: one byte per QPSK symbol (2 coded bits, I first)
    for (int c = 0; c < m_symbolsPerBlock / kSymbolsPerCall; c++) {
        while (m_coded.size() - m_codedHead < size_t(m_bytesPerCall))
            refill(src);
        gr_vector_const_void_star in{ m_coded.data() + m_codedHead };
        gr_vector_void_star o{ symbols + size_t(c) * kSymbolsPerCall };
        m_inner->general_work(4, g_counts, in, o);
        m_codedHead += size_t(m_bytesPerCall);
    }
}

void DvbsModulator::generate(TsPacketSource& src, std::vector<cfloat>& out)
{
    if (!m_pipe->started()) {
        TsPacketSource* s = &src;
        m_pipe->start([this, s](uint8_t* slot) { produce(*s, slot); }, "dvb-fec");
    }
    const uint8_t* symbols = m_pipe->acquire();
    const int64_t t0 = nowNs();
    const size_t start = out.size();
    out.resize(start + size_t(m_symbolsPerBlock));
    if (!symbols) {
        std::fill(out.begin() + long(start), out.end(), cfloat(0.0f, 0.0f));
        return;
    }
    gr_vector_const_void_star in{ symbols };
    gr_vector_void_star o{ out.data() + start };
    m_map->general_work(m_symbolsPerBlock, g_counts, in, o);
    m_pipe->release();
    m_backBusyNs += nowNs() - t0;
}

} // namespace tvforge
