/*
 * Minimal GNU Radio compatibility layer for TVForge.
 *
 * TVForge reuses the transmitter blocks of GNU Radio's gr-dtv module
 * without the GNU Radio runtime. This header provides just enough of the
 * gr::block API for those sources to compile unchanged; TVForge then calls
 * general_work()/work() directly with buffers sized to whole frames.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_BLOCK_H
#define TVFORGE_GR_COMPAT_BLOCK_H

#include <gnuradio/attributes.h>
#include <gnuradio/logger.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <gnuradio/types.h>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pmt {
typedef std::shared_ptr<long> pmt_t;
inline pmt_t string_to_symbol(const char*) { return std::make_shared<long>(0); }
inline long to_long(const pmt_t& p) { return p ? *p : 0; }
} // namespace pmt

namespace gr {

struct tag_t {
    uint64_t offset = 0;
    pmt::pmt_t key;
    pmt::pmt_t value;
};

class io_signature
{
public:
    typedef std::shared_ptr<io_signature> sptr;
    static sptr make(int min_streams, int max_streams, int sizeof_stream_item)
    {
        auto s = std::make_shared<io_signature>();
        s->min_streams = min_streams;
        s->max_streams = max_streams;
        s->item_size = sizeof_stream_item;
        return s;
    }
    int min_streams = 1;
    int max_streams = 1;
    int item_size = 1;
};

class block
{
public:
    typedef std::shared_ptr<block> sptr;

    block() : d_logger(std::make_shared<logger>("gr-dtv")),
              d_debug_logger(std::make_shared<logger>("gr-dtv-debug"))
    {
    }
    block(const std::string& name, io_signature::sptr in, io_signature::sptr out)
        : d_name(name),
          d_input_signature(std::move(in)),
          d_output_signature(std::move(out)),
          d_logger(std::make_shared<logger>(name)),
          d_debug_logger(std::make_shared<logger>(name + "-debug"))
    {
    }
    virtual ~block() = default;

    virtual void forecast(int noutput_items, gr_vector_int& ninput_items_required)
    {
        for (auto& n : ninput_items_required)
            n = noutput_items;
    }

    virtual int general_work(int, gr_vector_int&, gr_vector_const_void_star&,
                             gr_vector_void_star&)
    {
        return 0;
    }

    // --- scheduler hooks used by the gr-dtv sources ---
    void set_output_multiple(int m) { d_output_multiple = m; }
    int output_multiple() const { return d_output_multiple; }
    void set_relative_rate(double) {}
    void set_relative_rate(uint64_t, uint64_t) {}
    void consume_each(int n) { d_consumed = n; }
    void consume(int, int n) { d_consumed = n; }
    uint64_t nitems_read(unsigned int) const { return 0; }
    void get_tags_in_range(std::vector<tag_t>&, unsigned int, uint64_t, uint64_t,
                           const pmt::pmt_t&)
    {
    }

    // --- TVForge helpers ---
    int last_consumed() const { return d_consumed; }
    void reset_consumed() { d_consumed = 0; }
    const std::string& name() const { return d_name; }

protected:
    std::string d_name;
    io_signature::sptr d_input_signature;
    io_signature::sptr d_output_signature;
    int d_output_multiple = 1;
    int d_consumed = 0;

public:
    logger_ptr d_logger;
    logger_ptr d_debug_logger;
};

class sync_block : virtual public block
{
public:
    sync_block() = default;
    sync_block(const std::string& name, io_signature::sptr in, io_signature::sptr out)
        : block(name, in, out)
    {
    }
    virtual int work(int, gr_vector_const_void_star&, gr_vector_void_star&) = 0;
    int general_work(int noutput_items, gr_vector_int&, gr_vector_const_void_star& in,
                     gr_vector_void_star& out) override
    {
        int r = work(noutput_items, in, out);
        consume_each(noutput_items);
        return r;
    }
};

class sync_interpolator : public sync_block
{
public:
    sync_interpolator() = default;
    sync_interpolator(const std::string& name, io_signature::sptr in,
                      io_signature::sptr out, unsigned interpolation)
        : block(name, in, out), d_interpolation(interpolation)
    {
    }
    unsigned interpolation() const { return d_interpolation; }
    int general_work(int noutput_items, gr_vector_int&, gr_vector_const_void_star& in,
                     gr_vector_void_star& out) override
    {
        int r = work(noutput_items, in, out);
        consume_each(noutput_items / (int)d_interpolation);
        return r;
    }

protected:
    unsigned d_interpolation = 1;
};

} // namespace gr

namespace gnuradio {
template <typename T, typename... Args>
std::shared_ptr<T> make_block_sptr(Args&&... args)
{
    return std::make_shared<T>(std::forward<Args>(args)...);
}
} // namespace gnuradio

#endif
