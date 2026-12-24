// SPDX-License-Identifier: GPL-3.0-or-later
#include "VsbFilter.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

#if defined(_MSC_VER) && !defined(__GNUC__) && (defined(_M_X64) || defined(_M_IX86))
#include <immintrin.h>
#include <intrin.h>
#endif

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

// Folded complex FIR on a real input (see VsbFilter::process): 4 vectors of
// W outputs are kept in registers over all the taps. GCC/Clang vector
// extensions: the generic build uses 4-float vectors (SSE2 on x86-64, NEON
// on arm64), the AVX2 build 8-float vectors with FMA. Microsoft Visual C++
// has no vector extensions: the same loop is written with SSE / AVX2
// intrinsics further down.
constexpr size_t kPad = 32; // largest block (4 x 8 outputs)

#if defined(__GNUC__)
template <typename V, int W>
__attribute__((always_inline)) inline void firBody(const float* xp, const float* hr, const float* hi,
                                                   int half, size_t n, float* yr, float* yi)
{
#define TVFORGE_LD(v, p) __builtin_memcpy(&(v), (p), sizeof(V))
#define TVFORGE_ST(p, v)                                                                            \
    do {                                                                                           \
        const V tmp_ = (v);                                                                        \
        __builtin_memcpy((p), &tmp_, sizeof(V));                                                   \
    } while (0)
    const int last = 2 * half;
    for (size_t i0 = 0; i0 < n; i0 += 4 * W) {
        V r0 = {}, r1 = {}, r2 = {}, r3 = {}, q0 = {}, q1 = {}, q2 = {}, q3 = {};
        for (int j = 0; j < half; j++) {
            const float* a = xp + i0 + size_t(j);
            const float* b = xp + i0 + size_t(last - j);
            V cr, ci;
            for (int t = 0; t < W; t++) {
                cr[t] = hr[j];
                ci[t] = hi[j];
            }
            V a0, a1, a2, a3, b0, b1, b2, b3;
            TVFORGE_LD(a0, a);
            TVFORGE_LD(a1, a + W);
            TVFORGE_LD(a2, a + 2 * W);
            TVFORGE_LD(a3, a + 3 * W);
            TVFORGE_LD(b0, b);
            TVFORGE_LD(b1, b + W);
            TVFORGE_LD(b2, b + 2 * W);
            TVFORGE_LD(b3, b + 3 * W);
            r0 += cr * (a0 + b0);
            r1 += cr * (a1 + b1);
            r2 += cr * (a2 + b2);
            r3 += cr * (a3 + b3);
            q0 -= ci * (a0 - b0);
            q1 -= ci * (a1 - b1);
            q2 -= ci * (a2 - b2);
            q3 -= ci * (a3 - b3);
        }
        V c;
        for (int t = 0; t < W; t++)
            c[t] = hr[half];
        const float* a = xp + i0 + size_t(half);
        V m0, m1, m2, m3;
        TVFORGE_LD(m0, a);
        TVFORGE_LD(m1, a + W);
        TVFORGE_LD(m2, a + 2 * W);
        TVFORGE_LD(m3, a + 3 * W);
        TVFORGE_ST(yr + i0, r0 + c * m0);
        TVFORGE_ST(yr + i0 + W, r1 + c * m1);
        TVFORGE_ST(yr + i0 + 2 * W, r2 + c * m2);
        TVFORGE_ST(yr + i0 + 3 * W, r3 + c * m3);
        TVFORGE_ST(yi + i0, q0);
        TVFORGE_ST(yi + i0 + W, q1);
        TVFORGE_ST(yi + i0 + 2 * W, q2);
        TVFORGE_ST(yi + i0 + 3 * W, q3);
    }
}
#undef TVFORGE_LD
#undef TVFORGE_ST

typedef float v4f __attribute__((vector_size(16)));

void firGeneric(const float* xp, const float* hr, const float* hi, int half, size_t n, float* yr, float* yi)
{
    firBody<v4f, 4>(xp, hr, hi, half, n, yr, yi);
}

#if defined(__x86_64__) && !defined(__ANDROID__)
#define TVFORGE_VSB_AVX2 1
typedef float v8f __attribute__((vector_size(32)));

__attribute__((target("avx2,fma"))) void firAvx2(const float* xp, const float* hr, const float* hi, int half,
                                                 size_t n, float* yr, float* yi)
{
    firBody<v8f, 8>(xp, hr, hi, half, n, yr, yi);
}

bool haveAvx2()
{
    static const bool avx2 = __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
    return avx2;
}
#endif

#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
// --- Microsoft Visual C++ on x86 / x64 --------------------------------------
// MSVC accepts the AVX intrinsics in any function; the AVX2 version is only
// called when the processor (and the OS) support it.

