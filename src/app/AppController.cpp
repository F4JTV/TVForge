// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppController.h"
#include "../media/MediaPipeline.h"
#include "ChannelPlan.h"
#include "Devices.h"
#include "../media/QtCapture.h"
#if defined(Q_OS_ANDROID)
#include "../platform/AndroidPlatform.h"
#endif

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>
#include <vector>

namespace tvforge {

namespace {

struct VideoFormat {
    int w, h, fps;
    bool wide;
};
const VideoFormat kFormats[] = {
    { 720, 576, 25, true },   { 720, 576, 25, false },  { 1280, 720, 25, true },
    { 1280, 720, 50, true },  { 1920, 1080, 25, true }, { 1920, 1080, 50, true },
};

struct DvbtPreset {
    const char* name;
    int fft, cons, rate, guard;
};
const DvbtPreset kDvbtPresets[] = {
    { QT_TRANSLATE_NOOP("Presets", "8K 64-QAM 2/3 GI 1/32 (TNT France)"), 1, 2, 1, 0 },
    { QT_TRANSLATE_NOOP("Presets", "8K 64-QAM 3/4 GI 1/32"), 1, 2, 2, 0 },
    { QT_TRANSLATE_NOOP("Presets", "8K 64-QAM 2/3 GI 1/8"), 1, 2, 1, 2 },
    { QT_TRANSLATE_NOOP("Presets", "8K 16-QAM 2/3 GI 1/4"), 1, 1, 1, 3 },
    { QT_TRANSLATE_NOOP("Presets", "2K QPSK 1/2 GI 1/4 (robust)"), 0, 0, 0, 3 },
    { QT_TRANSLATE_NOOP("Presets", "8K 64-QAM 7/8 GI 1/32 (max rate)"), 1, 2, 4, 0 },
};

struct T2Preset {
    const char* name;
    int fft;
    bool ext;
    int guard, pilot, cons, rate, l1;
};
const T2Preset kT2Presets[] = {
    { QT_TRANSLATE_NOOP("Presets", "32K ext 256-QAM 2/3 GI 1/128 PP7"), 5, true, 0, 6, 3, 2, 3 },
    { QT_TRANSLATE_NOOP("Presets", "16K ext 64-QAM 2/3 GI 19/256 PP4"), 4, true, 3, 3, 2, 2, 1 },
    { QT_TRANSLATE_NOOP("Presets", "32K ext 256-QAM 3/5 GI 1/16 PP2"), 5, true, 2, 1, 3, 1, 1 },
    { QT_TRANSLATE_NOOP("Presets", "8K 16-QAM 1/2 GI 1/8 PP2 (robust)"), 3, false, 4, 1, 1, 0, 0 },
    { QT_TRANSLATE_NOOP("Presets", "8K QPSK 1/2 GI 1/4 PP1 (very robust)"), 3, false, 6, 0, 0, 0, 0 },
    { QT_TRANSLATE_NOOP("Presets", "32K ext 256-QAM 5/6 GI 1/128 PP7 (max rate)"), 5, true, 0, 6, 3, 5, 3 },
};

struct SatPreset {
    const char* name;
    double symbolRateKs;
    int cons, rate; // DVB-S: rate only
    bool shortFrames, pilots;
};
const SatPreset kSPresets[] = {
    { QT_TRANSLATE_NOOP("Presets", "QPSK 3/4, 5 MS/s"), 5000, 0, 2, false, false },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 7/8, 8 MS/s"), 8000, 0, 4, false, false },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 5/6, 10 MS/s (max)"), 10000, 0, 3, false, false },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 1/2, 2 MS/s (robust)"), 2000, 0, 0, false, false },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 2/3, 1 MS/s (DATV)"), 1000, 0, 1, false, false },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 1/2, 333 kS/s (DATV)"), 333, 0, 0, false, false },
};
const SatPreset kS2Presets[] = {
    { QT_TRANSLATE_NOOP("Presets", "8PSK 2/3 pilots, 5 MS/s"), 5000, 1, 5, false, true },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 3/4, 10 MS/s"), 10000, 0, 6, false, false },
    { QT_TRANSLATE_NOOP("Presets", "16APSK 3/4 pilots, 5 MS/s"), 5000, 2, 6, false, true },
    { QT_TRANSLATE_NOOP("Presets", "32APSK 4/5 pilots, 5 MS/s"), 5000, 3, 7, false, true },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 1/2 short pilots, 1 MS/s (DATV)"), 1000, 0, 3, true, true },
    { QT_TRANSLATE_NOOP("Presets", "QPSK 2/3 short pilots, 333 kS/s (DATV)"), 333, 0, 5, true, true },
};

struct AnaPreset {
    const char* name;
    int system;
    bool nicam, teletext, wss;
};
const AnaPreset kAnaPresets[] = {
    { QT_TRANSLATE_NOOP("Presets", "PAL B/G, NICAM stereo, teletext, WSS"), 0, true, true, true },
    { QT_TRANSLATE_NOOP("Presets", "PAL B/G, mono sound only"), 0, false, false, false },
    { QT_TRANSLATE_NOOP("Presets", "SECAM L, NICAM stereo, teletext, WSS"), 1, true, true, true },
    { QT_TRANSLATE_NOOP("Presets", "SECAM L, mono sound only"), 1, false, false, false },
    { QT_TRANSLATE_NOOP("Presets", "FM-ATV PAL, 8 MHz/V, sound subcarrier 6.5 MHz"), 2, false, false, false },
};

