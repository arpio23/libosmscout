#include "MapQuickView.h"
#include "MapRenderer.h"

MapQuickView::MapQuickView(QQuickItem* parent)
  : QQuickFramebufferObject(parent)
{
    setAcceptedMouseButtons(Qt::AllButtons);
    setFlag(ItemAcceptsInputMethod, true);
    setAcceptHoverEvents(true);
    setFlag(QQuickItem::ItemHasContents, true);
    setEnabled(true);
    setAcceptTouchEvents(true);

    double fontSize{3.0};
    double dpi = 96.0;

    database = std::make_shared<osmscout::Database>(databaseParameter);
    if (!database->Open("/home/droidian/osmin/maps/north-america-canada-20250811-023145/")) {
      std::cerr << "Cannot open db" << std::endl;
    }

    mapService = std::make_shared<osmscout::MapService>(database);
    styleConfig = std::make_shared<osmscout::StyleConfig>(database->GetTypeConfig());
    if (!styleConfig->Load("/home/droidian/dev/libosmscout/stylesheets/standard.oss")) {
      std::cerr << "Cannot open style" << std::endl;
    }

    drawParameter.SetFontName("/home/droidian/dev/libosmscout/libosmscout-map-opengl/data/fonts/LiberationSans-Regular.ttf");
    drawParameter.SetFontSize(fontSize);
    drawParameter.SetRenderSeaLand(true);
    drawParameter.SetRenderUnknowns(false);
    drawParameter.SetRenderBackground(true);
    drawParameter.SetRenderContourLines(false);
    drawParameter.SetRenderHillShading(false);
    drawParameter.SetLabelLineMinCharCount(15);
    drawParameter.SetLabelLineMaxCharCount(30);
    drawParameter.SetLabelLineFitToArea(true);
    // drawParameter.SetDrawWaysWithFixedWidth(true);
    // drawParameter.SetLineMinWidthPixel(0.5);
    // drawParameter.SetAreaMinDimensionMM(5.0);
    // drawParameter.SetDrawFadings(false);
    drawParameter.SetOptimizeWayNodes(osmscout::TransPolygon::none);
    drawParameter.SetOptimizeAreaNodes(osmscout::TransPolygon::none);
    // drawParameter.SetOptimizeWayNodes(osmscout::TransPolygon::OptimizeMethod::quality);
    // drawParameter.SetOptimizeAreaNodes(osmscout::TransPolygon::OptimizeMethod::quality);

    osmscout::Magnification magnification;
    magnification.SetLevel(osmscout::MagnificationLevel(m_currentTileZoomLevel));

    projection.Set(m_center,
                   0.0,
                   magnification,
                   dpi,
                   300,
                   400);

    loader = new MapDataLoader(this);

    connect(loader, &MapDataLoader::dataLoaded, this, [this](const osmscout::MapData& newData) {
        // if (this->needUpdate)
        //     return;
        this->m_currentTileZoomLevel = projection.GetMagnification().GetLevel();
        this->data = newData;
        emit dataNeedUpdate();
        update();
    });

    loader->requestLoad(projection, mapService, styleConfig, drawParameter, data, searchParameter);

    connect(this, &QQuickItem::widthChanged, this, &MapQuickView::updateProjectionAndData);
    connect(this, &QQuickItem::heightChanged, this, &MapQuickView::updateProjectionAndData);

    m_inertiaAnimation = new QVariantAnimation(this);
    connect(m_inertiaAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        QPointF offset = value.toPointF();
        QPointF delta = offset - m_panStartOffset;
        PanMapByScreenDelta(delta);
        m_panStartOffset = offset;
    });
}

QQuickFramebufferObject::Renderer* MapQuickView::createRenderer() const
{
    return new MapRenderer(const_cast<MapQuickView*>(this));
}

void MapQuickView::setVisualZoom(double zoom)
{
    if (qFuzzyCompare(zoom, m_visualZoom))
        return;

    m_visualZoom = zoom;
    emit visualZoomChanged();
    update();

    int tileZoomLevel = int(std::floor(zoom));
    if (tileZoomLevel != m_currentTileZoomLevel) {
        osmscout::Magnification magnification;
        magnification.SetLevel(osmscout::MagnificationLevel(tileZoomLevel));

        projection.Set(projection.GetCenter(),
                       projection.GetAngle(),
                       magnification,
                       projection.GetDPI(),
                       projection.GetWidth(),
                       projection.GetHeight());
        loader->requestLoad(projection, mapService, styleConfig, drawParameter, data, searchParameter);
    }
}

void MapQuickView::touchEvent(QTouchEvent* event)
{
    const auto& points = event->points();

    if (event->type() == QEvent::TouchBegin) {
        m_twoPointTouch = false;
        m_inertiaAnimation->stop();
    }

    if (points.count() == 1) {
        if (m_twoPointTouch)
            return;
        handlePan(points.first(), event->type());
        event->accept();
        loader->requestLoad(projection, mapService, styleConfig, drawParameter, data, searchParameter);
        return;
    }

    if (points.count() == 2) {
        m_twoPointTouch = true;
        handleZoom(points.at(0), points.at(1));
        handleRotation(points.at(0), points.at(1));
        event->accept();
    } else {
        event->ignore();
    }
}

