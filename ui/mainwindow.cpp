#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QMenuBar>
#include <QMenu>
#include <QMessageBox>
#include <QKeySequence>
#include <utility>
#include <QUrl>
#include <QDir>
#include <QDesktopServices>
#include <QSplitter>
#include <QStackedWidget>

#include "map/mappicker.h"
#include "ui/pages/recon/reconpage.h"
#include "ui/pages/database/databasepage.h"
#include "ui/pages/instruments/instrumentspage.h"
#include "ui/pages/settings/settingspage.h"
#include "ui/modules/alarmCenter/alarmdrawer.h"
#include "ui/modules/notifier/notifier.h"
#include "ui/modules/alarmCenter/alarmcenter.h"
#include "ui/modules/eventLog/eventlog.h"
#include "ui/modules/spectrumView/spectrumview.h"
#include "classes/drone_core.h"
#include "ui/modules/coreTexts/coretexts.h"
#include "ui/windows/dronecommands/dronecommandswindow.h"
#include "ui/windows/sdimport/sdimport.h"
#include "ui/windows/csvexport/csvexport.h"
#include "ui/modules/leftMenu/leftmenu.h"
#include "ui/modules/theme/thememanager.h"
#include <memory>
#include <limits>

namespace {
// Путь к карте, если в настройках ещё ничего не выбрано (как было захардкожено раньше)
const char DEFAULT_MAP_FILE[] = "D://Tiles//tiles_ukr_9-16.db";

const char KEY_SPLITTER[] = "ui/mainSplitter";      // ширины [страница, карта] между запусками

constexpr int PAGE_MIN_WIDTH     = 360;   // уже — поля страниц начинают сжиматься
constexpr int PAGE_DEFAULT_WIDTH = 480;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    ThemeManager::apply();              // тема и размеры текста из настроек

    setupMap();
    setupPages();
    setupMenu();
    setupAlarms();
    restoreSplitter();
    setupCore();
}


MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSplitter();
    QMainWindow::closeEvent(event);
}

// ---------------------------------------------------------------------------

void MainWindow::setupMap()
{
    mapWidget = new MapWidget(this);
    m_draw.setwindow(mapWidget);

    QString mapFile = Settings::instance().getValue(SettingsPage::KEY_MAP_FILE).toString();
    if (mapFile.isEmpty())
        mapFile = DEFAULT_MAP_FILE;
    mapWidget->setMapFile(mapFile);

    // Страницы слева, карта справа, между ними — перетаскиваемый разделитель (как в РХБ)
    pageStack = new QStackedWidget(this);
    pageStack->setMinimumWidth(PAGE_MIN_WIDTH);

    mainSplitter = new QSplitter(Qt::Horizontal, this);
    mainSplitter->addWidget(pageStack);
    mainSplitter->addWidget(mapWidget);
    mainSplitter->setStretchFactor(0, 0);       // при изменении окна растёт карта, страница сохраняет ширину
    mainSplitter->setStretchFactor(1, 1);
    mainSplitter->setCollapsible(0, false);     // сворачиваем сами — через меню
    mainSplitter->setCollapsible(1, false);
    mainSplitter->setHandleWidth(6);

    ui->horizontalLayout->addWidget(mainSplitter);

    // "Выбрать на карте" для полей координат (TextEditCoordinates и т.п.)
    mapPicker = new MapPicker(mapWidget, this);
}

void MainWindow::setupPages()
{
    reconPage       = new ReconPage();
    databasePage    = new DatabasePage();
    instrumentsPage = new InstrumentsPage();
    settingsPage    = new SettingsPage();

    pageActions = new QActionGroup(this);
    pageActions->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);

    // Кнопки страниц — левое меню (значки без подписей); строка меню — для команд
    leftMenu = new LeftMenu(this);
    ui->horizontalLayout->insertWidget(0, leftMenu);

    addPage(tr("Прилади"),      instrumentsPage, ":/icons/svg/bs5/house.svg");
    addPage(tr("База даних"),   databasePage,    ":/icons/svg/bs5/database.svg");
    addPage(tr("Розвідка"),     reconPage,       ":/icons/svg/bs5/geo-alt.svg");
    addPage(tr("Налаштування"), settingsPage,    ":/icons/svg/bs5/gear.svg", true);

    // --- связи страниц с картой ---
    connect(settingsPage, &SettingsPage::mapFileSelected, mapWidget, &MapWidget::setMapFile);
    // Тема или размер текста изменены — применить сейчас или после перезапуска
    connect(settingsPage, &SettingsPage::styleChangeRequested, this, [this](int themeId) {
        ThemeManager::requestChange(this, themeId);
    });

    connect(databasePage, &DatabasePage::archivePointsLoaded,          mapWidget, &MapWidget::setArchivePoints);
    connect(databasePage, &DatabasePage::clearArchiveMapDataRequested, mapWidget, &MapWidget::clearArchiveThreadLayerData);
    connect(databasePage, &DatabasePage::archiveTableThreatClicked,    mapWidget, &MapWidget::selectArchivePoint);
    connect(databasePage, &DatabasePage::querySearchAreaFormed,        mapWidget, &MapWidget::activeSearchAreaRecived);
    // Полигон с карты → фильтр «В заданій області» (без окна ввода координат)
    connect(mapWidget, &MapWidget::searchAreaSet, this, [this](const QString &area) {
        databasePage->setSearchArea(area);
        NotificationManager::showInfo(tr("Область пошуку встановлено — натисніть «Пошук» на сторінці «База даних»"));
    });
    connect(mapWidget, &MapWidget::archiveThreatClicked,  databasePage, &DatabasePage::onArchiveThreatClicked);
    connect(mapWidget, &MapWidget::centerPositionChanged, databasePage, &DatabasePage::onCenterMarkerChanged);
}

