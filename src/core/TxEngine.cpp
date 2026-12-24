// SPDX-License-Identifier: GPL-3.0-or-later
#include "TxEngine.h"
#include "FileIo.h"
#include "ThreadUtil.h"
#include "../hackrf/HackRfSink.h"
#include "SampleQueue.h"
#include "AvFifo.h"
#include "TsFifo.h"
#include "../dsp/HalfbandInterpolator.h"
#include "../modulator/AnalogModulator.h"
#include "../dsp/RrcInterpolator.h"

#include <gnuradio/fft/fft.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <fstream>

namespace tvforge {

namespace {

// Developer aid: TVFORGE_TSDUMP=file.ts records the exact TS fed to the modulator.
class TeeSource : public TsPacketSource
{
public:
    TeeSource(TsPacketSource& in, const char* path) : m_in(in), m_out(path, std::ios::binary) {}
    void readPacket(uint8_t* p) override
    {
        m_in.readPacket(p);
        m_out.write(reinterpret_cast<const char*>(p), 188);
    }

private:
    TsPacketSource& m_in;
    std::ofstream m_out;
};

// The analogue modulator reads pictures and sound, not TS packets
class NoTsSource : public TsPacketSource
{
public:
    void readPacket(uint8_t* p) override { std::fill(p, p + 188, uint8_t(0xFF)); }
};

int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
constexpr int kSpecFft = 2048;
constexpr int kSpecBins = 512;
} // namespace

TxEngine::TxEngine() = default;

TxEngine::~TxEngine() { stop(); }

void TxEngine::fail(const std::string& e)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (m_error.empty())
        m_error = e;
}

bool TxEngine::start(const TxConfig& cfg, std::string& error)
{
    stop();
    m_cfg = cfg;
    m_info = computeModulatorInfo(cfg.mod);
    if (!m_info.valid) {
        error = m_info.error;
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_error.clear();
        m_state = "Starting";
        m_spectrum.clear();
        m_specAcc.assign(kSpecFft, 0.0f);
        m_specCount = 0;
    }
    m_stop = false;
    m_onAir = false;
    setBackoff(cfg.backoffDb);

    // The modulator runs at the elementary rate (OFDM 1/T, or the symbol
    // rate for DVB-S/S2); the 2x oversampling or the root-raised-cosine
    // pulse shaping is done in the IQ conversion thread. (The HackRF limits
    // on the sample rate apply to the final rate, e.g. DVB-T2 1.7 MHz
    // needs 2x.)
    m_baseRate = m_info.baseSampleRate;
    m_fifo.reset();
    m_av.reset();
    int picW = 0, picH = 0;
    AnalogModulator::pictureSize(cfg.mod.analog, picW, picH);
    if (analog()) {
        // about half a second of pictures, two seconds of sound
        m_av = std::make_unique<AvFifo>(12, 2.0, picW, picH);
        m_av->setWaitForData(true);
    }
    try {
        if (analog())
            m_mod = std::make_unique<AnalogModulator>(cfg.mod, m_av.get());
        else
            m_mod = Modulator::create(cfg.mod, m_info, cfg.workerThreads, true);
    } catch (const std::exception& e) {
        error = std::string("Modulator: ") + e.what();
        m_av.reset();
        return false;
    }

    // Buffers between the stages. Everything ahead of the HackRF fills up
    // before transmission starts, so short CPU stalls of any stage (or of the
    // encoder) are absorbed.
    const double blockSeconds = double(m_mod->samplesPerBlock()) / m_baseRate;
    const double tsPacketsPerSecond = m_info.tsBitrate / 1504.0;
    const size_t fifoPackets =
        size_t(std::max(1.5, 3.0 * blockSeconds) * tsPacketsPerSecond) + 1024;
    const size_t queueSamples = size_t(std::max(0.25, 1.25 * blockSeconds) * m_baseRate);
    const size_t ringBytes =
        size_t(std::max(0.6, 2.5 * blockSeconds) * m_info.sampleRate) * 2 + 65536;
    if (!analog()) {
        m_fifo = std::make_unique<TsFifo>(fifoPackets);
        m_fifo->setWaitForData(true);
    }
    m_queue = std::make_unique<SampleQueue<cfloat>>(queueSamples);
    m_ring = std::make_unique<IqRing>(ringBytes);

    if (cfg.output == OutputMode::HackRf) {
        m_sink = std::make_unique<HackRfSink>();
        if (!m_sink->open(cfg.hackrfSerial, error)) {
            m_sink.reset();
            return false;
        }
        // Baseband filter: occupied bandwidth rounded up to the next MAX2837
        // setting. Analogue: the vision carrier is at 0 Hz and the sound
        // carriers up to 6.5 MHz above it, so the whole band (15 MHz, as
        // hacktv); FM-ATV fills the 20 Msps span (20 MHz).
        const double bw = isSatellite(cfg.mod.standard) ? m_info.occupiedBandwidth
                                                        : cfg.mod.bandwidthHz;
        const double filt =
            analog() ? (cfg.mod.analog.system == AnalogSystem::PalFm ? 20e6 : 15e6) : std::max(1.75e6, std::max(bw, std::min(m_info.sampleRate, bw * 1.25)));
        if (!m_sink->configure(cfg.frequencyHz, m_info.sampleRate, filt, cfg.txGainDb,
                               cfg.ampEnabled, error)) {
            m_sink.reset();
            return false;
        }
    }

    MediaConfig mc = cfg.media;
    mc.muxrate = m_info.tsBitrate;
    m_media = std::make_unique<MediaPipeline>();
    m_media->setPreviewWanted(m_previewWanted);
    bool mediaOk = false;
    if (analog()) {
        // active raster of 832 (1039 in FM-ATV) x 576 samples for 52 us x 4:3 (or 16:9)
        const bool wide = cfg.mod.analog.widescreen;
        mc.width = picW;
        mc.height = picH;
        mc.fpsNum = 25;
        mc.fpsDen = 1;
        mc.sarNum = wide ? 16 * picH : 4 * picH;
        mc.sarDen = wide ? 9 * picW : 3 * picW;
        mc.aspect = wide ? 16.0f / 9.0f : 4.0f / 3.0f;
        mediaOk = m_media->startAnalog(mc, m_av.get(), error);
    } else {
        mediaOk = m_media->start(mc, m_fifo.get(), error);
    }
    if (!mediaOk) {
        m_media.reset();
        m_sink.reset();
        return false;
    }

    m_running = true;
    m_modThread = std::thread(&TxEngine::modulatorThread, this);
    m_convThread = std::thread(&TxEngine::convertThread, this);
    if (cfg.output == OutputMode::IqFile)
        m_sinkThread = std::thread(&TxEngine::fileSinkThread, this);
    return true;
}

