// SPDX-License-Identifier: GPL-3.0-or-later
#include "ModulatorConfig.h"
#include "GrMapping.h"
#include "T2CellCounts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace tvforge {

namespace {

const double kT2GuardFraction[7] = { 1.0 / 128, 1.0 / 32, 1.0 / 16, 19.0 / 256,
                                     1.0 / 8,   19.0 / 128, 1.0 / 4 };
const double kDvbtGuardFraction[4] = { 1.0 / 32, 1.0 / 16, 1.0 / 8, 1.0 / 4 };
const int kT2FftSize[6] = { 1024, 2048, 4096, 8192, 16384, 32768 };
const int kT2CarriersNormal[6] = { 853, 1705, 3409, 6817, 13633, 27265 };
const int kT2CarriersExtended[6] = { 853, 1705, 3409, 6913, 13921, 27841 };

// ETSI EN 302 755, scattered pilot patterns allowed in SISO mode.
// Bit n set => PP(n+1) allowed. Columns follow Dvbt2Config::guard order.
const unsigned kPilotTable[6][7] = {
    // 1/128   1/32         1/16                19/256              1/8                 19/128              1/4
    { 0,      (1u << 3) | (1u << 4), (1u << 3) | (1u << 4), 0, (1u << 1) | (1u << 2), 0, (1u << 0) }, // 1K
    { 0,      (1u << 6) | (1u << 3), (1u << 3) | (1u << 4), 0, (1u << 1) | (1u << 2), 0, (1u << 0) }, // 2K
    { 0,      (1u << 6) | (1u << 3), (1u << 3) | (1u << 4), 0, (1u << 1) | (1u << 2), 0, (1u << 0) }, // 4K
    { (1u << 6), (1u << 6) | (1u << 3), (1u << 7) | (1u << 3) | (1u << 4),
      (1u << 7) | (1u << 3) | (1u << 4), (1u << 1) | (1u << 2) | (1u << 7),
      (1u << 1) | (1u << 2) | (1u << 7), (1u << 0) | (1u << 7) }, // 8K
    { (1u << 6), (1u << 6) | (1u << 3) | (1u << 5),
      (1u << 1) | (1u << 7) | (1u << 3) | (1u << 4),
      (1u << 1) | (1u << 7) | (1u << 3) | (1u << 4), (1u << 1) | (1u << 2) | (1u << 7),
      (1u << 1) | (1u << 2) | (1u << 7), (1u << 0) | (1u << 7) }, // 16K
    { (1u << 6), (1u << 3) | (1u << 5), (1u << 1) | (1u << 7) | (1u << 3),
      (1u << 1) | (1u << 7) | (1u << 3), (1u << 1) | (1u << 7), (1u << 1) | (1u << 7),
      0 }, // 32K
};

const int kKbchNormal[6] = { 32208, 38688, 43040, 48408, 51648, 53840 };
const int kKbchShort[6] = { 7032, 9552, 10632, 11712, 12432, 13152 };
const int kCellsNormal[4] = { 32400, 16200, 10800, 8100 };
const int kCellsShort[4] = { 8100, 4050, 2700, 2025 };

// Maximum time interleaver memory per PLP (EN 302 755): 2^19 + 2^15 cells.
const int kTiMemoryCells = (1 << 19) + (1 << 15);
const double kMaxT2FrameSeconds = 0.250;

std::string fmtRate(double bps)
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.3f Mbit/s", bps / 1e6);
    return buf;
}

} // namespace

double elementaryRate(double bandwidthHz)
{
    // 1.7 MHz channels use T = 71/131 us, all others T = 7/(8*B) us.
    if (std::fabs(bandwidthHz - 1.7e6) < 1e3)
        return 131e6 / 71.0;
    return bandwidthHz * 8.0 / 7.0;
}

bool t2GuardAllowed(int fft, int guard)
{
    if (fft < 0 || fft > 5 || guard < 0 || guard > 6)
        return false;
    return kPilotTable[fft][guard] != 0;
}

