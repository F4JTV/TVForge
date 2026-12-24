// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ModulatorConfig.h"

#include <complex>
#include <cstdint>
#include <memory>
#include <vector>

namespace tvforge {

using cfloat = std::complex<float>;

// Supplier of 188-byte MPEG-TS packets for the modulator. It must always
// deliver a packet (insert a null packet when no data is available).
class TsPacketSource
{
public:
    virtual ~TsPacketSource() = default;
    virtual void readPacket(uint8_t* packet188) = 0;
};

class Modulator
{
public:
    virtual ~Modulator() = default;

    // Appends the next block of baseband samples (one DVB-T group of four
    // OFDM symbols, or one complete DVB-T2 frame) at the elementary rate.
    // Samples are normalised to an RMS level of about 1.0.
    virtual void generate(TsPacketSource& src, std::vector<cfloat>& out) = 0;

    // Number of baseband samples produced per generate() call.
    virtual size_t samplesPerBlock() const = 0;

    // Stops the internal worker threads. Must be called before the TS source
    // passed to generate() is destroyed (the destructor also calls it).
    virtual void stop() {}

    // Busy seconds of each internal pipeline stage since the previous call,
    // waits excluded (for the load display). Thread safe.
    virtual std::vector<double> takeStageBusy() { return {}; }

    // elementaryRate = true: output at info.baseSampleRate (OFDM elementary
    // rate, or one value per symbol for DVB-S/S2); the caller then does the
    // oversampling / pulse shaping. false: output at info.sampleRate.
    static std::unique_ptr<Modulator> create(const ModulatorConfig& cfg,
                                             const ModulatorInfo& info,
                                             int workerThreads = 0,
                                             bool elementaryRate = false);
};

} // namespace tvforge