void TxEngine::stop()
{
    if (!m_running && !m_modThread.joinable())
        return;
    m_stop = true;
    if (m_fifo)
        m_fifo->close();
    if (m_av)
        m_av->close();
    if (m_queue)
        m_queue->close();
    if (m_ring)
        m_ring->close();
    if (m_sink)
        m_sink->stopTx();
    if (m_media)
        m_media->stop();
    if (m_modThread.joinable())
        m_modThread.join();
    if (m_convThread.joinable())
        m_convThread.join();
    if (m_sinkThread.joinable())
        m_sinkThread.join();
    if (m_sink)
        m_sink->close();
    m_sink.reset();
    m_media.reset();
    m_mod.reset();
    m_av.reset();
    m_queue.reset();
    m_onAir = false;
    m_running = false;
    std::lock_guard<std::mutex> lk(m_mutex);
    m_state = "Stopped";
}

void TxEngine::setTxGain(int db)
{
    m_cfg.txGainDb = db;
    if (m_sink)
        m_sink->setTxGain(db);
}

void TxEngine::setAmp(bool on)
{
    m_cfg.ampEnabled = on;
    if (m_sink)
        m_sink->setAmp(on);
}

void TxEngine::setBackoff(double db)
{
    m_cfg.backoffDb = db;
    m_scale = 127.0 * std::pow(10.0, -db / 20.0);
}

void TxEngine::updateSpectrum(const cfloat* buf, size_t n)
{
    static thread_local std::unique_ptr<FftPlan> plan;
    static thread_local std::vector<float> window;
    if (!plan) {
        plan = std::make_unique<FftPlan>(kSpecFft, false);
        window.resize(kSpecFft);
        for (int i = 0; i < kSpecFft; i++)
            window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / (kSpecFft - 1)));
    }
    if (n < size_t(kSpecFft))
        return;
    // The display refreshes a few times per second: analyse at most 16 FFTs
    // per refresh period instead of every block (saves modulator time).
    if (m_specCount >= 16 && nowMs() - m_lastSpecMs < 150)
        return;
    gr_complex* in = plan->inbuf();
    const gr_complex* out = plan->outbuf();
    const int segments = std::min<int>(4, int(n / kSpecFft));
    const size_t stride = n / size_t(segments);
    std::lock_guard<std::mutex> lk(m_mutex);
    for (int s = 0; s < segments; s++) {
        const cfloat* x = buf + size_t(s) * stride;
        for (int i = 0; i < kSpecFft; i++)
            in[i] = x[i] * window[size_t(i)];
        plan->execute();
        for (int i = 0; i < kSpecFft; i++)
            m_specAcc[size_t(i)] += std::norm(out[size_t((i + kSpecFft / 2) % kSpecFft)]);
        m_specCount++;
    }
    const int64_t t = nowMs();
    if (t - m_lastSpecMs >= 150 && m_specCount > 0) {
        m_lastSpecMs = t;
        std::vector<float> bins(kSpecBins);
        const int per = kSpecFft / kSpecBins;
        const float norm = 1.0f / float(m_specCount * kSpecFft);
        for (int b = 0; b < kSpecBins; b++) {
            float acc = 0.0f;
            for (int k = 0; k < per; k++)
                acc += m_specAcc[size_t(b * per + k)];
            bins[size_t(b)] = 10.0f * std::log10(acc * norm / per + 1e-12f);
        }
        m_spectrum = std::move(bins);
        std::fill(m_specAcc.begin(), m_specAcc.end(), 0.0f);
        m_specCount = 0;
    }
}

