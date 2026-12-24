// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QVariantList>

namespace tvforge {

struct Devices {
    // [{ path, name }] cameras: V4L2 nodes (Linux), DirectShow names
    // (Windows), Qt Multimedia ids (Android)
    static QVariantList cameras();
    // [{ id, name }] microphones: PulseAudio sources (Linux), DirectShow
    // (Windows), Qt Multimedia (Android), plus "none" and "default"
    static QVariantList audioInputs();
    // [{ serial, name }]
    static QVariantList hackrfs(QString* error = nullptr);
};

} // namespace tvforge
