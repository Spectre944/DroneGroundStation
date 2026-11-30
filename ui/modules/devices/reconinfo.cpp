#include "reconinfo.h"
#include "ui_reconinfo.h"

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QTimer>

#include "backend/coords/coordhandler.h"
#include "backend/utilities/utilities.h"
#include "ui/modules/indicatorPanel/indicatoritem.h"   // StatusColor
#include "ui/modules/notifier/notifier.h"
#include "ui/modules/eventLog/eventlog.h"
#include "ui/modules/theme/thememanager.h"

#include <QVBoxLayout>

ReconInfo::ReconInfo(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::ReconInfo)
{
    ui->setupUi(this);

    QFont title = ui->labelName->font();
    title.setBold(true);
    ui->labelName->setFont(title);
    ThemeManager::setRole(ui->labelName, "md");
    ThemeManager::setRole(ui->labelLastUpdate, "xs", "secondary");
    ui->labelIcon->setFixedSize(22, 22);
    ThemeManager::setMono(ui->lineEditGPS);

    // журнал событий — внутри карточки, под сводкой
    auto *logLay = new QVBoxLayout(ui->widgetLog);
    logLay->setContentsMargins(0, 4, 0, 0);
    m_log = new EventLog(ui->widgetLog);
    logLay->addWidget(m_log);

    connect(ui->pushButtonGPSCopy, &QPushButton::clicked, this, [this] {
        if (!m_hasPos)
            return;
        QApplication::clipboard()->setText(QStringLiteral("WGS84:%1,%2/")
                                               .arg(m_lat, 0, 'f', 7).arg(m_lon, 0, 'f', 7));
        NotificationManager::showInfo(tr("Координати збережено в буфер"));
    });

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &ReconInfo::tick);
    m_timer->start();

    updateIcons();
    updateLabels();
    tick();
}

ReconInfo::~ReconInfo()
{
    delete ui;
}

/////////////////////////////////// Данные ///////////////////////////////////

void ReconInfo::onRoutePoint(const RoutePoint &p)
{
    if (p.source == DataSource::Sd || (qFuzzyIsNull(p.lat) && qFuzzyIsNull(p.lon)))
        return;
    m_hasPos = true;
    m_lat = p.lat;
    m_lon = p.lon;
    m_inArea = p.inArea;
    m_lastRx = p.rxTime.isValid() ? p.rxTime : QDateTime::currentDateTime();
    ui->lineEditGPS->setText(QStringLiteral("%1, %2").arg(m_lat, 0, 'f', 6).arg(m_lon, 0, 'f', 6));
    updateLabels();
    tick();
}

/**
    @note Точка измерения — «сохранённая точка»: от неё считается «Від попередньої».
*/
void ReconInfo::onMeasurement(const Measurement &m)
{
    if (m.source == DataSource::Sd)
        return;
    if (!(qFuzzyIsNull(m.lat) && qFuzzyIsNull(m.lon))) {
        m_hasSave = true;
        m_saveLat = m.lat;
        m_saveLon = m.lon;
    }
    m_heightCm = m.lidarCm;
    ++m_count;
    updateLabels();
}

void ReconInfo::onLoggerStatus(const LoggerStatus &s)
{
    m_status = s;
    updateLabels();
}

void ReconInfo::onSessionStarted(const SessionInfo &info)
{
    m_flightStart = info.startTime.isValid() ? info.startTime : QDateTime::currentDateTime();
    m_count = 0;
    m_hasSave = false;
    updateLabels();
    tick();
}

void ReconInfo::onSessionFinished()
{
    m_flightStart = QDateTime();
    updateLabels();
    tick();
}

/////////////////////////////////// Вывод ///////////////////////////////////

