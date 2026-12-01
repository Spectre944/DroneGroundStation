#include "spectrumview.h"
#include "ui/modules/theme/thememanager.h"
#include "spectrumplot.h"
#include "waterfallplot.h"
#include "ui/components/card/cardheader.h"

#include <QActionGroup>
#include <QMenu>
#include <QComboBox>
#include <QGridLayout>
#include <QStackedWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>

namespace {


} // namespace


SpectrumView::SpectrumView(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    // ---- шапка: значок, «Спектр №N», состояние, меню «⋮» ----
    m_header = new CardHeader(tr("Спектр"), QStringLiteral(":/icons/svg/bs5/bar-chart-line.svg"), this);
    m_title = m_header->title();
    m_state = m_header->state();
    lay->addWidget(m_header);

    // ---- выбор спектра полёта (Р2-14) ----
    auto *pickRow = new QHBoxLayout();
    pickRow->setSpacing(8);
    m_pick = new QComboBox(this);
    m_pick->setMinimumContentsLength(12);
    m_pick->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    pickRow->addWidget(new QLabel(tr("Спектр:"), this));
    pickRow->addWidget(m_pick, 1);
    lay->addLayout(pickRow);

    m_liveHint = new QLabel(this);
    m_liveHint->setWordWrap(true);
    m_liveHint->hide();
    lay->addWidget(m_liveHint);

    // ---- график / водопад; нет спектра — компактная заглушка ----
    m_plot = new SpectrumPlot(this);
    m_waterfall = new WaterfallPlot(this);
    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_plot);
    m_stack->addWidget(m_waterfall);
    m_stack->setMinimumHeight(320);
    lay->addWidget(m_stack, 1);

    m_empty = new QLabel(tr("Спектра ще немає — з'явиться з першою порцією набору"), this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setMinimumHeight(80);
    m_empty->setWordWrap(true);
    ThemeManager::setRole(m_empty, "sm", "secondary");
    lay->addWidget(m_empty);

    // ход набора — прямо под графиком
    m_progress = new QProgressBar(this);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(4);
    m_progress->setRange(0, 1000);
    m_progress->hide();
    lay->addWidget(m_progress);

    // ---- меню «⋮»: всё, что было кнопками и галочками ----
    m_menu = new QMenu(this);
    m_wfAction = m_menu->addAction(tr("Водоспад"));
    m_wfAction->setCheckable(true);
    m_wfAction->setToolTip(tr("Порції набору за часом (зверху вниз) × канали"));
    m_logAction = m_menu->addAction(tr("Логарифмічна шкала"));
    m_logAction->setCheckable(true);
    m_cmpMenu = m_menu->addMenu(tr("Порівняти з"));
    m_menu->addSeparator();
    QAction *reset = m_menu->addAction(tr("Скинути масштаб"));
    QAction *clearAct = m_menu->addAction(tr("Очистити"));
    m_header->setMenu(m_menu);

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);

    connect(m_logAction, &QAction::toggled, m_plot, &SpectrumPlot::setLogScale);
    connect(m_logAction, &QAction::toggled, m_waterfall, &WaterfallPlot::setLogScale);
    connect(m_wfAction, &QAction::toggled, this, [this](bool on) {
        m_stack->setCurrentWidget(on ? static_cast<QWidget *>(m_waterfall) : m_plot);
    });
    connect(m_pick, &QComboBox::activated, this, [this](int i) { pick(m_pick->itemData(i).toInt()); });
    connect(m_cmpMenu, &QMenu::aboutToShow, this, &SpectrumView::fillCompareMenu);
    connect(m_plot, &SpectrumPlot::logScaleChanged, this, [this](bool on) {
        const QSignalBlocker b(m_logAction);
        m_logAction->setChecked(on);
        m_waterfall->setLogScale(on);
    });
    connect(reset, &QAction::triggered, m_plot, &SpectrumPlot::resetZoom);
    connect(clearAct, &QAction::triggered, this, &SpectrumView::clear);
    connect(m_plot, &SpectrumPlot::xRangeChanged, this, &SpectrumView::onRangeChanged);
    connect(m_timer, &QTimer::timeout, this, &SpectrumView::tick);

    m_waterfall->setLogScale(m_logAction->isChecked());
    fillLists();
    updateHeader();
    updateEmpty();
}