std::vector<int> validT2PilotPatterns(int fft, int guard)
{
    std::vector<int> r;
    if (!t2GuardAllowed(fft, guard))
        return r;
    for (int pp = 0; pp < 8; pp++)
        if (kPilotTable[fft][guard] & (1u << pp))
            r.push_back(pp);
    return r;
}

const char* t2GuardName(int g)
{
    static const char* n[] = { "1/128", "1/32", "1/16", "19/256", "1/8", "19/128", "1/4" };
    return (g >= 0 && g < 7) ? n[g] : "?";
}
const char* t2CodeRateName(int r)
{
    static const char* n[] = { "1/2", "3/5", "2/3", "3/4", "4/5", "5/6" };
    return (r >= 0 && r < 6) ? n[r] : "?";
}
const char* dvbtCodeRateName(int r)
{
    static const char* n[] = { "1/2", "2/3", "3/4", "5/6", "7/8" };
    return (r >= 0 && r < 5) ? n[r] : "?";
}
const char* constellationName(int c)
{
    static const char* n[] = { "QPSK", "16-QAM", "64-QAM", "256-QAM" };
    return (c >= 0 && c < 4) ? n[c] : "?";
}

const char* s2CodeRateName(int r)
{
    static const char* n[] = { "1/4", "1/3", "2/5", "1/2", "3/5", "2/3",
                               "3/4", "4/5", "5/6", "8/9", "9/10" };
    return (r >= 0 && r < 11) ? n[r] : "?";
}
const char* s2ConstellationName(int c)
{
    static const char* n[] = { "QPSK", "8PSK", "16APSK", "32APSK" };
    return (c >= 0 && c < 4) ? n[c] : "?";
}
double s2RollOff(int i)
{
    static const double r[] = { 0.35, 0.25, 0.20 };
    return (i >= 0 && i < 3) ? r[i] : 0.35;
}
bool s2ModcodAllowed(int c, int r, bool shortFrames)
{
    // EN 302 307-1 Table 12 (MODCODs of the broadcast profile)
    if (c < 0 || c > 3 || r < 0 || r > 10)
        return false;
    if (shortFrames && r == 10)
        return false; // no 9/10 short FECFRAME
    if (c == 1 && r == 7)
        return false; // no 8PSK 4/5
    static const int minRate[] = { 0, 4, 5, 6 }; // QPSK 1/4, 8PSK 3/5, 16APSK 2/3, 32APSK 3/4
    return r >= minRate[c];
}

namespace {
// Samples per symbol of the pulse shaping: at least 2 and the HackRF
// minimum of 2 Msps, up to 4 when the 20 Msps limit allows it.
int satSamplesPerSymbol(double sr)
{
    const int maxL = int(std::floor(20e6 / sr + 1e-9));
    const int minL = int(std::ceil(2e6 / sr - 1e-9));
    return std::max(minL, std::min(4, maxL));
}

const char* kSatSymbolRateError = "Symbol rate must be between 25 kS/s and 10 MS/s";

std::string fmtSymbolRate(double sr)
{
    char buf[48];
    if (sr >= 1e6)
        std::snprintf(buf, sizeof(buf), "%.4g MS/s", sr / 1e6);
    else
        std::snprintf(buf, sizeof(buf), "%.4g kS/s", sr / 1e3);
    return buf;
}
} // namespace

static ModulatorInfo computeDvbs(const ModulatorConfig& cfg)
{
    ModulatorInfo info;
    const DvbsConfig& s = cfg.dvbs;
    if (s.codeRate < 0 || s.codeRate > 4) {
        info.error = "Invalid DVB-S code rate";
        return info;
    }
    if (!(s.symbolRate >= kMinSymbolRate && s.symbolRate <= kMaxSymbolRate)) {
        info.error = kSatSymbolRateError;
        return info;
    }
    static const int k[] = { 1, 2, 3, 5, 7 };
    static const int n[] = { 2, 3, 4, 6, 8 };
    info.baseSampleRate = s.symbolRate;
    info.samplesPerSymbol = satSamplesPerSymbol(s.symbolRate);
    info.sampleRate = s.symbolRate * info.samplesPerSymbol;
    info.rollOff = 0.35;
    info.tsBitrate = s.symbolRate * 2.0 * double(k[s.codeRate]) / n[s.codeRate] * 188.0 / 204.0;
    info.occupiedBandwidth = s.symbolRate * (1.0 + info.rollOff);
    info.valid = true;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "DVB-S QPSK FEC %s, %s, %s", dvbtCodeRateName(s.codeRate),
                  fmtSymbolRate(s.symbolRate).c_str(), fmtRate(info.tsBitrate).c_str());
    info.summary = buf;
    return info;
}

