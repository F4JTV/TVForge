// SPDX-License-Identifier: GPL-3.0-or-later
//
// User-facing modulation parameters for DVB-T, DVB-T2, DVB-S, DVB-S2 and
// analogue PAL B/G / SECAM L television, plus the calculator that derives
// sample rate, useful TS bitrate and the automatic T2 frame layout.
#pragma once

#include <string>
#include <vector>

namespace tvforge {

enum class Standard { DvbT = 0, DvbT2 = 1, DvbS = 2, DvbS2 = 3, Analog = 4 };

inline bool isSatellite(Standard s) { return s == Standard::DvbS || s == Standard::DvbS2; }
inline bool isAnalog(Standard s) { return s == Standard::Analog; }

// ---- DVB-T (EN 300 744), non-hierarchical ----
struct DvbtConfig {
    int fft = 1;           // 0 = 2K, 1 = 8K
    int constellation = 2; // 0 = QPSK, 1 = 16-QAM, 2 = 64-QAM
    int codeRate = 1;      // 0 = 1/2, 1 = 2/3, 2 = 3/4, 3 = 5/6, 4 = 7/8
    int guard = 0;         // 0 = 1/32, 1 = 1/16, 2 = 1/8, 3 = 1/4
    bool includeCellId = false;
    int cellId = 0;
};

// ---- DVB-T2 (EN 302 755), single PLP, SISO, base profile ----
struct Dvbt2Config {
    int fft = 5;           // 0 = 1K, 1 = 2K, 2 = 4K, 3 = 8K, 4 = 16K, 5 = 32K
    bool extended = true;  // extended carrier mode (8K, 16K, 32K only)
    int guard = 0;         // 0 = 1/128, 1 = 1/32, 2 = 1/16, 3 = 19/256,
                           // 4 = 1/8, 5 = 19/128, 6 = 1/4
    int pilot = 6;         // 0..7 = PP1..PP8
    int constellation = 3; // 0 = QPSK, 1 = 16-QAM, 2 = 64-QAM, 3 = 256-QAM
    bool rotation = true;
    int codeRate = 2;      // 0 = 1/2, 1 = 3/5, 2 = 2/3, 3 = 3/4, 4 = 4/5, 5 = 5/6
    bool shortFrames = false; // FEC frame 16200 instead of 64800
    int l1Mod = 3;         // 0 = BPSK, 1 = QPSK, 2 = 16-QAM, 3 = 64-QAM
    int dataSymbols = 0;   // 0 = automatic
    int fecBlocks = 0;     // 0 = automatic (maximum that fits)
    int tiBlocks = 0;      // 0 = automatic
    bool highEfficiency = false; // HEM instead of normal mode
    int version = 0;       // 0 = 1.1.1, 1 = 1.2.1, 2 = 1.3.1
};

// ---- DVB-S (EN 300 421): QPSK, roll-off 0.35 ----
struct DvbsConfig {
    double symbolRate = 5e6; // symbols per second
    int codeRate = 2;        // 0 = 1/2, 1 = 2/3, 2 = 3/4, 3 = 5/6, 4 = 7/8
};

// ---- DVB-S2 (EN 302 307-1): CCM, one transport stream, normal mode ----
struct Dvbs2Config {
    double symbolRate = 5e6;
    int constellation = 1;   // 0 = QPSK, 1 = 8PSK, 2 = 16APSK, 3 = 32APSK
    int codeRate = 5;        // 0..10 = 1/4, 1/3, 2/5, 1/2, 3/5, 2/3, 3/4, 4/5, 5/6, 8/9, 9/10
    bool shortFrames = false; // FEC frame 16200 instead of 64800
    bool pilots = true;
    int rollOff = 0;         // 0 = 0.35, 1 = 0.25, 2 = 0.20
    int goldCode = 0;        // physical layer scrambling sequence n (0..262141)
};

// ---- Analogue television (signal generation from hacktv) ----
enum class AnalogSystem { PalBG = 0, SecamL = 1, PalFm = 2 }; // PalFm: FM-ATV

struct AnalogConfig {
    AnalogSystem system = AnalogSystem::PalBG;
    bool inverted = false;   // SECAM L' (VHF band I): sound below the vision carrier
    bool colour = true;
    bool nicam = true;       // NICAM 728 stereo in addition to the mono sound
    bool teletext = true;
    bool wss = true;         // widescreen signalling on line 23 (from the picture format)
    bool widescreen = false; // 16:9 anamorphic picture instead of 4:3
    std::string serviceName = "TVForge"; // teletext header and pages
    std::string channelName;            // shown on the teletext pages ("E21", "L5"...)
    double visionFrequencyHz = 0.0;     // shown on the teletext pages
    // FM-ATV: video deviation (peak-to-peak for 1 V at the CCIR 405-1
    // pre-emphasis cross-over frequency) and sound subcarrier
    double fmDeviationHz = 8e6;
    double fmSubcarrierHz = 6.5e6;
};

// Sample rate of the analogue modes: 16 Msps for the vestigial sideband
// systems (1024 samples per 64 us line, as hacktv), the HackRF maximum of
// 20 Msps for FM-ATV (1280 samples per line)
constexpr double kAnalogSampleRate = 16e6;
constexpr double kFmAtvSampleRate = 20e6;
inline double analogSampleRate(AnalogSystem s)
{
    return s == AnalogSystem::PalFm ? kFmAtvSampleRate : kAnalogSampleRate;
}

struct ModulatorConfig {
    Standard standard = Standard::DvbT;
    double bandwidthHz = 8e6; // terrestrial: 1 to 8 (DVB-T), 1.7 and 5 to 10 (DVB-T2) MHz
    int oversampling = 1;     // terrestrial: 1 or 2 (half-band interpolation)
    DvbtConfig dvbt;
    Dvbt2Config dvbt2;
    DvbsConfig dvbs;
    Dvbs2Config dvbs2;
    AnalogConfig analog;
};

struct ModulatorInfo {
    bool valid = false;
    std::string error;
    double baseSampleRate = 0.0; // OFDM elementary rate (1/T), or symbol rate
    double sampleRate = 0.0;     // rate sent to the HackRF (with oversampling)
    // Satellite: samples per symbol of the root-raised-cosine pulse shaping
    // (sampleRate = baseSampleRate * samplesPerSymbol), 0 for terrestrial.
    int samplesPerSymbol = 0;
    double rollOff = 0.0;
    double tsBitrate = 0.0;      // useful MPEG-TS bitrate, bit/s
    double occupiedBandwidth = 0.0;
    // DVB-T2 resolved frame layout
    int dataSymbols = 0;
    int fecBlocks = 0;
    int tiBlocks = 0;
    double frameDurationMs = 0.0;
    int maxFecBlocks = 0;
    int maxDataSymbols = 0;
    std::string summary;
};

ModulatorInfo computeModulatorInfo(const ModulatorConfig& cfg);

// Helpers for the UI
std::vector<int> validT2PilotPatterns(int fft, int guard); // returns 0..7
bool t2GuardAllowed(int fft, int guard);
double elementaryRate(double bandwidthHz); // 1/T for a channel bandwidth

const char* t2GuardName(int guard);
const char* t2CodeRateName(int rate);
const char* dvbtCodeRateName(int rate);
const char* constellationName(int c);
const char* s2CodeRateName(int rate);
const char* s2ConstellationName(int c);
// Analogue: sound and NICAM carriers relative to the vision carrier (Hz);
// for FM-ATV, the sound subcarrier of the frequency-modulated baseband
double analogSoundCarrier(AnalogSystem s);
double analogSoundCarrier(const AnalogConfig& c);
double analogNicamCarrier(AnalogSystem s);
bool s2ModcodAllowed(int constellation, int codeRate, bool shortFrames);
double s2RollOff(int index);

// Satellite symbol rate limits with the HackRF (2..20 Msps, >= 2 samples/symbol)
constexpr double kMinSymbolRate = 25e3;
constexpr double kMaxSymbolRate = 10e6;

} // namespace tvforge