void MainWindow::setupMenu()
{
    QMenuBar *bar = menuBar();

    // ---- «Розвідка»: команды текущему полёту ----
    // Доступность «Закінчити розвідку» — по DroneCore::allowedCommandsChanged (setupCore)
    QMenu *flight = bar->addMenu(tr("Розвідка"));
    actFinishRecon = flight->addAction(tr("Закінчити розвідку"));
    actFinishRecon->setToolTip(tr("ID08: логер закриває файл області і переходить у «Повернення»"));
    actFinishRecon->setEnabled(false);

    // «Завершити політ» — то же, что кнопка на странице «Розвідка» (с её подтверждением)
    actFinishFlight = flight->addAction(tr("Завершити політ"));
    actFinishFlight->setEnabled(false);
    connect(actFinishFlight, &QAction::triggered, reconPage, &ReconPage::requestFinishFlight);

    // Окно команд ID05–ID14 (Р2-4)
    flight->addSeparator();
    commandsWindow = new DroneCommandsWindow(this);
    commandsWindow->hide();
    actCommands = flight->addAction(tr("Команди дрону…"));
    actCommands->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    connect(actCommands, &QAction::triggered, this, [this] {
        commandsWindow->show();
        commandsWindow->raise();
        commandsWindow->activateWindow();
    });

    // Видно только при просмотре прошлого полёта — то же, что кнопка на плашке карты
    flight->addSeparator();
    actReturnLive = flight->addAction(tr("Повернутися до поточного польоту"));
    actReturnLive->setVisible(false);
    connect(actReturnLive, &QAction::triggered, this, &MainWindow::returnToCurrentFlight);

    // ---- «Бази даних»: архив ----
    QMenu *data = bar->addMenu(tr("Бази даних"));
    actOpenFlight = data->addAction(tr("Відкрити політ…"));
    actOpenFlight->setToolTip(tr("Список польотів на сторінці «База даних»"));
    connect(actOpenFlight, &QAction::triggered, this, [this] {
        showPage(pageStack->indexOf(databasePage));
        databasePage->showFlights();
    });

    // Импорт SD (Р2-6)
    data->addSeparator();
    sdImportWindow = new SdImport(this);
    sdImportWindow->hide();
    actSdImport = data->addAction(tr("Імпорт з SD-карти…"));
    connect(actSdImport, &QAction::triggered, this, [this] {
        sdImportWindow->show();
        sdImportWindow->raise();
        sdImportWindow->activateWindow();
    });
    // Экспорт CSV (Р2-7)
    csvExportWindow = new CsvExportWindow(this);
    csvExportWindow->hide();
    actCsvExport = data->addAction(tr("Експорт у CSV…"));
    connect(actCsvExport, &QAction::triggered, this, [this] { csvExportWindow->open(); });

    // ---- «Вигляд»: страницы (те же действия, что в левом меню) ----
    QMenu *view = bar->addMenu(tr("Вигляд"));
    for (const Page &page : std::as_const(pages))
        view->addAction(page.action);
    view->addSeparator();
    actCollapse = view->addAction(tr("Згорнути панель"));
    actCollapse->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    connect(actCollapse, &QAction::triggered, this, &MainWindow::hidePages);

    // ---- «Довідка» ----
    QMenu *help = bar->addMenu(tr("Довідка"));
    help->addAction(tr("Про програму"), this, [this] {
        QString text = tr("<b>Наземне ПО «ДРОН-1»</b><br>"
                         "Оператор радіаційної розвідки<br><br>");
        if (!QCoreApplication::applicationVersion().isEmpty())
            text += tr("Версія: %1<br>").arg(QCoreApplication::applicationVersion());
        text += tr("Збірка: %1<br>Qt %2").arg(QStringLiteral(__DATE__), QString::fromLatin1(qVersion()));
        QMessageBox::about(this, tr("Про програму"), text);
    });

    indicatorPanel = new IndicatorPanel(bar);
    bar->setCornerWidget(indicatorPanel, Qt::TopRightCorner);

    updateFlightActions();
}

