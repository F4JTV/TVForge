// SPDX-License-Identifier: GPL-3.0-or-later
#include "Dvbt2Modulator.h"
#include "GrMapping.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <future>
#include <stdexcept>
#include <thread>

namespace tvforge {

using namespace gr::dtv;

namespace {
gr_vector_int g_counts(1, 0);

const int kKbchNormal[6] = { 32208, 38688, 43040, 48408, 51648, 53840 };
const int kNbchNormal[6] = { 32400, 38880, 43200, 48600, 51840, 54000 };
const int kKbchShort[6] = { 7032, 9552, 10632, 11712, 12432, 13152 };
const int kNbchShort[6] = { 7200, 9720, 10800, 11880, 12600, 13320 };
const int kCellsNormal[4] = { 32400, 16200, 10800, 8100 };
const int kCellsShort[4] = { 8100, 4050, 2700, 2025 };
const int kFftSize[6] = { 1024, 2048, 4096, 8192, 16384, 32768 };

int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

void Dvbt2Modulator::FecChain::encode(const uint8_t* bbframe, cfloat* out, int kbch,
                                      int nbch, int nldpc, int cellsPerBlock)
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
        gr_vector_void_star o{ cells.data() };
        interleaver->general_work(cellsPerBlock, g_counts, in, o);
    }
    {
        gr_vector_const_void_star in{ cells.data() };
        gr_vector_void_star o{ out };
        mapper->general_work(cellsPerBlock, g_counts, in, o);
    }
}