void TxEngine::modulatorThread()
{
    setThreadName("dvb-modulator");
    raiseThreadPriority();
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_state = "Buffering";
    }
    // Wait for the first TS block (or pictures) so that the first frame
    // carries real data
    const double blockSeconds = double(m_mod->samplesPerBlock()) / m_baseRate;
    const size_t initialPackets = analog() ? 2 : std::min(
        m_fifo->capacity() * 8 / 10, size_t(1.2 * blockSeconds * m_info.tsBitrate / 1504.0) + 64);
    const int64_t waitStart = nowMs();
    while (!m_stop && (analog() ? m_av->size() : m_fifo->size()) < initialPackets) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!m_media->running() || nowMs() - waitStart > 20000) {
            const auto ms = m_media->stats();
            fail(ms.error.empty() ? "The source does not deliver data" : ms.error);
            m_running = false;
            m_queue->close();
            return;
        }
    }

    std::unique_ptr<TeeSource> tee;
    NoTsSource noTs;
    if (const char* dump = std::getenv("TVFORGE_TSDUMP"); dump && !analog())
        tee = std::make_unique<TeeSource>(*m_fifo, dump);
    TsPacketSource& source = analog() ? static_cast<TsPacketSource&>(noTs)
                             : tee     ? static_cast<TsPacketSource&>(*tee)
                                       : *m_fifo;

    std::vector<cfloat> buf;
    while (!m_stop) {
        buf.clear();
        m_mod->generate(source, buf);
        if (!m_queue->write(buf.data(), buf.size()))
            break;
    }
    // The modulator's front-end thread reads the TS source: stop it before
    // the source (tee) goes away.
    m_mod->stop();
    m_queue->close();
}

void TxEngine::convertThread()
{
    setThreadName("dvb-iqconv");
    raiseThreadPriority();
    const bool shaping = m_info.samplesPerSymbol > 0;
    const int os = m_cfg.mod.oversampling == 2 ? 2 : 1;
    // elementary-rate samples (or symbols) per pass, about 2 ms of output
    const size_t chunk =
        shaping ? std::max<size_t>(1024, size_t(2e-3 * m_baseRate)) : 32768;
    std::vector<cfloat> in(chunk), up;
    std::vector<int8_t> iq;
    HalfbandInterpolator interp;
    std::unique_ptr<RrcInterpolator> rrc;
    if (shaping)
        rrc = std::make_unique<RrcInterpolator>(m_info.samplesPerSymbol, m_info.rollOff);
    double busy = 0.0, span = 0.0;
    uint64_t clipped = 0, total = 0;
    m_mod->takeStageBusy(); // discard the start-up time

    while (!m_stop) {
        const size_t got = m_queue->read(in.data(), chunk);
        if (got == 0)
            break;
        const auto t0 = std::chrono::steady_clock::now();
        const cfloat* x = in.data();
        size_t n = got;
        if (rrc) {
            up.clear();
            rrc->process(in.data(), got, up);
            x = up.data();
            n = up.size();
        } else if (os == 2) {
            up.clear();
            interp.process(in.data(), got, up);
            x = up.data();
            n = up.size();
        }
        const float scale = float(m_scale.load());
        iq.resize(n * 2);
        {
            // Vectorisable float -> int8 conversion with rounding and clipping
            const float* f = reinterpret_cast<const float*>(x);
            int8_t* o = iq.data();
            size_t clip = 0;
            for (size_t i = 0; i < 2 * n; i++) {
                const float v = f[i] * scale;
                clip += (v > 127.f) | (v < -127.f);
                const float c = std::min(127.f, std::max(-127.f, v));
                o[i] = int8_t(int(c + 128.5f) - 128);
            }
            clipped += clip / 2;
        }
        total += n;
        updateSpectrum(x, n);
        busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        span += double(got) / m_baseRate;
        if (span >= 1.0) {
            // Throughput is set by the busiest stage of the chain
            double worst = busy;
            for (double b : m_mod->takeStageBusy())
                worst = std::max(worst, b);
            m_load = worst / span;
            m_clip = total ? double(clipped) / double(total) : 0.0;
            busy = span = 0.0;
            clipped = total = 0;
        }
        if (!m_onAir && m_ring->size() + iq.size() > m_ring->capacity()) {
            // Before transmission nothing runs in real time, so every buffer
            // of the chain is filled first: the IQ ring is full here, then
            // wait for the encoder to fill the TS FIFO too. The chain then
            // starts in its steady state, with the full margin everywhere.
            const int64_t t = nowMs();
            while (!m_stop && programFill() < 0.9 && m_media->running() && nowMs() - t < 10000)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (m_stop)
                break;
            if (m_cfg.output == OutputMode::HackRf) {
                std::string e;
                if (!m_sink->startTx(m_ring.get(), e)) {
                    fail(e);
                    break;
                }
            }
            // From now on the chain runs in real time: an empty TS FIFO
            // means null packets (counted as underflows); in the analogue
            // modes a missing picture is repeated and missing sound is silence.
            setProgramLive();
            // the load is only meaningful in real time: restart the measure
            m_mod->takeStageBusy();
            busy = span = 0.0;
            m_onAir = true;
            m_onAirSinceMs = nowMs();
            std::lock_guard<std::mutex> lk(m_mutex);
            m_state = "On air";
        }
        if (!m_ring->write(iq.data(), iq.size()))
            break;
    }
    m_running = m_stop ? m_running.load() : false;
}

