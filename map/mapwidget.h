#pragma once
// ============================================================================
//  mapwidget.h - виджет карты и все его слои.
//
//  ИЗ ПРОЕКТА (как и раньше, не определяются здесь):
//    TILE_SIZE, MIN_ZOOM, MAX_ZOOM, DRAG_THRESHOLD, GPS_DATA_TIMEOUT_MS,
//    CoordPairD, gpsData, airmarData, GeometryInfoWidget, mapcore/mapdraw/cdirprovider.
// ============================================================================

#include <functional>
#include <memory>

#include <QWidget>
#include <QObject>
#include <QList>
#include <QVector>
#include <QPair>
#include <QVariant>
#include <QImage>
#include <QPixmap>
#include <QPainter>
#include <QColor>
#include <QPoint>
#include <QPointF>
#include <QLineF>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QDateTime>
#include <QtMath>

#include "mapcore.h"        // smappoint, smarker, mapcore   (поправьте под ваши заголовки)
#include "maplayer.h"
#include "drawinglayer.h"
#include "doselayers.h"
#include "sessionviewlayer.h"
#include "spectrumlayer.h"
#include "coords/coordhandler.h"   // CoordHandler
#include "settings/settings.h"       // Settings
#include "utilities/utilities.h"
#include "data_types/data_types.h"

class QMenu;
namespace Ui { class MapWidget; }
class QPushButton;
class QMouseEvent;
class QWheelEvent;
class QKeyEvent;
class QContextMenuEvent;
class QResizeEvent;
class QPaintEvent;
class DoseTestFlight;
class QLabel;
class QFrame;

extern mapcore m_core;

// ============================================================================
//  ОСТАВИТЬ КАК ЕСТЬ: class MapLayer и class DrawingLayer из вашего текущего mapwidget.h
//  (в загруженных файлах их не было). Вставьте их сюда, выше всего остального.
//
//  В MapLayer добавить ОДНУ виртуальную функцию:
//      virtual void buildContextMenu(const QPoint &pos, QMenu &menu)
//      { Q_UNUSED(pos) Q_UNUSED(menu) }
//
//  Код ниже предполагает: MapLayer(QObject *parent), setVisible(bool)/isVisible(),
//  сигнал updateRequested(); у DrawingLayer - сигналы
//      polygonFinished(const QVector<smappoint>&), lineFinished(const QVector<smappoint>&).
// ============================================================================

// ======================================================================
// Геометрические помощники
// ======================================================================

// Общие геометрические помощники для слоёв карты.
// Заменяют дубли pointToSegmentDistance / calculateDistance / loadColor из старого файла.



extern mapcore m_core;

