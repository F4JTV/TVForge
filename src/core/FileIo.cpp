// SPDX-License-Identifier: GPL-3.0-or-later
#include "FileIo.h"
#include "../media/FfmpegUtil.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#include <unistd.h>
#endif

#include <cerrno>
#include <cstring>

namespace tvforge {

bool isContentUri(const std::string& path) { return path.rfind("content:", 0) == 0; }

#if defined(_WIN32)
static std::wstring widen(const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
#endif

bool File::open(const std::string& path, const char* mode)
{
    close();
#if defined(_WIN32)
    const std::wstring wmode = widen(mode);
    m_f = _wfopen(widen(path).c_str(), wmode.c_str());
#elif defined(__ANDROID__)
    if (isContentUri(path)) {
        const int fd = android::openContentFd(path, mode[0] == 'w' ? "wt" : "r");
        if (fd >= 0) {
            m_f = fdopen(fd, mode);
            if (!m_f)
                ::close(fd);
        }
    } else {
        m_f = std::fopen(path.c_str(), mode);
    }
#else
    m_f = std::fopen(path.c_str(), mode);
#endif
    if (m_f && mode[0] == 'w')
        std::setvbuf(m_f, nullptr, _IOFBF, 1 << 20);
    return m_f != nullptr;
}

void File::close()
{
    if (m_f)
        std::fclose(m_f);
    m_f = nullptr;
}

size_t File::read(void* buf, size_t n) { return m_f ? std::fread(buf, 1, n, m_f) : 0; }

bool File::write(const void* buf, size_t n) { return m_f && std::fwrite(buf, 1, n, m_f) == n; }

bool File::rewind()
{
    if (!m_f)
        return false;
    std::clearerr(m_f);
    return std::fseek(m_f, 0, SEEK_SET) == 0;
}

int openMediaInput(AVFormatContext** fmt, const std::string& url, const AVInputFormat* ifmt,
                   AVDictionary** options)
{
#if defined(__ANDROID__)
    if (isContentUri(url)) {
        // FFmpeg cannot read content:// URIs: the file descriptor from the
        // content resolver is handed to its "fd" protocol (it duplicates it)
        const int fd = android::openContentFd(url, "r");
        if (fd < 0)
            return AVERROR(EACCES);
        AVDictionary* opts = nullptr;
        if (options)
            av_dict_copy(&opts, *options, 0);
        av_dict_set_int(&opts, "fd", fd, 0);
        int r = avformat_open_input(fmt, "fd:", ifmt, &opts);
        av_dict_free(&opts);
        if (r < 0) {
            // older FFmpeg without the fd protocol: reopen through procfs
            const std::string proc = "file:/proc/self/fd/" + std::to_string(fd);
            r = avformat_open_input(fmt, proc.c_str(), ifmt, options);
        }
        ::close(fd);
        return r;
    }
#endif
    return avformat_open_input(fmt, url.c_str(), ifmt, options);
}

} // namespace tvforge
