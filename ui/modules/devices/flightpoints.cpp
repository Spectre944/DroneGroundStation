#include "flightpoints.h"
#include "ui/modules/theme/thememanager.h"

#include <QHeaderView>
#include <QItemSelectionModel>
#include <QVBoxLayout>

#include "backend/tables/tablemodel.h"
#include "backend/utilities/utilities.h"
#include "ui/modules/tables/tabledata.h"

FlightPoints::FlightPoints(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(4);

    m_control = new TableControl(this);
    m_control->setTableName(tr("Точки поточного польоту"));
    m_control->setIcon(IconHelper::createThemedIcon(QStringLiteral(":/icons/svg/bs5/geo-alt.svg"), QSize(20, 20)).pixmap(20, 20));
    m_control->setNavigatorBtnVisible(false);
    lay->addWidget(m_control);

    m_model = new SimpleTableModel(this);
    m_model->setHeaderDataFromList({tr("Координати"), tr("БДБГ-15С"), tr("Стан")});

    m_view = new StickyTableView(this);
    m_view->setModel(m_model);
    ThemeManager::setMono(m_view);
    m_view->setTabKeyNavigation(false);
    m_view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setAlternatingRowColors(true);
    m_view->setWordWrap(false);
    m_view->setMinimumHeight(800);
    lay->addWidget(m_view, 1);

    // ручная очистка — только вне разведки (кнопка ещё и недоступна, см. onLoggerStatus)
    connect(m_control, &TableControl::clearRequested, this, [this] {
        if (!m_recon)
            clear();
    });
    connect(m_control, &TableControl::adjustRequested, this, &FlightPoints::adjust);
    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex &current) {
        if (m_selecting || !current.isValid() || current.row() >= m_times.size())
            return;
        emit pointSelected(m_times[current.row()]);
    });
}

void FlightPoints::clear()
{
    m_model->clearData();
    m_times.clear();
}

void FlightPoints::onLoggerStatus(const LoggerStatus &s)
{
    const bool recon = s.mode == LoggerMode::Work;
    if (recon == m_recon)
        return;
    m_recon = recon;
    m_control->setButtonEnabled(TableControl::WidgetType::Clear, !recon);
    if (QWidget *b = m_control->getWidget(TableControl::WidgetType::Clear))
        b->setToolTip(recon ? tr("Очистити можна після закінчення розвідки") : QString());
}

void FlightPoints::adjust()
{
    m_view->resizeColumnsToContents();
    m_view->resizeRowsToContents();
}

void FlightPoints::onMeasurement(const Measurement &m)
{
    const QDateTime t = m.time.toLocalTime();
    const QString coords = tr("Координати\nш: %1\nд: %2\n\nЧас:  %3\nДата: %4")
                               .arg(m.lat, 0, 'f', 6).arg(m.lon, 0, 'f', 6)
                               .arg(t.toString("HH:mm:ss"), t.toString("dd.MM.yyyy"));

    const QString bdbg = tr("ПАЕД: ...... %1\nНа 1 м: .... %2\nВисота: .... %3\nТемп. код: . %4")
                             .arg(RadiationUtils::formatDoseRate(m.paed),
                                  m.hasPaed1m ? RadiationUtils::formatDoseRate(m.paed1m) : QStringLiteral("—"),
                                  m.lidarCm > 0 ? tr("%1 м").arg(m.lidarCm / 100.0, 0, 'f', 1) : QStringLiteral("—"))
                             .arg(m.tempCode);

    // достоверность: причина — по флагам (как в карточке точки на карте)
    QStringList why;
    if (m.flags & MfOutOfArea)   why << tr("поза областю");
    if (m.flags & MfLidarRange)  why << tr("висота поза діапазоном");
    if (m.flags & MfBdbgStat)    why << tr("стан БДБГ");
    if (m.flags & MfDeviceFault) why << tr("відмова приладу");
    const bool bad = !why.isEmpty();
    QString state = tr("Вимір: ..... %1\nДжерело: ... %2\nДостовірна:  %3")
                        .arg(m.id > 0 ? QStringLiteral("#%1").arg(m.id) : QStringLiteral("—"),
                             m.source == DataSource::Sd ? tr("SD-карта") : tr("радіо"),
                             bad ? tr("ні") : tr("так"));
    if (bad)
        state += QLatin1Char('\n') + why.join(QStringLiteral(",\n"));

    m_model->addRow({SimpleTableModel::CellData(coords),
                     SimpleTableModel::CellData(bdbg),
                     SimpleTableModel::CellData(state, bad)});
    m_times << m.time;

    adjust();
    if (!m_view->selectionModel()->hasSelection())
        m_view->scrollToBottom();       // оператор ничего не выбрал — видна последняя точка
}

void FlightPoints::selectByTime(const QDateTime &time)
{
    for (int i = m_times.size() - 1; i >= 0; --i)
        if (m_times[i] == time) {
            m_selecting = true;
            m_view->selectRow(i);
            m_view->scrollTo(m_model->index(i, 0));
            m_selecting = false;
            return;
        }
}