/**
    @brief «Завершити політ» — есть текущий полёт и не открыт прошлый;
           «Повернутися до поточного» — только при просмотре прошлого.
*/
void MainWindow::updateFlightActions()
{
    if (!actFinishFlight)
        return;
    actFinishFlight->setEnabled(currentSession.id > 0 && !viewingSession);
    actReturnLive->setVisible(viewingSession);
}

void MainWindow::setupAlarms()
{
    // Шторка тревог у правого края карты
    alarmDrawer = new AlarmDrawer(mapWidget);

    // TODO (шаг 3, заглушка ядра): подключить к DroneCore
    //   connect(core, &DroneCore::alarm,             alarmDrawer->center(), &AlarmCenter::onAlarm);
    //   connect(core, &DroneCore::alarmAcknowledged, alarmDrawer->center(), &AlarmCenter::onAlarmAcknowledged);
    //   connect(alarmDrawer->center(), &AlarmCenter::acknowledgeRequested, core, &DroneCore::acknowledgeAlarm);
    //   connect(alarmDrawer->center(), &AlarmCenter::showOnMapRequested, mapWidget, ...центрировать карту...);
}

// ---------------------------------------------------------------------------
//  Ядро (DroneCore)
// ---------------------------------------------------------------------------

/**
    @brief Создание ядра и подключение его сигналов к панелям окна.
    @note  Сейчас за DroneCore стоит заглушка ядра (порт «STUB», тестовые данные).
           Каждый блок — одна панель: что она получает от ядра и что отправляет в него.
*/
void MainWindow::setupCore()
{
    core = new DroneCore(this);     // родитель — окно: удаляется вместе с ним, деструктор остановит поток ядра

    // ---- панель индикаторов (верхний правый угол): связь, режим, спектр, радиомолчание, батарея, полёт ----
    connect(core, &DroneCore::linkStatusChanged,   indicatorPanel, &IndicatorPanel::onLinkStatus);
    connect(core, &DroneCore::loggerStatusChanged, indicatorPanel, &IndicatorPanel::onLoggerStatus);
    connect(core, &DroneCore::sessionStarted,      indicatorPanel, &IndicatorPanel::onSessionStarted);
    connect(core, &DroneCore::sessionFinished,     indicatorPanel, &IndicatorPanel::onSessionFinished);
    // sessionData (просмотр прошлого полёта) — см. блок «полёты (Р2-2)» ниже

    // ---- страница «Налаштування»: радиомодем, приборы логгера, окно предполётной проверки ----
    connect(core, &DroneCore::linkStatusChanged,      settingsPage, &SettingsPage::onLinkStatus);
    connect(core, &DroneCore::loggerStatusChanged,    settingsPage, &SettingsPage::onLoggerStatus);
    connect(core, &DroneCore::routePoint,             settingsPage, &SettingsPage::onRoutePoint);
    connect(core, &DroneCore::allowedCommandsChanged, settingsPage, &SettingsPage::onAllowedCommands);
    connect(settingsPage, &SettingsPage::commandRequested, core, [this](const CommandRequest &r) {
        core->sendCommand(r);                               // ID01 / ID02 / ID03 из окна проверки
    });
    // приборы: пришёл пакет прибора — «Останнє оновлення» с нуля
    connect(core, &DroneCore::measurement,     settingsPage, &SettingsPage::onMeasurement);
    connect(core, &DroneCore::spectrumUpdated, settingsPage, &SettingsPage::onSpectrum);
    // радиомодем (Р2-1): список портов, «Підключити» / «Відключити» в окне прибора
    settingsPage->setPortProvider([this] { return core->availablePorts(); });
    connect(settingsPage, &SettingsPage::portOpenRequested,  core, &DroneCore::openPort);
    connect(settingsPage, &SettingsPage::portCloseRequested, core, &DroneCore::closePort);
    // настройки ядра (Р2-5, часть): пороги ПАЕД, сетка — после «Зберегти»
    connect(settingsPage, &SettingsPage::coreSettingsChanged, core, [this](const CoreSettings &s) {
        core->applySettings(s);
        mapWidget->setDoseThresholds(s.warnLevel, s.alarmLevel);
        instrumentsPage->timeSeriesView()->setThresholds(s.warnLevel, s.alarmLevel);
        instrumentsPage->bdbg()->setThresholds(s.warnLevel, s.alarmLevel);
    });

    // ---- страница «Розвідка» (Р2-3): область, проверка ядром, ID04 ----
    connect(mapWidget, &MapWidget::reconAssigned, reconPage, &ReconPage::onAreaAssigned);
    connect(mapWidget, &MapWidget::reconCleared,  reconPage, &ReconPage::onAreaCleared);
    connect(mapWidget, &MapWidget::reconAssigned, core, [this](const QVector<smappoint> &pts, bool isRoute) {
        QVector<GeoPoint> v;
        v.reserve(pts.size());
        for (const smappoint &p : pts) {
            GeoPoint g;
            g.lat = p.latt;
            g.lon = p.longt;
            v.append(g);
        }
        core->checkArea(v, isRoute);                        // ответ — areaChecked
    });
    connect(reconPage, &ReconPage::areaEdited, mapWidget, &MapWidget::setReconArea);
    connect(core, &DroneCore::areaChecked, reconPage, &ReconPage::onAreaChecked);
    connect(core, &DroneCore::areaChecked, mapWidget, [this](const AreaCheck &c) {
        mapWidget->setReconCheck(c.ok, c.vertex, CoreTexts::areaError(c));
    });
    connect(core, &DroneCore::allowedCommandsChanged, reconPage, &ReconPage::onAllowedCommands);
    connect(core, &DroneCore::linkStatusChanged,      reconPage, &ReconPage::onLinkStatus);
    connect(core, &DroneCore::loggerStatusChanged,    reconPage, &ReconPage::onLoggerStatus);
    connect(core, &DroneCore::commandFinished,        reconPage, &ReconPage::onCommandFinished);
    connect(core, &DroneCore::sessionStarted,  reconPage, &ReconPage::onSessionStarted);
    connect(core, &DroneCore::sessionFinished, reconPage, &ReconPage::onSessionFinished);
    connect(reconPage, &ReconPage::startFlightRequested,  core, &DroneCore::startSession);
    connect(reconPage, &ReconPage::finishFlightRequested, core, &DroneCore::finishSession);
    connect(reconPage, &ReconPage::sendRequested, core, [this](const CommandRequest &r) {
        reconPage->onCommandSent(core->sendCommand(r));
    });
    connect(settingsPage, &SettingsPage::reconDefaultsChanged, reconPage, &ReconPage::setDefaults);
    // «Підготувати для розвідки» на карте — сразу открыть страницу, где область отправляется
    connect(mapWidget, &MapWidget::reconPrepareRequested, this, [this] {
        showPage(pageStack->indexOf(reconPage));
    });
    // Логер принял ID04 — на карте «Активна область» (сплошная), черновик больше не рисуется
    connect(core, &DroneCore::commandFinished, mapWidget, [this](const CommandOutcome &o) {
        if (o.request.id == 4 && o.result == CommandResult::Done)
            mapWidget->setActiveReconArea(o.request, o.finishTime);
    });
    // «Дії → Закінчити розвідку» (ID08): после «Виконано» активная область снимается с карты
    auto finishState = std::make_shared<QPair<bool, bool>>(false, false);   // ID08 разрешена, ждём ответ
    auto updateFinish = [this, finishState] {
        actFinishRecon->setEnabled(finishState->first && !finishState->second && finishReconSeq == 0);
    };
    connect(core, &DroneCore::allowedCommandsChanged, this, [finishState, updateFinish](const QList<quint8> &ids) {
        finishState->first = ids.contains(quint8(8));
        updateFinish();
    });
    connect(core, &DroneCore::linkStatusChanged, this, [finishState, updateFinish](const LinkStatus &st) {
        finishState->second = st.commandPending;
        updateFinish();
    });
    connect(actFinishRecon, &QAction::triggered, this, [this, updateFinish] {
        const auto answer = QMessageBox::question(this, tr("Закінчити розвідку"),
            tr("Логер закриє файл поточної області, зупинить вимірювання і перейде в режим «Повернення».\n\n"
               "Закінчити розвідку?"));
        if (answer != QMessageBox::Yes)
            return;
        CommandRequest r;
        r.id = 8;
        // Номер ещё не известен: если итог придёт прямо внутри sendCommand (заглушка в
        // потоке интерфейса), обработчик узнает «свою» команду по этому значению
        finishReconSeq = std::numeric_limits<quint32>::max();
        const quint32 seq = core->sendCommand(r);
        if (finishReconSeq == std::numeric_limits<quint32>::max())
            finishReconSeq = seq;           // итог ещё не пришёл — ждём по номеру
        updateFinish();
    });
    connect(core, &DroneCore::commandFinished, this, [this, updateFinish](const CommandOutcome &o) {
        if (o.request.id != 8)
            return;
        if (o.result == CommandResult::Done) {
            mapWidget->clearActiveReconArea();
            NotificationManager::showSuccess(tr("Логер перейшов у режим «Повернення»"), tr("Розвідку закінчено"));
        }
        const bool ours = finishReconSeq != 0 &&
                          (o.request.seq == finishReconSeq || finishReconSeq == std::numeric_limits<quint32>::max());
        if (!ours)
            return updateFinish();
        if (o.result != CommandResult::Done)
            NotificationManager::showError(CoreTexts::outcome(o), tr("Розвідку не закінчено"));
        finishReconSeq = 0;
        updateFinish();
    });

    // Порт открыт заново — ядро забывает принятую область (CoreEngine::openPort), карта тоже
    connect(core, &DroneCore::linkStatusChanged, mapWidget,
            [this, prev = std::make_shared<LinkState>(LinkState::Closed)](const LinkStatus &st) {
        if (*prev == LinkState::Closed && st.state != LinkState::Closed)
            mapWidget->clearActiveReconArea();
        *prev = st.state;
    });

    // ---- карта: дрон и путь, точки измерений, тепловая карта ----
    connect(core, &DroneCore::routePoint, mapWidget, [this](const RoutePoint &p) {
        mapWidget->updateDronePosition(p.lat, p.lon);
    });
    connect(core, &DroneCore::measurement, mapWidget, &MapWidget::onMeasurement);
    connect(core, &DroneCore::gridUpdated, mapWidget, &MapWidget::onGridUpdated);

    // ---- шторка тревог: тревоги, «Бачу», показать на карте (тосты показывает сама шторка) ----
    AlarmCenter *alarms = alarmDrawer->center();
    connect(core, &DroneCore::alarm,             alarms, &AlarmCenter::onAlarm);
    connect(core, &DroneCore::alarmAcknowledged, alarms, &AlarmCenter::onAlarmAcknowledged);
    connect(alarms, &AlarmCenter::acknowledgeRequested, core, &DroneCore::acknowledgeAlarm);
    connect(alarms, &AlarmCenter::showOnMapRequested, mapWidget, [this](double lat, double lon) {
        smappoint pt;
        pt.latt  = lat;
        pt.longt = lon;
        mapWidget->setCenter(pt);
    });

    // ---- страница «Прилади»: журнал событий и спектр (Р2-11: доступ через InstrumentsPage) ----
    if (auto *log = instrumentsPage->eventLog()) {
        connect(core, &DroneCore::event,           log, &EventLog::onEvent);
        connect(core, &DroneCore::commandFinished, log, &EventLog::onCommandFinished);
        connect(core, &DroneCore::alarm,           log, &EventLog::onAlarm);
        connect(core, &DroneCore::coreError,       log, &EventLog::onCoreError);
    }
    if (auto *spectrum = instrumentsPage->spectrumView()) {
        connect(core, &DroneCore::spectrumUpdated,  spectrum, &SpectrumView::setSpectrum);
        connect(core, &DroneCore::spectrumFinished, spectrum, &SpectrumView::setSpectrum);
        connect(core, &DroneCore::sessionStarted,   spectrum, &SpectrumView::clearLive);

        // Р2-14: значки спектров на карте; щелчок — спектр на странице «Прилади»
        connect(core, &DroneCore::spectrumUpdated,  mapWidget, &MapWidget::onSpectrum);
        connect(core, &DroneCore::spectrumFinished, mapWidget, &MapWidget::onSpectrum);
        connect(core, &DroneCore::sessionStarted,   mapWidget, &MapWidget::clearLiveSpectra);
        connect(mapWidget, &MapWidget::spectrumClicked, this,
                [this, spectrum](qint64 id, quint16 number, const QDateTime &start) {
            showPage(pageStack->indexOf(instrumentsPage));
            instrumentsPage->showSpectrum(true);
            spectrum->openSpectrum(id, number, start);
        });
        connect(spectrum, &SpectrumView::spectrumShown, mapWidget, &MapWidget::selectSpectrum);
    }

    // ---- карточки «Прилади»: сводка полёта и БДБГ-15С (живые данные) ----
    ReconInfo *recon = instrumentsPage->reconInfo();
    connect(core, &DroneCore::routePoint,          recon, &ReconInfo::onRoutePoint);
    connect(core, &DroneCore::measurement,         recon, &ReconInfo::onMeasurement);
    connect(core, &DroneCore::loggerStatusChanged, recon, &ReconInfo::onLoggerStatus);
    connect(core, &DroneCore::sessionStarted,      recon, &ReconInfo::onSessionStarted);
    connect(core, &DroneCore::sessionFinished,     recon, &ReconInfo::onSessionFinished);
    BdbgWidget *bdbg = instrumentsPage->bdbg();
    connect(core, &DroneCore::measurement,         bdbg, &BdbgWidget::onMeasurement);
    connect(core, &DroneCore::loggerStatusChanged, bdbg, &BdbgWidget::onLoggerStatus);
    connect(core, &DroneCore::spectrumUpdated,     bdbg, &BdbgWidget::setSpectrum);
    connect(core, &DroneCore::spectrumFinished,    bdbg, &BdbgWidget::setSpectrum);

    // Точки текущего полёта: таблица ↔ карта
    FlightPoints *points = instrumentsPage->flightPoints();
    connect(core, &DroneCore::measurement,    points, &FlightPoints::onMeasurement);
    connect(core, &DroneCore::sessionStarted, points, &FlightPoints::clear);
    connect(core, &DroneCore::loggerStatusChanged, points, &FlightPoints::onLoggerStatus);
    connect(points, &FlightPoints::pointSelected, mapWidget, &MapWidget::selectLiveMeasurement);
    connect(mapWidget, &MapWidget::measurementClicked, this, [this, points](qint64, int index) {
        if (mapWidget->isViewingSession())
            return;
        const Measurement m = mapWidget->liveMeasurement(index);
        if (m.time.isValid())
            points->selectByTime(m.time);
    });

    // ---- графики по времени полёта (Р2-9): текущий — живые измерения, прошлый — по запросу ----
    TimeSeriesView *series = instrumentsPage->timeSeriesView();
    connect(core, &DroneCore::measurement,     series, &TimeSeriesView::appendLive);
    connect(core, &DroneCore::timeSeriesReady, series, &TimeSeriesView::onTimeSeriesReady);
    connect(core, &DroneCore::sessionStarted,  series, [series](const SessionInfo &info) {
        series->clearLive(info.name);
    });

    // ---- окно команд ID05–ID14 (Р2-4) ----
    connect(core, &DroneCore::allowedCommandsChanged, commandsWindow, &DroneCommandsWindow::onAllowedCommands);
    connect(core, &DroneCore::linkStatusChanged,      commandsWindow, &DroneCommandsWindow::onLinkStatus);
    connect(core, &DroneCore::loggerStatusChanged,    commandsWindow, &DroneCommandsWindow::onLoggerStatus);
    connect(core, &DroneCore::commandFinished,        commandsWindow, &DroneCommandsWindow::onCommandFinished);
    connect(commandsWindow, &DroneCommandsWindow::sendRequested, core, [this](const CommandRequest &r) {
        commandsWindow->onCommandSent(core->sendCommand(r));
    });

    // ---- импорт SD (Р2-6) ----
    connect(sdImportWindow, &SdImport::importRequested, core, &DroneCore::importSd);
    connect(core, &DroneCore::sdProgress, sdImportWindow, &SdImport::onSdProgress);
    connect(core, &DroneCore::sdImported, sdImportWindow, &SdImport::onSdImported);
    connect(sdImportWindow, &SdImport::openFlightRequested, this, [this] {
        // Данные SD добавлены в текущий полёт, а если его нет — в последний
        if (currentSession.id > 0) {
            openFlight(currentSession.id);
        } else {
            openLatestAfterList = true;
            core->listSessions();
        }
    });

    // ---- экспорт CSV (Р2-7): окно и быстрый экспорт из ПКМ по полёту ----
    connect(csvExportWindow, &CsvExportWindow::flightsRequested, core, &DroneCore::listSessions);
    connect(core, &DroneCore::sessionsListed, csvExportWindow, &CsvExportWindow::onSessionsListed);
    connect(csvExportWindow, &CsvExportWindow::exportRequested, this,
            [this](qint64 id, const QString &folder, quint32 parts) {
        exportOwner = ExportOwner::Window;
        core->exportCsv(id, folder, parts);
    });
    connect(databasePage, &DatabasePage::quickExportRequested,  this, &MainWindow::quickExport);
    connect(databasePage, &DatabasePage::exportWindowRequested, csvExportWindow, &CsvExportWindow::open);
    connect(core, &DroneCore::exportFinished, this, [this](bool ok, const QString &path) {
        const ExportOwner owner = std::exchange(exportOwner, ExportOwner::None);
        if (owner == ExportOwner::Window) {
            csvExportWindow->onExportFinished(ok, path);    // может сразу отправить следующий полёт
        } else if (owner == ExportOwner::Quick) {
            if (ok)
                NotificationManager::showAction(NotificationManager::Success,
                                                QDir::toNativeSeparators(path), tr("Експорт CSV — збережено"),
                                                tr("Відкрити папку"), [path] {
                                                    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
                                                });
            else
                NotificationManager::showError(path, tr("Експорт CSV — помилка"));
        }
    });

    // ---- полёты (Р2-2): список в «База даних», просмотр прошлого на карте ----
    connect(databasePage, &DatabasePage::flightsRequested, core, &DroneCore::listSessions);
    connect(databasePage, &DatabasePage::pointsRequested,  core, &DroneCore::queryArchive);
    connect(core, &DroneCore::sessionsListed, databasePage, &DatabasePage::onSessionsListed);
    connect(core, &DroneCore::archiveResult,  databasePage, &DatabasePage::onArchiveResult);
    connect(databasePage, &DatabasePage::openFlightRequested, this, &MainWindow::openFlight);
    connect(core, &DroneCore::sessionsListed, this, [this](const QVector<SessionInfo> &list) {
        if (!openLatestAfterList)
            return;
        openLatestAfterList = false;
        if (!list.isEmpty())
            openFlight(list.first().id);                    // ядро даёт новые сверху
        else
            NotificationManager::showWarning(tr("У базі ще немає польотів"));
    });
    connect(core, &DroneCore::sessionStarted, this, [this](const SessionInfo &info) {
        currentSession = info;
        databasePage->setCurrentSession(info.id);
        csvExportWindow->setCurrentSession(info.id);
        updateFlightActions();
    });
    connect(core, &DroneCore::sessionFinished, this, [this](const SessionInfo &info) {
        if (info.id == currentSession.id) {
            currentSession = SessionInfo();
            databasePage->setCurrentSession(-1);
            csvExportWindow->setCurrentSession(-1);
        }
        updateFlightActions();
    });
    connect(core, &DroneCore::sessionData, this, [this](const SessionData &d) {
        if (restoringLive && d.info.id == currentSession.id) {
            restoringLive = false;
            applyLiveRestore(d);
        } else {
            applySessionView(d);
        }
    });
    connect(mapWidget, &MapWidget::sessionViewCloseRequested, this, &MainWindow::returnToCurrentFlight);

    // ---- ошибки ядра (порт, база) — уведомлением ----
    connect(core, &DroneCore::coreError, this, [](const QString &source, const QString &text) {
        NotificationManager::showError(source + ": " + text);
    });

    // ---- запуск ----
    const CoreSettings settings = settingsPage->coreSettings();     // из файла настроек (Р2-5)
    mapWidget->setDoseThresholds(settings.warnLevel, settings.alarmLevel);
    instrumentsPage->timeSeriesView()->setThresholds(settings.warnLevel, settings.alarmLevel);
    instrumentsPage->bdbg()->setThresholds(settings.warnLevel, settings.alarmLevel);
    core->applySettings(settings);

    // Порт — тот, что выбрали в прошлый раз (Р2-1). Его нет в системе — не открываем, сообщаем
    const QString port = settingsPage->savedPort();
    if (port == QLatin1String("STUB") || core->availablePorts().contains(port))
        core->openPort(port);
    else if (!port.isEmpty())
        NotificationManager::showWarning(tr("Порт %1 не знайдено. Виберіть порт: Налаштування → Радіомодем.").arg(port),
                                         tr("Радіомодем не підключено"));
}

