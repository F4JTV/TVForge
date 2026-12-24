// SPDX-License-Identifier: GPL-3.0-or-later
//
// Owns the whole transmit chain:
//   MediaPipeline -> TsFifo -> modulator thread -> IqRing -> HackRF (or IQ file)
#pragma once

#include "../media/MediaPipeline.h"
#include "../modulator/Modulator.h"


#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tvforge {

class TsFifo;
class AvFifo;
class IqRing;
class HackRfSink;
template <typename T>
class SampleQueue;

enum class OutputMode { HackRf = 0, IqFile = 1 };

struct TxConfig {
    ModulatorConfig mod;
    MediaConfig media;
    OutputMode output = OutputMode::HackRf;
    std::string hackrfSerial;
    uint64_t frequencyHz = 474000000;
    int txGainDb = 0;
    bool ampEnabled = false;
    double backoffDb = 12.0;
    std::string iqFilePath; // OutputMode::IqFile (signed 8-bit I/Q)
    int workerThreads = 0;
};

struct TxStats {
    bool running = false;
    bool onAir = false;
    std::string state;
    std::string error;
    double tsFill = 0.0;
    double iqFill = 0.0;
    uint64_t tsUnderflows = 0;   // analogue modes: pictures shown twice
    uint64_t audioGaps = 0;      // analogue modes: sound blocks replaced by silence
    bool analog = false;
    uint64_t usbUnderruns = 0;
    double modulatorLoad = 0.0; // busiest modulator stage: busy time / real time
    double clipRatio = 0.0;
    double secondsOnAir = 0.0;
    bool deviceLost = false; // HackRF stopped streaming (USB disconnected?)
    MediaStats media;
};

class TxEngine
{
public:
    TxEngine();
    ~TxEngine();

    bool start(const TxConfig& cfg, std::string& error);
    void stop();
    bool running() const { return m_running; }

    void setTxGain(int db);
    void setAmp(bool on);
    void setBackoff(double db);

    TxStats stats() const;
    std::vector<float> spectrum() const;
    // see MediaPipeline
    void setPreviewWanted(bool wanted);
    std::vector<PreviewPicture> takePreviews();

private:
    void modulatorThread();
    void convertThread();
    void fileSinkThread();
    void updateSpectrum(const cfloat* buf, size_t n);
    void fail(const std::string& e);
    // Programme buffer ahead of the modulator: TS FIFO, or the picture and
    // sound queue of the analogue modes
    double programFill() const;
    void setProgramLive();
    bool analog() const { return isAnalog(m_cfg.mod.standard); }

    TxConfig m_cfg;
    ModulatorInfo m_info;
    std::unique_ptr<TsFifo> m_fifo;
    std::unique_ptr<AvFifo> m_av;
    std::unique_ptr<IqRing> m_ring;
    std::unique_ptr<MediaPipeline> m_media;
    bool m_previewWanted = false;
    std::unique_ptr<Modulator> m_mod; // elementary rate, no oversampling
    std::unique_ptr<SampleQueue<cfloat>> m_queue; // modulator -> IQ conversion
    std::unique_ptr<HackRfSink> m_sink;
    std::thread m_modThread, m_convThread, m_sinkThread;
    double m_baseRate = 0.0; // elementary sample rate
    std::atomic<int64_t> m_convBusyNs{ 0 };
    std::atomic<bool> m_stop{ false };
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_onAir{ false };
    std::atomic<double> m_scale{ 1.0 };
    std::atomic<double> m_load{ 0.0 };
    std::atomic<double> m_clip{ 0.0 };
    std::atomic<uint64_t> m_fileUnderruns{ 0 };
    std::atomic<int64_t> m_onAirSinceMs{ 0 };
    mutable std::mutex m_mutex;
    std::string m_error;
    std::string m_state;
    std::vector<float> m_spectrum;
    std::vector<float> m_specAcc;
    int m_specCount = 0;
    int64_t m_lastSpecMs = 0;
};

} // namespace tvforge
