// SPDX-License-Identifier: GPL-3.0-or-later
//
// File access that works the same on every platform:
//  - paths are UTF-8 strings (converted to UTF-16 for the Windows C runtime)
//  - on Android, the "content://" URIs returned by the system file picker
//    are opened through the content resolver.
#pragma once

#include <cstdio>
#include <string>

struct AVFormatContext;
struct AVInputFormat;
struct AVDictionary;

namespace tvforge {

class File
{
public:
    File() = default;
    ~File() { close(); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    // mode: "rb" or "wb"
    bool open(const std::string& path, const char* mode);
    void close();
    bool isOpen() const { return m_f != nullptr; }
    explicit operator bool() const { return m_f != nullptr; }

    // Reads up to n bytes, returns the number read (0 at the end).
    size_t read(void* buf, size_t n);
    // true when all n bytes were read
    bool readAll(void* buf, size_t n) { return read(buf, n) == n; }
    bool write(const void* buf, size_t n);
    bool rewind();

private:
    std::FILE* m_f = nullptr;
};

// true for an Android content:// URI
bool isContentUri(const std::string& path);

// avformat_open_input() that also accepts Android content:// URIs.
int openMediaInput(AVFormatContext** fmt, const std::string& url, const AVInputFormat* ifmt,
                   AVDictionary** options);

} // namespace tvforge
