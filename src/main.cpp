// SPDX-License-Identifier: GPL-3.0-or-later
//
// TVForge (formerly DVBGen) - DVB-T / T2 / S / S2 and analogue TV test
// transmitter for HackRF.
#include "app/AppController.h"
#include "app/PreviewItem.h"
#include "app/SpectrumItem.h"
#include "media/FfmpegUtil.h"
#if defined(Q_OS_ANDROID)
#include "platform/AndroidPlatform.h"
#endif

#include <QGuiApplication>
#include <QIcon>
#include <QMouseEvent>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

using namespace tvforge;

static void applyDarkPalette()
{
    QPalette p;
    const QColor window(26, 30, 36), base(18, 21, 26), text(230, 232, 235), dim(139, 146, 158);
    const QColor accent(79, 195, 247);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, window);
    p.setColor(QPalette::ToolTipBase, base);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, dim);
    p.setColor(QPalette::Button, QColor(38, 43, 51));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, QColor(10, 12, 16));
    p.setColor(QPalette::Light, QColor(60, 66, 78));
    p.setColor(QPalette::Midlight, QColor(48, 54, 64));
    p.setColor(QPalette::Mid, QColor(34, 38, 46));
    p.setColor(QPalette::Dark, QColor(14, 16, 20));
    p.setColor(QPalette::Shadow, Qt::black);
    p.setColor(QPalette::Disabled, QPalette::Text, dim.darker(130));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, dim.darker(130));
    p.setColor(QPalette::Disabled, QPalette::WindowText, dim.darker(130));
    QGuiApplication::setPalette(p);
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("TVForge");
    QGuiApplication::setApplicationName("TVForge");
    QGuiApplication::setApplicationVersion(TVFORGE_VERSION);
    QGuiApplication::setDesktopFileName("tvforge");
    QGuiApplication::setWindowIcon(QIcon(":/TVForge/assets/tvforge-256.png"));
#if defined(Q_OS_ANDROID)
    android::setupEnvironment();
#endif

    avdevice_register_all();
    av_log_set_level(qEnvironmentVariableIsSet("TVFORGE_DEBUG") ? AV_LOG_INFO : AV_LOG_QUIET);

    if (AppController::mobile()) {
        QQuickStyle::setStyle("TVForgeTouch"); // qrc:/TVForgeTouch: large controls for fingers
        QQuickStyle::setFallbackStyle("Fusion");
    } else {
        QQuickStyle::setStyle("Fusion");
    }
    applyDarkPalette();

    AppController controller;
    qmlRegisterSingletonInstance("TVForge.Backend", 1, 0, "App", &controller);
    qmlRegisterType<SpectrumItem>("TVForge.Backend", 1, 0, "SpectrumView");
    qmlRegisterType<PreviewItem>("TVForge.Backend", 1, 0, "PreviewView");

    QQmlApplicationEngine engine;
    engine.addImportPath("qrc:/");
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl("qrc:/TVForge/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    controller.trackSafeArea(qobject_cast<QWindow*>(engine.rootObjects().value(0)));
    // Developer hooks used for automated checks (no effect in normal use):
    //   TVFORGE_SCREENSHOT=file.png  save the window after TVFORGE_SCREENSHOT_DELAY ms and quit
    //   TVFORGE_AUTOSTART=seconds    start the transmission, stop and quit after N seconds
    //   TVFORGE_WINDOW=412x900       window size
    //   TVFORGE_CLICK=x,y[;x,y...]   click there, one point every 300 ms after 700 ms
    //   TVFORGE_MOBILE=1             phone layout on a computer
    //   TVFORGE_AMATEUR_PRESET=n     load DATV / ATV preset n first
    if (qEnvironmentVariableIsSet("TVFORGE_AMATEUR_PRESET"))
        controller.applyAmateurPreset(qEnvironmentVariableIntValue("TVFORGE_AMATEUR_PRESET"));
    if (auto* w = qobject_cast<QWindow*>(engine.rootObjects().value(0)); w && qEnvironmentVariableIsSet("TVFORGE_WINDOW")) {
        const QStringList size = qEnvironmentVariable("TVFORGE_WINDOW").split('x');
        w->resize(size.value(0).toInt(), size.value(1).toInt());
    }
    if (qEnvironmentVariableIsSet("TVFORGE_CLICK")) {
        int when = 700;
        for (const QString& pt : qEnvironmentVariable("TVFORGE_CLICK").split(';')) {
            const QPointF pos(pt.section(',', 0, 0).toDouble(), pt.section(',', 1, 1).toDouble());
            QTimer::singleShot(when, &app, [&engine, pos] {
                QObject* w = engine.rootObjects().value(0);
                QMouseEvent press(QEvent::MouseButtonPress, pos, pos, pos, Qt::LeftButton, Qt::LeftButton, {});
                QCoreApplication::sendEvent(w, &press);
                QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, pos, Qt::LeftButton, Qt::NoButton, {});
                QCoreApplication::sendEvent(w, &release);
            });
            when += 300;
        }
    }
    const QByteArray shot = qgetenv("TVFORGE_SCREENSHOT");
    const int autostart = qEnvironmentVariableIntValue("TVFORGE_AUTOSTART");
    if (autostart > 0) {
        QTimer::singleShot(500, &controller, [&controller] { controller.start(); });
        QTimer::singleShot(500 + autostart * 1000, &app, [&controller] {
            controller.stop();
            if (qEnvironmentVariableIsEmpty("TVFORGE_SCREENSHOT"))
                QCoreApplication::quit();
        });
    }
    if (!shot.isEmpty()) {
        const int delay = qEnvironmentVariableIsSet("TVFORGE_SCREENSHOT_DELAY")
                              ? qEnvironmentVariableIntValue("TVFORGE_SCREENSHOT_DELAY")
                              : 1500;
        QTimer::singleShot(delay, &app, [&engine, shot] {
            if (auto* w = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0)))
                w->grabWindow().save(QString::fromLocal8Bit(shot));
            QCoreApplication::quit();
        });
    }
    const int rc = app.exec();
    controller.stop();
    return rc;
}
