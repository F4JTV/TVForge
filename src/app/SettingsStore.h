// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQmlPropertyMap>
#include <QTimer>
#include <QVariantMap>

namespace tvforge {

// Persistent key/value settings exposed to QML as plain properties
// (App.settings.txGain = 10). Values are saved with QSettings
// (see AppPaths for the location and the portable mode).
class SettingsStore : public QQmlPropertyMap
{
    Q_OBJECT
public:
    explicit SettingsStore(QObject* parent = nullptr);
    static QVariantMap defaults();

    int i(const QString& k) const { return value(k).toInt(); }
    double d(const QString& k) const { return value(k).toDouble(); }
    bool b(const QString& k) const { return value(k).toBool(); }
    QString s(const QString& k) const { return value(k).toString(); }
    void set(const QString& k, const QVariant& v);
    Q_INVOKABLE void resetToDefaults();

signals:
    void changed(const QString& key);

protected:
    QVariant updateValue(const QString& key, const QVariant& input) override;

private:
    void scheduleSave();
    void save();
    QTimer m_saveTimer;
};

} // namespace tvforge