// ---------------------------------------------------------------------------
//  Страницы
// ---------------------------------------------------------------------------

void MainWindow::addPage(const QString &title, QWidget *widget, const QString &svgPath, bool bottom)
{
    const int index = pageStack->addWidget(widget);

    Page page;
    page.widget = widget;
    page.action = new QAction(title, this);
    page.action->setCheckable(true);
    page.action->setShortcut(QKeySequence(Qt::CTRL | Qt::Key(Qt::Key_1 + index)));
    page.action->setToolTip(QStringLiteral("%1 (%2)").arg(title, page.action->shortcut().toString(QKeySequence::NativeText)));
    pageActions->addAction(page.action);
    connect(page.action, &QAction::triggered, this, [this, index] { togglePage(index); });

    if (bottom)
        leftMenu->addBottomPage(page.action, svgPath);
    else
        leftMenu->addPage(page.action, svgPath);

    pages.append(page);
}

void MainWindow::togglePage(int index)
{
    // Повторное нажатие на открытую страницу сворачивает стек — карта на всю ширину
    if (pageStack->isVisible() && pageStack->currentIndex() == index)
        hidePages();
    else
        showPage(index);
}

void MainWindow::showPage(int index)
{
    pageStack->setCurrentIndex(index);
    pages.at(index).action->setChecked(true);

    if (!pageStack->isVisible()) {
        pageStack->show();
        if (lastSizes.size() == 2 && lastSizes.at(0) > 0)
            mainSplitter->setSizes(lastSizes);
    }
}

