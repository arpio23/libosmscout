#include "MapRenderer.h"
#include "MapQuickView.h"

#include <QOpenGLFramebufferObjectFormat>
#include <QMatrix4x4>
#include <QElapsedTimer>

#include "earcut.hpp"
#include <array>
#include <cmath>

using Coord = std::array<double, 2>;
using Polygon = std::vector<std::vector<Coord>>;

static QVector4D QColorToVec4(const osmscout::Color& c) {
    return QVector4D(c.GetR(), c.GetG(), c.GetB(), c.GetA());
}

static QVector4D darkenColor(const QVector4D& color, float factor)
{
    return QVector4D(color.x() * factor,
                     color.y() * factor,
                     color.z() * factor,
                     color.w());
}

static TriangulatedArea triangulateArea(const osmscout::AreaRef& area,
                                        const osmscout::Projection& projection,
                                        const QSize& viewportSize,
                                        const QVector4D& topColor,
                                        const float extrHeight)
{
    if (area->rings.empty() || viewportSize.isEmpty())
        return {};

    float height = extrHeight;

    osmscout::GeoCoord center = projection.GetCenter();
    osmscout::Vertex2D centerPixel;
    if (!projection.GeoToPixel(center, centerPixel))
        return {};

    float cx = centerPixel.GetX();
    float cy = centerPixel.GetY();

    Polygon polygon;
    std::vector<std::vector<Coord>> rawRings;
    std::vector<Coord> flattenedCoords;

    for (const auto& ring : area->rings) {
        if (ring.nodes.size() < 3)
            continue;

        std::vector<Coord> coords;
        for (const auto& node : ring.nodes) {
            osmscout::Vertex2D v;
            if (projection.GeoToPixel(node.GetCoord(), v)) {
                coords.push_back({v.GetX() - cx, v.GetY() - cy});
            }
        }

        if (coords.size() >= 3) {
            polygon.push_back(coords);
            rawRings.push_back(coords);
            flattenedCoords.insert(flattenedCoords.end(), coords.begin(), coords.end());
        }
    }

    std::vector<uint32_t> indices = mapbox::earcut<uint32_t>(polygon);
    if (indices.empty())
        return {};

    std::vector<float> vertices;
    std::vector<uint32_t> fullIndices;

    for (const auto& pt : flattenedCoords) {
        vertices.push_back(static_cast<float>(pt[0]));
        vertices.push_back(static_cast<float>(pt[1]));
        vertices.push_back(height);
        vertices.push_back(topColor.x());
        vertices.push_back(topColor.y());
        vertices.push_back(topColor.z());
        vertices.push_back(topColor.w());
    }

    fullIndices = indices;

    // === Add side walls if height > 10 ===
    if (height > 10.0f) {
        QVector4D sideColor = darkenColor(topColor, 0.8f);
        uint32_t baseVertexCount = vertices.size() / 7;

        for (size_t ringIndex = 0; ringIndex < rawRings.size(); ++ringIndex) {
            const auto& ring = rawRings[ringIndex];

            if (ringIndex > 0)
                continue;

            size_t n = ring.size();
            for (size_t i = 0; i < n; ++i) {
                const Coord& p1 = ring[i];
                const Coord& p2 = ring[(i + 1) % n];

                float bx1 = static_cast<float>(p1[0]);
                float by1 = static_cast<float>(p1[1]);
                float bx2 = static_cast<float>(p2[0]);
                float by2 = static_cast<float>(p2[1]);

                float tx1 = bx1;
                float ty1 = by1;
                float tx2 = bx2;
                float ty2 = by2;

                uint32_t idx0 = baseVertexCount;

                // bottom1
                vertices.push_back(bx1);
                vertices.push_back(by1);
                vertices.push_back(0.0f); // z = ground
                vertices.push_back(sideColor.x());
                vertices.push_back(sideColor.y());
                vertices.push_back(sideColor.z());
                vertices.push_back(sideColor.w());

                // bottom2
                vertices.push_back(bx2);
                vertices.push_back(by2);
                vertices.push_back(0.0f);
                vertices.push_back(sideColor.x());
                vertices.push_back(sideColor.y());
                vertices.push_back(sideColor.z());
                vertices.push_back(sideColor.w());

                // top2
                vertices.push_back(tx2);
                vertices.push_back(ty2);
                vertices.push_back(height);
                vertices.push_back(sideColor.x());
                vertices.push_back(sideColor.y());
                vertices.push_back(sideColor.z());
                vertices.push_back(sideColor.w());

                // top1
                vertices.push_back(tx1);
                vertices.push_back(ty1);
                vertices.push_back(height);
                vertices.push_back(sideColor.x());
                vertices.push_back(sideColor.y());
                vertices.push_back(sideColor.z());
                vertices.push_back(sideColor.w());

                fullIndices.push_back(idx0 + 0);
                fullIndices.push_back(idx0 + 1);
                fullIndices.push_back(idx0 + 2);

                fullIndices.push_back(idx0 + 0);
                fullIndices.push_back(idx0 + 2);
                fullIndices.push_back(idx0 + 3);

                baseVertexCount += 4;
            }
        }
    }

    return {vertices, fullIndices, topColor};
}