struct OpsSse {
    using V = __m128;
    static constexpr int W = 4;
    static V zero() { return _mm_setzero_ps(); }
    static V set1(float x) { return _mm_set1_ps(x); }
    static V load(const float* p) { return _mm_loadu_ps(p); }
    static void store(float* p, V v) { _mm_storeu_ps(p, v); }
    static V add(V a, V b) { return _mm_add_ps(a, b); }
    static V sub(V a, V b) { return _mm_sub_ps(a, b); }
    static V madd(V acc, V a, V b) { return _mm_add_ps(acc, _mm_mul_ps(a, b)); }  // acc + a*b
    static V nmadd(V acc, V a, V b) { return _mm_sub_ps(acc, _mm_mul_ps(a, b)); } // acc - a*b
};

struct OpsAvx2 {
    using V = __m256;
    static constexpr int W = 8;
    static V zero() { return _mm256_setzero_ps(); }
    static V set1(float x) { return _mm256_set1_ps(x); }
    static V load(const float* p) { return _mm256_loadu_ps(p); }
    static void store(float* p, V v) { _mm256_storeu_ps(p, v); }
    static V add(V a, V b) { return _mm256_add_ps(a, b); }
    static V sub(V a, V b) { return _mm256_sub_ps(a, b); }
    static V madd(V acc, V a, V b) { return _mm256_fmadd_ps(a, b, acc); }
    static V nmadd(V acc, V a, V b) { return _mm256_fnmadd_ps(a, b, acc); }
};

template <typename O>
__forceinline void firBodyMsvc(const float* xp, const float* hr, const float* hi, int half, size_t n,
                               float* yr, float* yi)
{
    using V = typename O::V;
    constexpr int W = O::W;
    const int last = 2 * half;
    for (size_t i0 = 0; i0 < n; i0 += 4 * W) {
        V r0 = O::zero(), r1 = O::zero(), r2 = O::zero(), r3 = O::zero();
        V q0 = O::zero(), q1 = O::zero(), q2 = O::zero(), q3 = O::zero();
        for (int j = 0; j < half; j++) {
            const float* a = xp + i0 + size_t(j);
            const float* b = xp + i0 + size_t(last - j);
            const V cr = O::set1(hr[j]);
            const V ci = O::set1(hi[j]);
            const V a0 = O::load(a), a1 = O::load(a + W), a2 = O::load(a + 2 * W), a3 = O::load(a + 3 * W);
            const V b0 = O::load(b), b1 = O::load(b + W), b2 = O::load(b + 2 * W), b3 = O::load(b + 3 * W);
            r0 = O::madd(r0, cr, O::add(a0, b0));
            r1 = O::madd(r1, cr, O::add(a1, b1));
            r2 = O::madd(r2, cr, O::add(a2, b2));
            r3 = O::madd(r3, cr, O::add(a3, b3));
            q0 = O::nmadd(q0, ci, O::sub(a0, b0));
            q1 = O::nmadd(q1, ci, O::sub(a1, b1));
            q2 = O::nmadd(q2, ci, O::sub(a2, b2));
            q3 = O::nmadd(q3, ci, O::sub(a3, b3));
        }
        const V c = O::set1(hr[half]);
        const float* a = xp + i0 + size_t(half);
        O::store(yr + i0, O::madd(r0, c, O::load(a)));
        O::store(yr + i0 + W, O::madd(r1, c, O::load(a + W)));
        O::store(yr + i0 + 2 * W, O::madd(r2, c, O::load(a + 2 * W)));
        O::store(yr + i0 + 3 * W, O::madd(r3, c, O::load(a + 3 * W)));
        O::store(yi + i0, q0);
        O::store(yi + i0 + W, q1);
        O::store(yi + i0 + 2 * W, q2);
        O::store(yi + i0 + 3 * W, q3);
    }
}

void firGeneric(const float* xp, const float* hr, const float* hi, int half, size_t n, float* yr, float* yi)
{
    firBodyMsvc<OpsSse>(xp, hr, hi, half, n, yr, yi);
}

#define TVFORGE_VSB_AVX2 1
void firAvx2(const float* xp, const float* hr, const float* hi, int half, size_t n, float* yr, float* yi)
{
    firBodyMsvc<OpsAvx2>(xp, hr, hi, half, n, yr, yi);
}

