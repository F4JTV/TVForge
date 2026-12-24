// SPDX-License-Identifier: GPL-3.0-or-later
//
// Android services reached through JNI (Java side:
// packaging/android/src/org/tvforge/app/TVForgeNative.java).
#pragma once

#include <string>
#include <vector>

namespace tvforge::android {

// File descriptor for a content:// URI (mode "r", "w", "wt"...), -1 on error.
// The caller owns the descriptor.
int openContentFd(const std::string& uri, const char* mode);

struct UsbHackRf {
    std::string name;    // /dev/bus/usb/xxx/yyy
    std::string product; // "HackRF One", ...
};
std::vector<UsbHackRf> listHackRfs();

// Opens the first HackRF plugged in and returns its USB file descriptor
// (owned by the Java side until closeHackRf()). -1: no HackRF, -2: Android
// asked the user for the permission to use it (try again once granted).
int openHackRf();
void closeHackRf();

// Keeps the screen on (while transmitting).
void keepScreenOn(bool on);

// Points TMPDIR (used by the teletext page writer) at the app cache folder.
void setupEnvironment();

} // namespace tvforge::android
