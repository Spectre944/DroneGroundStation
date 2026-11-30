#include "bdbgwidget.h"
#include "ui_bdbgwidget.h"
#include "paedtrend.h"
#include "minispectrum.h"

#include <QEvent>
#include <QPainter>
#include <QTimer>
#include <QVBoxLayout>

#include "backend/utilities/utilities.h"
#include "ui/modules/indicatorPanel/indicatoritem.h"   // StatusColor
#include "ui/modules/theme/thememanager.h"

BdbgWidget::BdbgWidget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::BdbgWidget)
{
    ui->setupUi(this);

    // размеры текста — ролями стиля (ThemeManager): заголовок, крупное показание, мелкие подписи
    QFont title = ui->label_2->font();
    title.setBold(true);
    ui->label_2->setFont(title);
    ThemeManager::setRole(ui->label_2, "md");
    ThemeManager::setRole(ui->label, "xl");
    ThemeManager::setRole(ui->label_bdbg_paed, "xl");
    ThemeManager::setRole(ui->label_last_update, "xs", "secondary");
    ThemeManager::setRole(ui->label_static_error, "sm", "secondary");
    ui->label_icon->setFixedSize(22, 22);
    ui->label_bdbg_paed->setTextFormat(Qt::RichText);

    // мини-график — внутрь заготовки widget_time_graph
    auto *lay = new QVBoxLayout(ui->widget_time_graph);
    lay->setContentsMargins(0, 0, 0, 0);
    m_trend = new PaedTrend(ui->widget_time_graph);
    lay->setSpacing(6);
    lay->addWidget(m_trend);
    connect(m_trend, &PaedTrend::clicked, this, &BdbgWidget::trendClicked);
    m_spectrum = new MiniSpectrum(ui->widget_time_graph);
    m_spectrum->setFixedHeight(80);
    lay->addWidget(m_spectrum);
    connect(m_spectrum, &MiniSpectrum::clicked, this, &BdbgWidget::spectrumClicked);
    ui->gridLayout_3->setColumnStretch(0, 0);
    ui->gridLayout_3->setColumnStretch(1, 1);
    // мини-виджеты фиксированной высоты: карточка не растягивается по высоте ряда
    m_trend->setFixedHeight(80);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

    ui->label_static_error->setToolTip(tr("Статистична похибка БДБГ: логер її не передає (ID22) — відкрите питання"));

    m_ageTimer = new QTimer(this);
    m_ageTimer->setInterval(1000);
    connect(m_ageTimer, &QTimer::timeout, this, &BdbgWidget::updateAge);

    clear();
}

BdbgWidget::~BdbgWidget()
{
    delete ui;
}

void BdbgWidget::clear()
{
    m_trend->clear();
    m_lastRx = QDateTime();
    m_ageTimer->stop();
    ui->label_bdbg_paed->setText(QStringLiteral("—"));
    ui->label_bdbg_paed->setToolTip(QString());
    ui->label_static_error->setText(tr("похибка: —"));
    updateAge();
    updateIcon();
}

void BdbgWidget::setTrendExpanded(bool on)
{
    m_trend->setExpanded(on);
}

void BdbgWidget::setSpectrumExpanded(bool on)
{
    m_spectrum->setExpanded(on);
}

void BdbgWidget::setSpectrum(const Spectrum &s)
{
    if (s.info.source != DataSource::Sd)
        m_spectrum->setSpectrum(s);
}

void BdbgWidget::setThresholds(double warn, double alarm)
{
    m_warn = warn;
    m_alarm = alarm;
    m_trend->setThresholds(warn, alarm);
}

QColor BdbgWidget::levelColor(double v) const
{
    if (m_alarm > 0 && v >= m_alarm)
        return StatusColor::alarm();
    if (m_warn > 0 && v >= m_warn)
        return StatusColor::warning();
    return palette().color(QPalette::WindowText);
}

void BdbgWidget::onMeasurement(const Measurement &m)
{
    if (m.source == DataSource::Sd)
        return;                         // импорт SD — не текущее показание прибора

    m_lastRx = m.rxTime.isValid() ? m.rxTime : QDateTime::currentDateTime();
    m_trend->append(m.time.isValid() ? m.time : m_lastRx, m.paed);

    const QColor c = levelColor(m.shownPaed());
    ui->label_bdbg_paed->setText(QStringLiteral("<span style='color:%1'>%2</span>")
                                     .arg(c.name(), RadiationUtils::formatDoseRate(m.paed).toHtmlEscaped()));

    QStringList tip;
    tip << tr("ПАЕД на висоті польоту: %1").arg(RadiationUtils::formatDoseRate(m.paed));
    if (m.hasPaed1m)
        tip << tr("На 1 м: %1").arg(RadiationUtils::formatDoseRate(m.paed1m));
    if (m.lidarCm > 0)
        tip << tr("Висота: %1 м").arg(m.lidarCm / 100.0, 0, 'f', 1);
    tip << tr("Температура (код): %1").arg(m.tempCode);
    tip << tr("Байт Stat: 0x%1").arg(QString::number(m.bdbgStat, 16).rightJustified(2, QLatin1Char('0')).toUpper());
    ui->label_bdbg_paed->setToolTip(tip.join(QLatin1Char('\n')));

    if (!m_ageTimer->isActive())
        m_ageTimer->start();
    updateAge();
}

void BdbgWidget::onLoggerStatus(const LoggerStatus &status)
{
    const int i = int(LoggerDevice::Bdbg);
    const DeviceCheck c = i < status.devices.size() ? status.devices[i].check : DeviceCheck::NotChecked;
    if (c != m_check) {
        m_check = c;
        updateIcon();
    }
}

/**
    @brief «N с тому» / «N хв тому» от последнего измерения.
*/
void BdbgWidget::updateAge()
{
    if (!m_lastRx.isValid()) {
        ui->label_last_update->setText(tr("немає даних"));
        return;
    }
    const qint64 s = qMax<qint64>(0, m_lastRx.secsTo(QDateTime::currentDateTime()));
    ui->label_last_update->setText(s < 60 ? tr("%1 с тому").arg(s)
                                   : s < 3600 ? tr("%1 хв тому").arg(s / 60)
                                              : tr("%1 год тому").arg(s / 3600));
}

/**
    @brief Значок радиации цветом проверки прибора: исправен — зелёный, ошибка — красный,
           не проверялся — цвет текста.
*/
void BdbgWidget::updateIcon()
{
    QColor c = m_check == DeviceCheck::Ok   ? StatusColor::ok()
             : m_check == DeviceCheck::Fail ? StatusColor::alarm()
                                            : palette().color(QPalette::WindowText);
    const QIcon icon = IconHelper::createThemedIcon(QStringLiteral(":/icons/svg/bs5/radioactive.svg"), QSize(22, 22));
    QPixmap pm = icon.pixmap(22, 22);
    if (m_check != DeviceCheck::NotChecked) {
        QPainter p(&pm);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(pm.rect(), c);
    }
    ui->label_icon->setPixmap(pm);
    ui->label_icon->setToolTip(m_check == DeviceCheck::Ok   ? tr("БДБГ перевірено")
                             : m_check == DeviceCheck::Fail ? tr("БДБГ несправний")
                                                            : tr("БДБГ не перевірявся"));
}

void BdbgWidget::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::PaletteChange)
        updateIcon();
}
