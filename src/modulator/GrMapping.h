// SPDX-License-Identifier: GPL-3.0-or-later
// Conversions from TVForge's UI-ordered parameter indices to gr-dtv enums.
#pragma once

#include <gnuradio/dtv/dvb_config.h>
#include <gnuradio/dtv/dvbt2_config.h>
#include <gnuradio/dtv/dvbt_config.h>

namespace tvforge {

inline gr::dtv::dvb_guardinterval_t grT2Guard(int g)
{
    using namespace gr::dtv;
    static const dvb_guardinterval_t m[] = { GI_1_128, GI_1_32,   GI_1_16, GI_19_256,
                                             GI_1_8,   GI_19_128, GI_1_4 };
    return (g >= 0 && g < 7) ? m[g] : GI_1_32;
}

inline bool isT2OnlyGuard(int g) { return g == 0 || g == 3 || g == 5; }

inline gr::dtv::dvbt2_fftsize_t grT2FftSize(int fft, int guard)
{
    using namespace gr::dtv;
    switch (fft) {
    case 0:
        return FFTSIZE_1K;
    case 1:
        return FFTSIZE_2K;
    case 2:
        return FFTSIZE_4K;
    case 3:
        return isT2OnlyGuard(guard) ? FFTSIZE_8K_T2GI : FFTSIZE_8K;
    case 4:
        return FFTSIZE_16K;
    default:
        return isT2OnlyGuard(guard) ? FFTSIZE_32K_T2GI : FFTSIZE_32K;
    }
}

inline gr::dtv::dvb_code_rate_t grT2CodeRate(int r)
{
    using namespace gr::dtv;
    static const dvb_code_rate_t m[] = { C1_2, C3_5, C2_3, C3_4, C4_5, C5_6 };
    return (r >= 0 && r < 6) ? m[r] : C2_3;
}

inline gr::dtv::dvb_code_rate_t grDvbtCodeRate(int r)
{
    using namespace gr::dtv;
    static const dvb_code_rate_t m[] = { C1_2, C2_3, C3_4, C5_6, C7_8 };
    return (r >= 0 && r < 5) ? m[r] : C2_3;
}

inline gr::dtv::dvb_constellation_t grConstellation(int c)
{
    using namespace gr::dtv;
    static const dvb_constellation_t m[] = { MOD_QPSK, MOD_16QAM, MOD_64QAM, MOD_256QAM };
    return (c >= 0 && c < 4) ? m[c] : MOD_64QAM;
}

inline gr::dtv::dvb_guardinterval_t grDvbtGuard(int g)
{
    using namespace gr::dtv;
    static const dvb_guardinterval_t m[] = { GI_1_32, GI_1_16, GI_1_8, GI_1_4 };
    return (g >= 0 && g < 4) ? m[g] : GI_1_32;
}

inline gr::dtv::dvbt2_bandwidth_t grT2Bandwidth(double hz)
{
    using namespace gr::dtv;
    if (hz < 2e6)
        return BANDWIDTH_1_7_MHZ;
    if (hz < 5.5e6)
        return BANDWIDTH_5_0_MHZ;
    if (hz < 6.5e6)
        return BANDWIDTH_6_0_MHZ;
    if (hz < 7.5e6)
        return BANDWIDTH_7_0_MHZ;
    if (hz < 9e6)
        return BANDWIDTH_8_0_MHZ;
    return BANDWIDTH_10_0_MHZ;
}

} // namespace tvforge
