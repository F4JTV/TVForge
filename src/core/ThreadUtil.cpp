// SPDX-License-Identifier: GPL-3.0-or-later
#include "ThreadUtil.h"

#include <string>

#if defined(__linux__) // Linux and Android
#include <pthread.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace tvforge {

void setThreadName(const char* name)
{
#if defined(__linux__)
    pthread_setname_np(pthread_self(), std::string(name).substr(0, 15).c_str());
#elif defined(_WIN32)
    // SetThreadDescription exists from Windows 10 1607: looked up at run time
    using SetDesc = HRESULT(WINAPI*)(HANDLE, PCWSTR);
    static const SetDesc fn = reinterpret_cast<SetDesc>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")));
    if (fn) {
        std::wstring w;
        for (const char* p = name; *p && w.size() < 15; p++)
            w.push_back(wchar_t(static_cast<unsigned char>(*p)));
        fn(GetCurrentThread(), w.c_str());
    }
#else
    (void)name;
#endif
}

void lowerThreadPriority(int niceIncrement)
{
#if defined(__linux__)
    const pid_t tid = pid_t(syscall(SYS_gettid));
    const int cur = getpriority(PRIO_PROCESS, id_t(tid));
    setpriority(PRIO_PROCESS, id_t(tid), cur + niceIncrement);
#elif defined(_WIN32)
    // Windows threads do not inherit the priority: only this thread is
    // lowered; the modulator and USB threads are raised instead
    (void)niceIncrement;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#else
    (void)niceIncrement;
#endif
}

void raiseThreadPriority()
{
#if defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
#endif
}

} // namespace tvforge
