// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../core/TxEngine.h"
#include "SettingsStore.h"

#include <QList>
#include <QMargins>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QWindow>

#include <memory>

namespace tvforge {

class CameraPreview;

class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject* settings READ settingsObject CONSTANT)
    Q_PROPERTY(QVariantMap modInfo READ modInfo NOTIFY modInfoChanged)
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY statsChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool onAir READ onAir NOTIFY statsChanged)
    Q_PROPERTY(QList<qreal> spectrum READ spectrum NOTIFY spectrumChanged)
    // camera shown while nothing is transmitted (Qt Multimedia capture only)
    Q_PROPERTY(bool cameraPreviewAvailable READ cameraPreviewAvailable CONSTANT)
    Q_PROPERTY(bool cameraPreview READ cameraPreview WRITE setCameraPreview NOTIFY previewChanged)
    Q_PROPERTY(QString cameraPreviewStatus READ cameraPreviewStatus NOTIFY previewChanged)
    Q_PROPERTY(QVariantList hackrfDevices READ hackrfDevices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList cameras READ cameras NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList audioInputs READ audioInputs NOTIFY devicesChanged)
    Q_PROPERTY(QString hackrfError READ hackrfError NOTIFY devicesChanged)
    Q_PROPERTY(double frequencyHz READ frequencyHz NOTIFY modInfoChanged)
    Q_PROPERTY(double bandwidthHz READ bandwidthHz NOTIFY modInfoChanged)
    Q_PROPERTY(QVariantList validPilots READ validPilots NOTIFY modInfoChanged)
    Q_PROPERTY(QVariantList validGuards READ validGuards NOTIFY modInfoChanged)
    Q_PROPERTY(int videoBitrate READ videoBitrate NOTIFY modInfoChanged)
    Q_PROPERTY(int videoBitrateMax READ videoBitrateMax NOTIFY modInfoChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QStringList dvbtPresets READ dvbtPresets CONSTANT)
    Q_PROPERTY(QStringList t2Presets READ t2Presets CONSTANT)
    Q_PROPERTY(QStringList sPresets READ sPresets CONSTANT)
    Q_PROPERTY(QStringList s2Presets READ s2Presets CONSTANT)
    Q_PROPERTY(QVariantList validS2Rates READ validS2Rates NOTIFY modInfoChanged)
    Q_PROPERTY(bool satellite READ satellite NOTIFY modInfoChanged)
    Q_PROPERTY(bool analog READ analog NOTIFY modInfoChanged)
    // phone / tablet layout (Android, or TVFORGE_MOBILE=1 for tests)
    Q_PROPERTY(bool mobile READ mobile CONSTANT)
    Q_PROPERTY(QString platformName READ platformName CONSTANT)
    // parts of the window covered by a camera cutout or by system bars
    Q_PROPERTY(int safeTop READ safeTop NOTIFY safeAreaChanged)
    Q_PROPERTY(int safeLeft READ safeLeft NOTIFY safeAreaChanged)
    Q_PROPERTY(int safeRight READ safeRight NOTIFY safeAreaChanged)
    Q_PROPERTY(QStringList anaPresets READ anaPresets CONSTANT)
    Q_PROPERTY(QStringList amateurPresets READ amateurPresets CONSTANT)
    Q_PROPERTY(QStringList analogChannelNames READ analogChannelNames NOTIFY modInfoChanged)
    Q_PROPERTY(QVariantMap analogCarriers READ analogCarriers NOTIFY modInfoChanged)
    Q_PROPERTY(QString version READ version CONSTANT)

