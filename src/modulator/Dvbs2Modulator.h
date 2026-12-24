// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Modulator.h"
#include "SlotPipe.h"

#include <atomic>
#include <memory>

#include <gnuradio/dtv/dvb_bbheader_bb.h>
#include <gnuradio/dtv/dvb_bbscrambler_bb.h>
#include <gnuradio/dtv/dvb_bch_bb.h>
#include <gnuradio/dtv/dvb_ldpc_bb.h>
#include <gnuradio/dtv/dvbs2_interleaver_bb.h>
#include <gnuradio/dtv/dvbs2_modulator_bc.h>
#include <gnuradio/dtv/dvbs2_physical_cc.h>

namespace tvforge {

// DVB-S2 (EN 302 307-1) transmitter, CCM, one transport stream in normal
// mode, built from the gr-dtv blocks: BBHEADER -> BB scrambler -> BCH ->
// LDPC -> bit interleaver -> mapper -> PL framing (PLHEADER, pilots, PL
// scrambling). The output is one complex value per symbol; the
// root-raised-cosine pulse shaping is applied by the caller.
class Dvbs2Modulator : public Modulator
{
public:
    Dvbs2Modulator(const ModulatorConfig& cfg, const ModulatorInfo& info, int workerThreads);
    ~Dvbs2Modulator() override;
    void generate(TsPacketSource& src, std::vector<cfloat>& out) override;
    size_t samplesPerBlock() const override { return size_t(m_frames) * m_frameSymbols; }
    void stop() override;
    std::vector<double> takeStageBusy() override;

private:
    struct FecChain {
        gr::dtv::dvb_bbscrambler_bb::sptr scrambler;
        gr::dtv::dvb_bch_bb::sptr bch;
        gr::dtv::dvb_ldpc_bb::sptr ldpc;
        gr::dtv::dvbs2_interleaver_bb::sptr interleaver;
        gr::dtv::dvbs2_modulator_bc::sptr mapper;
        std::vector<uint8_t> scrambled, bch_out, ldpc_out, symbols;
        void encode(const uint8_t* bbframe, cfloat* out, int kbch, int nbch, int nldpc,
                    int payloadSymbols);
    };

    void fillBytes(TsPacketSource& src, size_t needed);
    // Front end (producer thread): mode adaptation + FEC + mapping of m_frames
    // BBFRAMEs into XFECFRAME symbols.
    void produce(TsPacketSource& src, cfloat* payload);

    int m_kbch, m_nbch, m_nldpc;
    int m_payloadSymbols; // symbols of one XFECFRAME (slots * 90)
    int m_frameSymbols;   // symbols of one PLFRAME
    int m_frames;         // PLFRAMEs per block
    float m_gain = 1.0f;
    bool m_gainSet = false;

    gr::dtv::dvb_bbheader_bb::sptr m_bbheader;
    std::vector<std::unique_ptr<FecChain>> m_chains;
    gr::dtv::dvbs2_physical_cc::sptr m_physical;

    std::vector<uint8_t> m_bytes;
    size_t m_bytesHead = 0;
    std::vector<uint8_t> m_bbframes;
    std::vector<cfloat> m_stuffed; // physical layer output (symbol, 0, symbol, 0...)

    std::atomic<int64_t> m_backBusyNs{ 0 };
    std::unique_ptr<SlotPipe> m_pipe; // last: stopped before the blocks go away
};

} // namespace tvforge