/**
    @brief Подменю «Порівняти з»: без сравнения, законченные спектры полёта, идущий набор.
*/
void SpectrumView::fillCompareMenu()
{
    m_cmpMenu->clear();
    auto *group = new QActionGroup(m_cmpMenu);
    auto add = [&](const QString &text, int index) {
        QAction *a = m_cmpMenu->addAction(text);
        a->setCheckable(true);
        a->setChecked(index == m_cmpIndex);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, index] { compareWith(index); });
    };
    add(tr("Без порівняння"), -2);
    for (int i = 0; i < m_list.size(); ++i)
        add(itemText(m_list[i]), i);
    if (!m_archive && m_hasLive && !m_live.info.finished)
        add(tr("Поточний набір"), -1);
}

void SpectrumView::compareWith(int index)
{
    m_cmpIndex = index;
    if (index == -1 && m_hasLive)
        setOverlay(m_live);
    else if (index >= 0 && index < m_list.size())
        setOverlay(m_list[index]);
    else {
        m_cmpIndex = -2;
        clearOverlay();
    }
}

/**
    @brief Нет спектра — вместо пустой сетки графика компактная строка (страница не растягивается).
*/
void SpectrumView::updateEmpty()
{
    m_stack->setVisible(m_has);
    m_empty->setVisible(!m_has);
}


/////////////////////////////////// Данные ///////////////////////////////////

/**
    @brief Живой набор (spectrumUpdated — одна новая порция, spectrumFinished — все порции).
    @note  Порции копятся в m_live — для «водопада» идущего набора. Законченный спектр
           попадает в список спектров текущего полёта. Окно показывает живой набор,
           только если выбран «Поточний» и не открыт прошлый полёт.
*/
void SpectrumView::setSpectrum(const Spectrum &s)
{
    if (m_hasLive && sameSpectrum(m_live.info, s.info) && !s.info.finished) {
        m_live.info = s.info;
        m_live.channels = s.channels;
        m_live.portionList += s.portionList;
    } else {
        m_live = s;                     // новый спектр или законченный (все порции)
    }
    m_hasLive = true;

    if (s.info.finished) {
        bool found = false;
        for (Spectrum &x : m_liveList)
            if (sameSpectrum(x.info, s.info)) {
                x = m_live;
                found = true;
            }
        if (!found)
            m_liveList << m_live;
        if (!m_archive) {
            m_list = m_liveList;
            fillLists();
        }
    } else if (!m_archive && m_pick->count() == 0) {
        fillLists();
    }

    if (!m_archive && m_showing < 0)
        display(m_live);
    updateLiveHint();
}

void SpectrumView::clearLive()
{
    m_liveList.clear();
    m_live = Spectrum();
    m_hasLive = false;
    if (!m_archive) {
        m_list.clear();
        m_showing = -1;
        clear();
        fillLists();
    }
    updateLiveHint();
}

/**
    @brief Прошлый полёт: список — его спектры, показан последний.
*/
void SpectrumView::showFlightSpectra(const QVector<Spectrum> &list, const QString &flightName)
{
    m_archive = true;
    m_flightName = flightName;
    m_list = list;
    clearOverlay();
    fillLists();
    if (m_list.isEmpty()) {
        m_showing = -2;                 // ничего не выбрано
        clear();
    } else {
        pick(m_list.size() - 1);
    }
    updateLiveHint();
}

void SpectrumView::showLive()
{
    m_archive = false;
    m_flightName.clear();
    m_list = m_liveList;
    clearOverlay();
    fillLists();
    pick(-1);
    updateLiveHint();
}