TriangulatedArea triangulatePolygon(const std::vector<osmscout::GeoCoord>& coords,
                                    const osmscout::Projection& projection,
                                    const QVector4D& color)
{
    if (coords.size() < 3)
        return {};

    Polygon polygon;
    std::vector<Coord> outer;

    for (const auto& coord : coords) {
        osmscout::Vertex2D v;
        if (projection.GeoToPixel(coord, v)) {
            outer.push_back({v.GetX(), v.GetY()});
        }
    }

    if (outer.size() < 3)
        return {};

    polygon.push_back(std::move(outer));

    std::vector<uint32_t> indices = mapbox::earcut<uint32_t>(polygon);

    if (indices.empty())
        return {};

    std::vector<float> vertices;
    for (const auto& pt : polygon[0]) {
        vertices.push_back(static_cast<float>(pt[0]));
        vertices.push_back(static_cast<float>(pt[1]));
        vertices.push_back(0.0f); // z
        vertices.push_back(color.x());
        vertices.push_back(color.y());
        vertices.push_back(color.z());
        vertices.push_back(color.w());
    }

    return {vertices, indices, color};
}

MapRenderer::MapRenderer(MapQuickView* view)
    : m_view(view)
{
    m_magnification.SetLevel(osmscout::MagnificationLevel(12));
    initializeOpenGLFunctions();

    setupShaders();

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ebo);

    connect(m_view, &MapQuickView::dataNeedUpdate, this, &MapRenderer::prepareMapDataAsync);
}

MapRenderer::~MapRenderer()
{
    for (auto& geom : m_areaGeometries) geom.destroy(this);
    for (auto& geom : m_wayGeometries) geom.destroy(this);
    glDeleteBuffers(1, &m_vbo);
    glDeleteBuffers(1, &m_ebo);
    glDeleteVertexArrays(1, &m_vao);
    delete m_program;
}

void MapRenderer::setupShaders()
{
    m_program = new QOpenGLShaderProgram();

    const char* vertSrc = R"(
        #version 320 es
        layout(location = 0) in vec3 aPos;
        layout(location = 1) in vec4 aColor;

        uniform mat4 Projection;
        uniform mat4 View;
        uniform mat4 Model;

        out vec4 vColor;

        void main() {
            vec4 worldPos = Model * vec4(aPos.xyz, 1.0);
            vec4 viewPos = View * worldPos;
            gl_Position = Projection * viewPos;
            vColor = aColor;
        })";

    const char* fragSrc = R"(
        #version 320 es
        precision mediump float;

        in vec4 vColor;
        out vec4 fragColor;

        void main() {
            fragColor = vColor;
        })";

    m_program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertSrc);
    m_program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragSrc);
    m_program->link();
}

QOpenGLFramebufferObject* MapRenderer::createFramebufferObject(const QSize &size)
{
    QOpenGLFramebufferObjectFormat format;
    format.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
    format.setSamples(4);
    return new QOpenGLFramebufferObject(size, format);
}

