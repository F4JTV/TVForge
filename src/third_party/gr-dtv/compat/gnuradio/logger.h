/*
 * Minimal GNU Radio compatibility layer for TVForge.
 * The gr-dtv blocks only use the logger for rare warnings, so a tiny
 * stderr logger with rate limiting is enough.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef TVFORGE_GR_COMPAT_LOGGER_H
#define TVFORGE_GR_COMPAT_LOGGER_H
#include <atomic>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>

namespace gr {

class logger
{
public:
    explicit logger(std::string name) : d_name(std::move(name)) {}

    template <typename... Args>
    void debug(const char*, Args&&...)
    {
    }
    template <typename... Args>
    void info(const char* fmt, Args&&... args)
    {
        emit("info", fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void warn(const char* fmt, Args&&... args)
    {
        emit("warning", fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void error(const char* fmt, Args&&... args)
    {
        emit("error", fmt, std::forward<Args>(args)...);
    }
    template <typename... Args>
    void fatal(const char* fmt, Args&&... args)
    {
        emit("fatal", fmt, std::forward<Args>(args)...);
    }

private:
    template <typename... Args>
    void emit(const char* level, const char* fmt, Args&&... args)
    {
        // Avoid flooding the console from a real-time processing thread.
        if (d_count.fetch_add(1) >= 20)
            return;
        std::ostringstream os;
        os << "[" << d_name << "] " << level << ": " << fmt;
        ((os << " " << args), ...);
        std::fprintf(stderr, "%s\n", os.str().c_str());
    }
    std::string d_name;
    std::atomic<int> d_count{ 0 };
};

typedef std::shared_ptr<logger> logger_ptr;

inline void
configure_default_loggers(logger_ptr& l, logger_ptr& d, const std::string& name)
{
    l = std::make_shared<logger>(name);
    d = std::make_shared<logger>(name + " (debug)");
}

} // namespace gr
#endif
