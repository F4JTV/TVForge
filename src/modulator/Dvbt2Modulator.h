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
#include <gnuradio/dtv/dvbt2_cellinterleaver_cc.h>
#include <gnuradio/dtv/dvbt2_framemapper_cc.h>
#include <gnuradio/dtv/dvbt2_freqinterleaver_cc.h>
#include <gnuradio/dtv/dvbt2_interleaver_bb.h>
#include <gnuradio/dtv/dvbt2_modulator_bc.h>
#include <gnuradio/dtv/dvbt2_p1insertion_cc.h>
#include <gnuradio/dtv/dvbt2_pilotgenerator_cc.h>

namespace tvforge {

// DVB-T2 (EN 302 755) single-PLP SISO transmitter built from the gr-dtv
// blocks. One generate() call produces one complete T2 frame (P1 + P2 +
// data symbols). FEC encoding of the BBFrames is spread over worker threads.
class Dvbt2Modulator : public Modulator
{
public:
    Dvbt2Modulator(const ModulatorConfig& cfg, const ModulatorInfo& info, int workerThreads);
    ~Dvbt2Modulator() override;
    void generate(TsPacketSource& src, std::vector<cfloat>& out) override;
    size_t samplesPerBlock() const override { return m_frameSamples; }
    void stop() override;
    std::vector<double> takeStageBusy() override;

private:
    struct FecChain {
        gr::dtv::dvb_bbscrambler_bb::sptr scrambler;
        gr::dtv::dvb_bch_bb::sptr bch;
        gr::dtv::dvb_ldpc_bb::sptr ldpc;
        gr::dtv::dvbt2_interleaver_bb::sptr interleaver;
        gr::dtv::dvbt2_modulator_bc::sptr mapper;
        std::vector<uint8_t> scrambled, bch_out, ldpc_out, cells;
        void encode(const uint8_t* bbframe, cfloat* out, int kbch, int nbch, int nldpc,
                    int cellsPerBlock);
    };

    void fillBytes(TsPacketSource& src, size_t needed);
    // Front end (producer thread): mode adaptation + FEC + mapping of one
    // frame worth of BBFrames into cells.
    void produce(TsPacketSource& src, cfloat* cells);

    int m_kbch, m_nbch, m_nldpc, m_cellSize;
    int m_fecBlocks;
    int m_fftSize, m_guardSamples, m_symbols;
    size_t m_mappedItems;
    size_t m_frameSamples;
    float m_gain = 1.0f;
    bool m_gainSet = false;

    gr::dtv::dvb_bbheader_bb::sptr m_bbheader;
    std::vector<std::unique_ptr<FecChain>> m_chains;
    gr::dtv::dvbt2_cellinterleaver_cc::sptr m_cellIl;
    gr::dtv::dvbt2_framemapper_cc::sptr m_frameMapper;
    gr::dtv::dvbt2_freqinterleaver_cc::sptr m_freqIl;
    gr::dtv::dvbt2_pilotgenerator_cc::sptr m_pilots;
    gr::dtv::dvbt2_p1insertion_cc::sptr m_p1;

    std::vector<uint8_t> m_bytes; // TS byte FIFO for the BB header block
    size_t m_bytesHead = 0;
    std::vector<uint8_t> m_bbframes; // fec * kbch bits
    std::vector<cfloat> m_ti;
    std::vector<cfloat> m_mapped;
    std::vector<cfloat> m_freq;
    std::vector<cfloat> m_ofdm;
    std::vector<cfloat> m_withGi;

    std::atomic<int64_t> m_backBusyNs{ 0 };
    std::unique_ptr<SlotPipe> m_pipe; // last: stopped before the blocks go away
};

} // namespace tvforge
