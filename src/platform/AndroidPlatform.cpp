// SPDX-License-Identifier: GPL-3.0-or-later
#include "AndroidPlatform.h"

#include <QCoreApplication>
#include <QFile>
#include <QtCore/qcoreapplication_platform.h>
#include <QDir>
#include <QJniEnvironment>
#include <QJniObject>
#include <QStandardPaths>

namespace tvforge::android {

namespace {
constexpr const char* kClass = "org/tvforge/app/TVForgeNative";

QJniObject context()
{
    // QAndroidApplication::context() returns a jobject before Qt 6.7 and a
    // QJniObject afterwards: both construct a QJniObject
    return QJniObject(QNativeInterface::QAndroidApplication::context());
}

void clearException()
{
    QJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
}
} // namespace

int openContentFd(const std::string& uri, const char* mode)
{
    const QJniObject juri = QJniObject::fromString(QString::fromStdString(uri));
    const QJniObject jmode = QJniObject::fromString(QString::fromLatin1(mode));
    const jint fd = QJniObject::callStaticMethod<jint>(
        kClass, "openContent", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)I",
        context().object(), juri.object<jstring>(), jmode.object<jstring>());
    clearException();
    return int(fd);
}

std::vector<UsbHackRf> listHackRfs()
{
    std::vector<UsbHackRf> out;
    const QJniObject list = QJniObject::callStaticObjectMethod(
        kClass, "listHackRf", "(Landroid/content/Context;)Ljava/lang/String;", context().object());
    clearException();
    if (!list.isValid())
        return out;
    // one "name<TAB>product" line per device
    for (const QString& line : list.toString().split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = line.split('\t');
        UsbHackRf d;
        d.name = f.value(0).toStdString();
        d.product = f.value(1).toStdString();
        out.push_back(d);
    }
    return out;
}

int openHackRf()
{
    const jint fd = QJniObject::callStaticMethod<jint>(kClass, "openHackRf",
                                                       "(Landroid/content/Context;)I", context().object());
    clearException();
    return int(fd);
}

void closeHackRf()
{
    QJniObject::callStaticMethod<void>(kClass, "closeHackRf", "()V");
    clearException();
}

void keepScreenOn(bool on)
{
    QJniObject::callStaticMethod<void>(kClass, "keepScreenOn", "(Landroid/content/Context;Z)V",
                                       context().object(), jboolean(on));
    clearException();
}

void setupEnvironment()
{
    QString tmp = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (tmp.isEmpty())
        tmp = QDir::tempPath();
    QDir().mkpath(tmp);
    qputenv("TMPDIR", QFile::encodeName(tmp));
}

} // namespace tvforge::android
