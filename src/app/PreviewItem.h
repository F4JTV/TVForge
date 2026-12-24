// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../media/PreviewPicture.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

#include <deque>

namespace tvforge {

class AppController;

// Shows the pictures being transmitted, or the camera before transmitting.
//
// The encoder works in bursts: it waits for room in the transport stream
// buffer, which the modulator empties one frame at a time (a quarter of a
// second in DVB-T2). The pictures are therefore queued and shown on a steady
// clock, a little behind the encoder. The delay follows the bursts: it grows
// when a picture arrives too late and shrinks when all arrive well ahead.
// While the item is not visible the pictures are not even computed.
class PreviewItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QObject* controller READ controller WRITE setController NOTIFY controllerChanged)
public:
    explicit PreviewItem(QQuickItem* parent = nullptr);
    ~PreviewItem() override;

    QObject* controller() const;
    void setController(QObject* c);

signals:
    void controllerChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;

private:
    void updateState();
    void tick();
    void show(const QImage& image);

    QPointer<AppController> m_controller;
    QTimer m_timer;
    QElapsedTimer m_clock;
    std::deque<PreviewPicture> m_queue;
    bool m_synced = false;
    double m_offset = 0.0;      // programme time - clock
    double m_minHeadroom = 0.0; // smallest advance of the pictures over the clock...
    double m_headroomStart = 0.0; // ... since this time
    double m_excess = 0.0; // delay to win back
    double m_lastTick = 0.0;
    QImage m_image;
    bool m_imageChanged = false;
    // TVFORGE_DEBUG statistics
    double m_statStart = 0.0, m_lastShown = 0.0, m_maxGap = 0.0;
    int m_shown = 0;
};

} // namespace tvforge