namespace mapgeo {

// longlatt2screen_xy отдаёт u_long: для точек левее/выше экрана значение "заворачивается".
// Приведение к int здесь возвращает правильную отрицательную координату.
inline QPoint toScreen(const smappoint &pt)
{
    u_long x = 0, y = 0;
    m_core.longlatt2screen_xy(x, y, pt);
    return QPoint(static_cast<int>(x), static_cast<int>(y));
}

inline smappoint toGeo(const QPoint &p)
{
    smappoint pt;
    m_core.screen_xy2longlatt(p.x(), p.y(), pt.longt, pt.latt);
    return pt;
}

inline QColor loadColor(const QString &key, const QColor &def)
{
    const QVariant v = Settings::instance().getValue(key);
    if (v.isValid()) {
        const QColor c(v.toString());
        if (c.isValid())
            return c;
    }
    return def;
}

inline double distanceM(const smappoint &a, const smappoint &b)
{
    return CoordHandler::distanceInMetersBetweenPoints(QPair<double, double>(a.latt, a.longt),
                                                       QPair<double, double>(b.latt, b.longt));
}

inline double lengthM(const QVector<smappoint> &pts, bool closed)
{
    double len = 0;
    for (int i = 0; i + 1 < pts.size(); ++i)
        len += distanceM(pts[i], pts[i + 1]);
    if (closed && pts.size() > 2)
        len += distanceM(pts.last(), pts.first());
    return len;
}

inline double areaKm2(const QVector<smappoint> &pts)
{
    QList<QPair<double, double>> l;
    for (const smappoint &p : pts)
        l.append(QPair<double, double>(p.latt, p.longt));
    return CoordHandler::calculatePolygonArea(l)[1].toDouble();   // [1] = км²
}

// Центроид полигона (взвешенный по площади; для вырожденного - среднее вершин).
inline smappoint centroid(const QVector<smappoint> &poly)
{
    smappoint c;
    c.latt = 0;
    c.longt = 0;
    const int n = poly.size();
    if (n == 0)
        return c;

    double a2 = 0, cx = 0, cy = 0;
    for (int i = 0; i < n; ++i) {
        const smappoint &p = poly[i];
        const smappoint &q = poly[(i + 1) % n];
        const double cross = p.longt * q.latt - q.longt * p.latt;
        a2 += cross;
        cx += (p.longt + q.longt) * cross;
        cy += (p.latt + q.latt) * cross;
    }

    if (qFuzzyIsNull(a2)) {
        for (const smappoint &p : poly) { c.latt += p.latt; c.longt += p.longt; }
        c.latt /= n;
        c.longt /= n;
    } else {
        c.longt = cx / (3.0 * a2);
        c.latt  = cy / (3.0 * a2);
    }
    return c;
}

// Ray casting
inline bool pointInPolygon(const QVector<smappoint> &poly, const smappoint &pt)
{
    bool inside = false;
    for (int i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        if ((poly[i].latt > pt.latt) != (poly[j].latt > pt.latt) &&
            pt.longt < (poly[j].longt - poly[i].longt) * (pt.latt - poly[i].latt) /
                               (poly[j].latt - poly[i].latt) + poly[i].longt)
            inside = !inside;
    }
    return inside;
}

inline double distToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 == 0.0)
        return QLineF(p, a).length();
    const double t = qBound(0.0, ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2, 1.0);
    return QLineF(p, a + ab * t).length();
}

// Сколько пикселей в одном метре в окрестности точки `at` на текущем зуме.
// Нужно для рендереров, у которых размер объекта задан в метрах (гекс-сетка и т.п.).
inline double pixelsPerMeter(const smappoint &at)
{
    smappoint b = at;
    b.latt += 0.001;                         // ~111 м
    const double m = distanceM(at, b);
    if (m <= 0.0)
        return 0.0;
    return QLineF(toScreen(at), toScreen(b)).length() / m;
}

// Упрощение замкнутого полигона до maxPoints вершин (алгоритм Висвалингама–Уайетта):
// по одной убирается вершина, дающая наименьший треугольник с соседями, - форма
// и площадь меняются минимально. Если вершин и так не больше - возвращается как есть.
QVector<smappoint> simplifyPolygon(const QVector<smappoint> &poly, int maxPoints);

} // namespace mapgeo

// ======================================================================
// GeometryStore
// ======================================================================

// Единый источник правды для пользовательских линий и полигонов.
// DrawingLayer кладёт сюда готовые фигуры, GeometryLayer рисует и выделяет,
// MapWidget/GeometryInfoWidget подписываются на сигналы.



enum class GeometryKind { Polygon, Line };
enum class GeometryRole { None, Recon };   // Recon = область/маршрут разведки

struct GeometryItem {
    int id = -1;                                   // стабильный id (индексы "плывут" при удалении)
    GeometryKind kind = GeometryKind::Polygon;
    GeometryRole role = GeometryRole::None;
    QVector<smappoint> points;
};

