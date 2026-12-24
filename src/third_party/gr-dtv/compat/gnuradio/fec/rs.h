/*
 * Reed-Solomon codec API compatible with GNU Radio's gr-fec rs.h
 * (originally Phil Karn's libfec, KA9Q). Only the char version is needed.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_FEC_RS_H
#define TVFORGE_GR_COMPAT_FEC_RS_H

#ifdef __cplusplus
extern "C" {
#endif

void* init_rs_char(unsigned int symsize, unsigned int gfpoly, unsigned int fcr,
                   unsigned int prim, unsigned int nroots);
void free_rs_char(void* rs);
void encode_rs_char(void* rs, const unsigned char* data, unsigned char* bb);

#ifdef __cplusplus
}
#endif

#endif
