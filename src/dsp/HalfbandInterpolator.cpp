// SPDX-License-Identifier: GPL-3.0-or-later
#include "HalfbandInterpolator.h"

#include <algorithm>
#include <cmath>

namespace tvforge {

namespace {
double besselI0(double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 50; k++) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < 1e-12 * sum)
            break;
    }
    return sum;
}
} // namespace

HalfbandInterpolator::HalfbandInterpolator(int halfTaps) : m_half(halfTaps)
{
    // Full filter length L = 4*halfTaps - 1, centred, cutoff fs_out/4.
    // Taps at odd offsets from the centre are the only non-zero ones besides
    // the centre tap (0.5, which becomes 1.0 after the x2 interpolation gain).
    const int L = 4 * halfTaps - 1;
    const int centre = (L - 1) / 2;
    const double beta = 8.0; // ~80 dB stop-band
    m_branch.resize(size_t(2 * halfTaps));
    for (int j = 0; j < 2 * halfTaps; j++) {
        // offset from centre: odd numbers -(2h-1) .. (2h-1)
        const int off = 2 * (j - halfTaps) + 1;
        const int n = centre + off;
        const double x = double(off) * 0.5; // sinc(n/2)
        const double sinc = std::sin(M_PI * x) / (M_PI * x);
        const double r = (2.0 * n) / (L - 1) - 1.0;
        const double w = besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(beta);
        m_branch[size_t(j)] = float(sinc * w); // includes x2 gain (0.5 * 2)
    }
    // The odd-phase branch is symmetric: c[j] == c[H-1-j]
    m_fold.assign(m_branch.begin(), m_branch.begin() + halfTaps);
    m_buf.assign(size_t(2 * halfTaps), std::complex<float>(0.0f, 0.0f));
}

void HalfbandInterpolator::process(const std::complex<float>* in, size_t n,
                                   std::vector<std::complex<float>>& out)
{
    const size_t H = size_t(2 * m_half);
    // m_buf holds the last H input samples followed by the new block
    m_buf.resize(H + n);
    std::copy(in, in + n, m_buf.begin() + long(H));

    const size_t start = out.size();
    out.resize(start + 2 * n);
    float* o = reinterpret_cast<float*>(out.data() + start);
    const float* x = reinterpret_cast<const float*>(m_buf.data());
    const float* c = m_fold.data();
    const size_t half = size_t(m_half);
    // Output delay is m_half input samples. For output pair k:
    //   even: x[k - m_half]
    //   odd : sum_j c[j] * x[k - j]   (window of H samples ending at k),
    //         folded with the symmetry of the coefficients
    for (size_t k = 0; k < n; k++) {
        const float* w = x + 2 * (k + 1); // oldest sample of the window
        float re = 0.0f, im = 0.0f;
        for (size_t j = 0; j < half; j++) {
            const size_t m = 2 * (H - 1 - j);
            re += c[j] * (w[2 * j] + w[m]);
            im += c[j] * (w[2 * j + 1] + w[m + 1]);
        }
        const float* d = x + 2 * (k + H - half);
        o[4 * k] = d[0];
        o[4 * k + 1] = d[1];
        o[4 * k + 2] = re;
        o[4 * k + 3] = im;
    }
    // keep the last H samples as history
    std::copy(m_buf.end() - long(H), m_buf.end(), m_buf.begin());
    m_buf.resize(H);
}

} // namespace tvforge
