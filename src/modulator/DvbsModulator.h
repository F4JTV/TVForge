// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Modulator.h"
#include "SlotPipe.h"

#include <atomic>
#include <memory>

#include <gnuradio/dtv/dvbs2_modulator_bc.h>
#include <gnuradio/dtv/dvbt_convolutional_interleaver.h>
#include <gnuradio/dtv/dvbt_energy_dispersal.h>
#include <gnuradio/dtv/dvbt_inner_coder.h>
#include <gnuradio/dtv/dvbt_reed_solomon_enc.h>

namespace tvforge {

// DVB-S (EN 300 421) channel coding, as in the gr-dtv DVB-S example: energy
// dispersal -> RS(204,188) -> convolutional interleaver (I=12) -> punctured
// convolutional code -> QPSK. The output is one complex value per symbol;
// the root-raised-cosine pulse shaping is applied by the caller.
class DvbsModulator : public Modulator
{
public:
    DvbsModulator(const ModulatorConfig& cfg, const ModulatorInfo& info);
    ~DvbsModulator() override;
    void generate(TsPacketSource& src, std::vector<cfloat>& out) override;
    size_t samplesPerBlock() const override { return size_t(m_symbolsPerBlock); }
    void stop() override;
    std::vector<double> takeStageBusy() override;

private:
    void produce(TsPacketSource& src, uint8_t* symbols);
    void refill(TsPacketSource& src);

    int m_symbolsPerBlock; // multiple of 4 * 1512
    int m_bytesPerCall;    // coded bytes for one inner coder call (4 * 1512 symbols)

    gr::dtv::dvbt_energy_dispersal::sptr m_dispersal;
    gr::dtv::dvbt_reed_solomon_enc::sptr m_rs;
    gr::dtv::dvbt_convolutional_interleaver::sptr m_outer;
    gr::dtv::dvbt_inner_coder::sptr m_inner;
    gr::dtv::dvbs2_modulator_bc::sptr m_map;

    std::vector<uint8_t> m_tsBuf, m_dispBuf, m_rsBuf, m_outerBuf;
    std::vector<uint8_t> m_coded; // FIFO of interleaved RS bytes
    size_t m_codedHead = 0;

    std::atomic<int64_t> m_backBusyNs{ 0 };
    std::unique_ptr<SlotPipe> m_pipe; // last: stopped before the blocks go away
};

} // namespace tvforge