static ModulatorInfo computeDvbs2(const ModulatorConfig& cfg)
{
    ModulatorInfo info;
    const Dvbs2Config& s = cfg.dvbs2;
    if (!s2ModcodAllowed(s.constellation, s.codeRate, s.shortFrames)) {
        info.error = std::string(s2ConstellationName(s.constellation)) + " " +
                     s2CodeRateName(s.codeRate) +
                     (s.shortFrames ? " is not a DVB-S2 MODCOD with short frames"
                                    : " is not a DVB-S2 MODCOD");
        return info;
    }
    if (s.rollOff < 0 || s.rollOff > 2 || s.goldCode < 0 || s.goldCode > 262141) {
        info.error = "Invalid DVB-S2 parameters";
        return info;
    }
    if (!(s.symbolRate >= kMinSymbolRate && s.symbolRate <= kMaxSymbolRate)) {
        info.error = kSatSymbolRateError;
        return info;
    }
    static const int kbchNormal[] = { 16008, 21408, 25728, 32208, 38688, 43040,
                                      48408, 51648, 53840, 57472, 58192 };
    static const int kbchShort[] = { 3072, 5232, 6312, 7032, 9552, 10632,
                                     11712, 12432, 13152, 14232, 0 };
    static const int bitsPerSymbol[] = { 2, 3, 4, 5 };
    const int nldpc = s.shortFrames ? 16200 : 64800;
    const int slots = nldpc / bitsPerSymbol[s.constellation] / 90;
    const int pilots = s.pilots ? 36 * ((slots - 1) / 16) : 0;
    const int frameSymbols = 90 + slots * 90 + pilots;
    const int kbch = s.shortFrames ? kbchShort[s.codeRate] : kbchNormal[s.codeRate];
    info.baseSampleRate = s.symbolRate;
    info.samplesPerSymbol = satSamplesPerSymbol(s.symbolRate);
    info.sampleRate = s.symbolRate * info.samplesPerSymbol;
    info.rollOff = s2RollOff(s.rollOff);
    info.tsBitrate = s.symbolRate * double(kbch - 80) / frameSymbols;
    info.occupiedBandwidth = s.symbolRate * (1.0 + info.rollOff);
    info.frameDurationMs = frameSymbols / s.symbolRate * 1000.0;
    info.valid = true;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "DVB-S2 %s %s%s%s, %s, %s", s2ConstellationName(s.constellation),
                  s2CodeRateName(s.codeRate), s.shortFrames ? " short" : "",
                  s.pilots ? " pilots" : "", fmtSymbolRate(s.symbolRate).c_str(),
                  fmtRate(info.tsBitrate).c_str());
    info.summary = buf;
    return info;
}

