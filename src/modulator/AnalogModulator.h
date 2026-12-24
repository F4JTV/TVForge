// SPDX-License-Identifier: GPL-3.0-or-later
//
// Analogue television transmitter (PAL B/G, SECAM L/L') built on the hacktv
// signal generator, with NICAM 728 stereo, teletext and WSS.
//
// Two hacktv renderers run side by side: the picture (with teletext/WSS and
// the vestigial sideband filter) in a worker thread, the sound carriers in
// the caller's thread. Their sum is exactly what hacktv produces in one pass
// (checked sample by sample), with the VSB filter of TVForge instead of
// hacktv's experimental one. Output: complex baseband at 16 Msps with the
// vision carrier at 0 Hz.
#pragma once

#include "Modulator.h"

#include <atomic>
#include <memory>
#include <string>
#include <vector>

struct tvforge_tv;

namespace tvforge {

class SlotPipe;
class VsbFilter;

// Picture and sound supplier of the analogue modulator. Both calls are made
// from different threads.
class AnalogSource
{
public:
    virtual ~AnalogSource() = default;
    // Picture of the next frame: 0x00RRGGBB pixels, width x height as given
    // by AnalogModulator::pictureSize(). Valid until the next call.
    virtual const uint32_t* nextFrame(float* ratio) = 0;
    // Next interleaved stereo 16-bit samples at 32 kHz (any count > 0).
    virtual const int16_t* nextAudio(size_t* frames) = 0;
};

class AnalogModulator : public Modulator
{
public:
    // Throws std::runtime_error if the generator cannot be initialised.
    AnalogModulator(const ModulatorConfig& cfg, AnalogSource* source);
    ~AnalogModulator() override;

    void generate(TsPacketSource& unused, std::vector<cfloat>& out) override;
    size_t samplesPerBlock() const override;
    void stop() override;
    std::vector<double> takeStageBusy() override;

    // Active picture size expected from the source: 832 x 576 (16 Msps),
    // 1039 x 576 in FM-ATV (20 Msps)
    static void pictureSize(const AnalogConfig& cfg, int& width, int& height);
    static constexpr double kAudioRate = 32000.0;

private:
    void release();
    void renderFm(uint8_t* slot);
    void renderPicture(uint8_t* slot);
    void filterPicture(uint8_t* slot);
    static const uint32_t* readVideo(void* ctx, float* ratio);
    static const int16_t* readAudio(void* ctx, size_t* frames);

    AnalogConfig m_cfg;
    AnalogSource* m_source;
    std::string m_ttDir;
    tvforge_tv* m_video = nullptr;
    tvforge_tv* m_audio = nullptr;
    std::unique_ptr<VsbFilter> m_vsb;
    // picture lines (int16, I only) -> VSB filter -> generate(): three
    // threads, the render, the filter and the sound + sum
    std::unique_ptr<SlotPipe> m_picturePipe;
    std::unique_ptr<SlotPipe> m_pipe;
    bool m_fm = false;        // FM-ATV: one instance renders the FM signal
    int m_lineSamples = 1024; // samples per 64 us line
    int m_width = 0;          // samples per line
    int16_t m_minEnvelope = 0; // lowest vision envelope sample
    std::vector<cfloat> m_audioDelay; // aligns the sound with the filtered picture
    std::atomic<int64_t> m_backBusyNs{ 0 };
};

} // namespace tvforge
