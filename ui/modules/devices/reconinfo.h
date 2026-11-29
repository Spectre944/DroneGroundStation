#ifndef RECONINFO_H
#define RECONINFO_H

/**
    @file  reconinfo.h
    @brief «Дані розвідки» на странице «Прилади» — по образцу ReconInfo из РХБ-2.0.
    @note  Вместо журнала команд (он — в EventLog) — сводка текущего полёта:
             Режим           — режим логгера и режим разведки (LoggerStatus);
             Тривалість      — от начала текущего полёта (sessionStarted), обновляется раз в секунду;
             Стан            — в области / вне области (последняя точка маршрута, ID19 / ID20 / ID22),
                               при радиомолчании — «радіомовчання»;
             Від попередньої — от последней точки измерения до текущего положения дрона, м;
             Висота          — LIDAR из последнего измерения;
             Вимірювань      — в текущем полёте;
             GPS             — координаты дрона + «скопіювати» («WGS84:ш,д/», как в РХБ).
           «Прилад GPS» из РХБ убран: источник GPS один — логгер.
           Журнал событий (EventLog) — часть карточки, под сводкой (widgetLog):
           сводка и журнал — одно целое, как в РХБ. Данные в журнал подаёт MainWindow
           через eventLog().
           Данные — только живые (по радио); импорт SD сводку не трогает.
*/

#include <QDateTime>
#include <QWidget>

#include "backend/classes/core_types.h"

namespace Ui { class ReconInfo; }
class EventLog;
class QTimer;

class ReconInfo : public QWidget
{
    Q_OBJECT
public:
    explicit ReconInfo(QWidget *parent = nullptr);
    ~ReconInfo() override;

    EventLog *eventLog() const { return m_log; }    ///< журнал событий внутри карточки

public slots:
    void onRoutePoint(const RoutePoint &p);
    void onMeasurement(const Measurement &m);
    void onLoggerStatus(const LoggerStatus &s);
    void onSessionStarted(const SessionInfo &info);
    void onSessionFinished();

protected:
    void changeEvent(QEvent *e) override;

private:
    void tick();                        ///< раз в секунду: длительность и давность
    void updateLabels();
    void updateIcons();

    Ui::ReconInfo *ui;
    QTimer *m_timer = nullptr;
    EventLog *m_log = nullptr;

    LoggerStatus m_status;
    QDateTime m_flightStart;            ///< начало текущего полёта; пусто — полёта нет
    QDateTime m_lastRx;                 ///< последняя точка маршрута (часы ПК)
    bool   m_hasPos = false;
    double m_lat = 0, m_lon = 0;
    bool   m_inArea = false;
    bool   m_hasSave = false;           ///< была точка измерения
    double m_saveLat = 0, m_saveLon = 0;
    int    m_heightCm = 0;
    int    m_count = 0;                 ///< измерений в полёте
};

#endif // RECONINFO_H