static ModulatorInfo computeDvbt(const ModulatorConfig& cfg)
{
    ModulatorInfo info;
    const DvbtConfig& t = cfg.dvbt;
    if (t.fft < 0 || t.fft > 1 || t.constellation < 0 || t.constellation > 2 ||
        t.codeRate < 0 || t.codeRate > 4 || t.guard < 0 || t.guard > 3) {
        info.error = "Invalid DVB-T parameters";
        return info;
    }
    // 5 to 8 MHz in EN 300 744; the same signal scaled down to 1 to 4 MHz
    // is used for amateur DATV
    if (cfg.bandwidthHz < 0.99e6 || cfg.bandwidthHz > 8.1e6) {
        info.error = "DVB-T supports channels of 1 to 8 MHz";
        return info;
    }
    const int N = t.fft == 0 ? 2048 : 8192;
    const int ndata = t.fft == 0 ? 1512 : 6048;
    const int carriers = t.fft == 0 ? 1705 : 6817;
    const int m = 2 * (t.constellation + 1);
    static const int k[] = { 1, 2, 3, 5, 7 };
    static const int n[] = { 2, 3, 4, 6, 8 };
    const double fs = elementaryRate(cfg.bandwidthHz);
    const double tsym = N * (1.0 + kDvbtGuardFraction[t.guard]) / fs;
    info.baseSampleRate = fs;
    info.sampleRate = fs * cfg.oversampling;
    info.tsBitrate = ndata * m * (double(k[t.codeRate]) / n[t.codeRate]) * (188.0 / 204.0) / tsym;
    info.occupiedBandwidth = carriers * fs / N;
    info.frameDurationMs = 68 * tsym * 1000.0;
    info.valid = true;
    static const char* gi[] = { "1/32", "1/16", "1/8", "1/4" };
    char buf[256];
    std::snprintf(buf, sizeof(buf), "DVB-T %s %s FEC %s GI %s, %s",
                  t.fft == 0 ? "2K" : "8K", constellationName(t.constellation),
                  dvbtCodeRateName(t.codeRate), gi[t.guard], fmtRate(info.tsBitrate).c_str());
    info.summary = buf;
    return info;
}

