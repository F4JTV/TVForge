// SPDX-License-Identifier: GPL-3.0-or-later
//
// Vestigial sideband filter of the analogue vision signal. The input is the
// real vision envelope (vision carrier at 0 Hz); the output is the complex
// baseband signal limited to [lowHz, highHz] around the carrier.
//
// The band-pass taps are a Kaiser-windowed low-pass shifted to the centre of
// the band: their real part is symmetric and their imaginary part
// antisymmetric, so with a real input the FIR folds into two half-length
// dot products (vectorised by the compiler). Delay: (taps - 1) / 2 samples.
#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace tvforge {

class VsbFilter
{
public:
    // lowHz < 0 < highHz: -6 dB points of the pass band
    VsbFilter(double sampleRate, double lowHz, double highHz, int taps = 129);

    // in: n real samples, read with the given stride; out: n complex samples
    void process(const int16_t* in, size_t stride, size_t n, std::complex<float>* out);

    int delay() const { return m_half; }
    // Frequency response (complex gain) at f Hz, for tests
    std::complex<double> response(double f) const;

private:
    double m_fs;
    int m_taps, m_half;
    std::vector<float> m_hr, m_hi; // band-pass taps 0..m_half (real, imaginary)
    std::vector<float> m_x;        // input with history
    std::vector<float> m_yr, m_yi;
};

} // namespace tvforge
