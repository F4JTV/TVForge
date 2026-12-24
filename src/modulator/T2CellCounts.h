// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <gnuradio/dtv/dvb_config.h>
#include <gnuradio/dtv/dvbt2_config.h>

namespace tvforge {

struct T2CellCounts {
    int N_P2 = 0;        // number of P2 symbols
    int C_P2 = 0;        // cells per P2 symbol
    int N_FC = 0;        // cells in the frame closing symbol (0 = none)
    int C_FC = 0;        // active cells in the frame closing symbol
    int C_DATA = 0;      // cells per normal data symbol (0 = invalid combination)
    int L1PostCells = 0; // L1-post cells (N_post / eta_mod)
};

T2CellCounts computeT2CellCounts(gr::dtv::dvbt2_fftsize_t fft,
                                 gr::dtv::dvbt2_extended_carrier_t carriers,
                                 gr::dtv::dvb_guardinterval_t gi,
                                 gr::dtv::dvbt2_pilotpattern_t pp,
                                 gr::dtv::dvbt2_papr_t papr,
                                 gr::dtv::dvbt2_preamble_t preamble,
                                 gr::dtv::dvbt2_l1constellation_t l1mod);

} // namespace tvforge
