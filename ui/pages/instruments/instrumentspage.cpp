#include "instrumentspage.h"

#include <QHBoxLayout>
#include "ui_instrumentspage.h"

InstrumentsPage::InstrumentsPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::InstrumentsPage)
{
    ui->setupUi(this);

    m_reconInfo = new ReconInfo(this);
    m_bdbg = new BdbgWidget(this);
    m_spectrum = new SpectrumView(this);
    m_eventLog = new EventLog(this);
    m_timeSeries = new TimeSeriesView(this);
    m_points = new FlightPoints(this);

    // «Дані розвідки» и журнал событий — в одной строке: сводка слева, журнал справа
    auto *reconRow = new QWidget(this);
    auto *reconLay = new QHBoxLayout(reconRow);
    reconLay->setContentsMargins(0, 0, 0, 0);
    reconLay->setSpacing(12);
    reconLay->addWidget(m_reconInfo, 1);
    reconLay->addWidget(m_eventLog, 1);

    // Порядок: БДБГ → спектр → графики полёта → дані розвідки + журнал → точки полёта
    addInstrumentWidget(m_bdbg);
    addInstrumentWidget(m_spectrum);
    addInstrumentWidget(m_timeSeries);
    addInstrumentWidget(reconRow);
    addInstrumentWidget(m_points);

}

InstrumentsPage::~InstrumentsPage()
{
    delete ui;
}

void InstrumentsPage::addInstrumentWidget(QWidget *widget, int stretch)
{
    // Последний элемент contentLayout - verticalSpacer, вставляем перед ним
    const int index = qMax(0, ui->contentLayout->count() - 1);
    ui->contentLayout->insertWidget(index, widget, stretch);
}