Dvbt2Modulator::Dvbt2Modulator(const ModulatorConfig& cfg, const ModulatorInfo& info,
                               int workerThreads)
{
    const Dvbt2Config& t = cfg.dvbt2;
    const dvb_framesize_t fs = t.shortFrames ? FECFRAME_SHORT : FECFRAME_NORMAL;
    const dvb_code_rate_t rate = grT2CodeRate(t.codeRate);
    const dvb_constellation_t cons = grConstellation(t.constellation);
    const dvbt2_rotation_t rot = t.rotation ? ROTATION_ON : ROTATION_OFF;
    const dvbt2_extended_carrier_t carriers = t.extended ? CARRIERS_EXTENDED : CARRIERS_NORMAL;
    const dvbt2_fftsize_t fft = grT2FftSize(t.fft, t.guard);
    const dvb_guardinterval_t gi = grT2Guard(t.guard);
    const dvbt2_pilotpattern_t pp = (dvbt2_pilotpattern_t)t.pilot;
    const dvbt2_l1constellation_t l1 = (dvbt2_l1constellation_t)t.l1Mod;
    const dvbt2_version_t version = (dvbt2_version_t)t.version;
    const dvbt2_inputmode_t inputMode = t.highEfficiency ? INPUTMODE_HIEFF : INPUTMODE_NORMAL;

    m_kbch = t.shortFrames ? kKbchShort[t.codeRate] : kKbchNormal[t.codeRate];
    m_nbch = t.shortFrames ? kNbchShort[t.codeRate] : kNbchNormal[t.codeRate];
    m_nldpc = t.shortFrames ? 16200 : 64800;
    m_cellSize = t.shortFrames ? kCellsShort[t.constellation] : kCellsNormal[t.constellation];
    m_fecBlocks = info.fecBlocks;
    m_fftSize = kFftSize[t.fft];
    static const double giFrac[7] = { 1.0 / 128, 1.0 / 32, 1.0 / 16, 19.0 / 256,
                                      1.0 / 8,   19.0 / 128, 1.0 / 4 };
    m_guardSamples = int(std::lround(m_fftSize * giFrac[t.guard]));

    m_bbheader = dvb_bbheader_bb::make(STANDARD_DVBT2, fs, rate, RO_0_35, inputMode,
                                       INBAND_OFF, m_fecBlocks, int(info.tsBitrate));

    if (workerThreads <= 0)
        workerThreads = std::max(1u, std::thread::hardware_concurrency());
    workerThreads = std::min(workerThreads, std::max(1, m_fecBlocks));
    for (int i = 0; i < workerThreads; i++) {
        auto c = std::make_unique<FecChain>();
        c->scrambler = dvb_bbscrambler_bb::make(STANDARD_DVBT2, fs, rate);
        c->bch = dvb_bch_bb::make(STANDARD_DVBT2, fs, rate);
        c->ldpc = dvb_ldpc_bb::make(STANDARD_DVBT2, fs, rate, MOD_OTHER);
        c->interleaver = dvbt2_interleaver_bb::make(fs, rate, cons);
        c->mapper = dvbt2_modulator_bc::make(fs, cons, rot);
        c->scrambled.resize(m_kbch);
        c->bch_out.resize(m_nbch);
        c->ldpc_out.resize(m_nldpc);
        c->cells.resize(m_cellSize);
        m_chains.push_back(std::move(c));
    }

    m_cellIl = dvbt2_cellinterleaver_cc::make(fs, cons, m_fecBlocks, info.tiBlocks);
    m_frameMapper = dvbt2_framemapper_cc::make(
        fs, rate, cons, rot, m_fecBlocks, info.tiBlocks, carriers, fft, gi, l1, pp, 2,
        info.dataSymbols, PAPR_OFF, version, PREAMBLE_T2_SISO, inputMode, RESERVED_OFF,
        L1_SCRAMBLED_OFF, INBAND_OFF);
    m_freqIl = dvbt2_freqinterleaver_cc::make(carriers, fft, pp, gi, info.dataSymbols,
                                              PAPR_OFF, version, PREAMBLE_T2_SISO);
    m_pilots = dvbt2_pilotgenerator_cc::make(carriers, fft, pp, gi, info.dataSymbols,
                                             PAPR_OFF, version, PREAMBLE_T2_SISO, MISO_TX1,
                                             EQUALIZATION_OFF,
                                             grT2Bandwidth(cfg.bandwidthHz), m_fftSize);
    m_p1 = dvbt2_p1insertion_cc::make(carriers, fft, gi, info.dataSymbols, PREAMBLE_T2_SISO,
                                      SHOWLEVELS_OFF, 3.3f);

    m_mappedItems = size_t(m_frameMapper->output_multiple());
    m_symbols = m_pilots->output_multiple();
    m_frameSamples = size_t(m_symbols) * (m_fftSize + m_guardSamples) + 2048;
    if (size_t(m_p1->output_multiple()) != m_frameSamples)
        throw std::runtime_error("DVB-T2 frame size mismatch between blocks");

    m_bbframes.resize(size_t(m_fecBlocks) * m_kbch);
    m_ti.resize(size_t(m_fecBlocks) * m_cellSize);
    m_mapped.resize(m_mappedItems);
    m_freq.resize(m_mappedItems);
    m_ofdm.resize(size_t(m_symbols) * m_fftSize);
    m_withGi.resize(size_t(m_symbols) * (m_fftSize + m_guardSamples));
    // Two frames of cells: FEC of frame n+1 runs while frame n is built
    m_pipe = std::make_unique<SlotPipe>(2, sizeof(cfloat) * m_ti.size());
}

Dvbt2Modulator::~Dvbt2Modulator() { stop(); }

void Dvbt2Modulator::stop()
{
    if (m_pipe)
        m_pipe->stop();
}

std::vector<double> Dvbt2Modulator::takeStageBusy()
{
    return { m_pipe ? m_pipe->takeProducerBusy() : 0.0,
             double(m_backBusyNs.exchange(0)) * 1e-9 };
}

void Dvbt2Modulator::fillBytes(TsPacketSource& src, size_t needed)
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

