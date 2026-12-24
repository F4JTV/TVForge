/*
 * Minimal GNU Radio compatibility layer for TVForge.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_TYPES_H
#define TVFORGE_GR_COMPAT_TYPES_H
#include <gnuradio/gr_complex.h>
#include <cstdint>
#include <cstring>
#include <vector>
typedef std::vector<int> gr_vector_int;
typedef std::vector<unsigned int> gr_vector_uint;
typedef std::vector<float> gr_vector_float;
typedef std::vector<double> gr_vector_double;
typedef std::vector<void*> gr_vector_void_star;
typedef std::vector<const void*> gr_vector_const_void_star;
#endif
