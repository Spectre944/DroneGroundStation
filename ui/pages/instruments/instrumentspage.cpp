#include "instrumentspage.h"

#include <QHBoxLayout>
#include "ui_instrumentspage.h"

InstrumentsPage::InstrumentsPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::InstrumentsPage)
{
    ui->setupUi(this);

    m_bdbg = new BdbgWidget(this);
    m_reconInfo = new ReconInfo(this);
    m_eventLog = m_reconInfo->eventLog();       // журнал — внутри «Дані розвідки»
    m_spectrum = new SpectrumView(this);
    m_timeSeries = new TimeSeriesView(this);
    m_points = new FlightPoints(this);

    // 1 ряд: слева БДБГ и «Дані розвідки» с журналом, справа спектр
    auto *row1 = new QWidget(this);
    auto *row1Lay = new QHBoxLayout(row1);
    row1Lay->setContentsMargins(0, 0, 0, 0);
    row1Lay->setSpacing(12);
    auto *left = new QVBoxLayout();
    left->setSpacing(8);
    left->addWidget(m_bdbg);
    left->addWidget(m_reconInfo, 1);
    row1Lay->addLayout(left, 1);
    row1Lay->addWidget(m_spectrum, 1);

    // 2 ряд: «Графіки польоту» — по щелчку на мини-графике БДБГ (скрыт для экономии места)
    m_timeSeries->hide();
    connect(m_bdbg, &BdbgWidget::trendClicked, this, [this] {
        const bool show = !m_timeSeries->isVisible();
        m_timeSeries->setVisible(show);
        m_bdbg->setTrendExpanded(show);
    });

    // 3 ряд: точки текущего полёта
    addInstrumentWidget(row1);
    addInstrumentWidget(m_timeSeries);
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
