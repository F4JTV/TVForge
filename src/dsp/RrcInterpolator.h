// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <complex>
#include <vector>

namespace tvforge {

// Root-raised-cosine pulse shaping for the satellite modes: interpolates a
// symbol stream by an integer number of samples per symbol (polyphase).
// The taps are normalised so that the output has the mean power of the
// input symbols.
class RrcInterpolator
{
public:
    RrcInterpolator(int samplesPerSymbol, double rollOff, int spanSymbols = 20);

    // Appends n * samplesPerSymbol output samples for n input symbols.
    void process(const std::complex<float>* in, size_t n, std::vector<std::complex<float>>& out);

    int samplesPerSymbol() const { return m_L; }
    // Root-raised-cosine impulse response, t in symbol periods (peak 1 - a + 4a/pi)
    static double rrc(double t, double rollOff);

private:
    int m_L;
    int m_taps;                                 // taps per phase
    std::vector<float> m_phase;                 // [phase][tap], reversed for a direct dot product
    std::vector<std::complex<float>> m_buf;     // history + current symbols
};

} // namespace tvforge
