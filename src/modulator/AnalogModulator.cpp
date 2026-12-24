// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnalogModulator.h"
#include "../dsp/VsbFilter.h"
#include "SlotPipe.h"
#include "TeletextPages.h"

#include "tvforge_tv.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <random>
#include <stdexcept>

#ifndef TVFORGE_VERSION
#define TVFORGE_VERSION "dev"
#endif

namespace tvforge {

namespace {
// New private folder in the temporary directory (portable mkdtemp)
std::string makeTempDir(const char* prefix)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base = fs::temp_directory_path(ec);
    if (ec)
        return {};
    std::random_device rd;
    for (int i = 0; i < 64; i++) {
        char name[64];
        std::snprintf(name, sizeof(name), "%s-%08x", prefix, unsigned(rd()));
        const fs::path p = base / name;
        if (fs::create_directory(p, ec))
            return p.string();
        if (ec)
            return {};
    }
    return {};
}
} // namespace

namespace {
constexpr int kLinesPerBlock = 125; // 8 ms, five blocks per frame

int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Pass band of the vision signal relative to the vision carrier (-6 dB
// points of the VSB filter): vestigial sideband, then the main sideband
// stopping short of the sound carrier (and of the NICAM carrier).
void vsbBand(const AnalogConfig& c, double& lo, double& hi)
{
    if (c.system == AnalogSystem::SecamL) {
        lo = -1.5e6;              // vestigial sideband 1.25 MHz
        hi = c.nicam ? 5.4e6 : 6.2e6; // video 6 MHz, 5.2 MHz with NICAM at 5.85 MHz
    } else {
        lo = -1.0e6; // vestigial sideband 0.75 MHz
        hi = 5.2e6;  // video 5 MHz
    }
}
} // namespace

void AnalogModulator::pictureSize(const AnalogConfig& cfg, int& width, int& height)
{
    // hacktv: ceil(pixel rate * 51.95 us) x 576
    width = int(std::ceil(analogSampleRate(cfg.system) * 51.95e-6 - 1e-9));
    height = 576;
}

AnalogModulator::AnalogModulator(const ModulatorConfig& cfg, AnalogSource* source)
    : m_cfg(cfg.analog), m_source(source)
{
    m_fm = m_cfg.system == AnalogSystem::PalFm;
    const double rate = analogSampleRate(m_cfg.system);
    m_lineSamples = int(std::lround(rate * 64e-6));
    tvforge_tv_config c{};
    c.system = m_fm ? TVFORGE_TV_PAL_FM : m_cfg.system == AnalogSystem::SecamL ? TVFORGE_TV_SECAM_L : TVFORGE_TV_PAL_BG;
    c.sample_rate = int(rate);
    c.fm_deviation = m_cfg.fmDeviationHz;
    c.fm_subcarrier = m_cfg.fmSubcarrierHz;
    c.fm_external = 1; // FM-ATV: the FM modulation runs in generate()
    c.colour = m_cfg.colour ? 1 : 0;
    c.sound = 1;
    c.nicam = m_cfg.nicam && !m_fm ? 1 : 0;
    c.vsb_filter = 0;
    c.teletext_label = m_cfg.serviceName.c_str();
    if (m_cfg.wss)
        c.wss = m_cfg.widescreen ? "16:9" : "4:3";

    try {
        if (m_cfg.teletext) {
            m_ttDir = makeTempDir("tvforge-teletext");
            if (m_ttDir.empty())
                throw std::runtime_error("Cannot create the teletext page directory");
            if (!writeTeletextPages(m_ttDir, m_cfg, TVFORGE_VERSION))
                throw std::runtime_error("Cannot write the teletext pages");
            c.teletext = m_ttDir.c_str();
        }

        if (m_fm) {
            // the sound subcarrier is part of the frequency-modulated
            // baseband: one instance renders everything
            c.render = TVFORGE_TV_ALL;
            m_video = tvforge_tv_open(&c, &AnalogModulator::readVideo, &AnalogModulator::readAudio, this);
        } else {
            c.render = TVFORGE_TV_VIDEO_ONLY;
            m_video = tvforge_tv_open(&c, &AnalogModulator::readVideo, nullptr, this);
            c.render = TVFORGE_TV_AUDIO_ONLY;
            m_audio = tvforge_tv_open(&c, nullptr, &AnalogModulator::readAudio, this);
        }
        if (!m_video || (!m_fm && !m_audio))
            throw std::runtime_error("Cannot initialise the analogue TV generator");
        m_width = tvforge_tv_line_width(m_video);
        m_minEnvelope = int16_t(std::max(-32768, tvforge_tv_min_envelope(m_video)));
        int w = 0, h = 0;
        pictureSize(m_cfg, w, h);
        if (m_width != m_lineSamples || tvforge_tv_active_width(m_video) != w ||
            tvforge_tv_active_lines(m_video) != h)
            throw std::runtime_error("Unexpected analogue TV line format");

        const size_t block = samplesPerBlock();
        if (!m_fm) {
            double lo = 0, hi = 0;
            vsbBand(m_cfg, lo, hi);
            m_vsb = std::make_unique<VsbFilter>(rate, lo, hi);
            m_audioDelay.assign(size_t(m_vsb->delay()), cfloat(0.0f, 0.0f));
            m_picturePipe = std::make_unique<SlotPipe>(3, block * sizeof(int16_t));
        }
        // FM-ATV: the slots hold hacktv's interleaved baseband lines
        m_pipe = std::make_unique<SlotPipe>(3, block * (m_fm ? 2 * sizeof(int16_t) : sizeof(cfloat)));
    } catch (...) {
        release(); // a destructor does not run after a throwing constructor
        throw;
    }
}

void AnalogModulator::release()
{
    stop();
    if (m_video)
        tvforge_tv_close(m_video);
    if (m_audio)
        tvforge_tv_close(m_audio);
    m_video = m_audio = nullptr;
    if (!m_ttDir.empty()) {
        std::error_code ec;
        std::filesystem::remove_all(m_ttDir, ec);
        m_ttDir.clear();
    }
}

AnalogModulator::~AnalogModulator() { release(); }

void AnalogModulator::stop()
{
    // the render first: the filter thread may be waiting for its lines
    if (m_picturePipe)
        m_picturePipe->stop();
    if (m_pipe)
        m_pipe->stop();
}

size_t AnalogModulator::samplesPerBlock() const { return size_t(kLinesPerBlock) * size_t(m_lineSamples); }

std::vector<double> AnalogModulator::takeStageBusy()
{
    if (!m_pipe)
        return {};
    if (m_fm)
        return { m_pipe->takeProducerBusy(), double(m_backBusyNs.exchange(0)) * 1e-9 };
    // the filter stage's busy time includes its wait for rendered lines
    const double render = m_picturePipe->takeProducerBusy();
    const double filter = std::max(0.0, m_pipe->takeProducerBusy() - m_picturePipe->takeConsumerWait());
    return { render, filter, double(m_backBusyNs.exchange(0)) * 1e-9 };
}

const uint32_t* AnalogModulator::readVideo(void* ctx, float* ratio)
{
    return static_cast<AnalogModulator*>(ctx)->m_source->nextFrame(ratio);
}

const int16_t* AnalogModulator::readAudio(void* ctx, size_t* frames)
{
    return static_cast<AnalogModulator*>(ctx)->m_source->nextAudio(frames);
}

// Worker thread: picture lines, teletext and WSS included (the vision
// envelope is real: only I is kept)
void AnalogModulator::renderPicture(uint8_t* slot)
{
    int16_t* out = reinterpret_cast<int16_t*>(slot);
    for (int l = 0; l < kLinesPerBlock; l++) {
        size_t n = 0;
        const int16_t* line = tvforge_tv_next_line(m_video, &n);
        if (!line || n != size_t(m_lineSamples)) {
            std::memset(out, 0, sizeof(int16_t) * size_t(m_lineSamples));
        } else {
            // residual carrier floor (negative modulation), see tvforge_tv.h
            const int16_t floor = m_minEnvelope;
            for (size_t i = 0; i < n; i++)
                out[i] = std::max(line[2 * i], floor);
        }
        out += m_lineSamples;
    }
}

// Worker thread (FM-ATV): picture, teletext, WSS, pre-emphasis and the sound
// subcarrier, as hacktv's interleaved baseband lines (FM done in generate())
void AnalogModulator::renderFm(uint8_t* slot)
{
    int16_t* out = reinterpret_cast<int16_t*>(slot);
    const size_t ls = size_t(m_lineSamples);
    for (int l = 0; l < kLinesPerBlock; l++) {
        size_t n = 0;
        const int16_t* line = tvforge_tv_next_line(m_video, &n);
        if (!line || n != ls)
            std::memset(out, 0, 2 * sizeof(int16_t) * ls);
        else
            std::memcpy(out, line, 2 * sizeof(int16_t) * ls);
        out += 2 * ls;
    }
}

// Worker thread: rendered lines through the VSB filter
void AnalogModulator::filterPicture(uint8_t* slot)
{
    cfloat* out = reinterpret_cast<cfloat*>(slot);
    const uint8_t* in = m_picturePipe->acquire();
    if (!in) {
        std::fill(out, out + samplesPerBlock(), cfloat(0.0f, 0.0f));
        return;
    }
    m_vsb->process(reinterpret_cast<const int16_t*>(in), 1, samplesPerBlock(), out);
    m_picturePipe->release();
}

void AnalogModulator::generate(TsPacketSource&, std::vector<cfloat>& out)
{
    if (!m_pipe->started()) {
        if (m_fm) {
            m_pipe->start([this](uint8_t* slot) { renderFm(slot); }, "dvb-tvpicture");
        } else {
            m_picturePipe->start([this](uint8_t* slot) { renderPicture(slot); }, "dvb-tvpicture");
            m_pipe->start([this](uint8_t* slot) { filterPicture(slot); }, "dvb-tvvsb");
        }
    }
    uint8_t* slot = m_pipe->acquire();
    const int64_t t0 = nowNs();
    const size_t start = out.size();
    out.resize(start + samplesPerBlock());
    cfloat* o = out.data() + start;
    if (!slot) {
        std::fill(o, o + samplesPerBlock(), cfloat(0.0f, 0.0f));
        return;
    }
    if (m_fm) {
        // frequency modulation (constant envelope), in place in the slot
        int16_t* iq = reinterpret_cast<int16_t*>(slot);
        const size_t n = samplesPerBlock();
        tvforge_tv_fm_modulate(m_video, iq, n);
        const float k = 1.0f / 32768.0f;
        for (size_t i = 0; i < n; i++)
            o[i] = cfloat(float(iq[2 * i]) * k, float(iq[2 * i + 1]) * k);
        m_pipe->release();
        m_backBusyNs += nowNs() - t0;
        return;
    }
    const size_t ls = size_t(m_lineSamples);
    const cfloat* video = reinterpret_cast<const cfloat*>(slot);
    const size_t d = m_audioDelay.size();
    const float k = 1.0f / 32768.0f;
    const float qSign = m_cfg.inverted ? -k : k; // L': spectrum inverted
    for (int l = 0; l < kLinesPerBlock; l++) {
        size_t n = 0;
        const int16_t* snd = tvforge_tv_next_line(m_audio, &n);
        const cfloat* v = video + size_t(l) * ls;
        cfloat* dst = o + size_t(l) * ls;
        // sound delayed like the filtered picture: first the samples kept
        // from the previous line, then this line's
        for (size_t i = 0; i < ls; i++) {
            cfloat s;
            if (i < d) {
                s = m_audioDelay[i];
            } else if (snd && i - d < n) {
                s = cfloat(float(snd[2 * (i - d)]), float(snd[2 * (i - d) + 1]));
            }
            const cfloat x = v[i] + s;
            dst[i] = cfloat(x.real() * k, x.imag() * qSign);
        }
        for (size_t i = 0; i < d; i++) {
            const size_t j = ls - d + i;
            m_audioDelay[i] = (snd && j < n) ? cfloat(float(snd[2 * j]), float(snd[2 * j + 1]))
                                             : cfloat(0.0f, 0.0f);
        }
    }
    m_pipe->release();
    m_backBusyNs += nowNs() - t0;
}

} // namespace tvforge