void MapQuickView::handlePan(const QTouchEvent::TouchPoint& point, QEvent::Type type)
{
    if (type == QEvent::TouchBegin) {
        m_isPanning = true;
        m_lastPanPoint = point.position();
        m_panVelocity = QPointF(0, 0);
        m_panTimer.start();
    }
    else if (type == QEvent::TouchUpdate && m_isPanning) {
        QPointF delta = point.position() - m_lastPanPoint;
        m_lastPanPoint = point.position();

        qint64 elapsed = m_panTimer.restart();
        if (elapsed > 0) {
            m_panVelocity = delta / elapsed * 1000;
        }
        PanMapByScreenDelta(delta);
    }
    else if ((type == QEvent::TouchEnd || type == QEvent::TouchCancel) && m_isPanning) {
        m_isPanning = false;
        if (!m_panVelocity.isNull()) {
            startInertialPan(m_panVelocity);
        }
    }
}

void MapQuickView::handleZoom(const QTouchEvent::TouchPoint& p1, const QTouchEvent::TouchPoint& p2)
{
    qreal currentDistance = QLineF(p1.position(), p2.position()).length();
    qreal previousDistance = QLineF(p1.lastPosition(), p2.lastPosition()).length();

    if (previousDistance <= 0.0 || currentDistance <= 0.0)
        return;

    qreal scale = currentDistance / previousDistance;

    double deltaZoom = std::log2(scale) * 5.0;
    double newZoom = m_visualZoom + deltaZoom;
    newZoom = std::clamp(newZoom, 2.0, 20.0);

    setVisualZoom(newZoom);
}

void MapQuickView::handleRotation(const QTouchEvent::TouchPoint& p1, const QTouchEvent::TouchPoint& p2)
{
    auto angleBetween = [](const QPointF& a, const QPointF& b){
        return std::atan2(b.y() - a.y(), b.x() - a.x());
    };

    qreal currentAngle = angleBetween(p1.position(), p2.position());
    qreal previousAngle = angleBetween(p1.lastPosition(), p2.lastPosition());
    qreal delta = currentAngle - previousAngle;

    if (delta > M_PI) delta -= 2 * M_PI;
    if (delta < -M_PI) delta += 2 * M_PI;

    const double sensitivity = 5.0;
    delta *= sensitivity;

    if (std::abs(delta) > 0.0001) {
        double newAngle = projection.GetAngle() + delta;
        newAngle = std::fmod(newAngle, 2 * M_PI);
        if (newAngle < 0) newAngle += 2 * M_PI;

        projection.Set(projection.GetCenter(),
                       newAngle,
                       projection.GetMagnification(),
                       projection.GetDPI(),
                       projection.GetWidth(),
                       projection.GetHeight());

        loader->requestLoad(projection, mapService, styleConfig, drawParameter, data, searchParameter);
    }
}

void MapQuickView::PanMapByScreenDelta(const QPointF& delta)
{
    if (delta.isNull())
        return;

    QSize size = this->size().toSize();
    int centerX = size.width() / 2;
    int centerY = size.height() / 2;

    osmscout::GeoCoord start, end;
    if (!projection.PixelToGeo(centerX, centerY, start) ||
        !projection.PixelToGeo(centerX + static_cast<int>(delta.x()),
                               centerY + static_cast<int>(delta.y()),
                               end)) {
        return;
    }

    double offsetX = start.GetLon() - end.GetLon();
    double offsetY = start.GetLat() - end.GetLat();

    osmscout::GeoCoord newCenter(
        projection.GetCenter().GetLat() + offsetY / 2,
        projection.GetCenter().GetLon() + offsetX / 2
    );

    m_center = newCenter;

    projection.Set(m_center,
                   projection.GetAngle(),
                   projection.GetMagnification(),
                   projection.GetDPI(),
                   projection.GetWidth(),
                   projection.GetHeight());
    loader->requestLoad(projection, mapService, styleConfig, drawParameter, data, searchParameter);
}

void MapQuickView::startInertialPan(const QPointF& velocity)
{
    const qreal maxVelocity = 2000.0;
    qreal speed = std::hypot(velocity.x(), velocity.y());

    QPointF clampedVelocity = velocity;
    if (speed > maxVelocity) {
        qreal scale = maxVelocity / speed;
        clampedVelocity *= scale;
        speed = maxVelocity;
    }

    const qreal deceleration = 2500.0;
    qreal durationSec = speed / deceleration;
    int durationMs = static_cast<int>(durationSec * 1000.0);

    QPointF totalDisplacement = clampedVelocity * (durationSec / 2.0);

    m_panStartOffset = QPointF(0, 0);
    m_panEndOffset = totalDisplacement;

    m_inertiaAnimation->stop();
    m_inertiaAnimation->setStartValue(m_panStartOffset);
    m_inertiaAnimation->setEndValue(m_panEndOffset);
    m_inertiaAnimation->setDuration(durationMs);
    m_inertiaAnimation->setEasingCurve(QEasingCurve::OutCubic);
    m_inertiaAnimation->start();
}

void MapQuickView::updateProjectionAndData()
{
    osmscout::Magnification magnification;
    magnification.SetLevel(osmscout::MagnificationLevel(m_currentTileZoomLevel));
    
    QSize size = this->size().toSize();
    if (size.isEmpty()) {
        return;
    }

    projection.Set(m_center,
                   projection.GetAngle(),
                   magnification,
                   projection.GetDPI(),
                   size.width(),
                   size.height());
    loader->requestLoad(projection, mapService, styleConfig, drawParameter, data, searchParameter);
}