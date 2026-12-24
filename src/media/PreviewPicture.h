// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>

namespace tvforge {

// Small picture for the preview, with its place in the programme.
struct PreviewPicture {
    QImage image;
    double time = 0.0; // seconds
};

} // namespace tvforge
