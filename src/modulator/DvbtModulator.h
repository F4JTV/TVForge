// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Modulator.h"
#include "SlotPipe.h"

#include <atomic>
#include <memory>

#include <gnuradio/dtv/dvbt_bit_inner_interleaver.h>
#include <gnuradio/dtv/dvbt_convolutional_interleaver.h>
#include <gnuradio/dtv/dvbt_energy_dispersal.h>
#include <gnuradio/dtv/dvbt_inner_coder.h>
#include <gnuradio/dtv/dvbt_map.h>
#include <gnuradio/dtv/dvbt_reed_solomon_enc.h>
#include <gnuradio/dtv/dvbt_reference_signals.h>
#include <gnuradio/dtv/dvbt_symbol_inner_interleaver.h>

namespace tvforge {

// DVB-T (EN 300 744) transmitter chain built from the gr-dtv blocks:
// energy dispersal -> RS(204,188) -> outer interleaver -> inner coder ->
// bit interleaver -> symbol interleaver -> mapper -> pilots/TPS + IFFT -> GI.
class DvbtModulator : public Modulator
{
public:
    DvbtModulator(const ModulatorConfig& cfg, const ModulatorInfo& info);
    ~DvbtModulator() override;
    void generate(TsPacketSource& src, std::vector<cfloat>& out) override;
    size_t samplesPerBlock() const override { return 4 * size_t(m_fftLen + m_cpLen); }
    void stop() override;
    std::vector<double> takeStageBusy() override;

private:
    // Front end (producer thread): TS -> energy dispersal -> RS -> outer
    // interleaver -> inner coder, 4 OFDM symbols of coded bits per slot.
    void produce(TsPacketSource& src, uint8_t* innerOut);
    void refill(TsPacketSource& src);

    int m_fftLen;
    int m_cpLen;
    int m_payload;   // data cells per OFDM symbol
    int m_bytesPer4; // coded bytes consumed by the inner coder for 4 symbols
    float m_gain = 1.0f;
    bool m_gainSet = false;

    gr::dtv::dvbt_energy_dispersal::sptr m_dispersal;
    gr::dtv::dvbt_reed_solomon_enc::sptr m_rs;
    gr::dtv::dvbt_convolutional_interleaver::sptr m_outer;
    gr::dtv::dvbt_inner_coder::sptr m_inner;
    gr::dtv::dvbt_bit_inner_interleaver::sptr m_bitIl;
    gr::dtv::dvbt_symbol_inner_interleaver::sptr m_symIl;
    gr::dtv::dvbt_map::sptr m_map;
    gr::dtv::dvbt_reference_signals::sptr m_ref;

    std::vector<uint8_t> m_tsBuf;
    std::vector<uint8_t> m_dispBuf;
    std::vector<uint8_t> m_rsBuf;
    std::vector<uint8_t> m_outerBuf;
    std::vector<uint8_t> m_coded; // FIFO of interleaved RS bytes
    size_t m_codedHead = 0;
    std::vector<uint8_t> m_bitOut;
    std::vector<uint8_t> m_symOut;
    std::vector<cfloat> m_cells;
    std::vector<cfloat> m_time;

    std::atomic<int64_t> m_backBusyNs{ 0 };
    std::unique_ptr<SlotPipe> m_pipe; // last: stopped before the blocks go away
};

} // namespace tvforge
