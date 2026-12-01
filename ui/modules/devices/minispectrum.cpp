#include "minispectrum.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

#include "ui/modules/indicatorPanel/indicatoritem.h"   // StatusColor

namespace {

QColor mix(const QColor &a, const QColor &b, double k)
{
    return QColor::fromRgbF(a.redF() * (1 - k) + b.redF() * k,
                            a.greenF() * (1 - k) + b.greenF() * k,
                            a.blueF() * (1 - k) + b.blueF() * k);
}

} // namespace

MiniSpectrum::MiniSpectrum(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::PointingHandCursor);
    setExpanded(false);
}

void MiniSpectrum::setSpectrum(const Spectrum &s)
{
    m_channels = s.channels;
    m_collecting = !s.info.finished;
    update();
}

void MiniSpectrum::clear()
{
    m_channels.clear();
    m_collecting = false;
    update();
}

void MiniSpectrum::setExpanded(bool on)
{
    m_expanded = on;
    setToolTip(on ? tr("Натисніть — сховати спектр") : tr("Натисніть — показати спектр"));
    update();
}

void MiniSpectrum::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->pos()))
        emit clicked();
}

void MiniSpectrum::enterEvent(QEnterEvent *)
{
    m_hover = true;
    update();
}

void MiniSpectrum::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void MiniSpectrum::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor base = palette().color(QPalette::Base);
    const QColor text = palette().color(QPalette::Text);
    const QColor muted = mix(base, text, 0.55);
    const QColor accent = StatusColor::spectrum();

    const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(m_expanded || m_hover ? accent : mix(base, text, 0.15), 1));
    p.setBrush(base);
    p.drawRoundedRect(frame, 6, 6);

    QFont sf = font();
    sf.setPointSizeF(qMax(7.0, sf.pointSizeF() - 1.5));
    p.setFont(sf);
    const QFontMetricsF fm(sf);

    // «▾ спектр» / «▴ сховати» — справа сверху; узко — только стрелка
    QString hint = m_expanded ? tr("▴ сховати") : tr("▾ спектр");
    if (fm.horizontalAdvance(hint) + 30 > frame.width())
        hint = m_expanded ? QStringLiteral("▴") : QStringLiteral("▾");
    p.setPen(m_hover || m_expanded ? accent : muted);
    p.drawText(QPointF(frame.right() - 6 - fm.horizontalAdvance(hint), frame.top() + fm.ascent() + 2), hint);

    // идёт набор — точка слева сверху
    if (m_collecting) {
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawEllipse(QPointF(frame.left() + 9, frame.top() + fm.height() / 2 + 2), 3, 3);
    }

    quint16 top = 0;
    for (quint16 v : std::as_const(m_channels))
        top = qMax(top, v);
    if (m_channels.isEmpty() || top == 0) {
        p.setPen(muted);
        p.drawText(frame, Qt::AlignCenter, tr("немає спектра"));
        return;
    }

    // контур: в каждом пикселе — максимум попавших каналов, шкала log(1 + N)
    const QRectF r = frame.adjusted(6, fm.height() + 4, -6, -5);
    const int n = m_channels.size();

    // сетка каналов 0, 256, 512, 768, 1024 — тонкие серые линии, только для ориентира
    p.setPen(QPen(mix(base, text, 0.18), 1));
    for (int c = 0; c <= 1024; c += 256) {
        const double x = qRound(r.left() + double(c) / 1024.0 * r.width()) + 0.5;
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    }
    const int cols = qMax(2, int(r.width()));
    const double lt = std::log1p(double(top));
    QPainterPath line;
    for (int x = 0; x < cols; ++x) {
        const int c0 = int(double(x) / cols * n);
        const int c1 = qMax(c0 + 1, int(double(x + 1) / cols * n));
        quint16 v = 0;
        for (int c = c0; c < c1 && c < n; ++c)
            v = qMax(v, m_channels[c]);
        const QPointF q(r.left() + x * r.width() / (cols - 1), r.bottom() - std::log1p(double(v)) / lt * r.height());
        if (x == 0)
            line.moveTo(q);
        else
            line.lineTo(q);
    }
    p.setPen(QPen(accent, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(line);
}