// Amateur television presets: each one sets everything needed for the
// transmission (standard and parameters, frequency, picture and sound
// encoding), in this order (settings that others are checked against
// first). Frequencies: QO-100 wideband transponder bandplan (BATC / AMSAT-DL,
// V3 2021), received through an LNB with a 9750 MHz LO; IARU Region 1
// (D)ATV segments: 70 cm DATV centred on 437 MHz, 23 cm 1243.25-1260 and
// 1272-1291 MHz, 13 cm 2370-2392 MHz; 70 cm AM-ATV vision carrier in
// 434.0-434.5 MHz.
struct AmateurPreset {
    const char* name;
    std::vector<std::pair<const char*, QVariant>> settings;
};

const std::vector<AmateurPreset>& amateurPresetList()
{
    using V = std::vector<std::pair<const char*, QVariant>>;
    // DVB-S2, normal frames without pilots (what Portsdown/Ryde use), roll-off 0.35
    auto s2 = [](double srKs, int cons, int rate, double freqMHz, double loMHz, int vcodec, int abitrate) {
        return V{ { "standard", 3 },        { "symbolRateKs", srKs },  { "s2Cons", cons },
                  { "s2Short", false },     { "s2Rate", rate },        { "s2Pilots", false },
                  { "s2RollOff", 0 },       { "s2Gold", 0 },           { "satFreqMHz", freqMHz },
                  { "lnbLoMHz", loMHz },    { "videoCodec", vcodec },  { "videoFormat", 0 },
                  { "videoBitrateKbps", 0 }, { "audioCodec", 1 },      { "audioBitrateKbps", abitrate } };
    };
    auto dvbs = [](double srKs, int rate, double freqMHz, int vcodec, int abitrate) {
        return V{ { "standard", 2 },        { "symbolRateKs", srKs },  { "dvbsRate", rate },
                  { "satFreqMHz", freqMHz }, { "lnbLoMHz", 0.0 },      { "videoCodec", vcodec },
                  { "videoFormat", 0 },     { "videoBitrateKbps", 0 }, { "audioCodec", 1 },
                  { "audioBitrateKbps", abitrate } };
    };
    auto dvbt = [](double bwMHz, int rate, double freqMHz, int vcodec, int abitrate) {
        return V{ { "standard", 0 },        { "dvbtFft", 0 },          { "dvbtCons", 0 },
                  { "dvbtRate", rate },     { "dvbtGuard", 0 },        { "band", 2 },
                  { "customFrequencyMHz", freqMHz }, { "bandwidthAuto", false },
                  { "bandwidthMHz", bwMHz }, { "oversampling", 2 },    { "videoCodec", vcodec },
                  { "videoFormat", 0 },     { "videoBitrateKbps", 0 }, { "audioCodec", 1 },
                  { "audioBitrateKbps", abitrate } };
    };
    auto atv = [](int system, double freqMHz) {
        return V{ { "standard", 4 },        { "anaSystem", system },   { "anaBand", 3 },
                  { "anaCustomMHz", freqMHz }, { "anaInverted", false }, { "anaColour", true },
                  { "anaNicam", false },    { "anaTeletext", false },  { "anaWss", false },
                  { "anaWide", false },     { "anaFmDeviationMHz", 8.0 }, { "anaFmSubcarrierMHz", 6.5 } };
    };
    static const std::vector<AmateurPreset> list = {
        { QT_TRANSLATE_NOOP("Presets", "QO-100 beacon: DVB-S2 QPSK 4/5, 1.5 MS/s (LNB IF)"),
          s2(1500, 0, 7, 10491.50 - 9750.0, 9750.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "QO-100 wide: DVB-S2 QPSK 2/3, 1 MS/s (LNB IF)"),
          s2(1000, 0, 5, 10494.75 - 9750.0, 9750.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "QO-100 narrow (nets): DVB-S2 QPSK 2/3, 333 kS/s (LNB IF)"),
          s2(333, 0, 5, 10499.25 - 9750.0, 9750.0, 2, 32) },
        // 3/4 rather than 2/3: at 125 kS/s, 2/3 leaves less than 64 kbit/s for the video
        { QT_TRANSLATE_NOOP("Presets", "QO-100 very narrow: DVB-S2 QPSK 3/4, 125 kS/s (LNB IF)"),
          s2(125, 0, 6, 10497.00 - 9750.0, 9750.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "QO-100 uplink 2409.75 MHz: DVB-S2 QPSK 2/3, 333 kS/s"),
          s2(333, 0, 5, 2409.75, 0.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-S2 QPSK 2/3, 333 kS/s"),
          s2(333, 0, 5, 437.0, 0.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1255 MHz: DVB-S2 QPSK 2/3, 1 MS/s"),
          s2(1000, 0, 5, 1255.0, 0.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1280 MHz: DVB-S QPSK 3/4, 2 MS/s"),
          dvbs(2000, 2, 1280.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "13 cm DATV 2380 MHz: DVB-S2 QPSK 3/4, 2 MS/s"),
          s2(2000, 0, 6, 2380.0, 0.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T 1 MHz QPSK 1/2"),
          dvbt(1.0, 0, 437.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1255 MHz: DVB-T 2 MHz QPSK 2/3"),
          dvbt(2.0, 1, 1255.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T2 1.7 MHz QPSK 1/2"),
          V{ { "standard", 1 },       { "t2Fft", 3 },           { "t2Extended", false },
             { "t2Guard", 4 },        { "t2Pilot", 1 },         { "t2Cons", 0 },
             { "t2Rate", 0 },         { "t2L1Mod", 0 },         { "t2Rotation", true },
             { "t2Short", false },    { "t2DataSymbols", 0 },   { "t2FecBlocks", 0 },
             { "t2TiBlocks", 0 },     { "band", 2 },            { "customFrequencyMHz", 437.0 },
             { "bandwidthAuto", false }, { "bandwidthMHz", 1.7 }, { "oversampling", 2 },
             { "videoCodec", 1 },     { "videoFormat", 0 },     { "videoBitrateKbps", 0 },
             { "audioCodec", 1 },     { "audioBitrateKbps", 64 } } },
        { QT_TRANSLATE_NOOP("Presets", "70 cm AM-ATV 434.25 MHz: PAL, FM sound 5.5 MHz"), atv(0, 434.25) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm FM-ATV 1280 MHz: PAL, sound subcarrier 6.5 MHz"), atv(2, 1280.0) },
        { QT_TRANSLATE_NOOP("Presets", "13 cm FM-ATV 2380 MHz: PAL, sound subcarrier 6.5 MHz"), atv(2, 2380.0) },
    };
    return list;
}

const QStringList kLiveKeys = { "txGain", "ampEnabled", "backoffDb", "anaBackoffDb" };

} // namespace

AppController::AppController(QObject* parent) : QObject(parent)
{
    connect(&m_settings, &SettingsStore::changed, this, &AppController::onSettingChanged);
    m_recompute.setSingleShot(true);
    m_recompute.setInterval(0);
    connect(&m_recompute, &QTimer::timeout, this, &AppController::recompute);
    m_poll.setInterval(200);
    connect(&m_poll, &QTimer::timeout, this, &AppController::poll);
    m_poll.start();
#if defined(Q_OS_ANDROID)
    connect(this, &AppController::runningChanged, this, [this] { android::keepScreenOn(running()); });
#endif
    recompute();
    refreshDevices();
}

AppController::~AppController() { m_engine.stop(); }

void AppController::onSettingChanged(const QString& key)
{
    if (m_cameraPreviewOn && (key == "sourceType" || key == "videoDevice" || key == "captureSize" || key == "captureFps"))
        QTimer::singleShot(0, this, &AppController::updateCameraPreview);
    // Keep the DVB-T2 guard interval and pilot pattern on valid combinations.
    if (key == "t2Fft" || key == "t2Guard") {
        const int fft = m_settings.i("t2Fft");
        if (!t2GuardAllowed(fft, m_settings.i("t2Guard"))) {
            for (int g : { 1, 2, 4, 0, 3, 5, 6 })
                if (t2GuardAllowed(fft, g)) {
                    m_settings.set("t2Guard", g);
                    break;
                }
        }
        const auto pps = validT2PilotPatterns(fft, m_settings.i("t2Guard"));
        const int cur = m_settings.i("t2Pilot");
        if (!pps.empty() && std::find(pps.begin(), pps.end(), cur) == pps.end())
            m_settings.set("t2Pilot", pps.front());
        if (fft < 3 && m_settings.b("t2Extended"))
            m_settings.set("t2Extended", false);
    }
    // Keep the DVB-S2 code rate on a MODCOD that exists for the constellation
    if (key == "s2Cons" || key == "s2Short" || key == "s2Rate") {
        const int c = m_settings.i("s2Cons");
        const bool sh = m_settings.b("s2Short");
        if (!s2ModcodAllowed(c, m_settings.i("s2Rate"), sh)) {
            int best = -1;
            for (int r = 0; r < 11; r++)
                if (s2ModcodAllowed(c, r, sh) &&
                    (best < 0 || std::abs(r - m_settings.i("s2Rate")) <
                                     std::abs(best - m_settings.i("s2Rate"))))
                    best = r;
            if (best >= 0)
                m_settings.set("s2Rate", best);
        }
    }
    if (key == "band") {
        const Band b = Band(m_settings.i("band"));
        if (b != Band::Custom) {
            const int ch = std::clamp(m_settings.i("channel"), ChannelPlan::firstChannel(b),
                                      ChannelPlan::lastChannel(b));
            m_settings.set("channel", ch);
        }
    }
    // Keep the analogue channel index inside the band's channel list
    if (key == "anaSystem" || key == "anaBand") {
        const auto list = AnalogChannelPlan::channels(m_settings.i("anaSystem"), m_settings.i("anaBand"));
        if (!list.empty())
            m_settings.set("anaChannel", std::clamp(m_settings.i("anaChannel"), 0, int(list.size()) - 1));
    }
    if (key == "audioCodec") {
        static const int def[] = { 192, 128, 384, 192 };
        m_settings.set("audioBitrateKbps", def[std::clamp(m_settings.i("audioCodec"), 0, 3)]);
    }
    if (kLiveKeys.contains(key) && m_running) {
        if (key == "txGain")
            m_engine.setTxGain(m_settings.i("txGain"));
        else if (key == "ampEnabled")
            m_engine.setAmp(m_settings.b("ampEnabled"));
        else if (key == "backoffDb" && !analog())
            m_engine.setBackoff(m_settings.d("backoffDb"));
        else if (key == "anaBackoffDb" && analog())
            m_engine.setBackoff(m_settings.d("anaBackoffDb"));
    }
    m_recompute.start();
}

double AppController::bandwidthHz() const
{
    if (analog()) {
        if (m_settings.i("anaSystem") == 2) { // FM-ATV: the signal itself
            const ModulatorInfo info = computeModulatorInfo(buildModConfig());
            return info.valid ? info.occupiedBandwidth : 0.0;
        }
        return AnalogChannelPlan::width(m_settings.i("anaSystem"), m_settings.i("anaBand"));
    }
    if (satellite()) {
        const ModulatorInfo info = computeModulatorInfo(buildModConfig());
        return info.valid ? info.occupiedBandwidth : 0.0;
    }
    const Band band = Band(m_settings.i("band"));
    if (m_settings.b("bandwidthAuto") && band != Band::Custom)
        return ChannelPlan::channelBandwidth(band);
    return m_settings.d("bandwidthMHz") * 1e6;
}

QVariantMap AppController::analogCarriers() const
{
    QVariantMap m;
    const int sys = m_settings.i("anaSystem");
    const bool fm = sys == 2;
    const int band = fm ? int(AnalogChannelPlan::Custom) : m_settings.i("anaBand");
    double vision = m_settings.d("anaCustomMHz") * 1e6;
    bool inv = sys == 1 && m_settings.b("anaInverted");
    QString name = fm ? QStringLiteral("ATV") : tr("Custom");
    if (band != AnalogChannelPlan::Custom) {
        const auto list = AnalogChannelPlan::channels(sys, band);
        if (!list.empty()) {
            const auto& c = list[size_t(std::clamp(m_settings.i("anaChannel"), 0, int(list.size()) - 1))];
            vision = c.visionHz;
            inv = c.inverted;
            name = QString::fromStdString(c.name);
        }
    }
    const double dir = inv ? -1.0 : 1.0;
    const AnalogSystem as = sys == 1 ? AnalogSystem::SecamL : AnalogSystem::PalBG;
    m["name"] = name;
    m["fm"] = fm;
    m["inverted"] = inv;
    m["vision"] = vision;
    m["sound"] = vision + dir * analogSoundCarrier(as);
    m["nicam"] = vision + dir * analogNicamCarrier(as);
    m["subcarrier"] = m_settings.d("anaFmSubcarrierMHz") * 1e6;
    return m;
}

QStringList AppController::analogChannelNames() const
{
    QStringList l;
    for (const auto& c : AnalogChannelPlan::channels(m_settings.i("anaSystem"), m_settings.i("anaBand")))
        l << QString::fromStdString(c.name);
    return l;
}

QStringList AppController::amateurPresets() const
{
    QStringList l;
    for (const auto& p : amateurPresetList())
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

void AppController::applyAmateurPreset(int index)
{
    const auto& list = amateurPresetList();
    if (index < 0 || index >= int(list.size()))
        return;
    for (const auto& kv : list[size_t(index)].settings)
        m_settings.set(QString::fromLatin1(kv.first), kv.second);
}

QStringList AppController::anaPresets() const
{
    QStringList l;
    for (const auto& p : kAnaPresets)
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

double AppController::frequencyHz() const
{
    const Band band = Band(m_settings.i("band"));
    double f;
    if (analog())
        f = analogCarriers().value("vision").toDouble(); // the HackRF is tuned to the vision carrier
    else if (satellite())
        f = m_settings.d("satFreqMHz") * 1e6;
    else if (band == Band::Custom)
        f = m_settings.d("customFrequencyMHz") * 1e6;
    else
        f = ChannelPlan::centreFrequency(band, m_settings.i("channel"));
    return f + m_settings.d("fineOffsetKHz") * 1e3;
}

ModulatorConfig AppController::buildModConfig() const
{
    ModulatorConfig c;
    c.standard = Standard(std::clamp(m_settings.i("standard"), 0, 4));
    if (isAnalog(c.standard)) {
        const QVariantMap car = analogCarriers();
        AnalogConfig& a = c.analog;
        const int sys = std::clamp(m_settings.i("anaSystem"), 0, 2);
        a.system = sys == 2 ? AnalogSystem::PalFm : sys == 1 ? AnalogSystem::SecamL : AnalogSystem::PalBG;
        a.fmDeviationHz = m_settings.d("anaFmDeviationMHz") * 1e6;
        a.fmSubcarrierHz = m_settings.d("anaFmSubcarrierMHz") * 1e6;
        a.inverted = car.value("inverted").toBool();
        a.colour = m_settings.b("anaColour");
        a.nicam = m_settings.b("anaNicam") && sys != 2;
        a.teletext = m_settings.b("anaTeletext");
        a.wss = m_settings.b("anaWss");
        a.widescreen = m_settings.b("anaWide");
        a.serviceName = m_settings.s("serviceName").toStdString();
        a.channelName = car.value("name").toString().toStdString();
        a.visionFrequencyHz = car.value("vision").toDouble() + m_settings.d("fineOffsetKHz") * 1e3;
        c.bandwidthHz = sys == 2 ? 0.0 : bandwidthHz(); // FM-ATV: from the deviation (computeModulatorInfo)
    } else if (!isSatellite(c.standard)) {
        const Band band = Band(m_settings.i("band"));
        c.bandwidthHz = m_settings.b("bandwidthAuto") && band != Band::Custom
                            ? ChannelPlan::channelBandwidth(band)
                            : m_settings.d("bandwidthMHz") * 1e6;
    }
    const double sr = m_settings.d("symbolRateKs") * 1e3;
    c.dvbs.symbolRate = sr;
    c.dvbs.codeRate = m_settings.i("dvbsRate");
    c.dvbs2.symbolRate = sr;
    c.dvbs2.constellation = m_settings.i("s2Cons");
    c.dvbs2.codeRate = m_settings.i("s2Rate");
    c.dvbs2.shortFrames = m_settings.b("s2Short");
    c.dvbs2.pilots = m_settings.b("s2Pilots");
    c.dvbs2.rollOff = m_settings.i("s2RollOff");
    c.dvbs2.goldCode = m_settings.i("s2Gold");
    c.oversampling = m_settings.i("oversampling") == 2 ? 2 : 1;
    c.dvbt.fft = m_settings.i("dvbtFft");
    c.dvbt.constellation = m_settings.i("dvbtCons");
    c.dvbt.codeRate = m_settings.i("dvbtRate");
    c.dvbt.guard = m_settings.i("dvbtGuard");
    c.dvbt.cellId = m_settings.i("dvbtCellId");
    c.dvbt.includeCellId = c.dvbt.cellId != 0;
    c.dvbt2.fft = m_settings.i("t2Fft");
    c.dvbt2.extended = m_settings.b("t2Extended") && c.dvbt2.fft >= 3;
    c.dvbt2.guard = m_settings.i("t2Guard");
    c.dvbt2.pilot = m_settings.i("t2Pilot");
    c.dvbt2.constellation = m_settings.i("t2Cons");
    c.dvbt2.rotation = m_settings.b("t2Rotation");
    c.dvbt2.codeRate = m_settings.i("t2Rate");
    c.dvbt2.shortFrames = m_settings.b("t2Short");
    c.dvbt2.l1Mod = m_settings.i("t2L1Mod");
    c.dvbt2.dataSymbols = m_settings.i("t2DataSymbols");
    c.dvbt2.fecBlocks = m_settings.i("t2FecBlocks");
    c.dvbt2.tiBlocks = m_settings.i("t2TiBlocks");
    c.dvbt2.highEfficiency = m_settings.b("t2Hem");
    c.dvbt2.version = m_settings.i("t2Version");
    return c;
}

TxConfig AppController::buildTxConfig() const
{
    TxConfig t;
    t.mod = buildModConfig();
    MediaConfig& m = t.media;
    m.source = SourceType(m_settings.i("sourceType"));
    m.videoDevice = m_settings.s("videoDevice").toStdString();
    m.videoInputFormat = m_settings.s("videoInputFormat").toStdString();
    const QStringList cs = m_settings.s("captureSize").split('x');
    if (cs.size() == 2) {
        m.captureWidth = cs[0].toInt();
        m.captureHeight = cs[1].toInt();
    }
    m.captureFps = m_settings.i("captureFps");
    m.audioDevice = m_settings.s("audioDevice").toStdString();
    m.filePath = m_settings.s("filePath").toStdString();
    m.loop = m_settings.b("loop");
    m.tsPath = m_settings.s("tsPath").toStdString();
    m.url = m_settings.s("url").toStdString();
    m.patternTitle = m_settings.s("patternTitle").toStdString();
    m.continuousTone = m_settings.b("continuousTone");
    m.videoCodec = VideoCodec(m_settings.i("videoCodec"));
    const int vf = std::clamp(m_settings.i("videoFormat"), 0, int(std::size(kFormats)) - 1);
    m.width = kFormats[vf].w;
    m.height = kFormats[vf].h;
    m.fpsNum = kFormats[vf].fps;
    m.fpsDen = 1;
    m.sdWide = kFormats[vf].wide;
    m.videoBitrate = m_settings.i("videoBitrateKbps") * 1000;
    m.preset = m_settings.s("preset").toStdString();
    m.audioCodec = AudioCodec(m_settings.i("audioCodec"));
    m.audioBitrate = m_settings.i("audioBitrateKbps") * 1000;
    m.audioLanguage = m_settings.s("audioLanguage").toStdString();
    m.muxrate = m_tsBitrate;

    ServiceInfo& si = m.service;
    si.serviceName = m_settings.s("serviceName").toStdString();
    si.providerName = m_settings.s("providerName").toStdString();
    si.networkName = m_settings.s("networkName").toStdString();
    si.eventName = m_settings.s("eventName").toStdString();
    si.language = m.audioLanguage;
    si.serviceId = uint16_t(m_settings.i("serviceId"));
    si.lcn = uint16_t(m_settings.i("lcn"));
    si.originalNetworkId = uint16_t(m_settings.i("onid"));
    si.transportStreamId = uint16_t(m_settings.i("tsid"));
    si.networkId = uint16_t(m_settings.i("networkId"));
    const bool hd = m.width >= 1280;
    switch (m.videoCodec) {
    case VideoCodec::Mpeg2:
        si.serviceType = hd ? 0x11 : 0x01;
        break;
    case VideoCodec::H264:
        si.serviceType = hd ? 0x19 : 0x16;
        break;
    case VideoCodec::Hevc:
        si.serviceType = 0x1F;
        break;
    }
    si.t2 = t.mod.standard == Standard::DvbT2;
    si.satellite = isSatellite(t.mod.standard);
    si.s2 = t.mod.standard == Standard::DvbS2;
    if (si.satellite) {
        const double down = m_settings.d("satFreqMHz") + std::max(0.0, m_settings.d("lnbLoMHz"));
        si.satFrequencyKHz = uint32_t(std::llround(down * 1e3));
        si.orbitalPosition = uint16_t(std::clamp(std::lround(m_settings.d("orbitalPosition") * 10),
                                                 0L, 1800L));
        si.orbitalEast = m_settings.b("orbitalEast");
        si.polarization = std::clamp(m_settings.i("satPolarization"), 0, 3);
        si.symbolRate = uint32_t(std::llround(m_settings.d("symbolRateKs") * 1e3));
        si.satRollOff = t.mod.dvbs2.rollOff;
        // descriptor codes
        static const int sFec[5] = { 1, 2, 3, 4, 5 };                         // 1/2 .. 7/8
        static const int s2Fec[11] = { 0, 0, 0, 1, 7, 2, 3, 8, 4, 6, 9 };     // 1/4 .. 9/10
        if (si.s2) {
            si.satFecInner = s2Fec[std::clamp(t.mod.dvbs2.codeRate, 0, 10)];
            static const int mt[4] = { 1, 2, 0, 0 }; // QPSK, 8PSK, APSK: auto
            si.satModulationType = mt[std::clamp(t.mod.dvbs2.constellation, 0, 3)];
        } else {
            si.satFecInner = sFec[std::clamp(t.mod.dvbs.codeRate, 0, 4)];
            si.satModulationType = 1;
        }
    }
    const Band band = Band(m_settings.i("band"));
    si.frequencyHz = uint32_t(std::llround(
        band == Band::Custom ? m_settings.d("customFrequencyMHz") * 1e6
                             : ChannelPlan::centreFrequency(band, m_settings.i("channel"))));
    si.bandwidthHz = t.mod.bandwidthHz;
    si.dvbtConstellation = t.mod.dvbt.constellation;
    si.dvbtCodeRate = t.mod.dvbt.codeRate;
    si.dvbtGuard = t.mod.dvbt.guard;
    si.dvbtMode = t.mod.dvbt.fft;
    si.t2Fft = t.mod.dvbt2.fft;
    si.t2Guard = t.mod.dvbt2.guard;
    si.cellId = uint16_t(t.mod.dvbt.cellId);
    if (si.t2)
        si.cellId = 0;
    // local time offset for the TOT
    const QDateTime now = QDateTime::currentDateTime();
    const QTimeZone tz = QTimeZone::systemTimeZone();
    si.utcOffsetMinutes = tz.offsetFromUtc(now) / 60;
    const QTimeZone::OffsetData next = tz.nextTransition(now);
    if (next.atUtc.isValid()) {
        si.nextOffsetChangeUtc = next.atUtc.toSecsSinceEpoch();
        si.nextUtcOffsetMinutes = next.offsetFromUtc / 60;
    } else {
        si.nextOffsetChangeUtc = 0;
        si.nextUtcOffsetMinutes = si.utcOffsetMinutes;
    }
    si.countryCode = "FRA";

    t.output = OutputMode(m_settings.i("outputMode"));
    t.hackrfSerial = m_settings.s("hackrfSerial").toStdString();
    t.frequencyHz = uint64_t(std::llround(frequencyHz()));
    t.txGainDb = std::clamp(m_settings.i("txGain"), 0, 47);
    t.ampEnabled = m_settings.b("ampEnabled");
    t.backoffDb = isAnalog(t.mod.standard) ? m_settings.d("anaBackoffDb") : m_settings.d("backoffDb");
    t.iqFilePath = m_settings.s("iqFilePath").toStdString();
    return t;
}

void AppController::recompute()
{
    const ModulatorConfig c = buildModConfig();
    const ModulatorInfo info = computeModulatorInfo(c);
    QVariantMap m;
    m["valid"] = info.valid;
    m["error"] = QString::fromStdString(info.error);
    m["summary"] = QString::fromStdString(info.summary);
    m["tsBitrate"] = info.tsBitrate;
    m["sampleRate"] = info.sampleRate;
    m["occupiedBandwidth"] = info.occupiedBandwidth;
    m["frameMs"] = info.frameDurationMs;
    m["dataSymbols"] = info.dataSymbols;
    m["fecBlocks"] = info.fecBlocks;
    m["tiBlocks"] = info.tiBlocks;
    m["maxFecBlocks"] = info.maxFecBlocks;
    m["maxDataSymbols"] = info.maxDataSymbols;
    m["tsBitrateText"] = formatRate(info.tsBitrate);
    m["symbolRate"] = info.samplesPerSymbol > 0 ? info.baseSampleRate : 0.0;
    m["samplesPerSymbol"] = info.samplesPerSymbol;
    m["rollOff"] = info.rollOff;
    m_tsBitrate = info.valid ? info.tsBitrate : 0.0;
    m_modInfo = m;
    emit modInfoChanged();
}

QVariantList AppController::validPilots() const
{
    QVariantList out;
    for (int p : validT2PilotPatterns(m_settings.i("t2Fft"), m_settings.i("t2Guard")))
        out.push_back(p);
    return out;
}

QVariantList AppController::validGuards() const
{
    QVariantList out;
    for (int g = 0; g < 7; g++)
        if (t2GuardAllowed(m_settings.i("t2Fft"), g))
            out.push_back(g);
    return out;
}

int AppController::videoBitrate() const
{
    if (m_tsBitrate <= 0)
        return 0;
    return MediaPipeline::effectiveVideoBitrate(buildTxConfig().media);
}

int AppController::videoBitrateMax() const
{
    if (m_tsBitrate <= 0)
        return 0;
    return maxVideoBitrate(m_tsBitrate, m_settings.i("audioBitrateKbps") * 1000);
}

QStringList AppController::dvbtPresets() const
{
    QStringList l;
    for (const auto& p : kDvbtPresets)
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

QStringList AppController::sPresets() const
{
    QStringList l;
    for (const auto& p : kSPresets)
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

QStringList AppController::s2Presets() const
{
    QStringList l;
    for (const auto& p : kS2Presets)
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

QVariantList AppController::validS2Rates() const
{
    QVariantList out;
    for (int r = 0; r < 11; r++)
        if (s2ModcodAllowed(m_settings.i("s2Cons"), r, m_settings.b("s2Short")))
            out.push_back(r);
    return out;
}

QStringList AppController::t2Presets() const
{
    QStringList l;
    for (const auto& p : kT2Presets)
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

void AppController::applyPreset(int index)
{
    const int standard = m_settings.i("standard");
    if (standard == 4) {
        if (index < 0 || index >= int(std::size(kAnaPresets)))
            return;
        const AnaPreset& p = kAnaPresets[index];
        m_settings.set("anaSystem", p.system);
        if (p.system == 2) {
            m_settings.set("anaFmDeviationMHz", 8.0);
            m_settings.set("anaFmSubcarrierMHz", 6.5);
        }
        m_settings.set("anaNicam", p.nicam);
        m_settings.set("anaTeletext", p.teletext);
        m_settings.set("anaWss", p.wss);
        m_settings.set("anaColour", true);
        return;
    }
    if (standard == 2 || standard == 3) {
        const SatPreset* list = standard == 2 ? kSPresets : kS2Presets;
        const int count = standard == 2 ? int(std::size(kSPresets)) : int(std::size(kS2Presets));
        if (index < 0 || index >= count)
            return;
        const SatPreset& p = list[index];
        m_settings.set("symbolRateKs", p.symbolRateKs);
        if (standard == 2) {
            m_settings.set("dvbsRate", p.rate);
        } else {
            m_settings.set("s2Short", p.shortFrames);
            m_settings.set("s2Cons", p.cons);
            m_settings.set("s2Rate", p.rate);
            m_settings.set("s2Pilots", p.pilots);
        }
        // Low-rate (DATV) presets: make room for the video with a lighter audio track.
        const ModulatorInfo info = computeModulatorInfo(buildModConfig());
        if (info.valid && maxVideoBitrate(info.tsBitrate, m_settings.i("audioBitrateKbps") * 1000) < 250000) {
            static const int lowAudio[] = { 64, 48, 96, 64 };
            const int low = lowAudio[std::clamp(m_settings.i("audioCodec"), 0, 3)];
            if (m_settings.i("audioBitrateKbps") > low)
                m_settings.set("audioBitrateKbps", low);
        }
        return;
    }
    if (standard == 0) {
        if (index < 0 || index >= int(std::size(kDvbtPresets)))
            return;
        const auto& p = kDvbtPresets[index];
        m_settings.set("dvbtFft", p.fft);
        m_settings.set("dvbtCons", p.cons);
        m_settings.set("dvbtRate", p.rate);
        m_settings.set("dvbtGuard", p.guard);
    } else {
        if (index < 0 || index >= int(std::size(kT2Presets)))
            return;
        const auto& p = kT2Presets[index];
        m_settings.set("t2Fft", p.fft);
        m_settings.set("t2Extended", p.ext);
        m_settings.set("t2Guard", p.guard);
        m_settings.set("t2Pilot", p.pilot);
        m_settings.set("t2Cons", p.cons);
        m_settings.set("t2Rate", p.rate);
        m_settings.set("t2L1Mod", p.l1);
        m_settings.set("t2Rotation", true);
        m_settings.set("t2Short", false);
        m_settings.set("t2DataSymbols", 0);
        m_settings.set("t2FecBlocks", 0);
        m_settings.set("t2TiBlocks", 0);
    }
}

QString AppController::formatRate(double bps) const
{
    if (bps >= 1e6)
        return QString("%1 Mbit/s").arg(bps / 1e6, 0, 'f', 3);
    return QString("%1 kbit/s").arg(bps / 1e3, 0, 'f', 1);
}

void AppController::refreshDevices()
{
    m_cameras = Devices::cameras();
    m_audioInputs = Devices::audioInputs();
    if (!m_running)
        m_hackrfs = Devices::hackrfs(&m_hackrfError);
    emit devicesChanged();
}

void AppController::setError(const QString& e)
{
    static const bool debug = qEnvironmentVariableIsSet("TVFORGE_DEBUG");
    if (debug && !e.isEmpty())
        qWarning("error: %s", qPrintable(e));
    m_lastError = e;
    emit lastErrorChanged();
}

void AppController::clearError() { setError(QString()); }

void AppController::start()
{
    if (m_running)
        return;
    clearError();
    recompute();
    if (!m_modInfo.value("valid").toBool()) {
        setError(m_modInfo.value("error").toString());
        return;
    }
    const TxConfig cfg = buildTxConfig();
    if (cfg.media.source == SourceType::File && !QFileInfo::exists(m_settings.s("filePath"))) {
        setError(tr("Choose a video file first."));
        return;
    }
    if (cfg.media.source == SourceType::TsFile && analog()) {
        setError(tr("The TS source is not available in the analogue mode: play the file with the File source."));
        return;
    }
    if (cfg.media.source == SourceType::TsFile && !QFileInfo::exists(m_settings.s("tsPath"))) {
        setError(tr("Choose a .ts file first."));
        return;
    }
    if (cfg.output == OutputMode::HackRf && m_hackrfs.isEmpty()) {
        refreshDevices();
        if (m_hackrfs.isEmpty()) {
#if defined(Q_OS_ANDROID)
            setError(tr("No HackRF found. Plug it in with a USB OTG adapter, then try again."));
#else
            setError(tr("No HackRF found. Check the USB connection and permissions."));
#endif
            return;
        }
    }
    std::string err;
    m_running = true;
    updateCameraPreview(); // the transmission needs the camera
    if (!m_engine.start(cfg, err)) {
        m_running = false;
        updateCameraPreview();
        setError(QString::fromStdString(err));
        return;
    }
    emit runningChanged();
}

void AppController::stop()
{
    if (!m_running)
        return;
    m_engine.stop();
    m_running = false;
    m_spectrum.clear();
    emit spectrumChanged();
    emit runningChanged();
    poll();
    // a little later: the capture of the transmission is released by the
    // event loop
    QTimer::singleShot(300, this, &AppController::updateCameraPreview);
}

QImage AppController::previewImage() const
{
#if defined(TVFORGE_QT_CAPTURE)
    if (!m_running && m_cameraPreview)
        return m_cameraPreview->image();
#endif
    return {};
}

bool AppController::cameraPreviewAvailable()
{
#if defined(TVFORGE_QT_CAPTURE)
    return true;
#else
    return false;
#endif
}

void AppController::setCameraPreview(bool on)
{
    if (on == m_cameraPreviewOn || (on && !cameraPreviewAvailable()))
        return;
    m_cameraPreviewOn = on;
    updateCameraPreview();
    emit previewChanged();
}

QString AppController::cameraPreviewStatus() const
{
#if defined(TVFORGE_QT_CAPTURE)
    if (m_cameraPreview)
        return QString::fromStdString(m_cameraPreview->status());
#endif
    return {};
}

// Starts, restarts or stops the camera preview after a change of its switch,
// of the transmission or of the camera settings.
void AppController::updateCameraPreview()
{
#if defined(TVFORGE_QT_CAPTURE)
    if (m_settings.i("sourceType") != int(SourceType::Webcam))
        m_cameraPreviewOn = false;
    m_cameraPreview.reset();
    if (m_cameraPreviewOn && !m_running) {
        m_cameraPreview = std::make_unique<CameraPreview>([this] { emit previewChanged(); });
        m_cameraPreview->start(buildTxConfig().media);
    }
    emit previewChanged();
#endif
}

void AppController::poll()
{
    const TxStats s = m_engine.stats();
    QVariantMap m;
    m["onAir"] = s.onAir;
    m["state"] = QString::fromStdString(m_running ? s.state : std::string("Idle"));
    m["error"] = QString::fromStdString(s.error);
    m["tsFill"] = s.tsFill;
    m["iqFill"] = s.iqFill;
    m["tsUnderflows"] = qulonglong(s.tsUnderflows);
    m["usbUnderruns"] = qulonglong(s.usbUnderruns);
    m["audioGaps"] = qulonglong(s.audioGaps);
    m["modLoad"] = s.modulatorLoad;
    m["clip"] = s.clipRatio;
    m["secondsOnAir"] = s.secondsOnAir;
    m["encFps"] = s.media.encodedFps;
    m["skippedFrames"] = qulonglong(s.media.skippedFrames);
    m["mediaStatus"] = QString::fromStdString(s.media.status);
    m["inputBitrate"] = s.media.inputBitrate;
    m["overload"] = s.media.overload;
    m["videoBitrate"] = s.media.videoBitrate;
    m_stats = m;
    emit statsChanged();

    static const bool debug = qEnvironmentVariableIsSet("TVFORGE_DEBUG");
    static int tick = 0;
    if (debug && m_running && (++tick % 5) == 0)
        qInfo("state=%s mod=%.0f%% ts=%.0f%% iq=%.0f%% fps=%.1f skipped=%llu tsUnder=%llu "
              "usbUnder=%llu audioGaps=%llu",
              s.state.c_str(), s.modulatorLoad * 100, s.tsFill * 100, s.iqFill * 100,
              s.media.encodedFps, (unsigned long long)s.media.skippedFrames,
              (unsigned long long)s.tsUnderflows, (unsigned long long)s.usbUnderruns,
              (unsigned long long)s.audioGaps);

    if (m_running) {
        const auto spec = m_engine.spectrum();
        if (!spec.empty()) {
            QList<qreal> l;
            l.reserve(int(spec.size()));
            for (float v : spec)
                l.push_back(v);
            m_spectrum = l;
            emit spectrumChanged();
        }
        if (s.deviceLost) {
            stop();
            setError(tr("The HackRF stopped streaming (USB disconnected or device error)."));
            return;
        }
        if (!m_engine.running()) {
            const QString e = QString::fromStdString(s.error);
            stop();
            setError(e.isEmpty() ? tr("Transmission stopped unexpectedly.") : e);
        }
    }
}

} // namespace tvforge

namespace tvforge {

bool AppController::mobile()
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    return true;
#else
    static const bool forced = qEnvironmentVariableIntValue("TVFORGE_MOBILE") != 0;
    return forced;
#endif
}

void AppController::trackSafeArea(QWindow* window)
{
    auto set = [this](const QMargins& m) {
        if (m != m_safeArea) {
            m_safeArea = m;
            emit safeAreaChanged();
        }
    };
    if (qEnvironmentVariableIsSet("TVFORGE_SAFE_TOP")) { // screenshots of the phone layout
        set(QMargins(0, qEnvironmentVariableIntValue("TVFORGE_SAFE_TOP"), 0, 0));
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (window && mobile()) {
        connect(window, &QWindow::safeAreaMarginsChanged, this, set);
        set(window->safeAreaMargins());
    }
#else
    Q_UNUSED(window)
#endif
}

QString AppController::platformName()
{
#if defined(Q_OS_ANDROID)
    return QStringLiteral("android");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QString AppController::displayName(const QString& path) const
{
    if (path.isEmpty())
        return {};
    if (path.startsWith(QLatin1String("content:"))) {
        // content://authority/tree/...%2Fname.ts -> name.ts
        const QString decoded = QUrl::fromPercentEncoding(path.toUtf8());
        const int slash = std::max(decoded.lastIndexOf('/'), decoded.lastIndexOf(':'));
        return slash >= 0 ? decoded.mid(slash + 1) : decoded;
    }
    return QFileInfo(path).fileName();
}

} // namespace tvforge
