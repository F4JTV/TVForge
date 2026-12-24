/*
 * FFT used by the TVForge gr-dtv compatibility layer: FFTW3 single precision
 * when available (TVFORGE_HAVE_FFTW), portable radix-2 otherwise.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <gnuradio/fft/fft.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#if defined(_WIN32)
#include <malloc.h>
#endif
#include <mutex>
#include <new>
#include <stdexcept>

#ifdef TVFORGE_HAVE_FFTW
#include <fftw3.h>
#endif

namespace tvforge {

namespace {
std::mutex& plannerMutex()
{
    static std::mutex m;
    return m;
}
std::string& wisdomPath()
{
    static std::string p;
    return p;
}
gr_complex* allocBuffer(unsigned int n)
{
#ifdef TVFORGE_HAVE_FFTW
    void* p = fftwf_malloc(sizeof(gr_complex) * n);
#elif defined(_WIN32)
    void* p = _aligned_malloc(sizeof(gr_complex) * n, 64);
#else
    void* p = std::aligned_alloc(64, ((sizeof(gr_complex) * n + 63) / 64) * 64);
#endif
    if (!p)
        throw std::bad_alloc();
    std::memset(p, 0, sizeof(gr_complex) * n);
    return static_cast<gr_complex*>(p);
}
void freeBuffer(gr_complex* p)
{
#ifdef TVFORGE_HAVE_FFTW
    fftwf_free(p);
#elif defined(_WIN32)
    _aligned_free(p);
#else
    std::free(p);
#endif
}
} // namespace

void FftPlan::setWisdomFile(const std::string& path)
{
    std::lock_guard<std::mutex> lk(plannerMutex());
    wisdomPath() = path;
#ifdef TVFORGE_HAVE_FFTW
    if (!path.empty())
        fftwf_import_wisdom_from_filename(path.c_str());
#endif
}

FftPlan::FftPlan(unsigned int size, bool inverse) : d_size(size), d_inverse(inverse)
{
    if (size < 2 || (size & (size - 1)) != 0)
        throw std::invalid_argument("FFT size must be a power of two");
    d_in = allocBuffer(size);
    d_out = allocBuffer(size);
#ifdef TVFORGE_HAVE_FFTW
    {
        // The FFTW planner is not thread safe. FFTW_MEASURE takes a moment
        // the first time; the result is kept in the wisdom file.
        std::lock_guard<std::mutex> lk(plannerMutex());
        fftwf_plan p = fftwf_plan_dft_1d(int(size), reinterpret_cast<fftwf_complex*>(d_in),
                                         reinterpret_cast<fftwf_complex*>(d_out),
                                         inverse ? FFTW_BACKWARD : FFTW_FORWARD,
                                         FFTW_MEASURE | FFTW_DESTROY_INPUT);
        if (p && !wisdomPath().empty())
            fftwf_export_wisdom_to_filename(wisdomPath().c_str());
        d_plan = p;
        std::memset(d_in, 0, sizeof(gr_complex) * size);
        std::memset(d_out, 0, sizeof(gr_complex) * size);
    }
    if (d_plan)
        return;
#endif
    d_log2 = 0;
    while ((1u << d_log2) < size)
        d_log2++;
    d_bitrev.resize(size);
    for (unsigned int i = 0; i < size; i++) {
        unsigned int r = 0;
        for (unsigned int b = 0; b < d_log2; b++)
            if (i & (1u << b))
                r |= 1u << (d_log2 - 1 - b);
        d_bitrev[i] = r;
    }
    d_twiddle.resize(size / 2);
    const double sign = inverse ? 1.0 : -1.0;
    for (unsigned int k = 0; k < size / 2; k++) {
        const double a = sign * 2.0 * M_PI * double(k) / double(size);
        d_twiddle[k] = gr_complex(float(std::cos(a)), float(std::sin(a)));
    }
}

FftPlan::~FftPlan()
{
#ifdef TVFORGE_HAVE_FFTW
    if (d_plan) {
        std::lock_guard<std::mutex> lk(plannerMutex());
        fftwf_destroy_plan(static_cast<fftwf_plan>(d_plan));
    }
#endif
    freeBuffer(d_in);
    freeBuffer(d_out);
}

void FftPlan::execute()
{
#ifdef TVFORGE_HAVE_FFTW
    if (d_plan) {
        fftwf_execute(static_cast<fftwf_plan>(d_plan));
        return;
    }
#endif
    for (unsigned int i = 0; i < d_size; i++)
        d_out[d_bitrev[i]] = d_in[i];
    radix2(d_out);
}

void FftPlan::execute(const gr_complex* in, gr_complex* out)
{
    if (in != d_in)
        std::memcpy(d_in, in, sizeof(gr_complex) * d_size);
    execute();
    if (out != d_out)
        std::memcpy(out, d_out, sizeof(gr_complex) * d_size);
}

void FftPlan::radix2(gr_complex* data) const
{
    const unsigned int n = d_size;
    float* d = reinterpret_cast<float*>(data);
    const float* tw = reinterpret_cast<const float*>(d_twiddle.data());
    for (unsigned int i = 0; i < n; i += 2) {
        float ar = d[2 * i], ai = d[2 * i + 1];
        float br = d[2 * i + 2], bi = d[2 * i + 3];
        d[2 * i] = ar + br;
        d[2 * i + 1] = ai + bi;
        d[2 * i + 2] = ar - br;
        d[2 * i + 3] = ai - bi;
    }
    for (unsigned int len = 4; len <= n; len <<= 1) {
        const unsigned int half = len >> 1;
        const unsigned int step = n / len;
        for (unsigned int i = 0; i < n; i += len) {
            float* a = d + 2 * i;
            float* b = d + 2 * (i + half);
            for (unsigned int k = 0; k < half; k++) {
                const float wr = tw[2 * k * step];
                const float wi = tw[2 * k * step + 1];
                const float br = b[2 * k] * wr - b[2 * k + 1] * wi;
                const float bi = b[2 * k] * wi + b[2 * k + 1] * wr;
                const float ar = a[2 * k];
                const float ai = a[2 * k + 1];
                a[2 * k] = ar + br;
                a[2 * k + 1] = ai + bi;
                b[2 * k] = ar - br;
                b[2 * k + 1] = ai - bi;
            }
        }
    }
}

} // namespace tvforge