public:
    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    QObject* settingsObject() { return &m_settings; }
    SettingsStore& settings() { return m_settings; }
    QVariantMap modInfo() const { return m_modInfo; }
    QVariantMap stats() const { return m_stats; }
    bool running() const { return m_running; }
    bool onAir() const { return m_stats.value("onAir").toBool(); }
    QList<qreal> spectrum() const { return m_spectrum; }
    static bool cameraPreviewAvailable();
    bool cameraPreview() const { return m_cameraPreviewOn; }
    void setCameraPreview(bool on);
    QString cameraPreviewStatus() const;
    QVariantList hackrfDevices() const { return m_hackrfs; }
    QVariantList cameras() const { return m_cameras; }
    QVariantList audioInputs() const { return m_audioInputs; }
    QString hackrfError() const { return m_hackrfError; }
    double frequencyHz() const;
    double bandwidthHz() const;
    QVariantList validPilots() const;
    QVariantList validGuards() const;
    int videoBitrate() const;
    int videoBitrateMax() const;
    QString lastError() const { return m_lastError; }
    QStringList dvbtPresets() const;
    QStringList t2Presets() const;
    QStringList sPresets() const;
    QStringList s2Presets() const;
    QVariantList validS2Rates() const;
    bool satellite() const
    {
        return m_settings.i("standard") == 2 || m_settings.i("standard") == 3;
    }
    int safeTop() const { return m_safeArea.top(); }
    int safeLeft() const { return m_safeArea.left(); }
    int safeRight() const { return m_safeArea.right(); }
    void trackSafeArea(QWindow* window);
    static bool mobile();
    static QString platformName();
    bool analog() const { return m_settings.i("standard") == 4; }
    QStringList anaPresets() const;
    QStringList amateurPresets() const;
    QStringList analogChannelNames() const;
    // Analogue: channel name, vision / sound / NICAM carrier frequencies (Hz), L'
    QVariantMap analogCarriers() const;
    QString version() const { return QStringLiteral(TVFORGE_VERSION); }

    // Pictures of the preview (PreviewItem): the camera before transmitting,
    // then what is being transmitted
    QImage previewImage() const;
    void setPreviewWanted(bool wanted) { m_engine.setPreviewWanted(wanted); }
    std::vector<PreviewPicture> takePreviews() { return m_engine.takePreviews(); }
    TxConfig buildTxConfig() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void applyPreset(int index);
    // Amateur DATV / ATV: standard, parameters, frequency and encoding
    Q_INVOKABLE void applyAmateurPreset(int index);
    Q_INVOKABLE void clearError();
    // File dialog URL -> path stored in the settings (Android: the
    // content:// URI itself, opened later through the content resolver)
    Q_INVOKABLE QString localPath(const QUrl& url) const
    {
        return url.isLocalFile() || url.scheme().isEmpty() ? url.toLocalFile() : url.toString();
    }
    Q_INVOKABLE QUrl fileUrl(const QString& path) const
    {
        return path.startsWith(QLatin1String("content:")) ? QUrl(path) : QUrl::fromLocalFile(path);
    }
    // File name to show for a stored path or content:// URI
    Q_INVOKABLE QString displayName(const QString& path) const;
    Q_INVOKABLE QString formatRate(double bps) const;

signals:
    void safeAreaChanged();
    void modInfoChanged();
    void statsChanged();
    void runningChanged();
    void spectrumChanged();
    void previewChanged();
    void devicesChanged();
    void lastErrorChanged();

private:
    void onSettingChanged(const QString& key);
    void recompute();
    void poll();
    void setError(const QString& e);
    void updateCameraPreview();
    ModulatorConfig buildModConfig() const;

    SettingsStore m_settings;
    TxEngine m_engine;
    QTimer m_poll;
    QTimer m_recompute;
    QVariantMap m_modInfo;
    QVariantMap m_stats;
    QList<qreal> m_spectrum;
    std::unique_ptr<CameraPreview> m_cameraPreview;
    bool m_cameraPreviewOn = false;
    QMargins m_safeArea;
    bool m_running = false;
    QVariantList m_hackrfs, m_cameras, m_audioInputs;
    QString m_hackrfError;
    QString m_lastError;
    double m_tsBitrate = 0.0;
};

} // namespace tvforge
