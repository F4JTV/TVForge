// SPDX-License-Identifier: GPL-3.0-or-later
#include "RrcInterpolator.h"

#include <algorithm>
#include <cmath>

namespace tvforge {

double RrcInterpolator::rrc(double t, double a)
{
    const double pi = M_PI;
    if (std::fabs(t) < 1e-9)
        return 1.0 - a + 4.0 * a / pi;
    if (a > 0.0 && std::fabs(std::fabs(t) - 1.0 / (4.0 * a)) < 1e-9)
        return a / std::sqrt(2.0) *
               ((1.0 + 2.0 / pi) * std::sin(pi / (4.0 * a)) + (1.0 - 2.0 / pi) * std::cos(pi / (4.0 * a)));
    const double num = std::sin(pi * t * (1.0 - a)) + 4.0 * a * t * std::cos(pi * t * (1.0 + a));
    const double den = pi * t * (1.0 - (4.0 * a * t) * (4.0 * a * t));
    return num / den;
}

RrcInterpolator::RrcInterpolator(int L, double rollOff, int spanSymbols)
    : m_L(std::max(1, L)), m_taps(std::max(2, spanSymbols))
{
    // Prototype filter of m_taps * L taps with its peak on a sample, so that
    // every L-th output sample falls exactly on a symbol instant (the one
    // tap missing to make it symmetric is ~1e-4 of the peak at 10 symbols).
    const int n = m_taps * m_L;
    std::vector<double> h(static_cast<size_t>(n));
    const double centre = n / 2.0;
    double energy = 0.0;
    for (int i = 0; i < n; i++) {
        h[size_t(i)] = rrc((i - centre) / m_L, rollOff);
        energy += h[size_t(i)] * h[size_t(i)];
    }
    // Output power = (sum h^2 / L) * symbol power: normalise sum h^2 to L
    const double g = std::sqrt(double(m_L) / energy);
    // y[k*L + p] = sum_j h[p + j*L] * s[k - j]; stored per phase in reverse
    // order of j so that the dot product runs over ascending symbols.
    m_phase.assign(size_t(m_L) * m_taps, 0.0f);
    for (int p = 0; p < m_L; p++)
        for (int j = 0; j < m_taps; j++)
            m_phase[size_t(p) * m_taps + size_t(m_taps - 1 - j)] = float(h[size_t(p + j * m_L)] * g);
    m_buf.assign(size_t(m_taps - 1), std::complex<float>(0.0f, 0.0f));
}

void RrcInterpolator::process(const std::complex<float>* in, size_t n,
                              std::vector<std::complex<float>>& out)
{
    const size_t hist = size_t(m_taps - 1);
    m_buf.resize(hist + n);
    std::copy(in, in + n, m_buf.begin() + long(hist));
    const size_t start = out.size();
    out.resize(start + n * size_t(m_L));
    float* o = reinterpret_cast<float*>(out.data() + start);
    const float* x = reinterpret_cast<const float*>(m_buf.data());
    const int T = m_taps;
    for (size_t k = 0; k < n; k++) {
        const float* w = x + 2 * k; // symbols k-T+1 .. k (current symbol last)
        for (int p = 0; p < m_L; p++) {
            const float* c = m_phase.data() + size_t(p) * T;
            float re = 0.0f, im = 0.0f;
            for (int j = 0; j < T; j++) {
                re += c[j] * w[2 * j];
                im += c[j] * w[2 * j + 1];
            }
            o[0] = re;
            o[1] = im;
            o += 2;
        }
    }
    std::copy(m_buf.end() - long(hist), m_buf.end(), m_buf.begin());
    m_buf.resize(hist);
}

} // namespace tvforge