class GeometryStore : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    int add(GeometryKind kind, const QVector<smappoint> &pts)
    {
        GeometryItem it;
        it.id = m_nextId++;
        it.kind = kind;
        it.points = pts;
        m_items.append(it);
        emit added(it.id);
        emit changed();
        return it.id;
    }

    bool remove(int id)
    {
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items[i].id != id)
                continue;
            const bool wasRecon = m_items[i].role == GeometryRole::Recon;
            m_items.removeAt(i);
            emit removed(id);
            if (wasRecon)
                emit reconChanged(-1);
            emit changed();
            return true;
        }
        return false;
    }

    // По умолчанию область разведки НЕ стирается кнопкой "Очистити".
    void clear(bool keepRecon = true)
    {
        const bool hadRecon = reconId() >= 0;
        QList<int> gone;
        for (int i = m_items.size() - 1; i >= 0; --i) {
            if (keepRecon && m_items[i].role == GeometryRole::Recon)
                continue;
            gone << m_items[i].id;
            m_items.removeAt(i);
        }
        if (gone.isEmpty())
            return;
        for (int id : gone)
            emit removed(id);
        if (!keepRecon && hadRecon)
            emit reconChanged(-1);
        emit changed();
    }

    const GeometryItem *find(int id) const
    {
        for (const GeometryItem &it : m_items)
            if (it.id == id)
                return &it;
        return nullptr;
    }

    const QList<GeometryItem> &items() const { return m_items; }

    // Порядковый номер (с 1) среди фигур того же типа - для подписей "Полігон #3"
    int ordinal(int id) const
    {
        const GeometryItem *target = find(id);
        if (!target)
            return 0;
        int n = 0;
        for (const GeometryItem &it : m_items) {
            if (it.kind == target->kind)
                ++n;
            if (it.id == id)
                return n;
        }
        return 0;
    }

    // id n-го (с 0) полигона/линии - для старого GeometryInfoWidget, который работает с индексами
    int idAt(GeometryKind kind, int n) const
    {
        for (const GeometryItem &it : m_items)
            if (it.kind == kind && n-- == 0)
                return it.id;
        return -1;
    }

    int reconId() const
    {
        for (const GeometryItem &it : m_items)
            if (it.role == GeometryRole::Recon)
                return it.id;
        return -1;
    }

    // Разведка одна: назначение новой снимает роль со старой.
    void assignRecon(int id)
    {
        GeometryItem *target = findMutable(id);
        if (!target || target->role == GeometryRole::Recon)
            return;
        for (GeometryItem &it : m_items)
            if (it.role == GeometryRole::Recon)
                it.role = GeometryRole::None;
        target->role = GeometryRole::Recon;
        emit reconChanged(id);
        emit changed();
    }

    // Заменить вершины фигуры (упрощение). Если это разведка - потребители узнают
    // через reconChanged, как при новом назначении.
    bool setPoints(int id, const QVector<smappoint> &pts)
    {
        GeometryItem *it = findMutable(id);
        if (!it)
            return false;
        it->points = pts;
        if (it->role == GeometryRole::Recon)
            emit reconChanged(id);
        emit changed();
        return true;
    }

    void clearRecon()
    {
        GeometryItem *cur = findMutable(reconId());
        if (!cur)
            return;
        cur->role = GeometryRole::None;
        emit reconChanged(-1);
        emit changed();
    }

signals:
    void added(int id);
    void removed(int id);
    void reconChanged(int id);   // -1 = разведка не назначена
    void changed();              // любое изменение набора/ролей -> перерисовка

private:
    GeometryItem *findMutable(int id)
    {
        for (GeometryItem &it : m_items)
            if (it.id == id)
                return &it;
        return nullptr;
    }

    QList<GeometryItem> m_items;
    int m_nextId = 1;
};

// ======================================================================
// GeometryLayer
// ======================================================================

// Слой пользовательских линий и полигонов:
//  - отрисовка (обычные + область/маршрут разведки)
//  - выделение (Ctrl+ЛКМ или ПКМ), подсветка вершин/сегментов
//  - информация ТОЛЬКО оверлеем на карте (без отдельных окон-подсказок)
//  - контекстное меню, в том числе "Призначити областю розвідки"



// Перевод точки карты в строку выбранного формата (WGS84 / MGRS / UTM / DMS / СК-42).
// При ошибке конвертации возвращает WGS84.
QString formatMapPoint(const smappoint &pt, CoordType type);

class GeometryLayer : public MapLayer
{
    Q_OBJECT
public:
    explicit GeometryLayer(GeometryStore *store, QObject *parent = nullptr);