void MapRenderer::prepareMapDataAsync()
{
    if(m_dataPreparing)
        return;

    m_dataPreparing = true;

    const auto view = m_view;
    const auto projection = m_view->projection;
    const auto style = m_view->styleConfig;
    const auto size = m_view->size().toSize();

    std::vector<osmscout::AreaRef> areasCopy(m_view->data.areas.begin(), m_view->data.areas.end());
    std::vector<osmscout::AreaRef> poiAreasCopy(m_view->data.poiAreas.begin(), m_view->data.poiAreas.end());
    std::vector<osmscout::WayRef> waysCopy(m_view->data.ways.begin(), m_view->data.ways.end());

    m_future = QtConcurrent::run([=, this]() {
        std::vector<RenderGeometry> newAreaGeometries;
        std::vector<RenderGeometry> newWayGeometries;
        std::vector<RenderGeometry> newGroundGeometries;

        // === ground generation ===
        osmscout::FillStyleRef landFill = style->GetLandFillStyle(projection);
        osmscout::FillStyleRef seaFill = style->GetSeaFillStyle(projection);
        osmscout::FillStyleRef coastFill = style->GetCoastFillStyle(projection);
        osmscout::FillStyleRef unknownFill = style->GetUnknownFillStyle(projection);

        for (const auto& tile : view->data.groundTiles) {
            osmscout::FillStyleRef fill;

            switch (tile.type) {
                case osmscout::GroundTile::land:    fill = landFill; break;
                case osmscout::GroundTile::water:   fill = seaFill; break;
                case osmscout::GroundTile::coast:   fill = coastFill; break;
                case osmscout::GroundTile::unknown: fill = unknownFill; break;
            }

            if (!fill)
                continue;

            QVector4D color = QColorToVec4(fill->GetFillColor());

            osmscout::GeoCoord minCoord(tile.yAbs * tile.cellHeight - 90.0,
                                         tile.xAbs * tile.cellWidth - 180.0);
            osmscout::GeoCoord maxCoord(minCoord.GetLat() + tile.cellHeight,
                                         minCoord.GetLon() + tile.cellWidth);

            if (tile.coords.empty()) {
                osmscout::Vertex2D tl, tr, br, bl;

                if (!projection.GeoToPixel(minCoord, bl) ||
                    !projection.GeoToPixel(osmscout::GeoCoord(minCoord.GetLat(), maxCoord.GetLon()), br) ||
                    !projection.GeoToPixel(maxCoord, tr) ||
                    !projection.GeoToPixel(osmscout::GeoCoord(maxCoord.GetLat(), minCoord.GetLon()), tl)) {
                    continue;
                }

                std::vector<float> vertices = {
                    static_cast<float>(tl.GetX()), static_cast<float>(tl.GetY()), 0.0f, color.x(), color.y(), color.z(), color.w(),
                    static_cast<float>(tr.GetX()), static_cast<float>(tr.GetY()), 0.0f, color.x(), color.y(), color.z(), color.w(),
                    static_cast<float>(br.GetX()), static_cast<float>(br.GetY()), 0.0f, color.x(), color.y(), color.z(), color.w(),
                    static_cast<float>(bl.GetX()), static_cast<float>(bl.GetY()), 0.0f, color.x(), color.y(), color.z(), color.w(),
                };

                std::vector<uint32_t> indices = {0, 1, 2, 2, 3, 0};

                RenderGeometry geom;
                geom.vertexBuffer = std::move(vertices);
                geom.indexBuffer = std::move(indices);
                geom.color = color;
                newGroundGeometries.push_back(std::move(geom));

            } else {
                std::vector<osmscout::GeoCoord> geoCoords;

                for (const auto& c : tile.coords) {
                    double lat = minCoord.GetLat() + c.y * tile.cellHeight / osmscout::GroundTile::Coord::CELL_MAX;
                    double lon = minCoord.GetLon() + c.x * tile.cellWidth  / osmscout::GroundTile::Coord::CELL_MAX;
                    geoCoords.emplace_back(lat, lon);
                }

                for (int i = static_cast<int>(geoCoords.size()) - 1; i >= 0; --i) {
                    for (int j = 0; j < i; ++j) {
                        if (fabs(geoCoords[i].GetLat() - geoCoords[j].GetLat()) < 1e-9 &&
                            fabs(geoCoords[i].GetLon() - geoCoords[j].GetLon()) < 1e-10) {
                            geoCoords.erase(geoCoords.begin() + i);
                            break;
                        }
                    }
                }

                auto triangulated = triangulatePolygon(geoCoords, projection, color);

                std::vector<float> vertices;
                std::vector<uint32_t> indices;

                if (!triangulated.vertexBuffer.empty() && triangulated.indexBuffer.size() >= 3) {
                    RenderGeometry geom;
                    geom.vertexBuffer = std::move(triangulated.vertexBuffer);
                    geom.indexBuffer = std::move(triangulated.indexBuffer);
                    geom.color = triangulated.color;
                    newGroundGeometries.push_back(std::move(geom));
                }
            }
        }

        // === area generation ===
        std::vector<osmscout::AreaRef> allAreas;
        allAreas.reserve(areasCopy.size() + poiAreasCopy.size());
        allAreas.insert(allAreas.end(), areasCopy.begin(), areasCopy.end());
        allAreas.insert(allAreas.end(), poiAreasCopy.begin(), poiAreasCopy.end());

        for (const auto& area : allAreas) {
            if (!area || area->rings.empty())
                continue;

            osmscout::TypeInfoRef typeInfo = area->GetType();
            size_t ringId = osmscout::Area::outerRingId;

            std::string typeNameStd = typeInfo->GetName();
            QString typeName = QString::fromStdString(typeNameStd);
            float extrHeight = 0.01f;

            if (!typeName.contains("landuse", Qt::CaseInsensitive)) {
                extrHeight = 0.02f;
            }
            if (typeName.contains("wood", Qt::CaseInsensitive) || typeName.contains("leisure", Qt::CaseInsensitive)) {
                extrHeight = 0.03f;
            }
            if (typeName.contains("water", Qt::CaseInsensitive) || typeName.contains("parking", Qt::CaseInsensitive)) {
                extrHeight = 0.04f;
            }

            bool skipArea = false;

            for (size_t i = 0; i < area->rings.size(); i++) {
                const osmscout::Area::Ring &ring = area->rings[i];

                if (ring.IsMaster() || ring.GetRing() != ringId || (!ring.IsTopOuter() && ring.GetType()->GetIgnore())) {
                    skipArea = true;
                    break;
                }

                osmscout::TypeInfoRef type = ring.IsTopOuter() ? area->GetType() : ring.GetType();
                osmscout::FillStyleRef fillStyle = style->GetAreaFillStyle(type, ring.GetFeatureValueBuffer(), projection);

                std::vector<osmscout::BorderStyleRef> borderStyles;
                style->GetAreaBorderStyles(type, ring.GetFeatureValueBuffer(), projection, borderStyles);

                if (!fillStyle && borderStyles.empty()) {
                    skipArea = true;
                    break;
                }

                osmscout::GeoBox ringBoundingBox = ring.GetBoundingBox();

                osmscout::BorderStyleRef borderStyle;
                if (!borderStyles.empty() &&
                    borderStyles.front()->GetDisplayOffset() == 0.0 &&
                    borderStyles.front()->GetOffset() == 0.0) {
                    borderStyle = borderStyles.front();
                }

                double borderWidth = borderStyle ? borderStyle->GetWidth() : 0.0;

                if (!IsVisibleArea(projection, ringBoundingBox, borderWidth / 2.0)) {
                    skipArea = true;
                    break;
                }

                if (typeName.contains("building", Qt::CaseInsensitive)) {
                    extrHeight = (ringBoundingBox.GetHeight() * 10000.0f) + 10.0f;
                }
            }

            if (skipArea)
                continue;

            auto fillStyle = style->GetAreaFillStyle(area->GetType(), area->GetFeatureValueBuffer(), projection);
            if (!fillStyle)
                continue;

            QVector4D color = QColorToVec4(fillStyle->GetFillColor());

            auto triangulated = triangulateArea(area, projection, size, color, extrHeight);

            if (!triangulated.vertexBuffer.empty() && !triangulated.indexBuffer.empty()) {
                RenderGeometry geom;
                geom.vertexBuffer = std::move(triangulated.vertexBuffer);
                geom.indexBuffer = std::move(triangulated.indexBuffer);
                geom.color = triangulated.color;
                newAreaGeometries.push_back(std::move(geom));
            }
        }

        // === way generation ===
        osmscout::WidthFeatureValueReader widthReader(*style->GetTypeConfig());

        const osmscout::GeoCoord center = projection.GetCenter();
        osmscout::Vertex2D centerPixel;
        float cx = 0.0f, cy = 0.0f;
        if (projection.GeoToPixel(center, centerPixel)) {
            cx = centerPixel.GetX();
            cy = centerPixel.GetY();
        }

        const double pixelSize = projection.GetPixelSize();

        auto getZOrder = [](const QString& typeName) -> float {
            static const std::vector<std::pair<QString, float>> zOrderMap = {
                { "link", 0.09f },
                { "unclassified", 0.11f },
                { "service", 0.12f },
                { "residential", 0.13f },
                { "tertiary", 0.14f },
                { "trunk", 0.15f },
                { "secondary", 0.16f },
                { "primary", 0.17f },
            };

            for (const auto& [key, order] : zOrderMap) {
                if (typeName.contains(key, Qt::CaseInsensitive))
                    return order;
            }
            return 0.1f;
        };

        auto addTriangle = [](std::vector<float>& vertices, std::vector<uint32_t>& indices,
                              uint32_t baseIndex,
                              const QVector2D& v0, const QVector2D& v1, const QVector2D& v2,
                              float zOrder, const QVector4D& color) {
            
            auto pushVertex = [&](const QVector2D& pos) {
                vertices.push_back(pos.x());
                vertices.push_back(pos.y());
                vertices.push_back(zOrder);
                vertices.push_back(color.x());
                vertices.push_back(color.y());
                vertices.push_back(color.z());
                vertices.push_back(color.w());
            };

            pushVertex(v0);
            pushVertex(v1);
            pushVertex(v2);

            indices.push_back(baseIndex);
            indices.push_back(baseIndex + 1);
            indices.push_back(baseIndex + 2);
        };

        for (const auto& way : waysCopy) {
            if (!way || way->nodes.size() < 2)
                continue;

            const osmscout::GeoBox wayBox = way->GetBoundingBox();
            if (!IsVisibleArea(projection, wayBox, 0.0))
                continue;

            std::vector<osmscout::LineStyleRef> lineStyles;
            style->GetWayLineStyles(way->GetFeatureValueBuffer(), projection, lineStyles);
            if (lineStyles.empty())
                continue;

            std::vector<QVector2D> points;
            points.reserve(way->nodes.size());
            for (const auto& node : way->nodes) {
                osmscout::Vertex2D v;
                if (projection.GeoToPixel(node.GetCoord(), v)) {
                    points.emplace_back(v.GetX() - cx, v.GetY() - cy);
                }
            }
            if (points.size() < 2)
                continue;

            osmscout::FeatureValueBuffer buffer(way->GetFeatureValueBuffer());
            osmscout::TypeInfoRef typeInfo = way->GetType();

            const QString typeName = QString::fromStdString(typeInfo ? typeInfo->GetName() : "");
            float zOrder = getZOrder(typeName);

            auto* widthValue = widthReader.GetValue(buffer);

            for (int l = static_cast<int>(lineStyles.size()) - 1; l >= 0; --l) {
                const auto& lineStyle = lineStyles[l];

                double lineWidth = 0.0;
                if (lineStyle->GetWidth() > 0.0) {
                    lineWidth += widthValue ? (widthValue->GetWidth() / pixelSize) : (lineStyle->GetWidth() / pixelSize);
                }
                if (lineStyle->GetDisplayWidth() > 0.0) {
                    lineWidth += projection.ConvertWidthToPixel(lineStyle->GetDisplayWidth());
                }
                if (lineWidth <= 0.0)
                    continue;

                const QVector4D color = QColorToVec4(lineStyle->GetLineColor());
                const float halfWidth = static_cast<float>(lineWidth / 2.0f);

                std::vector<float> vertices;
                std::vector<uint32_t> indices;
                vertices.reserve((points.size() - 1) * (4 + 6*7));
                indices.reserve((points.size() - 1) * (6 + 6*2));

                uint32_t vertexBaseIndex = 0;

                if(l == 0)
                    zOrder += 0.01f;

                for (size_t i = 0; i < points.size() - 1; ++i) {
                    const QVector2D& p0 = points[i];
                    const QVector2D& p1 = points[i + 1];

                    QVector2D dir = (p1 - p0).normalized();
                    QVector2D normal(-dir.y(), dir.x());

                    QVector2D p0Left = p0 + normal * halfWidth;
                    QVector2D p0Right = p0 - normal * halfWidth;
                    QVector2D p1Left = p1 + normal * halfWidth;
                    QVector2D p1Right = p1 - normal * halfWidth;

                    auto pushVertex = [&](const QVector2D& pos) {
                        vertices.push_back(pos.x());
                        vertices.push_back(pos.y());
                        vertices.push_back(zOrder);
                        vertices.push_back(color.x());
                        vertices.push_back(color.y());
                        vertices.push_back(color.z());
                        vertices.push_back(color.w());
                    };

                    pushVertex(p0Left);
                    pushVertex(p0Right);
                    pushVertex(p1Left);
                    pushVertex(p1Right);

                    indices.push_back(vertexBaseIndex + 0);
                    indices.push_back(vertexBaseIndex + 1);
                    indices.push_back(vertexBaseIndex + 2);

                    indices.push_back(vertexBaseIndex + 2);
                    indices.push_back(vertexBaseIndex + 1);
                    indices.push_back(vertexBaseIndex + 3);

                    if (i > 0) {
                        const QVector2D& joint = p0;

                        QVector2D prevDir = (p0 - points[i - 1]).normalized();
                        QVector2D currDir = (p1 - p0).normalized();

                        QVector2D prevNormal(-prevDir.y(), prevDir.x());
                        QVector2D currNormal(-currDir.y(), currDir.x());

                        QVector2D prevLeft = joint + prevNormal * halfWidth;
                        QVector2D prevRight = joint - prevNormal * halfWidth;
                        QVector2D currLeft = joint + currNormal * halfWidth;
                        QVector2D currRight = joint - currNormal * halfWidth;

                        addTriangle(vertices, indices, vertexBaseIndex + 4, joint, prevLeft, currLeft, zOrder, color);
                        addTriangle(vertices, indices, vertexBaseIndex + 7, joint, prevRight, currRight, zOrder, color);

                        vertexBaseIndex += 10;
                    } else {
                        vertexBaseIndex += 4;
                    }
                }

                if (!vertices.empty() && !indices.empty()) {
                    RenderGeometry geom;
                    geom.vertexBuffer = std::move(vertices);
                    geom.indexBuffer = std::move(indices);
                    geom.color = color;
                    newWayGeometries.push_back(std::move(geom));
                }
            }
        }

        // === Combine & batch geometry ===
        std::vector<float> allVertices;
        std::vector<uint32_t> allIndices;
        std::vector<BatchedDraw> combinedDraws;

        uint32_t vertexOffset = 0;

        auto batchGeometry = [&](const std::vector<RenderGeometry>& geometries) {
            for (const auto& geom : geometries) {
                BatchedDraw draw;
                draw.indexOffset = static_cast<int>(allIndices.size());
                draw.indexCount = static_cast<int>(geom.indexBuffer.size());
                draw.color = geom.color;

                allVertices.insert(allVertices.end(), geom.vertexBuffer.begin(), geom.vertexBuffer.end());

                for (uint32_t idx : geom.indexBuffer) {
                    allIndices.push_back(idx + vertexOffset);
                }

                vertexOffset += static_cast<uint32_t>(geom.vertexBuffer.size() / 7);
                combinedDraws.push_back(draw);
            }
        };

        batchGeometry(newGroundGeometries);
        batchGeometry(newAreaGeometries);
        batchGeometry(newWayGeometries);

        {
            std::lock_guard<std::mutex> lock(m_geometryMutex);

            PreparedGeometry prepared;
            prepared.vertices = std::move(allVertices);
            prepared.indices = std::move(allIndices);
            prepared.drawBatches = std::move(combinedDraws);

            m_preparedGeometry = std::move(prepared);
        }
    });

    connect(&m_watcher, &QFutureWatcher<void>::finished, [this]() {
        m_dataReady = true;
        m_dataPreparing = false;
    });

    m_watcher.setFuture(m_future);
}