static ModulatorInfo computeDvbt2(const ModulatorConfig& cfg)
{
    ModulatorInfo info;
    const Dvbt2Config& t = cfg.dvbt2;
    if (t.fft < 0 || t.fft > 5 || t.guard < 0 || t.guard > 6 || t.pilot < 0 || t.pilot > 7 ||
        t.constellation < 0 || t.constellation > 3 || t.codeRate < 0 || t.codeRate > 5 ||
        t.l1Mod < 0 || t.l1Mod > 3) {
        info.error = "Invalid DVB-T2 parameters";
        return info;
    }
    if (!t2GuardAllowed(t.fft, t.guard)) {
        info.error = std::string("Guard interval ") + t2GuardName(t.guard) +
                     " is not allowed with this FFT size";
        return info;
    }
    if (!(kPilotTable[t.fft][t.guard] & (1u << t.pilot))) {
        info.error = "Pilot pattern PP" + std::to_string(t.pilot + 1) +
                     " is not allowed with this FFT size and guard interval";
        return info;
    }
    if (t.extended && t.fft < 3) {
        info.error = "Extended carrier mode needs 8K, 16K or 32K";
        return info;
    }
    const bool bwOk = std::fabs(cfg.bandwidthHz - 1.7e6) < 1e3 ||
                      (cfg.bandwidthHz > 4.9e6 && cfg.bandwidthHz < 10.1e6);
    if (!bwOk) {
        info.error = "DVB-T2 supports 1.7, 5, 6, 7, 8 and 10 MHz channels";
        return info;
    }

    const auto cells = computeT2CellCounts(
        grT2FftSize(t.fft, t.guard), t.extended ? gr::dtv::CARRIERS_EXTENDED : gr::dtv::CARRIERS_NORMAL,
        grT2Guard(t.guard), (gr::dtv::dvbt2_pilotpattern_t)t.pilot, gr::dtv::PAPR_OFF,
        gr::dtv::PREAMBLE_T2_SISO, (gr::dtv::dvbt2_l1constellation_t)t.l1Mod);
    if (cells.C_DATA == 0) {
        info.error = "This FFT / pilot pattern combination is not defined";
        return info;
    }

    const int N = kT2FftSize[t.fft];
    const double fs = elementaryRate(cfg.bandwidthHz);
    const int giSamples = int(std::lround(N * kT2GuardFraction[t.guard]));
    const double tsym = (N + giSamples) / fs;
    const double tp1 = 2048.0 / fs;

    // Maximum number of data symbols that keeps the T2 frame <= 250 ms.
    int maxData = int(std::floor((kMaxT2FrameSeconds - tp1) / tsym)) - cells.N_P2;
    if (t.fft == 5 && ((maxData + cells.N_P2) % 2))
        maxData--; // keep L_F even in 32K mode
    info.maxDataSymbols = maxData;
    int ldata = t.dataSymbols > 0 ? t.dataSymbols : maxData;
    const int minData = 3;
    if (ldata < minData) {
        info.error = "Too few data symbols per T2 frame";
        return info;
    }
    if (ldata > maxData) {
        info.error = "T2 frame longer than 250 ms: reduce the number of data symbols (max " +
                     std::to_string(maxData) + ")";
        return info;
    }

    int totalCells;
    if (cells.N_FC == 0)
        totalCells = cells.N_P2 * cells.C_P2 + ldata * cells.C_DATA;
    else
        totalCells = cells.N_P2 * cells.C_P2 + (ldata - 1) * cells.C_DATA + cells.N_FC;
    const int overhead = 1840 + cells.L1PostCells + (cells.N_FC - cells.C_FC);
    const int cellSize = t.shortFrames ? kCellsShort[t.constellation] : kCellsNormal[t.constellation];
    const int maxFec = (totalCells - overhead) / cellSize;
    info.maxFecBlocks = maxFec;
    if (maxFec < 1) {
        info.error = "T2 frame too short to carry one FEC block";
        return info;
    }
    int fec = t.fecBlocks > 0 ? t.fecBlocks : maxFec;
    if (fec > maxFec) {
        info.error = "Too many FEC blocks for this frame (max " + std::to_string(maxFec) + ")";
        return info;
    }
    const int maxPerTi = kTiMemoryCells / cellSize;
    int ti = t.tiBlocks > 0 ? t.tiBlocks : (fec + maxPerTi - 1) / maxPerTi;
    if (ti < 1)
        ti = 1;
    if (ti > fec) {
        info.error = "More TI blocks than FEC blocks";
        return info;
    }
    if ((fec + ti - 1) / ti > maxPerTi) {
        info.error = "Time interleaver memory exceeded: use at least " +
                     std::to_string((fec + maxPerTi - 1) / maxPerTi) + " TI blocks";
        return info;
    }

    const int kbch = t.shortFrames ? kKbchShort[t.codeRate] : kKbchNormal[t.codeRate];
    const double tframe = tp1 + (cells.N_P2 + ldata) * tsym;
    double rate = double(fec) * double(kbch - 80) / tframe;
    if (t.highEfficiency)
        rate *= 188.0 / 187.0;

    const int carriers = t.extended ? kT2CarriersExtended[t.fft] : kT2CarriersNormal[t.fft];
    info.baseSampleRate = fs;
    info.sampleRate = fs * cfg.oversampling;
    info.tsBitrate = rate;
    info.occupiedBandwidth = carriers * fs / N;
    info.dataSymbols = ldata;
    info.fecBlocks = fec;
    info.tiBlocks = ti;
    info.frameDurationMs = tframe * 1000.0;
    info.valid = true;
    static const char* fftn[] = { "1K", "2K", "4K", "8K", "16K", "32K" };
    char buf[320];
    std::snprintf(buf, sizeof(buf), "DVB-T2 %s%s %s%s FEC %s GI %s PP%d, %d sym, %d FEC, %s",
                  fftn[t.fft], t.extended ? "E" : "", constellationName(t.constellation),
                  t.rotation ? " rot" : "", t2CodeRateName(t.codeRate), t2GuardName(t.guard),
                  t.pilot + 1, ldata, fec, fmtRate(rate).c_str());
    info.summary = buf;
    return info;
}

double analogSoundCarrier(AnalogSystem s)
{
    return s == AnalogSystem::SecamL ? 6.5e6 : 5.5e6;
}

double analogSoundCarrier(const AnalogConfig& c)
{
    return c.system == AnalogSystem::PalFm ? c.fmSubcarrierHz : analogSoundCarrier(c.system);
}

double analogNicamCarrier(AnalogSystem) { return 5.85e6; }

