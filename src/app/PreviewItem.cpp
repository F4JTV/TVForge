// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreviewItem.h"
#include "AppController.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QSGImageNode>

#include <algorithm>

namespace tvforge {

namespace {
constexpr double kFirstDelay = 0.15; // s, behind the newest picture
constexpr double kMargin = 0.03;
constexpr double kMaxAhead = 1.2; // more than this queued: jump forward
} // namespace

PreviewItem::PreviewItem(QQuickItem* parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    m_clock.start();
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(8);
    connect(&m_timer, &QTimer::timeout, this, &PreviewItem::tick);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &PreviewItem::updateState);
}

PreviewItem::~PreviewItem()
{
    if (m_controller)
        m_controller->setPreviewWanted(false);
}

QObject* PreviewItem::controller() const { return m_controller; }

void PreviewItem::setController(QObject* c)
{
    auto* a = qobject_cast<AppController*>(c);
    if (a == m_controller)
        return;
    if (m_controller)
        disconnect(m_controller, nullptr, this, nullptr);
    m_controller = a;
    if (a) {
        connect(a, &AppController::runningChanged, this, &PreviewItem::updateState);
        connect(a, &AppController::previewChanged, this, [this] { // camera before transmitting
            if (!m_controller->running())
                show(m_controller->previewImage());
        });
    }
    updateState();
    emit controllerChanged();
}

void PreviewItem::itemChange(ItemChange change, const ItemChangeData& data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged || change == ItemSceneChange)
        updateState();
}

void PreviewItem::geometryChange(const QRectF& now, const QRectF& before)
{
    QQuickItem::geometryChange(now, before);
    update();
}

void PreviewItem::updateState()
{
    if (!m_controller)
        return;
    const auto state = QGuiApplication::applicationState();
    const bool shown = isVisible() && window() && state != Qt::ApplicationSuspended && state != Qt::ApplicationHidden;
    const bool play = shown && m_controller->running();
    m_controller->setPreviewWanted(play);
    if (play == m_timer.isActive())
        return;
    m_queue.clear();
    m_synced = false;
    if (play) {
        m_controller->takePreviews(); // left from before
        m_shown = 0;
        m_maxGap = 0.0;
        m_statStart = m_lastShown = m_clock.nsecsElapsed() * 1e-9;
        m_timer.start();
    } else {
        m_timer.stop();
        show(m_controller->running() ? m_image : m_controller->previewImage());
    }
}

void PreviewItem::tick()
{
    const double now = m_clock.nsecsElapsed() * 1e-9;
    for (PreviewPicture& p : m_controller->takePreviews()) {
        if (!m_synced) {
            m_synced = true;
            m_offset = p.time - now - kFirstDelay;
            m_minHeadroom = 1e9;
            m_headroomStart = m_lastTick = now;
            m_excess = 0.0;
        }
        const double headroom = p.time - (now + m_offset);
        if (headroom < 0.0) {
            m_offset -= kMargin - headroom; // late: stay further behind
            m_excess = 0.0;
        }
        m_minHeadroom = std::min(m_minHeadroom, headroom);
        m_queue.push_back(std::move(p));
    }
    if (m_queue.empty())
        return;
    if (now - m_headroomStart > 4.0) {
        m_excess = std::max(0.0, m_minHeadroom - 0.08); // needlessly far behind
        m_minHeadroom = 1e9;
        m_headroomStart = now;
    }
    // caught up by playing 3 % faster, which cannot be seen
    const double step = std::min(m_excess, 0.03 * (now - m_lastTick));
    m_offset += step;
    m_excess -= step;
    m_lastTick = now;
    if (m_queue.back().time - (now + m_offset) > kMaxAhead) { // buffers filling at the start
        m_offset = m_queue.back().time - now - kFirstDelay;
        m_excess = 0.0;
    }

    QImage image;
    while (!m_queue.empty() && m_queue.front().time <= now + m_offset) {
        image = std::move(m_queue.front().image);
        m_queue.pop_front();
    }
    if (image.isNull())
        return;
    show(image);
    m_maxGap = std::max(m_maxGap, now - m_lastShown);
    m_lastShown = now;
    m_shown++;
    static const bool debug = qEnvironmentVariableIsSet("TVFORGE_DEBUG");
    if (now - m_statStart >= 3.0) {
        if (debug)
            qInfo("preview: %.1f pictures/s, longest gap %.0f ms, delay %.0f ms", m_shown / (now - m_statStart),
                  m_maxGap * 1e3, m_queue.empty() ? 0.0 : (m_queue.back().time - (now + m_offset)) * 1e3);
        m_statStart = now;
        m_shown = 0;
        m_maxGap = 0.0;
    }
}

void PreviewItem::show(const QImage& image)
{
    m_image = image;
    m_imageChanged = true;
    update();
}

QSGNode* PreviewItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    auto* node = static_cast<QSGImageNode*>(old);
    if (m_image.isNull() || width() < 1 || height() < 1) {
        delete node;
        m_imageChanged = true;
        return nullptr;
    }
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        m_imageChanged = true;
    }
    if (m_imageChanged) {
        node->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureIsOpaque));
        m_imageChanged = false;
    }
    const QSizeF s = QSizeF(m_image.size()).scaled(size(), Qt::KeepAspectRatio);
    node->setRect(QRectF((width() - s.width()) / 2, (height() - s.height()) / 2, s.width(), s.height()));
    node->setSourceRect(QRectF(QPointF(0, 0), QSizeF(m_image.size())));
    return node;
}

} // namespace tvforge
