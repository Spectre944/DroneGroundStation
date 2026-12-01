#include "instrumentspage.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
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

    // Раскладка — по форме страницы (instrumentspage.ui, gridLayout):
    //   0: БДБГ | «Дані розвідки» с журналом
    //   1: спектр — по щелчку на мини-спектре БДБГ
    //   2: графики полёта — по щелчку на мини-графике БДБГ
    //   3: точки текущего полёта
    place(ui->widget_bdbg, m_bdbg);
    place(ui->widget_recon_data, m_reconInfo);
    place(ui->widge_spectrum, m_spectrum);
    place(ui->widget_flight_data, m_timeSeries);
    place(ui->widget_checkpoin_table, m_points);

    // лишняя высота — таблице точек, верхние ряды — по содержимому
    ui->gridLayout->setRowStretch(0, 0);
    ui->gridLayout->setRowStretch(3, 1);
    ui->gridLayout->setAlignment(ui->widget_bdbg, Qt::AlignTop);
    m_reconInfo->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    m_reconInfo->setMaximumHeight(320);         // журнал внутри — не выше ~10 строк

    m_spectrum->setMinimumHeight(420);          // раскрытый спектр — график нормальной высоты
    ui->widge_spectrum->hide();
    ui->widget_flight_data->hide();
    connect(m_bdbg, &BdbgWidget::spectrumClicked, this, [this] {
        showSpectrum(!ui->widge_spectrum->isVisible());
    });
    connect(m_bdbg, &BdbgWidget::trendClicked, this, [this] {
        const bool show = !ui->widget_flight_data->isVisible();
        ui->widget_flight_data->setVisible(show);
        m_bdbg->setTrendExpanded(show);
    });

}

InstrumentsPage::~InstrumentsPage()
{
    delete ui;
}

/**
    @brief Карточка — внутрь заготовки из формы (без отступов).
*/
void InstrumentsPage::place(QWidget *slot, QWidget *card)
{
    auto *lay = new QVBoxLayout(slot);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(card);
}

void InstrumentsPage::showSpectrum(bool show)
{
    ui->widge_spectrum->setVisible(show);
    m_bdbg->setSpectrumExpanded(show);
}

void InstrumentsPage::addInstrumentWidget(QWidget *widget, int stretch)
{
    // Последний элемент contentLayout - verticalSpacer, вставляем перед ним
    const int index = qMax(0, ui->contentLayout->count() - 1);
    ui->contentLayout->insertWidget(index, widget, stretch);
}