namespace {
std::string extras(const AnalogConfig& a)
{
    std::string s;
    if (a.teletext)
        s += ", teletext";
    if (a.wss)
        s += ", WSS";
    s += a.widescreen ? ", 16:9" : ", 4:3";
    return s;
}

ModulatorInfo computeFmAtv(const ModulatorConfig& cfg)
{
    const AnalogConfig& a = cfg.analog;
    ModulatorInfo info;
    if (a.fmDeviationHz < 1e6 || a.fmDeviationHz > 16e6) {
        info.error = "FM-ATV video deviation must be between 1 and 16 MHz/V";
        return info;
    }
    if (a.fmSubcarrierHz < 5e6 || a.fmSubcarrierHz > 8e6) {
        info.error = "FM-ATV sound subcarrier must be between 5 and 8 MHz";
        return info;
    }
    info.valid = true;
    info.baseSampleRate = kFmAtvSampleRate;
    info.sampleRate = kFmAtvSampleRate;
    info.frameDurationMs = 40.0;
    // Carson's rule as used for FM-ATV (2 x peak deviation + 2 x 4.5 MHz):
    // 17 MHz for 8 MHz/V. Measured 99 % power bandwidth: 14 MHz at 8 MHz/V.
    info.occupiedBandwidth = 2.0 * (a.fmDeviationHz / 2.0 + 4.5e6);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "FM-ATV PAL%s, %.0f MHz/V, sound subcarrier %.2f MHz",
                  a.colour ? "" : " (monochrome)", a.fmDeviationHz / 1e6, a.fmSubcarrierHz / 1e6);
    info.summary = buf + extras(a);
    return info;
}

ModulatorInfo computeAnalog(const ModulatorConfig& cfg)
{
    const AnalogConfig& a = cfg.analog;
    if (a.system == AnalogSystem::PalFm)
        return computeFmAtv(cfg);
    ModulatorInfo info;
    info.valid = true;
    info.baseSampleRate = kAnalogSampleRate;
    info.sampleRate = kAnalogSampleRate;
    info.frameDurationMs = 40.0;
    const bool secam = a.system == AnalogSystem::SecamL;
    // vestigial sideband + main sideband up to the sound carrier (FM or AM,
    // about +/-100 kHz) or the NICAM carrier (728 kbit/s DQPSK, roll-off
    // 0.4 or 1.0: about +/-350 kHz), whichever is higher
    double upper = analogSoundCarrier(a.system) + 0.1e6;
    if (a.nicam)
        upper = std::max(upper, analogNicamCarrier(a.system) + 0.35e6);
    info.occupiedBandwidth = (secam ? 1.25e6 : 0.75e6) + upper;
    std::string s = secam ? (a.inverted ? "SECAM L'" : "SECAM L") : "PAL B/G";
    if (!a.colour)
        s += " (monochrome)";
    s += secam ? ", AM sound 6.5 MHz" : ", FM sound 5.5 MHz";
    if (a.nicam)
        s += " + NICAM 5.85 MHz";
    info.summary = s + extras(a);
    return info;
}
} // namespace

ModulatorInfo computeModulatorInfo(const ModulatorConfig& cfg)
{
    ModulatorInfo info;
    if (cfg.oversampling != 1 && cfg.oversampling != 2) {
        info.error = "Oversampling must be 1 or 2";
        return info;
    }
    switch (cfg.standard) {
    case Standard::DvbT:
        info = computeDvbt(cfg);
        break;
    case Standard::DvbT2:
        info = computeDvbt2(cfg);
        break;
    case Standard::DvbS:
        return computeDvbs(cfg); // pulse shaping always within the HackRF limits
    case Standard::DvbS2:
        return computeDvbs2(cfg);
    case Standard::Analog:
        return computeAnalog(cfg);
    }
    if (info.valid && info.sampleRate > 20e6) {
        info.valid = false;
        info.error = "Sample rate above the HackRF limit (20 Msps): disable oversampling";
    }
    if (info.valid && info.sampleRate < 2e6) {
        info.valid = false;
        info.error = "Sample rate below the HackRF minimum (2 Msps): enable 2x oversampling";
    }
    return info;
}

} // namespace tvforge
