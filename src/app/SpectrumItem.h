// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QList>
#include <QQuickPaintedItem>

namespace tvforge {

// Lightweight spectrum plot of the transmitted baseband.
class SpectrumItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QList<qreal> values READ values WRITE setValues NOTIFY valuesChanged)
    Q_PROPERTY(qreal spanHz READ spanHz WRITE setSpanHz NOTIFY spanHzChanged)
    Q_PROPERTY(qreal centreHz READ centreHz WRITE setCentreHz NOTIFY centreHzChanged)
    Q_PROPERTY(QColor traceColor MEMBER m_trace NOTIFY styleChanged)
    Q_PROPERTY(QColor gridColor MEMBER m_grid NOTIFY styleChanged)
    Q_PROPERTY(QColor textColor MEMBER m_text NOTIFY styleChanged)
public:
    explicit SpectrumItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;

    QList<qreal> values() const { return m_values; }
    void setValues(const QList<qreal>& v);
    qreal spanHz() const { return m_span; }
    void setSpanHz(qreal s);
    qreal centreHz() const { return m_centre; }
    void setCentreHz(qreal c);

signals:
    void valuesChanged();
    void spanHzChanged();
    void centreHzChanged();
    void styleChanged();

private:
    QList<qreal> m_values;
    qreal m_span = 9.14e6;
    qreal m_centre = 0.0;
    qreal m_ref = 0.0; // smoothed reference level
    QColor m_trace = QColor(80, 200, 255);
    QColor m_grid = QColor(60, 66, 78);
    QColor m_text = QColor(150, 156, 168);
};

} // namespace tvforge
