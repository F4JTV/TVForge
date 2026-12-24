// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QSettings>
#include <QString>

#include <memory>

namespace tvforge {

// Where TVForge keeps its settings and data.
//
// Normal installs use the platform default (registry on Windows,
// ~/.config/TVForge/TVForge.conf on Linux, app preferences on Android).
// Portable mode (Windows/Linux zip builds): when a file named "portable.txt"
// or "TVForge.ini" sits next to the executable, the settings are kept in
// TVForge.ini and data files in a "data" folder next to the executable, so
// the program can run from a USB stick without leaving anything behind.
struct AppPaths {
    static bool portable();
    // New QSettings object for the application settings. The first call
    // also imports the settings of DVBGen (the former name of TVForge).
    static std::unique_ptr<QSettings> settings();
    // Writable folder for data files (created on demand).
    static QString dataDir();
    // Folder offered by default for IQ recordings.
    static QString recordingsDir();
};

} // namespace tvforge
