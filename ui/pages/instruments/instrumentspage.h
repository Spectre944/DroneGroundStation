#ifndef INSTRUMENTSPAGE_H
#define INSTRUMENTSPAGE_H

#include <QWidget>

#include "ui/modules/spectrumView/spectrumview.h"
#include "ui/modules/eventLog/eventlog.h"
#include "ui/modules/timeSeries/timeseriesview.h"
#include "ui/modules/devices/bdbgwidget.h"
#include "ui/modules/devices/reconinfo.h"
#include "ui/modules/devices/flightpoints.h"

namespace Ui {
class InstrumentsPage;
}

// Страница "Прилади" - пустой шаблон.
// Содержимое прокручивается; виджеты приборов добавляются в contentLayout
// (в дизайнере - перед verticalSpacer, или из кода через addInstrumentWidget()).
class InstrumentsPage : public QWidget
{
    Q_OBJECT

public:
    explicit InstrumentsPage(QWidget *parent = nullptr);
    ~InstrumentsPage();

    // Добавить виджет прибора в конец списка (над растяжкой)
    void addInstrumentWidget(QWidget *widget, int stretch = 0);

    /// «Графіки польоту» (Р2-9) — данные подаёт MainWindow::setupCore
    TimeSeriesView *timeSeriesView() const { return m_timeSeries; }
    /// Окно спектра и журнал событий (Р2-11) — данные подаёт MainWindow::setupCore
    SpectrumView   *spectrumView() const   { return m_spectrum; }
    EventLog       *eventLog() const       { return m_eventLog; }
    /// Карточки сверху страницы: сводка полёта и прибор БДБГ-15С
    ReconInfo      *reconInfo() const      { return m_reconInfo; }
    BdbgWidget     *bdbg() const           { return m_bdbg; }
    FlightPoints   *flightPoints() const   { return m_points; }

    /// Показать / скрыть полное окно спектра (мини-спектр БДБГ, значок спектра на карте)
    void showSpectrum(bool show);

private:
    void place(QWidget *slot, QWidget *card);
    Ui::InstrumentsPage *ui;
    TimeSeriesView *m_timeSeries = nullptr;
    SpectrumView   *m_spectrum = nullptr;
    EventLog       *m_eventLog = nullptr;
    ReconInfo      *m_reconInfo = nullptr;
    BdbgWidget     *m_bdbg = nullptr;
    FlightPoints   *m_points = nullptr;
};

#endif // INSTRUMENTSPAGE_H
