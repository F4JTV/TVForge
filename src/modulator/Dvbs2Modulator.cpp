// SPDX-License-Identifier: GPL-3.0-or-later
#include "Dvbs2Modulator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <stdexcept>
#include <thread>

namespace tvforge {

using namespace gr::dtv;

namespace {
gr_vector_int g_counts(1, 0);

const dvb_code_rate_t kRates[11] = { C1_4, C1_3, C2_5, C1_2, C3_5, C2_3,
                                     C3_4, C4_5, C5_6, C8_9, C9_10 };
const dvb_constellation_t kConst[4] = { MOD_QPSK, MOD_8PSK, MOD_16APSK, MOD_32APSK };
const dvbs2_rolloff_factor_t kRollOff[3] = { RO_0_35, RO_0_25, RO_0_20 };
const int kBits[4] = { 2, 3, 4, 5 };
const int kKbchNormal[11] = { 16008, 21408, 25728, 32208, 38688, 43040,
                              48408, 51648, 53840, 57472, 58192 };
const int kNbchNormal[11] = { 16200, 21600, 25920, 32400, 38880, 43200,
                              48600, 51840, 54000, 57600, 58320 };
const int kKbchShort[11] = { 3072, 5232, 6312, 7032, 9552, 10632, 11712, 12432, 13152, 14232, 0 };
const int kNbchShort[11] = { 3240, 5400, 6480, 7200, 9720, 10800, 11880, 12600, 13320, 14400, 0 };

int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

void Dvbs2Modulator::FecChain::encode(const uint8_t* bbframe, cfloat* out, int kbch, int nbch,
                                      int nldpc, int payloadSymbols)
{
    {
        gr_vector_const_void_star in{ bbframe };
        gr_vector_void_star o{ scrambled.data() };
        scrambler->general_work(kbch, g_counts, in, o);
    }
    {
        gr_vector_const_void_star in{ scrambled.data() };
        gr_vector_void_star o{ bch_out.data() };
        bch->general_work(nbch, g_counts, in, o);
    }
    {
        gr_vector_const_void_star in{ bch_out.data() };
        gr_vector_void_star o{ ldpc_out.data() };
        ldpc->general_work(nldpc, g_counts, in, o);
    }
    {
        gr_vector_const_void_star in{ ldpc_out.data() };
        gr_vector_void_star o{ symbols.data() };
        interleaver->general_work(payloadSymbols, g_counts, in, o);
    }
    {
        gr_vector_const_void_star in{ symbols.data() };
        gr_vector_void_star o{ out };
        mapper->general_work(payloadSymbols, g_counts, in, o);
    }
}

Dvbs2Modulator::Dvbs2Modulator(const ModulatorConfig& cfg, const ModulatorInfo&,
                               int workerThreads)
{
    const Dvbs2Config& s = cfg.dvbs2;
    const dvb_framesize_t fs = s.shortFrames ? FECFRAME_SHORT : FECFRAME_NORMAL;
    const dvb_code_rate_t rate = kRates[s.codeRate];
    const dvb_constellation_t cons = kConst[s.constellation];

    m_kbch = s.shortFrames ? kKbchShort[s.codeRate] : kKbchNormal[s.codeRate];
    m_nbch = s.shortFrames ? kNbchShort[s.codeRate] : kNbchNormal[s.codeRate];
    m_nldpc = s.shortFrames ? 16200 : 64800;
    if (m_kbch == 0)
        throw std::invalid_argument("DVB-S2 MODCOD not available with short frames");
    const int slots = m_nldpc / kBits[s.constellation] / 90;
    m_payloadSymbols = slots * 90;
    m_frameSymbols = 90 + m_payloadSymbols + (s.pilots ? 36 * ((slots - 1) / 16) : 0);
    // Blocks of about 20 ms (whole PLFRAMEs)
    m_frames = std::clamp(int(std::lround(s.symbolRate * 0.020 / m_frameSymbols)), 1, 64);

    m_bbheader = dvb_bbheader_bb::make(STANDARD_DVBS2, fs, rate, kRollOff[s.rollOff],
                                       INPUTMODE_NORMAL, INBAND_OFF, 0, 0);
    if (workerThreads <= 0)
        workerThreads = std::max(1u, std::thread::hardware_concurrency());
    workerThreads = std::min(workerThreads, m_frames);
    for (int i = 0; i < workerThreads; i++) {
        auto c = std::make_unique<FecChain>();
        c->scrambler = dvb_bbscrambler_bb::make(STANDARD_DVBS2, fs, rate);
        c->bch = dvb_bch_bb::make(STANDARD_DVBS2, fs, rate);
        c->ldpc = dvb_ldpc_bb::make(STANDARD_DVBS2, fs, rate, MOD_OTHER);
        c->interleaver = dvbs2_interleaver_bb::make(fs, rate, cons);
        c->mapper = dvbs2_modulator_bc::make(fs, rate, cons, INTERPOLATION_OFF);
        c->scrambled.resize(size_t(m_kbch));
        c->bch_out.resize(size_t(m_nbch));
        c->ldpc_out.resize(size_t(m_nldpc));
        c->symbols.resize(size_t(m_payloadSymbols));
        m_chains.push_back(std::move(c));
    }
    m_physical = dvbs2_physical_cc::make(fs, rate, cons, s.pilots ? PILOTS_ON : PILOTS_OFF,
                                         s.goldCode);
    if (m_physical->output_multiple() != 2 * m_frameSymbols)
        throw std::runtime_error("DVB-S2 PLFRAME size mismatch");

    m_bbframes.resize(size_t(m_frames) * m_kbch);
    m_stuffed.resize(size_t(2) * m_frames * m_frameSymbols);
    m_pipe = std::make_unique<SlotPipe>(2, sizeof(cfloat) * size_t(m_frames) * m_payloadSymbols);
}

Dvbs2Modulator::~Dvbs2Modulator() { stop(); }

void Dvbs2Modulator::stop()
{
    if (m_pipe)
        m_pipe->stop();
}

std::vector<double> Dvbs2Modulator::takeStageBusy()
{
    return { m_pipe ? m_pipe->takeProducerBusy() : 0.0,
             double(m_backBusyNs.exchange(0)) * 1e-9 };
}

void Dvbs2Modulator::fillBytes(TsPacketSource& src, size_t needed)
{
    if (m_bytes.size() - m_bytesHead >= needed)
        return;
    if (m_bytesHead > 0) {
        m_bytes.erase(m_bytes.begin(), m_bytes.begin() + long(m_bytesHead));
        m_bytesHead = 0;
    }
    uint8_t pkt[188];
    while (m_bytes.size() < needed) {
        src.readPacket(pkt);
        pkt[0] = 0x47;
        m_bytes.insert(m_bytes.end(), pkt, pkt + 188);
    }
}

void Dvbs2Modulator::produce(TsPacketSource& src, cfloat* payload)
{
    // 1. Mode adaptation (sequential: packet position and CRC-8 state)
    const size_t perFrameBytes = size_t(m_kbch - 80) / 8;
    const size_t needed = perFrameBytes + 188;
    for (int f = 0; f < m_frames; f++) {
        fillBytes(src, needed);
        gr_vector_const_void_star in{ m_bytes.data() + m_bytesHead };
        gr_vector_void_star o{ m_bbframes.data() + size_t(f) * m_kbch };
        m_bbheader->general_work(m_kbch, g_counts, in, o);
        m_bytesHead += size_t(m_bbheader->last_consumed());
    }
    // 2. FEC + interleaving + mapping, one frame per worker at a time
    const int workers = int(m_chains.size());
    auto run = [this, payload, workers](int w) {
        for (int f = w; f < m_frames; f += workers)
            m_chains[size_t(w)]->encode(m_bbframes.data() + size_t(f) * m_kbch,
                                        payload + size_t(f) * m_payloadSymbols, m_kbch, m_nbch,
                                        m_nldpc, m_payloadSymbols);
    };
    if (workers == 1) {
        run(0);
    } else {
        std::vector<std::future<void>> tasks;
        for (int w = 0; w < workers; w++)
            tasks.push_back(std::async(std::launch::async, run, w));
        for (auto& t : tasks)
            t.get();
    }
}

void Dvbs2Modulator::generate(TsPacketSource& src, std::vector<cfloat>& out)
{
    if (!m_pipe->started()) {
        TsPacketSource* s = &src;
        m_pipe->start([this, s](uint8_t* slot) { produce(*s, reinterpret_cast<cfloat*>(slot)); },
                      "dvb-fec");
    }
    const cfloat* payload = reinterpret_cast<const cfloat*>(m_pipe->acquire());
    const int64_t t0 = nowNs();
    const size_t start = out.size();
    out.resize(start + samplesPerBlock());
    if (!payload) {
        std::fill(out.begin() + long(start), out.end(), cfloat(0.0f, 0.0f));
        return;
    }
    // 3. PL framing; the gr-dtv block outputs every symbol followed by a zero
    // (2x zero stuffing for its RRC filter): keep the symbols only.
    {
        gr_vector_const_void_star in{ payload };
        gr_vector_void_star o{ m_stuffed.data() };
        m_physical->general_work(int(m_stuffed.size()), g_counts, in, o);
    }
    m_pipe->release();
    cfloat* dst = out.data() + start;
    for (size_t i = 0; i < samplesPerBlock(); i++)
        dst[i] = m_stuffed[2 * i];
    if (!m_gainSet) {
        // unit mean power (APSK rings and PLHEADER/pilots differ in power)
        double p = 0.0;
        for (size_t i = 0; i < samplesPerBlock(); i++)
            p += std::norm(dst[i]);
        p /= double(samplesPerBlock());
        m_gain = p > 0.0 ? float(1.0 / std::sqrt(p)) : 1.0f;
        m_gainSet = true;
    }
    for (size_t i = 0; i < samplesPerBlock(); i++)
        dst[i] *= m_gain;
    m_backBusyNs += nowNs() - t0;
}

} // namespace tvforge
