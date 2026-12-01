#ifndef PAEDTREND_H
#define PAEDTREND_H

/**
    @file  paedtrend.h
    @brief Мини-график ПАЕД по времени для карточки прибора (упрощённый TimeSeriesPlot).
    @note  Только одна линия — ПАЕД за последние windowS секунд (по умолчанию 10 мин),
           без осей и мыши: лёгкая заливка под линией, пунктир порогов «попередження» /
           «тривога» (если линия до них дотягивает), точка последнего значения цветом
           уровня и подписи «макс» и окна времени в углах.
           Шкала Y — от 0 до максимума в окне (с запасом), чтобы фон и пики читались сразу.
           Щелчок — clicked(): страница «Прилади» показывает / скрывает полный «Графіки польоту»;
           в правом верхнем углу — «▾ графіки» / «▴ сховати».
*/

#include <QDateTime>
#include <QVector>
#include <QWidget>

class PaedTrend : public QWidget
{
    Q_OBJECT
public:
    explicit PaedTrend(QWidget *parent = nullptr);

    void append(const QDateTime &time, double paed);    ///< новое значение (мкЗв/год)
    void clear();
    void setThresholds(double warn, double alarm);
    void setWindowS(int seconds);                       ///< ширина окна, с
    void setExpanded(bool on);                          ///< полный график открыт — значок «▴»

signals:
    void clicked();                                     ///< щелчок — показать / скрыть полный график

public:

    QSize sizeHint() const override { return QSize(220, 120); }
    QSize minimumSizeHint() const override { return QSize(120, 50); }

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    struct Point { qint64 t; double v; };
    QColor levelColor(double v) const;

    QVector<Point> m_points;
    int    m_windowS = 600;
    double m_warn = 0;
    double m_alarm = 0;
    bool   m_expanded = false;
    bool   m_hover = false;
};

#endif // PAEDTREND_H
