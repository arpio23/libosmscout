#pragma once

#include <QQuickFramebufferObject>
#include <QVariantAnimation>
#include <QElapsedTimer>

#include <osmscout/db/Database.h>
#include <osmscoutmap/MapService.h>
#include <osmscoutmap/StyleConfig.h>
#include <osmscout/projection/MercatorProjection.h>
#include <osmscoutmap/MapData.h>

#include "MapDataLoader.h"

class MapRenderer;

class MapQuickView : public QQuickFramebufferObject
{
    Q_OBJECT
    Q_PROPERTY(double visualZoom READ visualZoom WRITE setVisualZoom NOTIFY visualZoomChanged)

public:
    MapQuickView(QQuickItem* parent = nullptr);
    Renderer* createRenderer() const override;

    double visualZoom() const { return m_visualZoom; }
    void setVisualZoom(double zoom);

    bool needUpdate = false;
    MapDataLoader* loader = nullptr;

signals:
    void visualZoomChanged();
    void dataNeedUpdate();

private:
    void PanMapByScreenDelta(const QPointF& delta);
    void handlePan(const QTouchEvent::TouchPoint& point, QEvent::Type type);
    void handleZoom(const QTouchEvent::TouchPoint& p1, const QTouchEvent::TouchPoint& p2);
    void handleRotation(const QTouchEvent::TouchPoint& p1, const QTouchEvent::TouchPoint& p2);
    void startInertialPan(const QPointF& velocity);

    osmscout::DatabaseParameter databaseParameter;
    osmscout::DatabaseRef       database;
    osmscout::MapServiceRef     mapService;
    osmscout::StyleConfigRef    styleConfig;

    osmscout::MercatorProjection  projection;
    osmscout::MapParameter        drawParameter;
    osmscout::AreaSearchParameter searchParameter;
    osmscout::MapData             data;

    double m_visualZoom = 16.0;
    int m_currentTileZoomLevel = 16;
    osmscout::GeoCoord m_center = osmscout::GeoCoord(53.0285, -112.8);

    bool m_isPanning = false;
    QPointF m_lastPanPoint;
    QPointF m_panVelocity;
    QElapsedTimer m_panTimer;

    QVariantAnimation* m_inertiaAnimation = nullptr;
    QPointF m_panStartOffset;
    QPointF m_panEndOffset;

    bool m_twoPointTouch = false;
    
private slots:
    void updateProjectionAndData();

protected:
    void touchEvent(QTouchEvent* event) override;

    friend class MapRenderer;
};