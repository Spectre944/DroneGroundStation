#ifndef BDBGWIDGET_H
#define BDBGWIDGET_H

/**
    @file  bdbgwidget.h
    @brief Карточка прибора БДБГ-15С на странице «Прилади»: текущая ПАЕД, мини-график, давность данных.
    @note  Форма — bdbgwidget.ui (набросок Никиты): значок и название, «N с тому»,
           крупно «ПАЕД  X мкЗв/год», под ними — строка статистической погрешности,
           справа — мини-график ПАЕД (PaedTrend) за последние 10 минут и под ним мини-спектр
           (MiniSpectrum, контур идущего спектра); щелчок по каждому раскрывает полный
           график / окно спектра на странице.
           Данные — живые измерения (DroneCore::measurement → onMeasurement); точки
           из импорта SD карточку не трогают — это не текущее показание.
           ПАЕД показывается как её выдаёт прибор (на высоте полёта); цвет — по порогам
           для значения, по которому идут тревоги (на 1 м, если посчитана). На 1 м,
           температура (код) и байт Stat — в подсказке.
           Статистическую погрешность логгер не передаёт (протокол ID22) — строка «—»
           с подсказкой; вопрос открыт (байт Stat БДБГ).
           Значок — цветом результата проверки прибора (LoggerStatus::devices[Bdbg]).
*/

#include <QDateTime>
#include <QWidget>

#include "backend/classes/core_types.h"

namespace Ui { class BdbgWidget; }
class PaedTrend;
class MiniSpectrum;
class QTimer;

class BdbgWidget : public QWidget
{
    Q_OBJECT
public:
    explicit BdbgWidget(QWidget *parent = nullptr);
    ~BdbgWidget() override;

public slots:
    void onMeasurement(const Measurement &m);
    void onLoggerStatus(const LoggerStatus &status);
    void setThresholds(double warn, double alarm);
    void clear();                       ///< новый полёт
    void setTrendExpanded(bool on);     ///< полный график открыт — отметка на мини-графике
    void setSpectrumExpanded(bool on);  ///< полное окно спектра открыто — отметка на мини-спектре
    void setSpectrum(const Spectrum &s);///< живой набор → мини-спектр

signals:
    void trendClicked();                ///< щелчок по мини-графику
    void spectrumClicked();             ///< щелчок по мини-спектру

protected:
    void changeEvent(QEvent *e) override;

private:
    void updateAge();
    void updateIcon();
    QColor levelColor(double v) const;

    Ui::BdbgWidget *ui;
    PaedTrend *m_trend = nullptr;
    MiniSpectrum *m_spectrum = nullptr;
    QTimer    *m_ageTimer = nullptr;
    QDateTime  m_lastRx;                ///< когда пришло последнее измерение (часы ПК)
    DeviceCheck m_check = DeviceCheck::NotChecked;
    double     m_warn = 0;
    double     m_alarm = 0;
};

#endif // BDBGWIDGET_H