void MapRenderer::render()
{
    QElapsedTimer timer;
    timer.start();

    if (!m_view || !m_view->styleConfig) {
        return;
    }

    //qDebug() << "New frame start:" << " 0 ms";
    auto drawBatches = [this](GLuint vao, const std::vector<BatchedDraw>& draws) {
        this->glBindVertexArray(vao);
        for (const auto& draw : draws) {
            this->glDrawElements(GL_TRIANGLES, draw.indexCount, GL_UNSIGNED_INT,
                reinterpret_cast<void*>(static_cast<size_t>(draw.indexOffset) * sizeof(uint32_t)));
        }
    };

    glEnable(GL_MULTISAMPLE);
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    osmscout::FillStyleRef landFill = m_view->styleConfig->GetLandFillStyle(m_view->projection);
    const auto& c = landFill->GetFillColor();
    glClearColor(c.GetR(), c.GetG(), c.GetB(), c.GetA());
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    if (m_dataReady && m_preparedGeometry.has_value()) {
        std::lock_guard<std::mutex> lock(m_geometryMutex);

        const auto& prepared = m_preparedGeometry.value();

        uploadBatchedGeometry(prepared.vertices, prepared.indices, m_combinedVAO, m_combinedVBO, m_combinedEBO);

        size_t vertexDataSize = prepared.vertices.size() * sizeof(float);
        size_t indexDataSize = prepared.indices.size() * sizeof(uint32_t);
        float totalSizeMB = static_cast<float>(vertexDataSize + indexDataSize) / (1024.0f * 1024.0f);

        // qDebug() << "Uploaded vertex data:" << vertexDataSize << "bytes,"
        //          << "index data:" << indexDataSize << "bytes,"
        //          << "total:" << totalSizeMB << "MB";

        m_combinedDraws = prepared.drawBatches;

        m_preparedGeometry.reset();
        m_dataReady = false;
    }

    m_program->bind();

    QMatrix4x4 projection;
    projection.setToIdentity();

    QMatrix4x4 view;
    view.setToIdentity();

    float zoom = m_view->visualZoom();

    float tiltDeg;
    const float baseRadius = 600.0f;
    float radius = baseRadius * std::pow(2.0f, (16.0f - zoom) * 0.2f);

    if (zoom <= 12.0f) {
        tiltDeg = 90.0f;
    } else if (zoom >= 16.0f) {
        tiltDeg = 45.0f;
    } else {
        float t = (zoom - 12.0f) / 4.0f;
        tiltDeg = 90.0f + t * (45.0f - 90.0f);
    }

    float tiltRad = qDegreesToRadians(tiltDeg);
    float eyeY = radius * std::cos(tiltRad);
    float eyeZ = radius * std::sin(tiltRad);

    view.lookAt(QVector3D(0.0f, eyeY, eyeZ),
                QVector3D(0.0f, 0.0f, 0.0f),
                QVector3D(0.0f, 1.0f, 0.0f));

    projection.perspective(50.0f,
         float(m_view->size().width()) / float(m_view->size().height()),
         10.0f,
         3000.0f);

    QMatrix4x4 model;
    model.setToIdentity();

    float zoomScale = std::pow(2.0f, zoom - m_view->m_currentTileZoomLevel);
    model.scale(zoomScale);

    m_program->setUniformValue("Projection", projection);
    m_program->setUniformValue("View", view);
    m_program->setUniformValue("Model", model);

    drawBatches(m_combinedVAO, m_combinedDraws);

    glBindVertexArray(0);
    m_program->release();

    GLenum err;
    while ((err = glGetError()) != GL_NO_ERROR) {
        qDebug() << "GL error:" << QString::number(err, 16);
    }

    //qDebug() << "Total render time:" << timer.elapsed() << "ms" << "LOD" << m_view->m_currentTileZoomLevel;
}