void TxEngine::fileSinkThread()
{
    setThreadName("dvb-iqfile");
    File out;
    if (!out.open(m_cfg.iqFilePath, "wb")) {
        fail("Cannot write " + m_cfg.iqFilePath);
        return;
    }
    // Consume at the real sample rate, like the HackRF would.
    const size_t chunk = size_t(m_info.sampleRate * 0.01) * 2; // 10 ms
    std::vector<int8_t> buf(chunk);
    while (!m_stop && !m_onAir)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto next = std::chrono::steady_clock::now();
    while (!m_stop) {
        next += std::chrono::milliseconds(10);
        std::this_thread::sleep_until(next);
        const size_t got = m_ring->read(buf.data(), chunk);
        if (got < chunk) {
            std::fill(buf.begin() + long(got), buf.end(), int8_t(0));
            m_fileUnderruns++;
        }
        if (!out.write(buf.data(), chunk)) {
            fail("Write error on " + m_cfg.iqFilePath + " (disk full?)");
            return;
        }
    }
}

TxStats TxEngine::stats() const
{
    TxStats s;
    s.running = m_running;
    s.onAir = m_onAir;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        s.state = m_state;
        s.error = m_error;
    }
    s.analog = analog();
    if (m_fifo) {
        s.tsFill = double(m_fifo->size()) / double(m_fifo->capacity());
        s.tsUnderflows = m_fifo->underflows();
    }
    if (m_av) {
        s.tsFill = double(m_av->size()) / double(m_av->capacity());
        s.tsUnderflows = m_av->underflows();
        s.audioGaps = m_av->audioUnderflows();
    }
    if (m_ring)
        s.iqFill = double(m_ring->size()) / double(m_ring->capacity());
    s.usbUnderruns = m_sink ? m_sink->underruns() : m_fileUnderruns.load();
    s.modulatorLoad = m_load;
    s.clipRatio = m_clip;
    if (m_onAir)
        s.secondsOnAir = double(nowMs() - m_onAirSinceMs) / 1000.0;
    if (m_onAir && m_sink && !m_stop && !m_sink->streaming())
        s.deviceLost = true;
    if (m_media) {
        s.media = m_media->stats();
        if (s.error.empty() && !s.media.error.empty())
            s.error = s.media.error;
    }
    return s;
}

double TxEngine::programFill() const
{
    if (m_av)
        return double(m_av->size()) / double(m_av->capacity());
    return m_fifo ? double(m_fifo->size()) / double(m_fifo->capacity()) : 1.0;
}

void TxEngine::setProgramLive()
{
    if (m_fifo)
        m_fifo->setWaitForData(false);
    if (m_av)
        m_av->setWaitForData(false);
}

std::vector<float> TxEngine::spectrum() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_spectrum;
}

void TxEngine::setPreviewWanted(bool wanted)
{
    m_previewWanted = wanted;
    if (m_media)
        m_media->setPreviewWanted(wanted);
}

std::vector<PreviewPicture> TxEngine::takePreviews()
{
    return m_media ? m_media->takePreviews() : std::vector<PreviewPicture>();
}

} // namespace tvforge
