/*
 * Minimal GNU Radio compatibility layer for TVForge.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_GR_COMPLEX_H
#define TVFORGE_GR_COMPAT_GR_COMPLEX_H
#include <complex>
typedef std::complex<float> gr_complex;
typedef std::complex<double> gr_complexd;
#endif
