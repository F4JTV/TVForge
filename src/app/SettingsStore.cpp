// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsStore.h"
#include "AppPaths.h"

#include <QDir>
#include <QSettings>

namespace tvforge {

QVariantMap SettingsStore::defaults()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QString camera = "/dev/video0";
#else
    const QString camera; // first camera found (DirectShow name / Android camera id)
#endif
    return {
        // source
        { "sourceType", 3 },
        { "videoDevice", camera },
        { "videoInputFormat", "" },
        { "captureSize", "1280x720" },
        { "captureFps", 30 },
        { "audioDevice", "default" },
        { "filePath", "" },
        { "loop", true },
        { "tsPath", "" },
        { "url", "udp://@:1234" },
        { "patternTitle", "TVForge" },
        { "continuousTone", false },
        // encoding
        { "videoCodec", 1 },
        { "videoFormat", 2 },
        { "videoBitrateKbps", 0 },
        { "preset", "veryfast" },
        { "audioCodec", 0 },
        { "audioBitrateKbps", 192 },
        { "audioLanguage", "fra" },
        // service
        { "serviceName", "TVForge Test" },
        { "providerName", "TVForge" },
        { "networkName", "TVForge" },
        { "eventName", "TVForge test transmission" },
        { "serviceId", 1 },
        { "lcn", 1 },
        { "onid", 0x20FA },
        { "tsid", 1 },
        { "networkId", 0x20FA },
        // modulation
        { "standard", 0 },
        { "dvbtFft", 1 },
        { "dvbtCons", 2 },
        { "dvbtRate", 1 },
        { "dvbtGuard", 0 },
        { "dvbtCellId", 0 },
        { "t2Fft", 5 },
        { "t2Extended", true },
        { "t2Guard", 0 },
        { "t2Pilot", 6 },
        { "t2Cons", 3 },
        { "t2Rotation", true },
        { "t2Rate", 2 },
        { "t2Short", false },
        { "t2L1Mod", 3 },
        { "t2DataSymbols", 0 },
        { "t2FecBlocks", 0 },
        { "t2TiBlocks", 0 },
        { "t2Hem", false },
        { "t2Version", 0 },
        { "symbolRateKs", 5000.0 }, // DVB-S / DVB-S2 symbol rate, kS/s
        { "dvbsRate", 2 },
        { "s2Cons", 1 },
        { "s2Rate", 5 },
        { "s2Short", false },
        { "s2Pilots", true },
        { "s2RollOff", 0 },
        { "s2Gold", 0 },
        { "expert", false },
        { "mobileTab", 0 },          // phone layout: last page shown
        // RF
        { "band", 1 },
        { "channel", 21 },
        { "customFrequencyMHz", 474.0 },
        { "fineOffsetKHz", 0.0 },
        { "anaSystem", 0 },          // analogue: 0 = PAL B/G, 1 = SECAM L, 2 = FM-ATV
        { "anaBand", 2 },            // 0 = VHF I, 1 = VHF III, 2 = UHF, 3 = custom
        { "anaChannel", 0 },         // index in the band's channel list
        { "anaCustomMHz", 471.25 },  // custom vision carrier frequency
        { "anaInverted", false },    // custom frequency: System L' (inverted)
        { "anaColour", true },
        { "anaNicam", true },
        { "anaTeletext", true },
        { "anaWss", true },
        { "anaWide", false },        // 16:9 anamorphic picture
        { "anaBackoffDb", 0.0 },     // analogue: back-off from the peak level
        { "anaFmDeviationMHz", 8.0 }, // FM-ATV: MHz per volt at the pre-emphasis cross-over
        { "anaFmSubcarrierMHz", 6.5 }, // FM-ATV: sound subcarrier
        { "satFreqMHz", 1250.0 },   // satellite: transmitted (L-band IF) frequency
        { "lnbLoMHz", 9750.0 },     // receiver LNB LO, for the NIT (0 = none)
        { "satPolarization", 0 },
        { "orbitalPosition", 19.2 },
        { "orbitalEast", true },
        { "bandwidthAuto", true },
        { "bandwidthMHz", 8.0 },
        { "oversampling", 1 },
        { "txGain", 0 },
        { "ampEnabled", false },
        { "backoffDb", 12.0 },
        { "hackrfSerial", "" },
        { "outputMode", 0 },
        { "iqFilePath", QDir(AppPaths::recordingsDir()).filePath("tvforge.cs8") },
    };
}

SettingsStore::SettingsStore(QObject* parent) : QQmlPropertyMap(this, parent)
{
    const auto st = AppPaths::settings();
    const QVariantMap def = defaults();
    for (auto it = def.constBegin(); it != def.constEnd(); ++it) {
        QVariant v = st->value(it.key(), it.value());
        // keep the type of the default (QSettings returns strings for ini files)
        if (v.metaType() != it.value().metaType() && v.canConvert(it.value().metaType()))
            v.convert(it.value().metaType());
        insert(it.key(), v);
    }
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &SettingsStore::save);
    connect(this, &QQmlPropertyMap::valueChanged, this, [this](const QString& key, const QVariant&) {
        scheduleSave();
        emit changed(key);
    });
}

void SettingsStore::set(const QString& k, const QVariant& v)
{
    if (value(k) == v)
        return;
    insert(k, v);
    scheduleSave();
    emit changed(k);
}

void SettingsStore::resetToDefaults()
{
    const QVariantMap def = defaults();
    for (auto it = def.constBegin(); it != def.constEnd(); ++it)
        set(it.key(), it.value());
}

QVariant SettingsStore::updateValue(const QString& key, const QVariant& input)
{
    const QVariant cur = value(key);
    QVariant v = input;
    if (cur.isValid() && v.metaType() != cur.metaType() && v.canConvert(cur.metaType()))
        v.convert(cur.metaType());
    return v;
}

void SettingsStore::scheduleSave() { m_saveTimer.start(); }

void SettingsStore::save()
{
    const auto st = AppPaths::settings();
    for (const QString& k : keys())
        st->setValue(k, value(k));
}

} // namespace tvforge