void Dvbt2Modulator::produce(TsPacketSource& src, cfloat* cells)
{
    // 1. Mode adaptation (sequential, keeps the packet/CRC state)
    const size_t perFrameBytes = size_t(m_kbch - 80) / 8;
    const size_t needed = perFrameBytes + perFrameBytes / 187 + 2 + 188;
    for (int b = 0; b < m_fecBlocks; b++) {
        fillBytes(src, needed);
        gr_vector_const_void_star in{ m_bytes.data() + m_bytesHead };
        gr_vector_void_star o{ m_bbframes.data() + size_t(b) * m_kbch };
        m_bbheader->general_work(m_kbch, g_counts, in, o);
        m_bytesHead += size_t(m_bbheader->last_consumed());
    }

    // 2. FEC + bit interleaving + mapping, spread across worker chains
    const int workers = int(m_chains.size());
    if (workers == 1) {
        for (int b = 0; b < m_fecBlocks; b++)
            m_chains[0]->encode(m_bbframes.data() + size_t(b) * m_kbch,
                                cells + size_t(b) * m_cellSize, m_kbch, m_nbch,
                                m_nldpc, m_cellSize);
    } else {
        std::vector<std::future<void>> tasks;
        tasks.reserve(workers);
        for (int w = 0; w < workers; w++) {
            tasks.push_back(std::async(std::launch::async, [this, w, workers, cells]() {
                for (int b = w; b < m_fecBlocks; b += workers)
                    m_chains[w]->encode(m_bbframes.data() + size_t(b) * m_kbch,
                                        cells + size_t(b) * m_cellSize, m_kbch,
                                        m_nbch, m_nldpc, m_cellSize);
            }));
        }
        for (auto& f : tasks)
            f.get();
    }
}

void Dvbt2Modulator::generate(TsPacketSource& src, std::vector<cfloat>& out)
{
    if (!m_pipe->started()) {
        TsPacketSource* s = &src;
        m_pipe->start([this, s](uint8_t* slot) { produce(*s, reinterpret_cast<cfloat*>(slot)); },
                      "dvb-fec");
    }
    const cfloat* cells = reinterpret_cast<const cfloat*>(m_pipe->acquire());
    const int64_t t0 = nowNs();
    if (!cells) { // stopped
        out.resize(out.size() + m_frameSamples, cfloat(0.0f, 0.0f));
        return;
    }

    // 3. Cell + time interleaving
    {
        gr_vector_const_void_star in{ cells };
        gr_vector_void_star o{ m_ti.data() };
        m_cellIl->general_work(int(m_ti.size()), g_counts, in, o);
    }
    m_pipe->release();
    // 4. Frame builder (L1-pre, L1-post, data, dummy cells)
    {
        gr_vector_const_void_star in{ m_ti.data() };
        gr_vector_void_star o{ m_mapped.data() };
        m_frameMapper->general_work(int(m_mappedItems), g_counts, in, o);
    }
    // 5. Frequency interleaver
    {
        gr_vector_const_void_star in{ m_mapped.data() };
        gr_vector_void_star o{ m_freq.data() };
        m_freqIl->general_work(int(m_mappedItems), g_counts, in, o);
    }
    // 6. Pilots + IFFT
    {
        gr_vector_const_void_star in{ m_freq.data() };
        gr_vector_void_star o{ m_ofdm.data() };
        m_pilots->general_work(m_symbols, g_counts, in, o);
    }
    // 7. Guard interval
    {
        cfloat* dst = m_withGi.data();
        for (int s = 0; s < m_symbols; s++) {
            const cfloat* sym = m_ofdm.data() + size_t(s) * m_fftSize;
            std::memcpy(dst, sym + (m_fftSize - m_guardSamples), sizeof(cfloat) * m_guardSamples);
            std::memcpy(dst + m_guardSamples, sym, sizeof(cfloat) * m_fftSize);
            dst += m_fftSize + m_guardSamples;
        }
    }
    // 8. P1 preamble
    const size_t start = out.size();
    out.resize(start + m_frameSamples);
    {
        gr_vector_const_void_star in{ m_withGi.data() };
        gr_vector_void_star o{ out.data() + start };
        m_p1->general_work(int(m_frameSamples), g_counts, in, o);
    }

    if (!m_gainSet) {
        double p = 0.0;
        for (size_t i = start; i < out.size(); i++)
            p += std::norm(out[i]);
        p /= double(m_frameSamples);
        m_gain = p > 0 ? float(1.0 / std::sqrt(p)) : 1.0f;
        m_gainSet = true;
    }
    for (size_t i = start; i < out.size(); i++)
        out[i] *= m_gain;
    m_backBusyNs += nowNs() - t0;
}

} // namespace tvforge