void MainWindow::hidePages()
{
    if (pageStack->isVisible())
        lastSizes = mainSplitter->sizes();
    pageStack->hide();
    for (const Page &page : std::as_const(pages))
        page.action->setChecked(false);
}

// ---------------------------------------------------------------------------
//  Ширина страницы между запусками
// ---------------------------------------------------------------------------

void MainWindow::restoreSplitter()
{
    // Хранится как «ширина страницы,ширина карты», например «480,1200»
    const QStringList parts = Settings::instance().getValue(KEY_SPLITTER).toString().split(',');
    int page = PAGE_DEFAULT_WIDTH, map = 1000;
    if (parts.size() == 2) {
        page = qMax(PAGE_MIN_WIDTH, parts.at(0).toInt());
        map  = qMax(1, parts.at(1).toInt());
    }
    lastSizes = {page, map};
    mainSplitter->setSizes(lastSizes);
    hidePages();    // при запуске — только карта, как было с боковыми панелями
}

void MainWindow::saveSplitter()
{
    // Ширина открытой страницы; если стек свёрнут — последней открытой
    if (pageStack->isVisible())
        lastSizes = mainSplitter->sizes();
    if (lastSizes.size() != 2)
        return;

    Settings::instance().setValue(KEY_SPLITTER, QStringLiteral("%1,%2").arg(lastSizes.at(0)).arg(lastSizes.at(1)));
    Settings::instance().saveSettings();
}

