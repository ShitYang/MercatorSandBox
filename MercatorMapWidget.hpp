#pragma once

#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QVector2D>
#include <QVector3D>
#include <QMatrix4x4>
#include <QTime>
#include <QMouseEvent>
#include <QWheelEvent>

class MercatorMapWidget : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT
    
public:
    explicit MercatorMapWidget(QWidget* parent = nullptr);
    ~MercatorMapWidget();
    
    // 视图控制
    void setViewCenter(double lon, double lat);
    void setZoomLevel(double level);
    void zoomIn();
    void zoomOut();
    void resetView();
    
    // 经纬度 ↔ 屏幕坐标转换
    QPointF lonLatToScreen(double lon, double lat) const;
    QVector2D screenToLonLat(const QPointF& screenPos) const;
    
protected:
    // OpenGL生命周期
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;
    
    // 交互事件
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    
private:
    // 墨卡托投影计算
    double latToMercatorY(double lat) const;
    double mercatorYToLat(double y) const;
    
    // 投影坐标 ↔ 世界坐标
    QVector2D projectLonLat(double lon, double lat) const;
    QVector2D unprojectWorld(const QVector2D& worldPos) const;
    
    // 视图矩阵计算
    QMatrix4x4 getViewMatrix() const;
    QMatrix4x4 getProjectionMatrix() const;
    
    // 渲染函数
    void renderBackground();
    void renderGrid();
    void renderText();
    void renderTestPoints();
    
    // 更新网格数据
    void updateGridData();
    
private:
    // OpenGL对象
    QOpenGLShaderProgram* m_program;
    QOpenGLBuffer m_gridVbo;
    QOpenGLVertexArrayObject m_gridVao;
    
    // 视图状态
    QVector2D m_viewCenter;     // 视图中心的世界坐标
    double m_zoomLevel;         // 缩放级别 (1.0 = 全球可见)
    QMatrix4x4 m_viewMatrix;
    QMatrix4x4 m_projectionMatrix;
    
    // 交互状态
    bool m_dragging;
    QPoint m_lastMousePos;
    QVector2D m_dragStartViewCenter;
    
    // 网格数据
    struct GridLine {
        QVector3D start;
        QVector3D end;
        QColor color;
    };
    QVector<GridLine> m_longitudeLines;  // 经线
    QVector<GridLine> m_latitudeLines;   // 纬线
    
    // 渲染参数
    int m_gridDensity;          // 网格密度（根据缩放级别调整）
    QColor m_bgColor;
    QColor m_gridColor;
    QColor m_equatorColor;
    QColor m_primeMeridianColor;
    
    // 测试点（用于验证）
    QVector<QVector2D> m_testPoints;
};