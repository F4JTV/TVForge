/*
 * Minimal GNU Radio compatibility layer for TVForge.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_EXPJ_H
#define TVFORGE_GR_COMPAT_EXPJ_H
#include <gnuradio/gr_complex.h>
#include <cmath>
static inline gr_complex gr_expj(float phase)
{
    return gr_complex(std::cos(phase), std::sin(phase));
}
#endif