    void draw(QPainter &p) override;
    bool mouseMove(QMouseEvent *e) override;
    bool mouseRelease(QMouseEvent *e) override;
    bool keyPress(QKeyEvent *e) override;
    void buildContextMenu(const QPoint &pos, QMenu &menu) override;

    int  selectedId() const { return m_selectedId; }
    void select(int id);
    void clearSelection() { select(-1); }   // снимает и выделение активной области

    // Формат координат для подсказок и "Скопіювати координати" (выбирается в панели над картой)
    void setCoordType(CoordType type) { m_coordType = type; }

    /**
        @brief Результат проверки области разведки ядром (DroneCore::areaChecked).
        @param state   1 — область годится (зелёная), 0 — ошибка (красная), -1 — не проверена (обычный цвет)
        @param vertex  вершина с ошибкой (с 0), -1 — вся область
        @param text    текст ошибки — в плашке «Область розвідки»
    */
    void setReconCheck(int state, int vertex = -1, const QString &text = QString());

    /**
        @brief Активная область — та, что логер принял (ID01 на ID04), с временем приёма.
        @note  Рисуется сплошной линией отдельно от черновика (области разведки в GeometryStore).
               Пока черновик совпадает с активной, рисуется только активная.
               Пустой список — активной области нет (новый сеанс связи).
    */
    void setActiveRecon(const QVector<smappoint> &points, const QDateTime &acceptedAt,
                        const QStringList &params = {});

signals:
    void selectionChanged(int id);
    void reconPrepareRequested();     ///< «Підготувати для розвідки» — открыть страницу «Розвідка»
    void searchAreaRequested(const QVector<smappoint> &points);  ///< «Встановити область пошуку»

private:
    struct InfoBox {
        QString title;
        QStringList lines;
        QPoint pos;          // только для hover-подсказки (экранные координаты курсора)
        bool valid = false;
    };

    int  hitTest(const QPoint &pos) const;
    QVector<QPoint> screenPoints(const GeometryItem &it) const;
    smappoint anchorOf(const GeometryItem &it) const;
    void refreshSummary();
    void copyCoordinates(int id) const;
    void simplify(int id);            // до CoreConst::AreaMaxVertices вершин

    void drawItem(QPainter &p, const GeometryItem &it);
    void drawSelection(QPainter &p);
    void drawInfo(QPainter &p);

    GeometryStore *m_store;
    CoordType m_coordType = CoordType::WGS84_String;

    int m_selectedId = -1;
    int m_hoverPoint = -1;
    int m_hoverSegment = -1;

    InfoBox   m_summary;          // постоянная плашка у выделенной фигуры
    smappoint m_summaryAnchor;    // в гео-координатах, чтобы ездила вместе с картой
    InfoBox   m_tip;              // подсказка под курсором (точка / отрезок)

    QImage m_pointIcon;
    QColor m_lineColor, m_polyColor, m_polyFill;
    QColor m_reconColor, m_reconFill;
    QColor m_highlight, m_hover, m_labelBg;

    int     m_reconCheck = -1;    ///< 1 — ok, 0 — ошибка, -1 — не проверена
    int     m_reconBadVertex = -1;
    QString m_reconError;

    QVector<smappoint> m_active;  ///< область, принятая логером (ID04 «Виконано»)
    QDateTime          m_activeAt;
    QStringList        m_activeParams;   ///< параметры принятой ID04 — строками для плашки

    bool               m_activeSelected = false;   ///< выделена активная область (Ctrl+клик / ПКМ)

    bool sameAsActive(const GeometryItem &it) const;
    bool activeContains(const QPoint &pos) const;
    void drawActive(QPainter &p);
    /// Строки статуса для плашки: «Ще не відправлено» + проверка / «Прийнята логером о …»
    QStringList reconStatusLines(const GeometryItem *it) const;
};

// ======================================================================
// Отрисовка угроз (ThreatRenderer)
// ======================================================================