// ---------------------------------------------------------------------------
//  Полёты (Р2-2): просмотр прошлого полёта и возврат к текущему
// ---------------------------------------------------------------------------

/**
    @brief ПКМ по полёту → «Експортувати в CSV»: все части в <папка программы>/export,
           имена файлов — от ядра; итог — уведомлением с кнопкой «Відкрити папку».
*/
void MainWindow::quickExport(qint64 sessionId)
{
    if (exportOwner != ExportOwner::None || csvExportWindow->isBusy()) {
        NotificationManager::showWarning(tr("Зачекайте — триває попередній експорт"));
        return;
    }
    exportOwner = ExportOwner::Quick;
    core->exportCsv(sessionId, CsvExportWindow::defaultFolder(), ExAll);
}

void MainWindow::openFlight(qint64 sessionId)
{
    if (sessionId <= 0)
        return;
    restoringLive = false;
    core->openSession(sessionId);       // ответ — sessionData → applySessionView
}

/**
    @brief Открыт прошлый полёт: карта, журнал, тревоги, индикатор — его данные;
           отправка команд недоступна (readOnly). Живые данные при этом пишутся в базу.
*/
void MainWindow::applySessionView(const SessionData &d)
{
    viewingSession = true;
    mapWidget->showSessionView(d);
    alarmDrawer->center()->setAlarms(d.alarms);
    if (auto *log = instrumentsPage->eventLog())
        log->loadSession(d);
    instrumentsPage->timeSeriesView()->showArchive(d.info.id, d.info.name);
    instrumentsPage->spectrumView()->showFlightSpectra(d.spectra, d.info.name);
    core->requestTimeSeries(d.info.id);             // ответ — timeSeriesReady → графики
    indicatorPanel->onSessionOpened(d.info);
    reconPage->setReadOnly(true);
    commandsWindow->setReadOnly(true);
    updateFlightActions();
    NotificationManager::showInfo(tr("Перегляд польоту «%1»").arg(d.info.name));
}