/**
    @brief Щелчок по значку спектра на карте: показать этот спектр.
    @note  Идущий набор — «Поточний»; иначе — по номеру в базе или по номеру и времени начала.
*/
void SpectrumView::openSpectrum(qint64 id, quint16 number, const QDateTime &startTime)
{
    SpectrumInfo want;
    want.id = id;
    want.number = number;
    want.startTime = startTime;
    for (int i = 0; i < m_list.size(); ++i)
        if (sameSpectrum(m_list[i].info, want)) {
            pick(i);
            return;
        }
    if (!m_archive && m_hasLive && sameSpectrum(m_live.info, want))
        pick(-1);
}

bool SpectrumView::sameSpectrum(const SpectrumInfo &a, const SpectrumInfo &b)
{
    if (a.id > 0 && b.id > 0)
        return a.id == b.id;
    return a.number == b.number && a.startTime == b.startTime;
}

QString SpectrumView::itemText(const Spectrum &s) const
{
    const SpectrumInfo &i = s.info;
    QString t = tr("№%1").arg(i.number);
    if (i.startTime.isValid())
        t += QStringLiteral(" · ") + i.startTime.toLocalTime().toString("HH:mm:ss");
    t += QStringLiteral(" · ") + tr("%1 порц.").arg(i.portions);
    t += QStringLiteral(" · ") + tr("%1 мкЗв/год").arg(QLocale().toString(i.lastPaed, 'f', 2));
    if (i.source == DataSource::Sd)
        t += QStringLiteral(" · SD");
    return t;
}

void SpectrumView::fillLists()
{
    const QSignalBlocker b1(m_pick);
    m_pick->clear();
    if (!m_archive)
        m_pick->addItem(tr("Поточний (живий набір)"), -1);
    for (int i = 0; i < m_list.size(); ++i)
        m_pick->addItem(itemText(m_list[i]), i);
    if (m_pick->count() == 0)
        m_pick->addItem(tr("Спектрів у польоті немає"), -2);
    if (m_cmpIndex >= m_list.size())
        compareWith(-2);                // сравниваемый спектр ушёл из списка

    const int at = m_pick->findData(m_showing);
    if (at >= 0)
        m_pick->setCurrentIndex(at);
}

void SpectrumView::pick(int index)
{
    m_showing = index;
    const int at = m_pick->findData(index);
    if (at >= 0) {
        const QSignalBlocker b(m_pick);
        m_pick->setCurrentIndex(at);
    }
    if (index == -1) {
        if (m_hasLive)
            display(m_live);
        else
            clear();
    } else if (index >= 0 && index < m_list.size()) {
        display(m_list[index]);
    }
    if (m_has)
        emit spectrumShown(m_spectrum.info.id, m_spectrum.info.number);
    updateLiveHint();
}

/**
    @brief Подсказка над графиком: показан не идущий набор, а он есть.
*/
void SpectrumView::updateLiveHint()
{
    const bool collecting = m_hasLive && !m_live.info.finished;
    const bool away = m_archive || m_showing != -1;
    if (collecting && away) {
        m_liveHint->setText(tr("<span style='color:#8E6CEF'>Йде набір спектра №%1</span> — "
                               "щоб дивитися його, оберіть «Поточний»%2")
                                .arg(m_live.info.number)
                                .arg(m_archive ? tr(" після повернення до поточного польоту") : QString()));
        m_liveHint->show();
    } else {
        m_liveHint->hide();
    }
}

void SpectrumView::display(const Spectrum &s)
{
    const bool isNew = !m_has || s.info.number != m_spectrum.info.number
                       || s.info.startTime != m_spectrum.info.startTime;
    if (isNew)
        m_seenAt = QDateTime::currentDateTimeUtc();

    m_spectrum = s;
    m_has = true;
    m_plot->setData(s.channels);
    m_waterfall->setPortions(s.portionList);

    if (s.info.finished)
        m_timer->stop();
    else if (!m_timer->isActive())
        m_timer->start();

    updateHeader();
    updateInfo();
    updateEmpty();
}

void SpectrumView::setOverlay(const Spectrum &s)
{
    m_overlayNumber = s.info.number;
    m_plot->setOverlay(s.channels);
    updateInfo();
}

void SpectrumView::clearOverlay()
{
    m_cmpIndex = -2;
    m_overlayNumber = 0;
    m_plot->clearOverlay();
    updateInfo();
}