// Стратегия отрисовки угроз. ThreatLayer хранит данные и выделение,
// а КАК они выглядят на карте решает сменный ThreatRenderer.
//
//   IconThreatRenderer      - иконка на точку (как сейчас)
//   HexGridThreatRenderer   - (позже) гекс-сетка, цвет по уровню радиации
//   ...                     - тепловая карта, кластеры и т.д.



struct ThreatRenderContext {
    QRect viewport;               // видимая область (для отсечения). При hitTest может быть пустым
    int zoom = 0;                 // текущий зум: рендереры с кэшем перестраивают его при смене зума
    int selectedIndex = -1;       // индекс выбранной угрозы в массиве данных слоя
    quint64 dataVersion = 0;      // растёт при любом изменении данных: ключ для ленивых кэшей
};

class ThreatRenderer
{
public:
    virtual ~ThreatRenderer() = default;

    virtual QString id() const = 0;

    virtual void draw(QPainter &p,
                      const QVector<smarker> &threats,
                      const ThreatRenderContext &ctx) = 0;

    // Индекс угрозы под курсором или -1. Для агрегирующих рендереров (гекс) -
    // индекс "представителя" ячейки, например самой сильной угрозы в ней.
    virtual int hitTest(const QVector<smarker> &threats,
                        const QPoint &pos,
                        const ThreatRenderContext &ctx) const = 0;
};

// ---------------------------------------------------------------------------

class IconThreatRenderer : public ThreatRenderer
{
public:
    IconThreatRenderer(QVector<QImage> icons, QColor highlight, qreal opacity = 1.0);

    QString id() const override { return QStringLiteral("icons"); }
    void draw(QPainter &p, const QVector<smarker> &threats, const ThreatRenderContext &ctx) override;
    int hitTest(const QVector<smarker> &threats, const QPoint &pos, const ThreatRenderContext &ctx) const override;

    // Набор иконок по битовой маске типа (0 = чекпоинт, 1..7 = R/C/B комбинации)
    static QVector<QImage> loadDefaultIcons();

private:
    QVector<QImage> m_icons;
    QColor m_highlight;
    qreal m_opacity;
};

// ======================================================================
// ThreatLayer
// ======================================================================

// Один класс вместо BaseThreatLayer + ThreatLayer + ArchiveThreatLayer.
// Активные и архивные угрозы - два экземпляра с разным Kind.



class ThreatLayer : public MapLayer
{
    Q_OBJECT
public:
    enum class Kind { Active, Archive };

    explicit ThreatLayer(Kind kind, QObject *parent = nullptr);

    Kind kind() const { return m_kind; }

    // Сменить способ отображения "на лету" (иконки <-> гекс-сетка ...)
    void setRenderer(std::unique_ptr<ThreatRenderer> renderer);
    const ThreatRenderer *renderer() const { return m_renderer.get(); }

    void setThreats(const QVector<smarker> &threats);
    void addThreat(const smarker &threat);
    void clear();

    int  selectedIndex() const { return m_selected; }
    void selectAndCenter(int index);     // из внешнего списка: выделить + центрировать

    void draw(QPainter &p) override;
    bool mouseRelease(QMouseEvent *e) override;

signals:
    void threatSelected(int index, const smarker &threat);
    void centerRequested(const smarker &threat);

private:
    ThreatRenderContext context() const;
    void dataTouched();

    Kind m_kind;
    std::unique_ptr<ThreatRenderer> m_renderer;
    QVector<smarker> m_threats;
    int m_selected = -1;
    quint64 m_version = 1;
    QRect m_lastViewport;
};

// ======================================================================
// VehicleLayer
// ======================================================================

// Маркер машины + пройденный путь (с градиентом прозрачности).



class VehicleLayer : public MapLayer
{
    Q_OBJECT
public:
    explicit VehicleLayer(QObject *parent = nullptr);

    void draw(QPainter &p) override;

    void updateVehiclePosition(const smappoint &pos);
    void updateVehiclePosition(const CoordPairD &pos);   // first = latt, second = longt
    smappoint getVehiclePosition() const { return m_pos; }
    bool isValidPosition() const { return m_valid; }
    void setPositionValidation(bool valid) { m_valid = valid; emit updateRequested(); }

