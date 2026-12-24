/*
 * Reed-Solomon encoder over GF(2^8), API compatible with gr-fec / libfec.
 * Algorithm after Phil Karn, KA9Q (libfec, LGPL).
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <gnuradio/fec/rs.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
struct rs_char {
    int mm, nn, nroots, fcr, prim, iprim;
    std::vector<unsigned char> alpha_to, index_of, genpoly;
    // TVForge fast path for 16 parity bytes (DVB-T RS(204,188)): for every
    // feedback value, the 16-byte register update as two 64-bit words.
    std::vector<uint64_t> fast_lo, fast_hi;
    int modnn(int x) const
    {
        while (x >= nn) {
            x -= nn;
            x = (x >> mm) + (x & nn);
        }
        return x;
    }
};
} // namespace

void* init_rs_char(unsigned int symsize, unsigned int gfpoly, unsigned int fcr,
                   unsigned int prim, unsigned int nroots)
{
    if (symsize > 8 || fcr >= (1u << symsize) || prim == 0 ||
        prim >= (1u << symsize) || nroots >= (1u << symsize))
        return nullptr;
    auto* rs = new rs_char();
    rs->mm = symsize;
    rs->nn = (1 << symsize) - 1;
    rs->alpha_to.resize(rs->nn + 1);
    rs->index_of.resize(rs->nn + 1);
    const int A0 = rs->nn;
    rs->index_of[0] = A0;
    rs->alpha_to[A0] = 0;
    int sr = 1;
    for (int i = 0; i < rs->nn; i++) {
        rs->index_of[sr] = i;
        rs->alpha_to[i] = sr;
        sr <<= 1;
        if (sr & (1 << symsize))
            sr ^= gfpoly;
        sr &= rs->nn;
    }
    if (sr != 1) {
        delete rs;
        return nullptr;
    }
    rs->genpoly.resize(nroots + 1);
    rs->fcr = fcr;
    rs->prim = prim;
    rs->nroots = nroots;
    int iprim;
    for (iprim = 1; (iprim % prim) != 0; iprim += rs->nn)
        ;
    rs->iprim = iprim / prim;

    rs->genpoly[0] = 1;
    for (int i = 0, root = fcr * prim; i < (int)nroots; i++, root += prim) {
        rs->genpoly[i + 1] = 1;
        for (int j = i; j > 0; j--) {
            if (rs->genpoly[j] != 0)
                rs->genpoly[j] = rs->genpoly[j - 1] ^
                                 rs->alpha_to[rs->modnn(rs->index_of[rs->genpoly[j]] + root)];
            else
                rs->genpoly[j] = rs->genpoly[j - 1];
        }
        rs->genpoly[0] = rs->alpha_to[rs->modnn(rs->index_of[rs->genpoly[0]] + root)];
    }
    for (int i = 0; i <= (int)nroots; i++)
        rs->genpoly[i] = rs->index_of[rs->genpoly[i]];
    if (nroots == 16 && symsize == 8) {
        rs->fast_lo.assign(256, 0);
        rs->fast_hi.assign(256, 0);
        for (int fb = 1; fb < 256; fb++) {
            const int f = rs->index_of[fb];
            uint64_t lo = 0, hi = 0;
            for (int k = 0; k < 16; k++) {
                const int g = k < 15 ? rs->genpoly[16 - (k + 1)] : rs->genpoly[0];
                const uint64_t v = rs->alpha_to[rs->modnn(f + g)];
                if (k < 8)
                    lo |= v << (8 * k);
                else
                    hi |= v << (8 * (k - 8));
            }
            rs->fast_lo[fb] = lo;
            rs->fast_hi[fb] = hi;
        }
    }
    return rs;
}

void free_rs_char(void* p) { delete static_cast<rs_char*>(p); }

void encode_rs_char(void* p, const unsigned char* data, unsigned char* bb)
{
    const rs_char* rs = static_cast<const rs_char*>(p);
    const int NROOTS = rs->nroots;
    const int NN = rs->nn;
    const int A0 = NN;
    std::memset(bb, 0, NROOTS);
    // Leading zero bytes leave an all-zero register unchanged (shortened codes)
    int first = 0;
    while (first < NN - NROOTS && data[first] == 0)
        first++;
    if (!rs->fast_lo.empty()) {
        uint64_t lo = 0, hi = 0;
        const uint64_t* tlo = rs->fast_lo.data();
        const uint64_t* thi = rs->fast_hi.data();
        for (int i = first; i < NN - NROOTS; i++) {
            const unsigned fb = (data[i] ^ unsigned(lo)) & 0xff;
            lo = ((lo >> 8) | (hi << 56)) ^ tlo[fb];
            hi = (hi >> 8) ^ thi[fb];
        }
        for (int k = 0; k < 8; k++) {
            bb[k] = (unsigned char)(lo >> (8 * k));
            bb[8 + k] = (unsigned char)(hi >> (8 * k));
        }
        return;
    }
    for (int i = first; i < NN - NROOTS; i++) {
        const unsigned char feedback = rs->index_of[data[i] ^ bb[0]];
        if (feedback != A0) {
            for (int j = 1; j < NROOTS; j++)
                bb[j] ^= rs->alpha_to[rs->modnn(feedback + rs->genpoly[NROOTS - j])];
        }
        std::memmove(&bb[0], &bb[1], NROOTS - 1);
        if (feedback != A0)
            bb[NROOTS - 1] = rs->alpha_to[rs->modnn(feedback + rs->genpoly[0])];
        else
            bb[NROOTS - 1] = 0;
    }
}
