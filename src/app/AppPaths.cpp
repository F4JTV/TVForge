// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace tvforge {

namespace {

QString appDir() { return QCoreApplication::applicationDirPath(); }

// DVBGen 1.x stored the same keys under organisation/application "DVBGen".
// Values that still hold the old default names are renamed.
void importDvbgenSettings(QSettings& to)
{
    QSettings from("DVBGen", "DVBGen");
    const QStringList keys = from.allKeys();
    if (keys.isEmpty())
        return;
    static const char* const renamed[] = { "patternTitle", "serviceName", "providerName",
                                           "networkName", "eventName" };
    for (const QString& k : keys) {
        QVariant v = from.value(k);
        for (const char* r : renamed) {
            if (k == QLatin1String(r) && v.toString().contains(QLatin1String("DVBGen")))
                v = v.toString().replace(QLatin1String("DVBGen"), QLatin1String("TVForge"));
        }
        if (k == QLatin1String("iqFilePath") && v.toString().endsWith(QLatin1String("dvbgen.cs8"))) {
            QString p = v.toString();
            p.chop(int(sizeof("dvbgen.cs8")) - 1);
            v = p + QLatin1String("tvforge.cs8");
        }
        to.setValue(k, v);
    }
    to.sync();
}

} // namespace

bool AppPaths::portable()
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    return false;
#else
    static const bool p = QFileInfo::exists(appDir() + "/portable.txt") ||
                          QFileInfo::exists(appDir() + "/TVForge.ini");
    return p;
#endif
}

std::unique_ptr<QSettings> AppPaths::settings()
{
    std::unique_ptr<QSettings> st;
    if (portable())
        st = std::make_unique<QSettings>(appDir() + "/TVForge.ini", QSettings::IniFormat);
    else
        st = std::make_unique<QSettings>();
    static bool checked = false;
    if (!checked) {
        checked = true;
        if (!portable() && st->allKeys().isEmpty())
            importDvbgenSettings(*st);
    }
    return st;
}

QString AppPaths::dataDir()
{
    QString d = portable() ? appDir() + "/data"
                           : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (d.isEmpty())
        d = QDir::tempPath() + "/TVForge";
    QDir().mkpath(d);
    return d;
}

QString AppPaths::recordingsDir()
{
#if defined(Q_OS_ANDROID)
    // app-specific external storage: writable without any permission and
    // reachable from a PC over USB (Android/data/org.tvforge.app/files/Movies)
    const QString d = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (!d.isEmpty())
        QDir().mkpath(d);
    return d.isEmpty() ? QDir::homePath() : d;
#else
    if (portable())
        return dataDir();
    const QString v = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    return v.isEmpty() ? QDir::homePath() : v;
#endif
}

} // namespace tvforge