void SpectrumView::clear()
{
    m_has = false;
    m_spectrum = Spectrum();
    m_overlayNumber = 0;
    m_timer->stop();
    m_plot->clear();
    m_waterfall->clear();
    updateHeader();
    updateEmpty();
}


/////////////////////////////////// Отображение ///////////////////////////////////

void SpectrumView::updateHeader()
{
    if (!m_has) {
        m_title->setText(tr("Спектр"));
        m_state->setText(tr("немає даних"));
        m_progress->hide();
        return;
    }

    const SpectrumInfo &i = m_spectrum.info;
    m_title->setText(tr("Спектр №%1").arg(i.number));
    if (m_archive)
        m_title->setText(m_title->text() + QStringLiteral("  <span style='color:#8E6CEF; font-weight:normal'>%1</span>")
                                               .arg(tr("архівний · політ «%1»").arg(m_flightName.toHtmlEscaped())));

    if (i.finished) {
        m_state->setText(tr("закінчено · %1").arg(stopReasonText(i.stopReason)));
        m_progress->hide();
        return;
    }

    // ход набора — полосой под графиком; время текстом не пишем
    const qint64 elapsed = m_seenAt.isValid() ? m_seenAt.secsTo(QDateTime::currentDateTimeUtc()) : 0;
    m_state->setText(tr("йде набір"));
    if (i.setDurationS > 0) {
        m_progress->setValue(int(qMin<qint64>(1000, elapsed * 1000 / i.setDurationS)));
        m_progress->show();
    } else {
        m_progress->hide();             // до команды «Зупинити» — конца не знаем
    }
}

void SpectrumView::updateInfo()
{
    if (!m_has) {
        m_plot->setInfoLines({});
        return;
    }
    const SpectrumInfo &i = m_spectrum.info;
    const QLocale loc;

    quint64 total = 0;
    for (quint16 v : m_spectrum.channels)
        total += v;

    QStringList lines;
    lines << tr("Порцій: %1").arg(i.portions)
          << tr("Сума: %1 імп.").arg(loc.toString(total))
          << tr("ПАЕД: %1 мкЗв/год").arg(loc.toString(i.lastPaed, 'f', 2))
          << tr("Висота: %1 м").arg(loc.toString(i.lidarCm / 100.0, 'f', 1))
          << QStringLiteral("%1 %2").arg(i.lat, 0, 'f', 5).arg(i.lon, 0, 'f', 5);
    if (i.source == DataSource::Sd)
        lines << tr("Джерело: SD-карта");
    if (m_overlayNumber > 0)
        lines << tr("Пунктир: спектр №%1").arg(m_overlayNumber);
    m_plot->setInfoLines(lines);
}

QString SpectrumView::stopReasonText(SpectrumStopReason r) const
{
    switch (r) {
    case SpectrumStopReason::None:          return tr("—");
    case SpectrumStopReason::Measurement:   return tr("логер повернувся до вимірів");
    case SpectrumStopReason::CommandStop:   return tr("зупинено оператором");
    case SpectrumStopReason::CommandFinish: return tr("закінчено розвідку");
    case SpectrumStopReason::NewArea:       return tr("нова область");
    case SpectrumStopReason::NewSpectrum:   return tr("почався новий спектр");
    case SpectrumStopReason::LoggerError:   return tr("аварія");
    case SpectrumStopReason::TimeElapsed:   return tr("минув заданий час");
    case SpectrumStopReason::ChannelFull:   return tr("канал заповнено (55705)");
    }
    return QString();
}

void SpectrumView::tick()
{
    updateHeader();
}


/////////////////////////////////// Диапазон каналов ///////////////////////////////////

void SpectrumView::onRangeChanged(double from, double to)
{
    // диапазон каналов графика → «водопад» (поля «від / до» убраны: масштаб — мышью на графике)
    m_waterfall->setChannelRange(qMax(0, int(std::ceil(from))),
                                 qMin(CoreConst::SpectrumChannels - 1, int(std::floor(to))));
}
