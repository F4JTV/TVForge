// SPDX-License-Identifier: GPL-3.0-or-later
#include "Devices.h"
#include "../hackrf/HackRfSink.h"
#include "../media/FfmpegUtil.h"

#include <QDir>
#include <QVariantMap>

#if defined(TVFORGE_QT_CAPTURE)
#include "../media/QtCapture.h"
#elif defined(__linux__)
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstring>

namespace tvforge {

QVariantList Devices::cameras()
{
#if defined(TVFORGE_QT_CAPTURE)
    return QtCaptureDevices::cameras();
#elif defined(_WIN32)
    QVariantList out;
    for (const auto& [name, description] : dshowDevices(AVMEDIA_TYPE_VIDEO)) {
        QVariantMap m;
        m["path"] = QString::fromStdString(name);
        m["name"] = QString::fromStdString(description);
        out.push_back(m);
    }
    return out;
#elif defined(__linux__)
    QVariantList out;
    QDir dev("/dev");
    QStringList nodes = dev.entryList(QStringList() << "video*", QDir::System | QDir::Files);
    std::sort(nodes.begin(), nodes.end(), [](const QString& a, const QString& b) {
        return a.mid(5).toInt() < b.mid(5).toInt();
    });
    for (const QString& n : nodes) {
        const QString path = "/dev/" + n;
        const int fd = ::open(path.toLocal8Bit().constData(), O_RDWR | O_NONBLOCK);
        if (fd < 0)
            continue;
        v4l2_capability cap;
        std::memset(&cap, 0, sizeof(cap));
        if (::ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
            const uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps
                                                                             : cap.capabilities;
            if (caps & V4L2_CAP_VIDEO_CAPTURE) {
                QVariantMap m;
                m["path"] = path;
                m["name"] = QString("%1 (%2)")
                                .arg(QString::fromLocal8Bit(reinterpret_cast<const char*>(cap.card)))
                                .arg(path);
                out.push_back(m);
            }
        }
        ::close(fd);
    }
    return out;
#else
    return {};
#endif
}

QVariantList Devices::audioInputs()
{
#if defined(TVFORGE_QT_CAPTURE)
    return QtCaptureDevices::audioInputs();
#else
    QVariantList out;
    QVariantMap none;
    none["id"] = QString();
    none["name"] = QObject::tr("No audio (silence)");
    out.push_back(none);
    QVariantMap def;
    def["id"] = QString("default");
    def["name"] = QObject::tr("Default input");
    out.push_back(def);
#if defined(_WIN32)
    for (const auto& [name, description] : dshowDevices(AVMEDIA_TYPE_AUDIO)) {
        QVariantMap m;
        m["id"] = QString::fromStdString(name);
        m["name"] = QString::fromStdString(description);
        out.push_back(m);
    }
    return out;
#endif
    const AVInputFormat* pulse = av_find_input_format("pulse");
    if (pulse) {
        AVDeviceInfoList* list = nullptr;
        if (avdevice_list_input_sources(pulse, nullptr, nullptr, &list) >= 0 && list) {
            for (int i = 0; i < list->nb_devices; i++) {
                const AVDeviceInfo* d = list->devices[i];
                if (!d->device_name)
                    continue;
                const QString id = QString::fromUtf8(d->device_name);
                if (id.endsWith(".monitor"))
                    continue; // output monitors are not microphones
                QVariantMap m;
                m["id"] = id;
                m["name"] = d->device_description ? QString::fromUtf8(d->device_description) : id;
                out.push_back(m);
            }
            avdevice_free_list_devices(&list);
        }
    }
    return out;
#endif
}

QVariantList Devices::hackrfs(QString* error)
{
    QVariantList out;
    std::string err;
    const auto list = HackRfSink::listDevices(&err);
    if (error)
        *error = QString::fromStdString(err);
    for (const auto& d : list) {
        QVariantMap m;
        m["serial"] = QString::fromStdString(d.serial);
        QString s = QString::fromStdString(d.serial);
        while (s.startsWith('0') && s.size() > 8)
            s.remove(0, 1);
        m["name"] = QString("%1  %2").arg(QString::fromStdString(d.board), s);
        out.push_back(m);
    }
    return out;
}

} // namespace tvforge
