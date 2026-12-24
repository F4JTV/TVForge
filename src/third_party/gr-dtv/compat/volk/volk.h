/*
 * Minimal VOLK replacement for TVForge (only the kernels gr-dtv TX uses).
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_VOLK_COMPAT_H
#define TVFORGE_VOLK_COMPAT_H
#include <complex>
#include <vector>

namespace volk {
template <typename T>
using vector = std::vector<T>;
}

static inline void volk_32f_s32f_multiply_32f(float* out, const float* in, float scalar,
                                              unsigned int num_points)
{
    for (unsigned int i = 0; i < num_points; i++)
        out[i] = in[i] * scalar;
}

static inline void volk_32fc_x2_multiply_32fc(std::complex<float>* out,
                                              const std::complex<float>* a,
                                              const std::complex<float>* b,
                                              unsigned int num_points)
{
    for (unsigned int i = 0; i < num_points; i++)
        out[i] = a[i] * b[i];
}
#endif
