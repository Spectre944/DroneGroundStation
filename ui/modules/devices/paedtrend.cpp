#include "paedtrend.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include "ui/modules/indicatorPanel/indicatoritem.h"   // StatusColor

namespace {

QColor mix(const QColor &a, const QColor &b, double k)
{
    return QColor::fromRgbF(a.redF() * (1 - k) + b.redF() * k,
                            a.greenF() * (1 - k) + b.greenF() * k,
                            a.blueF() * (1 - k) + b.blueF() * k);
}

QString shortDose(double v)
{
    if (v < 10)   return QString::number(v, 'f', 2);
    if (v < 100)  return QString::number(v, 'f', 1);
    return QString::number(v, 'f', 0);
}

} // namespace

PaedTrend::PaedTrend(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::PointingHandCursor);
    setExpanded(false);
}

void PaedTrend::setExpanded(bool on)
{
    m_expanded = on;
    setToolTip(on ? tr("Натисніть — сховати графіки польоту") : tr("Натисніть — показати графіки польоту"));
    update();
}

void PaedTrend::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->pos()))
        emit clicked();
}

void PaedTrend::enterEvent(QEnterEvent *)
{
    m_hover = true;
    update();
}

void PaedTrend::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void PaedTrend::append(const QDateTime &time, double paed)
{
    const qint64 t = (time.isValid() ? time : QDateTime::currentDateTimeUtc()).toMSecsSinceEpoch();
    m_points.append({t, paed});
    // хранить не больше окна (с запасом): график — «последние N минут»
    const qint64 from = t - qint64(m_windowS) * 2000;
    int drop = 0;
    while (drop < m_points.size() && m_points[drop].t < from)
        ++drop;
    if (drop > 0)
        m_points.remove(0, drop);
    update();
}

void PaedTrend::clear()
{
    m_points.clear();
    update();
}

void PaedTrend::setThresholds(double warn, double alarm)
{
    m_warn = warn;
    m_alarm = alarm;
    update();
}

void PaedTrend::setWindowS(int seconds)
{
    m_windowS = qMax(30, seconds);
    update();
}

QColor PaedTrend::levelColor(double v) const
{
    if (m_alarm > 0 && v >= m_alarm)
        return StatusColor::alarm();
    if (m_warn > 0 && v >= m_warn)
        return StatusColor::warning();
    return StatusColor::info();
}

void PaedTrend::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor base = palette().color(QPalette::Base);
    const QColor text = palette().color(QPalette::Text);
    const QColor muted = mix(base, text, 0.55);

    const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    // рамка ярче при наведении и когда полный график открыт — видно, что это кнопка
    p.setPen(QPen(m_expanded || m_hover ? StatusColor::info() : mix(base, text, 0.15), 1));
    p.setBrush(base);
    p.drawRoundedRect(frame, 6, 6);

    QFont sf = font();
    sf.setPointSizeF(qMax(7.0, sf.pointSizeF() - 1.5));
    p.setFont(sf);
    const QFontMetricsF fm(sf);

    // «▾ графіки» / «▴ сховати» — справа сверху
    QString hint = m_expanded ? tr("▴ сховати") : tr("▾ графіки");
    // узко (крупный шрифт) — только стрелка, чтобы не наезжать на «макс»
    if (fm.horizontalAdvance(hint) + fm.horizontalAdvance(tr("макс %1").arg(QStringLiteral("0.00"))) + 24 > frame.width())
        hint = m_expanded ? QStringLiteral("▴") : QStringLiteral("▾");
    p.setPen(m_hover || m_expanded ? StatusColor::info() : muted);
    p.drawText(QPointF(frame.right() - 6 - fm.horizontalAdvance(hint), frame.top() + fm.ascent() + 2), hint);

    if (m_points.isEmpty()) {
        p.setPen(muted);
        p.drawText(frame, Qt::AlignCenter, tr("немає даних"));
        return;
    }

    // окно: последние m_windowS секунд до последней точки
    const qint64 t1 = m_points.last().t;
    const qint64 t0 = t1 - qint64(m_windowS) * 1000;
    double hi = 0;
    for (const Point &pt : std::as_const(m_points))
        if (pt.t >= t0)
            hi = qMax(hi, pt.v);
    // пороги — в шкале, только если линия до них «дотягивает» (не меньше трети порога)
    for (double lv : {m_warn, m_alarm})
        if (lv > 0 && hi * 3 >= lv)
            hi = qMax(hi, lv);
    hi = hi > 0 ? hi * 1.15 : 1.0;

    const QRectF r = frame.adjusted(6, fm.height() + 2, -6, -fm.height() - 1);
    auto px = [&](const Point &pt) {
        return QPointF(r.left() + double(pt.t - t0) / double(t1 - t0 > 0 ? t1 - t0 : 1) * r.width(),
                       r.bottom() - pt.v / hi * r.height());
    };

    // пороги
    for (double lv : {m_warn, m_alarm}) {
        if (lv <= 0 || lv > hi)
            continue;
        const double y = r.bottom() - lv / hi * r.height();
        p.setPen(QPen(levelColor(lv), 1, Qt::DashLine));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }

    // линия и заливка
    QPainterPath line, area;
    bool first = true;
    QPointF last;
    for (const Point &pt : std::as_const(m_points)) {
        if (pt.t < t0)
            continue;
        const QPointF q = px(pt);
        if (first) {
            line.moveTo(q);
            area.moveTo(q.x(), r.bottom());
            area.lineTo(q);
            first = false;
        } else {
            line.lineTo(q);
            area.lineTo(q);
        }
        last = q;
    }
    area.lineTo(last.x(), r.bottom());
    area.closeSubpath();
    QColor fill = StatusColor::info();
    fill.setAlpha(40);
    p.fillPath(area, fill);
    p.setPen(QPen(StatusColor::info(), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(line);

    // последнее значение — точка цветом уровня
    p.setPen(QPen(base, 1.5));
    p.setBrush(levelColor(m_points.last().v));
    p.drawEllipse(last, 3.5, 3.5);

    // подписи: максимум в окне — слева сверху, окно — справа снизу
    double mx = 0;
    for (const Point &pt : std::as_const(m_points))
        if (pt.t >= t0)
            mx = qMax(mx, pt.v);
    p.setPen(muted);
    p.drawText(QPointF(frame.left() + 6, frame.top() + fm.ascent() + 2), tr("макс %1").arg(shortDose(mx)));
    const QString span = m_windowS >= 60 ? tr("%1 хв").arg(m_windowS / 60) : tr("%1 с").arg(m_windowS);
    p.drawText(QPointF(frame.right() - 6 - fm.horizontalAdvance(span), frame.bottom() - fm.descent() - 2), span);
}