bool haveAvx2()
{
    static const bool avx2 = [] {
        int r[4];
        __cpuid(r, 0);
        if (r[0] < 7)
            return false;
        __cpuid(r, 1);
        const bool fma = (r[2] & (1 << 12)) != 0;
        const bool osxsave = (r[2] & (1 << 27)) != 0;
        const bool avx = (r[2] & (1 << 28)) != 0;
        if (!fma || !osxsave || !avx)
            return false;
        if ((_xgetbv(0) & 6) != 6) // the OS saves the XMM and YMM registers
            return false;
        __cpuidex(r, 7, 0);
        return (r[1] & (1 << 5)) != 0;
    }();
    return avx2;
}

#else
// --- any other compiler: plain loops ----------------------------------------
void firGeneric(const float* xp, const float* hr, const float* hi, int half, size_t n, float* yr, float* yi)
{
    const int last = 2 * half;
    for (size_t i = 0; i < n; i++) {
        float r = 0.0f, q = 0.0f;
        for (int j = 0; j < half; j++) {
            const float a = xp[i + size_t(j)], b = xp[i + size_t(last - j)];
            r += hr[j] * (a + b);
            q -= hi[j] * (a - b);
        }
        yr[i] = r + hr[half] * xp[i + size_t(half)];
        yi[i] = q;
    }
}
#endif
} // namespace

VsbFilter::VsbFilter(double sampleRate, double lowHz, double highHz, int taps)
    : m_fs(sampleRate), m_taps(taps | 1), m_half((taps | 1) / 2)
{
    // Kaiser-windowed sinc low-pass, cut-off = half the pass band (-6 dB),
    // beta 7 (about 70 dB stop band), unity gain, shifted to the band centre
    const double fc = (lowHz + highHz) / 2.0;
    const double halfWidth = (highHz - lowHz) / 2.0;
    const double beta = 7.0;
    const double wc = halfWidth / sampleRate; // cycles per sample
    std::vector<double> h(static_cast<size_t>(m_taps));
    double sum = 0.0;
    for (int k = 0; k < m_taps; k++) {
        const double t = k - m_half;
        const double sinc = t == 0 ? 2.0 * wc : std::sin(2.0 * M_PI * wc * t) / (M_PI * t);
        const double r = t / m_half;
        const double w = besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(beta);
        h[size_t(k)] = sinc * w;
        sum += h[size_t(k)];
    }
    m_hr.resize(size_t(m_half) + 1);
    m_hi.resize(size_t(m_half) + 1);
    for (int k = 0; k <= m_half; k++) {
        const double ph = 2.0 * M_PI * fc / sampleRate * (k - m_half);
        m_hr[size_t(k)] = float(h[size_t(k)] / sum * std::cos(ph));
        m_hi[size_t(k)] = float(h[size_t(k)] / sum * std::sin(ph));
    }
    m_x.assign(size_t(m_taps - 1), 0.0f);
}

std::complex<double> VsbFilter::response(double f) const
{
    // taps k and 2M - k: hr symmetric, hi antisymmetric
    std::complex<double> r(0.0, 0.0);
    const double x = 2.0 * M_PI * f / m_fs;
    for (int k = 0; k < m_taps; k++) {
        const int j = k <= m_half ? k : m_taps - 1 - k;
        const double sign = k <= m_half ? 1.0 : -1.0;
        const std::complex<double> hk(m_hr[size_t(j)], sign * m_hi[size_t(j)]);
        r += hk * std::polar(1.0, -x * k);
    }
    return r;
}

void VsbFilter::process(const int16_t* in, size_t stride, size_t n, std::complex<float>* out)
{
    const size_t hist = size_t(m_taps - 1);
    m_x.resize(hist + n);
    for (size_t i = 0; i < n; i++)
        m_x[hist + i] = float(in[i * stride]);
    // y[i] = sum_k h[k] x[i - k]: with xp the block with its history and
    // j = 2M - k, yr = sum_j hr[j] xp[i + j] and yi = -sum_j hi[j] xp[i + j];
    // folded on the pairs (j, 2M - j).
    m_yr.assign(n + kPad, 0.0f);
    m_yi.assign(n + kPad, 0.0f);
    m_x.resize(hist + n + kPad, 0.0f); // room for the last partial block
#if defined(TVFORGE_VSB_AVX2)
    if (haveAvx2())
        firAvx2(m_x.data(), m_hr.data(), m_hi.data(), m_half, n, m_yr.data(), m_yi.data());
    else
#endif
        firGeneric(m_x.data(), m_hr.data(), m_hi.data(), m_half, n, m_yr.data(), m_yi.data());
    const float* yr = m_yr.data();
    const float* yi = m_yi.data();
    m_x.resize(hist + n);
    for (size_t i = 0; i < n; i++)
        out[i] = std::complex<float>(yr[i], yi[i]);
    std::copy(m_x.end() - long(hist), m_x.end(), m_x.begin());
    m_x.resize(hist);
}

} // namespace tvforge
