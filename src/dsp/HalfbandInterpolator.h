// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <complex>
#include <vector>

namespace tvforge {

// 2x interpolator using a linear-phase half-band FIR (Kaiser window).
// Odd output samples are computed by the polyphase branch, even samples
// are the delayed input (centre tap), so the cost is ~ntaps/4 MACs/sample.
class HalfbandInterpolator
{
public:
    explicit HalfbandInterpolator(int halfTaps = 16);
    // Appends 2*in.size() samples to out.
    void process(const std::complex<float>* in, size_t n,
                 std::vector<std::complex<float>>& out);

private:
    std::vector<float> m_branch;               // odd-phase coefficients
    std::vector<float> m_fold;                  // first half (branch is symmetric)
    std::vector<std::complex<float>> m_buf;     // history + current block
    int m_half;
};

} // namespace tvforge