    void setVehicleVisible(bool on) { m_vehicleVisible = on; emit updateRequested(); }
    void setPathVisible(bool on)    { m_pathVisible = on;    emit updateRequested(); }

    void onReconEnded() { clearPath(); }
    void clearPath() { m_path.clear(); emit updateRequested(); }

private:
    static constexpr int MAX_PATH_POINTS = 5000;   // раньше путь рос бесконечно

    QImage m_icon;
    smappoint m_pos;
    QList<smappoint> m_path;
    QColor m_pathColor = QColor(255, 0, 0);
    bool m_valid = false;
    bool m_vehicleVisible = true;
    bool m_pathVisible = true;
};

// ======================================================================
// SearchAreaLayer
// ======================================================================

// Область поиска (приходит снаружи строкой координат, как раньше).



class SearchAreaLayer : public MapLayer
{
    Q_OBJECT
public:
    explicit SearchAreaLayer(QObject *parent = nullptr);

    void draw(QPainter &p) override;

    void activeSearchAreaRecived(const QString &areaCoordinates);   // имя сохранено для совместимости
    void clear();

private:
    QVector<smappoint> m_area;
    QColor m_color, m_fill;
};

// ======================================================================
// MapWidget
// ======================================================================

class MapWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MapWidget(QWidget *parent = nullptr);
    ~MapWidget() override;

    // --- карта ---
    bool setMapFile(const QString &path);
    void setCenter(const smappoint &pt);
    int  zoom() const;
    void setZoom(int z);

    // --- слои ---
    void addLayer(MapLayer *layer);
    void removeLayer(MapLayer *layer);

    const GeometryStore *geometry() const { return store; }

    // --- рисование (используется MapPicker) ---
    void startPolygonDrawing();
    void startLineDrawing();
    void cancelDrawing();
    bool isDrawing() const;

    // Слева поверх карты может быть открыта страница (оверлей MainWindow):
    // кнопки карты (левая колонка, координаты сверху) сдвигаются вправо, чтобы не оказаться под ней.
    void setLeftInset(int px);

signals:
    void zoomChanged(int zoom);
    void centerPositionChanged(const smappoint &pt);

    void coordinatesArrayReady(const QVector<smappoint> &coords);   // завершена линия/полигон
    void geometryFinished(GeometryKind kind, const QVector<smappoint> &coords);  // то же + тип фигуры
    void threatClicked(int index);
    void archiveThreatClicked(int index);
    void measurementClicked(qint64 id, int index);   // клик по точке измерения
    void spectrumClicked(qint64 id, quint16 number, const QDateTime &startTime);  // клик по значку спектра (Р2-14)
    void sessionViewCloseRequested();                // кнопка «Повернутися до поточного» на плашке просмотра
    void searchAreaSet(const QString &area);         // полигон → фильтр «В заданій області» («WGS84:ш,д/…»)
    void drawingCanceled();

    // Разведка назначается через контекстное меню фигуры (вместо ReconAreaLayer)
    void reconAssigned(const QVector<smappoint> &points, bool isRoute);  // линия = маршрут, полигон = область
    void reconCleared();                                                  // область разведки снята / удалена
    void reconPrepareRequested();                                         // «Підготувати для розвідки» из меню

