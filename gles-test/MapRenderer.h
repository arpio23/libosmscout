#pragma once

#include <QFuture>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QQuickFramebufferObject>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QVector4D>
#include <QObject>
#include <vector>
#include <osmscout/projection/MercatorProjection.h>
#include <osmscoutmap/MapData.h>
#include <osmscoutmap/Styles.h>

class MapQuickView;

struct TriangulatedArea {
    std::vector<float> vertexBuffer;
    std::vector<uint32_t> indexBuffer;
    QVector4D color;
};

struct RenderGeometry {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei indexCount = 0;
    QVector4D color;

    std::vector<float> vertexBuffer;
    std::vector<uint32_t> indexBuffer;

    void destroy(QOpenGLExtraFunctions* funcs) {
        if (vbo != 0) funcs->glDeleteBuffers(1, &vbo);
        if (ebo != 0) funcs->glDeleteBuffers(1, &ebo);
        if (vao != 0) funcs->glDeleteVertexArrays(1, &vao);
        vao = vbo = ebo = 0;
    }
};

struct BatchedDraw {
    int indexOffset = 0;
    int indexCount = 0;
    QVector4D color;
};

struct PreparedGeometry {
    std::vector<float> vertices;
    std::vector<uint32_t> indices;
    std::vector<BatchedDraw> drawBatches;
};

class MapRenderer : public QObject, public QQuickFramebufferObject::Renderer, protected QOpenGLExtraFunctions
{
     Q_OBJECT
public:
    explicit MapRenderer(MapQuickView* view);
    ~MapRenderer() override;

    void render() override;
    QOpenGLFramebufferObject* createFramebufferObject(const QSize &size) override;

    bool IsVisibleArea(const osmscout::Projection& projection,
                                const osmscout::GeoBox& boundingBox,
                                double pixelOffset);

    void uploadBatchedGeometry(const std::vector<float>& vertices,
                                        const std::vector<uint32_t>& indices,
                                        GLuint& vao,
                                        GLuint& vbo,
                                        GLuint& ebo);

public slots:
    void prepareMapDataAsync();

private:
    MapQuickView* m_view;
    QOpenGLShaderProgram* m_program = nullptr;

    std::vector<RenderGeometry> m_wayGeometries;
    std::vector<RenderGeometry> m_areaGeometries;

    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_ebo = 0;

    osmscout::MercatorProjection m_projection;
    osmscout::Magnification m_magnification;

    void setupShaders();

    QFuture<void> m_future;
    QFutureWatcher<void> m_watcher;
    bool m_dataReady = false;
    bool m_dataPreparing = false;
    bool m_needsGeometryClear = false;

    std::mutex m_geometryMutex;

    GLuint m_areaVAO = 0, m_areaVBO = 0, m_areaEBO = 0;
    std::vector<BatchedDraw> m_areaDraws;

    GLuint m_wayVAO = 0, m_wayVBO = 0, m_wayEBO = 0;
    std::vector<BatchedDraw> m_wayDraws;

    GLuint m_groundVAO = 0, m_groundVBO = 0, m_groundEBO = 0;
    std::vector<BatchedDraw> m_groundDraws;

    GLuint m_combinedVAO = 0;
    GLuint m_combinedVBO = 0;
    GLuint m_combinedEBO = 0;

    std::vector<BatchedDraw> m_combinedDraws;

    std::optional<PreparedGeometry> m_preparedGeometry;
};