/**
    @brief «Повернутися до поточного»: карта — живые точки и сетка (MapWidget их копил);
           журнал и тревоги — из базы текущего полёта (перечитываем его), если он есть.
*/
void MainWindow::returnToCurrentFlight()
{
    if (!viewingSession)
        return;
    viewingSession = false;
    mapWidget->closeSessionView();
    instrumentsPage->timeSeriesView()->showLive();
    instrumentsPage->spectrumView()->showLive();
    reconPage->setReadOnly(false);
    commandsWindow->setReadOnly(false);
    updateFlightActions();

    if (currentSession.id > 0) {
        restoringLive = true;
        core->openSession(currentSession.id);     // ответ — sessionData → applyLiveRestore
        indicatorPanel->onSessionStarted(currentSession);
    } else {
        alarmDrawer->center()->setAlarms({});
        if (auto *log = instrumentsPage->eventLog())
            log->loadSession(SessionData());
        SessionInfo none;
        indicatorPanel->onSessionFinished(none);
    }
}

void MainWindow::applyLiveRestore(const SessionData &d)
{
    alarmDrawer->center()->setAlarms(d.alarms);
    if (auto *log = instrumentsPage->eventLog())
        log->loadSession(d);
    indicatorPanel->onSessionStarted(currentSession);
}