public slots:
    void zoomIn();
    void zoomOut();
    void centerOnPoint(const smarker &marker);

    /**
        @brief Новое положение дрона (из ядра, DroneCore::routePoint).
        @param lat Широта, градусы.
        @param lon Долгота, градусы.
        @note  Иконка дрона переносится, путь дорисовывается; при включённом
               «Центрувати карту на дроні» карта следует за дроном.
    */
    void updateDronePosition(double lat, double lon);

    void onReconEnded();

    void setupActiveThreads(const QVector<smarker> &threats);
    void appendActiveThread(const smarker &threat);
    void setupdArchiveThreads(const QVector<smarker> &threats);
    void clearThreadLayerData();
    void clearArchiveThreadLayerData();
    void markSelectedDanger(int index);
    void markSelectedArchiveDanger(int index);

    /**
        @brief Точки, найденные на странице «База даних» (DroneCore::queryArchive).
        @note  Рисуются так же, как точки разведки: цвет по шкале ПАЕД и значения рядом
               (отдельный MeasurementLayer). Клик по точке — archiveThreatClicked(index).
    */
    void setArchivePoints(const QVector<Measurement> &points);
    void selectArchivePoint(int index);
    /// Точка текущего полёта по времени (таблица «Точки поточного польоту») — выделить и центрировать
    void selectLiveMeasurement(const QDateTime &time);
    /// Точка текущего полёта по номеру в слое (из measurementClicked); вне просмотра прошлого полёта
    Measurement liveMeasurement(int index) const;
    bool isViewingSession() const { return m_viewing; }
    void activeSearchAreaRecived(QString coordinates);

    // --- данные разведки (Ф5, Ф7, Ф8): подключаются к DroneCore ---
    //   connect(core, &DroneCore::measurement, map, &MapWidget::onMeasurement);
    //   connect(core, &DroneCore::gridUpdated, map, &MapWidget::onGridUpdated);
    /**
        @brief Задать область разведки списком вершин (страница «Розвідка», поле координат).
        @note  Если область уже есть — меняются её вершины, иначе добавляется полигон и
               назначается разведкой. Дальше всё как при рисовании: reconAssigned.
               Те же вершины повторно — ничего не делает (нет зацикливания с полем координат).
    */
    void setReconArea(const QVector<smappoint> &points);

    /// Результат DroneCore::areaChecked: цвет области и вершина с ошибкой
    void setReconCheck(bool ok, int vertex, const QString &error);

    /// Логер принял область (ID04 «Виконано»): вершины и параметры — из самой команды
    void setActiveReconArea(const CommandRequest &id04, const QDateTime &acceptedAt);
    /// Активной области больше нет: ID08 «Виконано» (разведка закончена) или новый сеанс связи
    void clearActiveReconArea();

    void onMeasurement(const Measurement &m);                  // новая точка (живой полёт)
    void onSpectrum(const Spectrum &s);                        // спектр текущего полёта: значок на карте (Р2-14)
    void clearLiveSpectra();                                   // новый полёт — значки прошлых спектров убрать
    void selectSpectrum(qint64 id, quint16 number);            // подсветить значок открытого спектра
    void setMeasurements(const QVector<Measurement> &list);    // весь полёт сразу (архив, SessionData)
    void onGridUpdated(const GridData &grid);                  // тепловая карта
    void clearDoseData();                                      // точки + сетка
    void setDoseThresholds(float warn, float alarm);           // CoreSettings::warnLevel / alarmLevel
    void selectMeasurement(qint64 id);                         // из таблицы: выделить + центрировать

    /**
        @brief Просмотр прошлого полёта (Р2-2): маршрут, точки, области, его тепловая карта.
        @note  Живые точки и сетка текущего полёта на это время не теряются: они копятся
               и возвращаются в closeSessionView(). Тепловая карта прошлого полёта приходит
               от ядра отдельным gridUpdated сразу после sessionData.
               Сверху по центру — плашка «Перегляд польоту …» с кнопкой возврата
               (sessionViewCloseRequested).
    */
    void showSessionView(const SessionData &data);
    void closeSessionView();
    bool isSessionView() const { return m_viewing; }

    // ТЕСТ: полёт "змейкой" вокруг центра карты. live = точки приходят по таймеру,
    // сетка пересчитывается на лету (как будет от ядра); иначе - всё сразу.
    void loadTestDoseData(bool live = false);

    // void onUpdateGpsPositionData(gpsData data);
    // void onUpdateAirmarPositionData(airmarData data);

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void leaveEvent(QEvent *event) override;
    bool event(QEvent *event) override;