void ReconInfo::tick()
{
    if (m_flightStart.isValid()) {
        const qint64 s = qMax<qint64>(0, m_flightStart.secsTo(QDateTime::currentDateTime()));
        ui->labelReconDuration->setText(tr("Тривалість: %1")
                                            .arg(QStringLiteral("%1:%2:%3")
                                                     .arg(s / 3600, 2, 10, QLatin1Char('0'))
                                                     .arg(s / 60 % 60, 2, 10, QLatin1Char('0'))
                                                     .arg(s % 60, 2, 10, QLatin1Char('0'))));
    } else {
        ui->labelReconDuration->setText(tr("Тривалість: —"));
    }

    if (!m_lastRx.isValid()) {
        ui->labelLastUpdate->setText(tr("немає даних"));
        return;
    }
    const qint64 s = qMax<qint64>(0, m_lastRx.secsTo(QDateTime::currentDateTime()));
    ui->labelLastUpdate->setText(s < 60 ? tr("%1 с тому").arg(s)
                                 : s < 3600 ? tr("%1 хв тому").arg(s / 60)
                                            : tr("%1 год тому").arg(s / 3600));
}

void ReconInfo::updateLabels()
{
    // ---- режим ----
    QString mode;
    switch (m_status.mode) {
    case LoggerMode::Test:   mode = tr("перевірка"); break;
    case LoggerMode::Expect: mode = tr("очікування"); break;
    case LoggerMode::Work:   mode = tr("розвідка"); break;
    case LoggerMode::Return: mode = tr("повернення"); break;
    case LoggerMode::Error:  mode = tr("аварія"); break;
    default:                 mode = QStringLiteral("—"); break;
    }
    QString recon;
    switch (m_status.reconMode) {
    case ReconMode::Operator: recon = tr("за командою"); break;
    case ReconMode::Time:     recon = tr("за часом"); break;
    case ReconMode::Distance: recon = tr("за відстанню"); break;
    default: break;
    }
    if (m_status.spectrumStage == SpectrumStage::Preparing || m_status.spectrumStage == SpectrumStage::Collecting)
        recon = tr("набір спектра");
    ui->labelTypeOfRecon->setText(recon.isEmpty() ? tr("Режим: %1").arg(mode)
                                                  : tr("Режим: %1 · %2").arg(mode, recon));

    // ---- стан ----
    QString state = QStringLiteral("—");
    QString color;
    if (m_status.radioSilence) {
        state = tr("радіомовчання");
        color = StatusColor::warning().name();
    } else if (m_hasPos) {
        state = m_inArea ? tr("в області") : tr("поза областю");
        color = m_inArea ? StatusColor::ok().name() : QString();
    }
    ui->labelMovementState->setText(color.isEmpty()
                                        ? tr("Стан: %1").arg(state)
                                        : tr("Стан: %1").arg(QStringLiteral("<span style='color:%1'>%2</span>").arg(color, state)));

    // ---- от последней точки измерения ----
    if (m_hasSave && m_hasPos) {
        const double d = CoordHandler::distanceInMetersBetweenPoints({m_saveLat, m_saveLon}, {m_lat, m_lon});
        ui->labelSavePointDist->setText(tr("Від попередньої: %1 м").arg(qRound(d)));
    } else {
        ui->labelSavePointDist->setText(tr("Від попередньої: —"));
    }

    ui->labelHeight->setText(m_heightCm > 0 ? tr("Висота: %1 м").arg(m_heightCm / 100.0, 0, 'f', 1)
                                            : tr("Висота: —"));
    ui->labelMeasurements->setText(tr("Вимірювань: %1").arg(m_count));
    ui->pushButtonGPSCopy->setEnabled(m_hasPos);
}

void ReconInfo::updateIcons()
{
    ui->labelIcon->setPixmap(IconHelper::createThemedIcon(QStringLiteral(":/icons/svg/bs5/geo-alt.svg"), QSize(22, 22))
                                 .pixmap(22, 22));
    ui->pushButtonGPSCopy->setIcon(IconHelper::createThemedIcon(QStringLiteral(":/icons/svg/bs5/copy.svg")));
}

void ReconInfo::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::PaletteChange)
        updateIcons();
}