void MapRenderer::uploadBatchedGeometry(const std::vector<float>& vertices,
                                        const std::vector<uint32_t>& indices,
                                        GLuint& vao,
                                        GLuint& vbo,
                                        GLuint& ebo)
{
    if (vao == 0) glGenVertexArrays(1, &vao);
    if (vbo == 0) glGenBuffers(1, &vbo);
    if (ebo == 0) glGenBuffers(1, &ebo);

    glBindVertexArray(vao);

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);

    constexpr GLsizei stride = sizeof(float) * 7;

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(sizeof(float) * 3));

    glBindVertexArray(0);
}

bool MapRenderer::IsVisibleArea(const osmscout::Projection& projection,
                                const osmscout::GeoBox& boundingBox,
                                double pixelOffset)
{
    osmscout::Vertex2D minPixel, maxPixel;

    projection.GeoToPixel(boundingBox.GetMinCoord(), minPixel);
    projection.GeoToPixel(boundingBox.GetMaxCoord(), maxPixel);

    double xMin = std::min(minPixel.GetX(), maxPixel.GetX()) - pixelOffset;
    double xMax = std::max(minPixel.GetX(), maxPixel.GetX()) + pixelOffset;
    double yMin = std::min(minPixel.GetY(), maxPixel.GetY()) - pixelOffset;
    double yMax = std::max(minPixel.GetY(), maxPixel.GetY()) + pixelOffset;

    double areaMinDimension = m_view->projection.ConvertWidthToPixel(m_view->drawParameter.GetAreaMinDimensionMM());

    if ((xMax - xMin <= areaMinDimension) &&
        (yMax - yMin <= areaMinDimension)) {
        return false;
    }

    return !(xMin >= projection.GetWidth() ||
             yMin >= projection.GetHeight() ||
             xMax < 0 ||
             yMax < 0);
}