private:
    void applyMapTheme();         // цвета кнопок/рамки координат под светлую или тёмную тему
    void setupLayers();
    void setupConnections();
    void setupButtons();          // кнопки из mapwidget.ui (раскладка как в прошлом проекте)
    void copyCenterCoordinates();
    void setupCoordTypeBox();
    void setCoordType(CoordType type);
    void setupFilterMenu();
    void addFilter(const QString &text, bool checked, std::function<void(bool)> setter);

    void onDrawingModeChanged(DrawingLayer::Mode mode);
    void onReconChanged(int id);
    void syncGeometryList();
    void syncCenter();
    void adjustZoom(int delta);
    void updateCursor();
    void disableTracking();
    void updateUnifiedPositionData();

    // --- карта ---
    QPixmap *p_map = nullptr;
    smappoint centerPosition;

    // --- слои (порядок добавления = порядок отрисовки снизу вверх) ---
    QList<MapLayer *> layers;
    GeometryStore   *store = nullptr;
    SearchAreaLayer *searchLayer = nullptr;
    GeometryLayer   *geometryLayer = nullptr;
    ThreatLayer     *archiveLayer = nullptr;
    ThreatLayer     *threatLayer = nullptr;
    VehicleLayer    *vehicleLayer = nullptr;
    DrawingLayer    *drawing = nullptr;

    // --- доза ---
    DoseColorScale    doseScale;
    DoseGridLayer    *doseGridLayer = nullptr;
    MeasurementLayer *measurementLayer = nullptr;
    SpectrumLayer    *spectrumLayer = nullptr;      ///< значки спектров (Р2-14)
    MeasurementLayer *archivePointsLayer = nullptr;   ///< точки поиска по базе
    DoseLegendLayer  *doseLegend = nullptr;
    DoseTestFlight   *testFlight = nullptr;

    // --- просмотр прошлого полёта (Р2-2) ---
    SessionViewLayer    *sessionLayer = nullptr;
    QFrame              *sessionBanner = nullptr;
    QLabel              *sessionBannerText = nullptr;
    bool                 m_viewing = false;
    bool                 m_expectViewGrid = false;      ///< ждём сетку прошлого полёта
    QVector<GeoPoint>    m_viewArea;                    ///< по ней узнаём сетку прошлого полёта
    QVector<Measurement> m_liveMeasurements;            ///< точки текущего полёта (на время просмотра)
    QVector<SpectrumInfo> m_liveSpectra;                ///< спектры текущего полёта (на время просмотра)
    GridData             m_liveGrid;                    ///< последняя сетка текущего полёта
    void applyGrid(const GridData &grid);
    void placeSessionBanner();
    void fitToPoints(const QVector<QPointF> &norm);      ///< зум и центр, чтобы всё было видно
    // GeometryInfoWidget *geometryInfoWidget = nullptr;

    // --- перетаскивание ---
    QPoint dragStartPos;
    bool isDragging = false;

    Ui::MapWidget *ui = nullptr;
    int defaultLeftMargin = 0;
    CoordType coordType = CoordType::WGS84_String;

    // --- кнопки рисования (указатели на виджеты из ui) ---
    QPushButton *btnLine = nullptr, *btnPolygon = nullptr, *btnFinish = nullptr,
                *btnUndo = nullptr, *btnCancel = nullptr, *btnClear = nullptr;
    bool drawingWasActive = false;
    DrawingLayer::Mode lastDrawingMode = DrawingLayer::Mode::None;

    // --- кнопки управления картой (из ui) ---
    QPushButton *btnZoomIn = nullptr, *btnZoomOut = nullptr, *btnTrack = nullptr,
                *btnFilter = nullptr;
    QMenu *filterMenu = nullptr;
    QString themeKey;             // какая тема применена (чтобы не зациклиться на StyleChange)

    // --- машина ---
    bool trackMarkerMode = false;
    bool syncingGeometryList = false;
    // gpsData lastGps;        QDateTime lastGpsUpdate;
    // airmarData lastAirmar;  QDateTime lastAirmarUpdate;

    static constexpr int MAX_ZOOM = 16;
    static constexpr int MIN_ZOOM = 3;
    static constexpr int DRAG_THRESHOLD = 5;
};
