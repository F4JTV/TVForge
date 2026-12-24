// SPDX-License-Identifier: GPL-3.0-or-later
#include "SpectrumItem.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace tvforge {

SpectrumItem::SpectrumItem(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &SpectrumItem::styleChanged, this, [this] { update(); });
}

void SpectrumItem::setValues(const QList<qreal>& v)
{
    m_values = v;
    if (!v.isEmpty()) {
        QList<qreal> sorted = v;
        std::sort(sorted.begin(), sorted.end());
        const qreal top = sorted[int(sorted.size() * 0.9)]; // in-band level
        m_ref = m_ref == 0.0 ? top : 0.8 * m_ref + 0.2 * top;
    }
    emit valuesChanged();
    update();
}

void SpectrumItem::setSpanHz(qreal s)
{
    if (qFuzzyCompare(s, m_span))
        return;
    m_span = s;
    emit spanHzChanged();
    update();
}

void SpectrumItem::setCentreHz(qreal c)
{
    if (qFuzzyCompare(c, m_centre))
        return;
    m_centre = c;
    emit centreHzChanged();
    update();
}

void SpectrumItem::paint(QPainter* p)
{
    const QRectF r = boundingRect().adjusted(40, 6, -8, -18);
    if (r.width() < 10 || r.height() < 10)
        return;
    const qreal topDb = std::ceil((m_ref + 10.0) / 10.0) * 10.0;
    const qreal rangeDb = 80.0;
    QFont f = p->font();
    f.setPixelSize(10);
    p->setFont(f);

    p->setPen(QPen(m_grid, 1));
    for (int i = 0; i <= 8; i++) {
        const qreal y = r.top() + r.height() * i / 8.0;
        p->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p->setPen(m_text);
        p->drawText(QRectF(0, y - 7, 36, 14), Qt::AlignRight | Qt::AlignVCenter,
                    QString::number(int(-rangeDb * i / 8.0)));
        p->setPen(QPen(m_grid, 1));
    }
    for (int i = 0; i <= 10; i++) {
        const qreal x = r.left() + r.width() * i / 10.0;
        p->drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    }
    p->setPen(m_text);
    const qreal half = m_span / 2.0;
    for (int i : { 0, 5, 10 }) {
        const qreal x = r.left() + r.width() * i / 10.0;
        const qreal hz = m_centre - half + m_span * i / 10.0;
        const QString label = m_centre > 0 ? QString::number(hz / 1e6, 'f', 3) + " MHz"
                                           : QString::number((hz) / 1e6, 'f', 2) + " MHz";
        Qt::Alignment al = i == 0 ? Qt::AlignLeft : (i == 10 ? Qt::AlignRight : Qt::AlignHCenter);
        const qreal w = 120;
        const qreal lx = i == 0 ? x : (i == 10 ? x - w : x - w / 2);
        p->drawText(QRectF(lx, r.bottom() + 2, w, 14), al | Qt::AlignVCenter, label);
    }

    if (m_values.size() < 2)
        return;
    QPainterPath path;
    const int n = int(m_values.size());
    for (int i = 0; i < n; i++) {
        const qreal x = r.left() + r.width() * i / qreal(n - 1);
        const qreal db = std::clamp(m_values[i] - topDb, -rangeDb, 0.0);
        const qreal y = r.top() + r.height() * (-db / rangeDb);
        if (i == 0)
            path.moveTo(x, y);
        else
            path.lineTo(x, y);
    }
    QPainterPath fill = path;
    fill.lineTo(r.right(), r.bottom());
    fill.lineTo(r.left(), r.bottom());
    fill.closeSubpath();
    QColor fc = m_trace;
    fc.setAlpha(40);
    p->fillPath(fill, fc);
    p->setPen(QPen(m_trace, 1.4));
    p->drawPath(path);
}

} // namespace tvforge
