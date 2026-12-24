// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <vector>

namespace tvforge {

// Bounded single-producer / single-consumer queue of samples between the
// modulator thread and the IQ conversion thread. Both sides block; close()
// releases them.
template <typename T>
class SampleQueue
{
public:
    explicit SampleQueue(size_t capacity) : m_buf(std::max<size_t>(capacity, 1)) {}

    // Writes all n samples (waits for room). False once closed.
    bool write(const T* data, size_t n)
    {
        while (n > 0) {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_notFull.wait(lk, [this] { return m_closed || m_count < m_buf.size(); });
            if (m_closed)
                return false;
            const size_t cap = m_buf.size();
            size_t k = std::min(n, cap - m_count);
            size_t tail = (m_head + m_count) % cap;
            const size_t first = std::min(k, cap - tail);
            std::copy(data, data + first, m_buf.begin() + long(tail));
            std::copy(data + first, data + k, m_buf.begin());
            m_count += k;
            data += k;
            n -= k;
            lk.unlock();
            m_notEmpty.notify_one();
        }
        return true;
    }

    // Reads exactly n samples (waits for them). Returns fewer only once closed.
    size_t read(T* data, size_t n)
    {
        size_t done = 0;
        while (done < n) {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_notEmpty.wait(lk, [this] { return m_closed || m_count > 0; });
            if (m_count == 0)
                break; // closed and drained
            const size_t cap = m_buf.size();
            const size_t k = std::min(n - done, m_count);
            const size_t first = std::min(k, cap - m_head);
            std::copy(m_buf.begin() + long(m_head), m_buf.begin() + long(m_head + first),
                      data + done);
            std::copy(m_buf.begin(), m_buf.begin() + long(k - first), data + done + first);
            m_head = (m_head + k) % cap;
            m_count -= k;
            done += k;
            lk.unlock();
            m_notFull.notify_one();
        }
        return done;
    }

    void close()
    {
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_closed = true;
        }
        m_notFull.notify_all();
        m_notEmpty.notify_all();
    }

    size_t capacity() const { return m_buf.size(); }

private:
    std::vector<T> m_buf;
    size_t m_head = 0, m_count = 0;
    bool m_closed = false;
    std::mutex m_mutex;
    std::condition_variable m_notFull, m_notEmpty;
};

} // namespace tvforge
