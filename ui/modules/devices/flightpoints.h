#ifndef FLIGHTPOINTS_H
#define FLIGHTPOINTS_H

/**
    @file  flightpoints.h
    @brief «Точки поточного польоту» на странице «Прилади» — по образцу таблицы
           «Поточні дані» из DevicePage РХБ-2.0.
    @note  Строка — одно измерение текущего полёта (DroneCore::measurement), многострочные
           ячейки, как в РХБ и в «База даних»:
             «Координати» — ш / д, время и дата;
             «БДБГ-15С»   — ПАЕД, на 1 м, высота, код температуры;
             «Стан»       — номер, источник (радіо / SD), достоверность; недостоверная —
                            красным (SimpleTableModel::CellData::isError), с причиной.
           Новый полёт (sessionStarted) — таблица заново.
           «Очистити» вручную — только вне разведки: пока логгер в режиме «розвідка»
           (LoggerStatus::mode == Work) кнопка недоступна, чтобы не потерять точки идущей разведки.
           Выбор строки → pointSelected(time): MainWindow центрирует карту на точке;
           щелчок по точке на карте → selectByTime(): строка выделяется.
*/

#include <QDateTime>
#include <QVector>
#include <QWidget>

#include "backend/classes/core_types.h"

class SimpleTableModel;
class StickyTableView;
class TableControl;

class FlightPoints : public QWidget
{
    Q_OBJECT
public:
    explicit FlightPoints(QWidget *parent = nullptr);

public slots:
    void onMeasurement(const Measurement &m);
    void clear();                               ///< новый полёт
    void onLoggerStatus(const LoggerStatus &s); ///< разведка идёт — «Очистити» недоступна
    void selectByTime(const QDateTime &time);   ///< точка выбрана на карте

signals:
    void pointSelected(const QDateTime &time);  ///< строка выбрана — показать точку на карте

private:
    void adjust();

    TableControl     *m_control = nullptr;
    StickyTableView  *m_view = nullptr;
    SimpleTableModel *m_model = nullptr;
    QVector<QDateTime> m_times;                 ///< время точки каждой строки
    bool m_selecting = false;                   ///< выделение от карты — сигнал не слать
    bool m_recon = false;                       ///< идёт разведка — ручная очистка запрещена
};

#endif // FLIGHTPOINTS_H
