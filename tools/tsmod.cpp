// SPDX-License-Identifier: GPL-3.0-or-later
// tvforge-tsmod: offline DVB-T / DVB-T2 / DVB-S / DVB-S2 modulator
// (TS file -> complex float IQ file).
// Used for verification against GNU Radio and for recording test signals.
#include "../src/modulator/Modulator.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

using namespace tvforge;

class FileTsSource : public TsPacketSource
{
public:
    explicit FileTsSource(const std::string& path) : f(path, std::ios::binary) {}
    bool ok() const { return bool(f); }
    void readPacket(uint8_t* p) override
    {
        if (!f.read(reinterpret_cast<char*>(p), 188)) {
            f.clear();
            f.seekg(0);
            f.read(reinterpret_cast<char*>(p), 188);
        }
    }
    std::ifstream f;
};

static int arg(std::map<std::string, std::string>& a, const char* k, int def)
{
    auto it = a.find(k);
    return it == a.end() ? def : std::atoi(it->second.c_str());
}

int main(int argc, char** argv)
{
    std::map<std::string, std::string> a;
    for (int i = 1; i + 1 < argc; i += 2)
        a[argv[i]] = argv[i + 1];
    if (!a.count("--in") || !a.count("--out")) {
        std::fprintf(stderr,
                     "usage: tvforge-tsmod --in file.ts --out file.cf32 [--std t|t2|s|s2] [--blocks N]\n"
                     "  DVB-T : --fft 0|1 --cons 0..2 --rate 0..4 --gi 0..3\n"
                     "  DVB-T2: --fft 0..5 --ext 0|1 --gi 0..6 --pp 0..7 --cons 0..3 --rot 0|1\n"
                     "          --rate 0..5 --short 0|1 --l1 0..3 --syms N --fec N --ti N --hem 0|1\n"
                     "  DVB-S : --sr symbols/s --rate 0..4 (1/2 2/3 3/4 5/6 7/8)\n"
                     "  DVB-S2: --sr symbols/s --cons 0..3 (QPSK 8PSK 16APSK 32APSK)\n"
                     "          --rate 0..10 (1/4 1/3 2/5 1/2 3/5 2/3 3/4 4/5 5/6 8/9 9/10)\n"
                     "          --short 0|1 --pilots 0|1 --rolloff 0..2 (0.35 0.25 0.20) --gold N\n"
                     "  --bw Hz --os 1|2 --threads N\n"
                     "  --symbols 1  output the elementary rate (DVB-S/S2: one value per symbol,\n"
                     "               no pulse shaping; DVB-T/T2: no oversampling)\n");
        return 1;
    }
    ModulatorConfig cfg;
    const std::string std_ = a["--std"];
    cfg.standard = std_ == "t2" ? Standard::DvbT2
                   : std_ == "s" ? Standard::DvbS
                   : std_ == "s2" ? Standard::DvbS2
                                  : Standard::DvbT;
    const double sr = a.count("--sr") ? std::atof(a["--sr"].c_str()) : 5e6;
    cfg.bandwidthHz = a.count("--bw") ? std::atof(a["--bw"].c_str()) : 8e6;
    cfg.oversampling = arg(a, "--os", 1);
    if (cfg.standard == Standard::DvbS) {
        cfg.dvbs.symbolRate = sr;
        cfg.dvbs.codeRate = arg(a, "--rate", 2);
    } else if (cfg.standard == Standard::DvbS2) {
        cfg.dvbs2.symbolRate = sr;
        cfg.dvbs2.constellation = arg(a, "--cons", 1);
        cfg.dvbs2.codeRate = arg(a, "--rate", 5);
        cfg.dvbs2.shortFrames = arg(a, "--short", 0) != 0;
        cfg.dvbs2.pilots = arg(a, "--pilots", 1) != 0;
        cfg.dvbs2.rollOff = arg(a, "--rolloff", 0);
        cfg.dvbs2.goldCode = arg(a, "--gold", 0);
    } else if (cfg.standard == Standard::DvbT) {
        cfg.dvbt.fft = arg(a, "--fft", 1);
        cfg.dvbt.constellation = arg(a, "--cons", 2);
        cfg.dvbt.codeRate = arg(a, "--rate", 1);
        cfg.dvbt.guard = arg(a, "--gi", 0);
    } else {
        cfg.dvbt2.fft = arg(a, "--fft", 5);
        cfg.dvbt2.extended = arg(a, "--ext", 1) != 0;
        cfg.dvbt2.guard = arg(a, "--gi", 0);
        cfg.dvbt2.pilot = arg(a, "--pp", 6);
        cfg.dvbt2.constellation = arg(a, "--cons", 3);
        cfg.dvbt2.rotation = arg(a, "--rot", 1) != 0;
        cfg.dvbt2.codeRate = arg(a, "--rate", 2);
        cfg.dvbt2.shortFrames = arg(a, "--short", 0) != 0;
        cfg.dvbt2.l1Mod = arg(a, "--l1", 3);
        cfg.dvbt2.dataSymbols = arg(a, "--syms", 0);
        cfg.dvbt2.fecBlocks = arg(a, "--fec", 0);
        cfg.dvbt2.tiBlocks = arg(a, "--ti", 0);
        cfg.dvbt2.highEfficiency = arg(a, "--hem", 0) != 0;
    }
    ModulatorInfo info = computeModulatorInfo(cfg);
    if (!info.valid) {
        std::fprintf(stderr, "invalid configuration: %s\n", info.error.c_str());
        return 2;
    }
    std::fprintf(stderr, "%s\nsample rate %.6f Msps, TS %.3f bit/s, frame %.3f ms\n",
                 info.summary.c_str(), info.sampleRate / 1e6, info.tsBitrate,
                 info.frameDurationMs);
    if (cfg.standard == Standard::DvbT2)
        std::fprintf(stderr, "layout syms=%d fec=%d ti=%d\n", info.dataSymbols, info.fecBlocks,
                     info.tiBlocks);
    FileTsSource src(a["--in"]);
    if (!src.ok()) {
        std::fprintf(stderr, "cannot open %s\n", a["--in"].c_str());
        return 3;
    }
    const bool elementary = arg(a, "--symbols", 0) != 0;
    const double outRate = elementary ? info.baseSampleRate : info.sampleRate;
    auto mod = Modulator::create(cfg, info, arg(a, "--threads", 0), elementary);
    std::ofstream out(a["--out"], std::ios::binary);
    const int blocks = arg(a, "--blocks", 10);
    std::vector<cfloat> buf;
    auto t0 = std::chrono::steady_clock::now();
    size_t total = 0;
    for (int b = 0; b < blocks; b++) {
        buf.clear();
        mod->generate(src, buf);
        out.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(buf.size() * sizeof(cfloat)));
        total += buf.size();
    }
    double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::fprintf(stderr, "%zu samples in %.3f s => %.2fx real time\n", total, el,
                 (total / outRate) / el);
    return 0;
}
