/*
 * Minimal gr::fft replacement for TVForge.
 * Same conventions as GNU Radio: fft_complex_rev computes the unnormalised
 * inverse DFT (exp(+j...)), fft_complex_fwd the unnormalised forward DFT.
 * Uses FFTW3 (single precision) when available, a radix-2 FFT otherwise.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_FFT_H
#define TVFORGE_GR_COMPAT_FFT_H
#include <gnuradio/gr_complex.h>
#include <memory>
#include <string>
#include <vector>
#include <volk/volk.h>

namespace tvforge {

// Complex FFT for power-of-two sizes. The plan owns aligned input and output
// buffers: filling inbuf() and calling execute() avoids any copy.
class FftPlan
{
public:
    FftPlan(unsigned int size, bool inverse);
    ~FftPlan();
    FftPlan(const FftPlan&) = delete;
    FftPlan& operator=(const FftPlan&) = delete;

    gr_complex* inbuf() { return d_in; }
    gr_complex* outbuf() { return d_out; }
    void execute(); // inbuf() -> outbuf()
    void execute(const gr_complex* in, gr_complex* out); // copies when needed
    unsigned int size() const { return d_size; }

    // Loads / saves the FFTW planner state so that later starts are fast.
    static void setWisdomFile(const std::string& path);

private:
    void radix2(gr_complex* data) const;

    unsigned int d_size;
    bool d_inverse;
    gr_complex* d_in = nullptr;
    gr_complex* d_out = nullptr;
    void* d_plan = nullptr; // fftwf_plan
    unsigned int d_log2 = 0;
    std::vector<unsigned int> d_bitrev;
    std::vector<gr_complex> d_twiddle;
};
} // namespace tvforge

namespace gr {
namespace fft {

template <bool Inverse>
class fft_complex_base
{
public:
    explicit fft_complex_base(unsigned int fft_size, int nthreads = 1)
        : d_plan(std::make_unique<tvforge::FftPlan>(fft_size, Inverse))
    {
        (void)nthreads;
    }
    gr_complex* get_inbuf() { return d_plan->inbuf(); }
    gr_complex* get_outbuf() { return d_plan->outbuf(); }
    unsigned int inbuf_length() const { return d_plan->size(); }
    unsigned int outbuf_length() const { return d_plan->size(); }
    void execute() { d_plan->execute(); }

private:
    std::unique_ptr<tvforge::FftPlan> d_plan;
};

typedef fft_complex_base<true> fft_complex_rev;
typedef fft_complex_base<false> fft_complex_fwd;

} // namespace fft
} // namespace gr
#endif
