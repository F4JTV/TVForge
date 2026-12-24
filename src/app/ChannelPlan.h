// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace tvforge {

enum class Band { VhfIII = 0, Uhf = 1, Custom = 2 };

struct ChannelPlan {
    static int firstChannel(Band b) { return b == Band::VhfIII ? 5 : 21; }
    static int lastChannel(Band b) { return b == Band::VhfIII ? 12 : 69; }
    // Centre frequency in Hz of a European VHF III (7 MHz) or UHF (8 MHz) channel.
    static double centreFrequency(Band b, int channel)
    {
        if (b == Band::VhfIII)
            return (177.5 + 7.0 * (channel - 5)) * 1e6;
        return (474.0 + 8.0 * (channel - 21)) * 1e6;
    }
    static double channelBandwidth(Band b) { return b == Band::VhfIII ? 7e6 : 8e6; }
};

} // namespace tvforge

#include <string>
#include <vector>

namespace tvforge {

// Analogue television channels: vision carrier frequencies.
//   System B/G (CCIR): E2-E4 (band I, 7 MHz), E5-E12 (band III, 7 MHz), 21-69 (UHF, 8 MHz)
//   System L (France): L2-L4 (band I, L': sound 6.5 MHz below the vision
//   carrier), L5-L10 (band III, 8 MHz), 21-69 (UHF, 8 MHz)
struct AnalogChannel {
    std::string name;
    double visionHz;
    bool inverted; // System L'
};

struct AnalogChannelPlan {
    enum Band { VhfI = 0, VhfIII = 1, Uhf = 2, Custom = 3 };

    static std::vector<AnalogChannel> channels(int system, int band)
    {
        std::vector<AnalogChannel> v;
        const bool l = system == 1;
        if (band == VhfI) {
            if (l) {
                v = { { "L2", 55.75e6, true }, { "L3", 60.50e6, true }, { "L4", 63.75e6, true } };
            } else {
                for (int c = 2; c <= 4; c++)
                    v.push_back({ "E" + std::to_string(c), (48.25 + 7.0 * (c - 2)) * 1e6, false });
            }
        } else if (band == VhfIII) {
            if (l) {
                for (int c = 5; c <= 10; c++)
                    v.push_back({ "L" + std::to_string(c), (176.0 + 8.0 * (c - 5)) * 1e6, false });
            } else {
                for (int c = 5; c <= 12; c++)
                    v.push_back({ "E" + std::to_string(c), (175.25 + 7.0 * (c - 5)) * 1e6, false });
            }
        } else if (band == Uhf) {
            for (int c = 21; c <= 69; c++)
                v.push_back({ std::to_string(c), (471.25 + 8.0 * (c - 21)) * 1e6, false });
        }
        return v;
    }
    // channel width: 7 MHz for System B (VHF), 8 MHz otherwise
    static double width(int system, int band)
    {
        return (system == 0 && band != Uhf) ? 7e6 : 8e6;
    }
};

} // namespace tvforge
