// SPDX-License-Identifier: GPL-3.0-or-later
//
// Teletext test pages written as .tti files for the hacktv teletext
// inserter: 100 index, 101 colours and graphics, 102 technical information,
// 888 subtitles. The header row carries the service name and the clock.
#pragma once

#include "ModulatorConfig.h"

#include <string>

namespace tvforge {

// Writes the pages into an existing directory; returns false on I/O error.
bool writeTeletextPages(const std::string& dir, const AnalogConfig& cfg, const std::string& version);

} // namespace tvforge
