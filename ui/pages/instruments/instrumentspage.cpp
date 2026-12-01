#include "instrumentspage.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include "ui_instrumentspage.h"

InstrumentsPage::InstrumentsPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::InstrumentsPage)
{
    ui->setupUi(this);

    m_bdbg = new BdbgWidget(this);
    // «Дані розвідки» пока не показывается (пробуем журнал рядом с БДБГ): объект остаётся,
    // чтобы MainWindow подключал его как раньше и вернуть было одной строкой place(...)
    m_reconInfo = new ReconInfo(this);
    m_reconInfo->hide();
    m_eventLog = new EventLog(this);
    m_spectrum = new SpectrumView(this);
    m_timeSeries = new TimeSeriesView(this);
    m_points = new FlightPoints(this);

    // Раскладка — по форме страницы (instrumentspage.ui, gridLayout):
    //   0: БДБГ | журнал событий (шире — stretch 1 : 2)
    //   1: спектр — по щелчку на мини-спектре БДБГ
    //   2: графики полёта — по щелчку на мини-графике БДБГ
    //   3: точки текущего полёта
    place(ui->widget_bdbg, m_bdbg);
    place(ui->widget_recon_data, m_eventLog);
    place(ui->widge_spectrum, m_spectrum);
    place(ui->widget_flight_data, m_timeSeries);
    place(ui->widget_checkpoin_table, m_points);

    // лишняя высота — таблице точек, верхние ряды — по содержимому
    // отступы по сетке 8 px: между карточками 10, внутри карточки 12, внутри шапки 8
    ui->gridLayout->setHorizontalSpacing(10);
    ui->gridLayout->setVerticalSpacing(10);
    ui->gridLayout->setRowStretch(0, 0);
    ui->gridLayout->setRowStretch(3, 1);
    ui->gridLayout->setColumnStretch(0, 1);     // БДБГ
    ui->gridLayout->setColumnStretch(1, 2);     // журнал — шире
    ui->gridLayout->setAlignment(ui->widget_bdbg, Qt::AlignTop);
    m_eventLog->setMaximumHeight(320);          // журнал — не выше ~10 строк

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
    @brief Карточка — внутрь заготовки из формы: рамка-карточка (фон, скругление, граница —
           правило QFrame[card="true"] в теме) и внутренний отступ 12 px.
*/
void InstrumentsPage::place(QWidget *slot, QWidget *card)
{
    auto *lay = new QVBoxLayout(slot);
    lay->setContentsMargins(0, 0, 0, 0);

    auto *frame = new QFrame(slot);
    frame->setProperty("card", true);
    frame->setSizePolicy(card->sizePolicy());
    auto *inner = new QVBoxLayout(frame);
    inner->setContentsMargins(12, 12, 12, 12);
    inner->addWidget(card);
    lay->addWidget(frame);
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
