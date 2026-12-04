#include "ui/bar_chart.h"

#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace vx::ui {

namespace {
constexpr int kLabelHeight = 18;
constexpr int kValueHeight = 16;
constexpr int kGap = 6;
} // namespace

BarChart::BarChart(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMouseTracking(true);
}

void BarChart::setBars(const QList<Bar> &bars)
{
    m_bars = bars;
    update();
}

void BarChart::setMaximum(double maximum)
{
    m_maximum = maximum;
    update();
}

void BarChart::setPercent(bool percent)
{
    m_percent = percent;
    update();
}

void BarChart::setDecimals(int decimals)
{
    m_decimals = decimals;
    update();
}

QSize BarChart::sizeHint() const
{
    return {260, 130};
}

QSize BarChart::minimumSizeHint() const
{
    return {120, 110};
}

QString BarChart::valueText(double value) const
{
    if (m_percent)
        return QStringLiteral("%1%").arg(int(std::lround(value * 100)));
    return QString::number(value, 'f', m_decimals);
}

QRectF BarChart::barRect(int index) const
{
    const int count = std::max<int>(1, int(m_bars.size()));
    const double slot = double(width()) / count;
    const double top = kValueHeight;
    const double bottom = height() - kLabelHeight;
    double maximum = m_maximum;
    for (const Bar &bar : m_bars)
        maximum = std::max(maximum, bar.value);
    if (maximum <= 0)
        maximum = 1;
    const double ratio = std::clamp(m_bars.at(index).value / maximum, 0.0, 1.0);
    const double barHeight = (bottom - top) * ratio;
    const double barWidth = std::max(4.0, slot - kGap);
    return QRectF(slot * index + (slot - barWidth) / 2, bottom - barHeight, barWidth, barHeight);
}

void BarChart::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    const double bottom = height() - kLabelHeight;
    painter.setPen(QPen(pal.color(QPalette::Mid), 1));
    painter.drawLine(QPointF(0, bottom + 0.5), QPointF(width(), bottom + 0.5));
    if (m_bars.isEmpty())
        return;
    const double slot = double(width()) / m_bars.size();
    QFont small = font();
    small.setPointSize(std::max(small.pointSize() - 1, 7));
    painter.setFont(small);
    for (int i = 0; i < m_bars.size(); ++i) {
        const Bar &bar = m_bars.at(i);
        const QRectF rect = barRect(i);
        painter.setPen(Qt::NoPen);
        painter.setBrush(bar.color.isValid() ? bar.color : pal.color(QPalette::Highlight));
        painter.drawRoundedRect(rect, 2, 2);
        painter.setPen(pal.color(QPalette::WindowText));
        const QRectF valueRect(slot * i, rect.top() - kValueHeight, slot, kValueHeight);
        if (bar.value > 0)
            painter.drawText(valueRect, Qt::AlignHCenter | Qt::AlignBottom, valueText(bar.value));
        painter.setPen(pal.color(QPalette::PlaceholderText));
        const QRectF labelRect(slot * i, bottom + 2, slot, kLabelHeight - 2);
        painter.drawText(labelRect, Qt::AlignHCenter | Qt::AlignTop,
                         QFontMetrics(small).elidedText(bar.label, Qt::ElideRight, int(slot)));
    }
}

bool BarChart::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        if (!m_bars.isEmpty()) {
            const int index = std::clamp(int(help->pos().x() / (double(width()) / m_bars.size())), 0,
                                         int(m_bars.size()) - 1);
            const Bar &bar = m_bars.at(index);
            QToolTip::showText(help->globalPos(),
                               bar.tip.isEmpty() ? QStringLiteral("%1: %2").arg(bar.label, valueText(bar.value))
                                                 : bar.tip,
                               this);
        }
        return true;
    }
    return QWidget::event(event);
}

} // namespace vx::ui
