// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace tvforge {

// Names the calling thread (top -H / htop on Linux, debuggers and Process
// Explorer on Windows), at most 15 characters.
void setThreadName(const char* name);

// Lowers the scheduling priority of the calling thread. On Linux and Android
// the threads it creates afterwards (codec worker threads, decoder threads)
// inherit it. Used for everything that is not real-time critical, so that
// the modulator and the HackRF USB thread always get the CPU first: when the
// machine is short of CPU the picture stutters instead of the RF signal
// breaking up. An unprivileged process cannot undo this, so it is only called
// from dedicated media threads.
void lowerThreadPriority(int niceIncrement = 10);

// Raises the priority of a real-time critical thread where an unprivileged
// process may do so (Windows). No effect on Linux and Android, where the
// media threads are lowered instead.
void raiseThreadPriority();

} // namespace tvforge
