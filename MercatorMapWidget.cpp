#include "MercatorMapWidget.hpp"
#include <QOpenGLContext>
#include <QOpenGLShader>
#include <QDebug>
#include <cmath>

// 常量定义
constexpr double PI = 3.14159265358979323846;
constexpr double EARTH_RADIUS = 6378137.0;  // WGS84椭球体长半轴（米）
constexpr double EARTH_CIRCUMFERENCE = 2.0 * PI * EARTH_RADIUS;
constexpr double MAX_LAT = 85.05112878;     // 墨卡托投影有效最大纬度（±85.05°）

// 顶点着色器（简单绘制）
const char* VERTEX_SHADER_SRC = R"(
#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;

uniform mat4 modelViewProjection;
out vec3 fragColor;

void main() {
    gl_Position = modelViewProjection * vec4(position, 1.0);
    fragColor = color;
}
)";

// 片段着色器
const char* FRAGMENT_SHADER_SRC = R"(
#version 330 core
in vec3 fragColor;
out vec4 outColor;

void main() {
    outColor = vec4(fragColor, 1.0);
}
)";

MercatorMapWidget::MercatorMapWidget(QWidget* parent)
    : QOpenGLWidget(parent)
    , m_program(nullptr)
    , m_viewCenter(0.0f, 0.0f)          // 中心在经度0，纬度0
    , m_zoomLevel(2.0)                  // 初始缩放级别
    , m_dragging(false)
    , m_gridDensity(10)
    , m_bgColor(10, 20, 40)            // 深蓝色背景
    , m_gridColor(100, 150, 200, 150)  // 半透明蓝色网格
    , m_equatorColor(255, 100, 100)    // 红色赤道
    , m_primeMeridianColor(100, 255, 100) // 绿色本初子午线
{
    setFocusPolicy(Qt::StrongFocus);
    
    // 添加测试点
    m_testPoints.append(QVector2D(0.0f, 0.0f));      // 赤道与本初子午线交点
    m_testPoints.append(QVector2D(116.4074f, 39.9042f));  // 北京
    m_testPoints.append(QVector2D(-74.0060f, 40.7128f));  // 纽约
    m_testPoints.append(QVector2D(151.2093f, -33.8688f)); // 悉尼
}

MercatorMapWidget::~MercatorMapWidget() {
    makeCurrent();
    delete m_program;
    m_gridVbo.destroy();
    m_gridVao.destroy();
    doneCurrent();
}

// ==================== 墨卡托投影计算 ====================
double MercatorMapWidget::latToMercatorY(double lat) const {
    // 将纬度限制在有效范围内
    lat = qBound(-MAX_LAT, lat, MAX_LAT);
    
    // 墨卡托投影公式: y = R * ln(tan(π/4 + φ/2))
    // 其中 φ 是纬度（弧度）
    double phi = lat * PI / 180.0;
    double y = EARTH_RADIUS * std::log(std::tan(PI/4.0 + phi/2.0));
    
    // 归一化到 [-1, 1] 范围（方便OpenGL渲染）
    return y / (EARTH_CIRCUMFERENCE / 2.0);
}

double MercatorMapWidget::mercatorYToLat(double y) const {
    // 反墨卡托投影公式: φ = 2 * atan(exp(y/R)) - π/2
    // 先将归一化坐标转回米制
    double y_meters = y * (EARTH_CIRCUMFERENCE / 2.0);
    double lat_rad = 2.0 * std::atan(std::exp(y_meters / EARTH_RADIUS)) - PI/2.0;
    return lat_rad * 180.0 / PI;
}

QVector2D MercatorMapWidget::projectLonLat(double lon, double lat) const {
    // 经度线性映射: x = lon * (地球周长/360度)
    double x = (lon / 180.0) * (EARTH_CIRCUMFERENCE / 2.0);
    // 归一化到 [-1, 1]
    x = x / (EARTH_CIRCUMFERENCE / 2.0);
    
    double y = latToMercatorY(lat);
    
    return QVector2D(x, y);
}

QVector2D MercatorMapWidget::unprojectWorld(const QVector2D& worldPos) const {
    // 世界坐标 x 转回经度
    double x_meters = worldPos.x() * (EARTH_CIRCUMFERENCE / 2.0);
    double lon = (x_meters / EARTH_RADIUS) * 180.0 / PI;
    
    // 世界坐标 y 转回纬度
    double lat = mercatorYToLat(worldPos.y());
    
    return QVector2D(lon, lat);
}

// ==================== 坐标转换 ====================
QPointF MercatorMapWidget::lonLatToScreen(double lon, double lat) const {
    QVector2D worldPos = projectLonLat(lon, lat);
    QVector4D clipPos = m_projectionMatrix * m_viewMatrix * QVector4D(worldPos.x(), worldPos.y(), 0.0f, 1.0f);
    
    // 归一化设备坐标转屏幕坐标
    double screenX = (clipPos.x() / clipPos.w() + 1.0f) * 0.5f * width();
    double screenY = (1.0f - (clipPos.y() / clipPos.w() + 1.0f) * 0.5f) * height();
    
    return QPointF(screenX, screenY);
}

QVector2D MercatorMapWidget::screenToLonLat(const QPointF& screenPos) const {
    // 屏幕坐标转归一化设备坐标
    float ndcX = (2.0f * screenPos.x() / width()) - 1.0f;
    float ndcY = 1.0f - (2.0f * screenPos.y() / height());
    
    // 逆变换: 屏幕 → 世界
    QMatrix4x4 invMVP = (m_projectionMatrix * m_viewMatrix).inverted();
    QVector4D worldPos = invMVP * QVector4D(ndcX, ndcY, 0.0f, 1.0f);
    
    return unprojectWorld(QVector2D(worldPos.x(), worldPos.y()));
}

// ==================== OpenGL初始化 ====================
void MercatorMapWidget::initializeGL() {
    initializeOpenGLFunctions();
    
    // 设置OpenGL状态
    glClearColor(m_bgColor.redF(), m_bgColor.greenF(), m_bgColor.blueF(), 1.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
    
    // 创建着色器程序
    m_program = new QOpenGLShaderProgram(this);
    m_program->addShaderFromSourceCode(QOpenGLShader::Vertex, VERTEX_SHADER_SRC);
    m_program->addShaderFromSourceCode(QOpenGLShader::Fragment, FRAGMENT_SHADER_SRC);
    m_program->link();
    
    if (!m_program->isLinked()) {
        qDebug() << "Shader linking failed:" << m_program->log();
    }
    
    // 初始化网格VAO/VBO
    m_gridVao.create();
    m_gridVbo.create();
    
    // 初始更新网格数据
    updateGridData();
}

void MercatorMapWidget::resizeGL(int w, int h) {
    glViewport(0, 0, w, h);
    updateGridData();
}

QMatrix4x4 MercatorMapWidget::getViewMatrix() const {
    QMatrix4x4 view;
    // 根据缩放级别计算缩放因子
    float scale = std::pow(2.0f, m_zoomLevel);
    
    // 先缩放，再平移（将视图中心移到原点）
    view.translate(-m_viewCenter.x(), -m_viewCenter.y());
    view.scale(scale, scale);
    
    return view;
}

QMatrix4x4 MercatorMapWidget::getProjectionMatrix() const {
    QMatrix4x4 projection;
    
    // 使用正交投影，保持宽高比
    float aspect = static_cast<float>(width()) / height();
    // float worldHeight = 2.0f / std::pow(2.0f, m_zoomLevel);
    float worldHeight = 2.0f;
    float worldWidth = worldHeight * aspect;
    
    projection.ortho(-worldWidth/2, worldWidth/2, -worldHeight/2, worldHeight/2, -1.0f, 1.0f);
    return projection;
}

// ==================== 网格数据更新 ====================
void MercatorMapWidget::updateGridData() {
    // 根据缩放级别调整网格密度
    if (m_zoomLevel < 3.0) {
        m_gridDensity = 10;  // 低缩放：每10度一条线
    } else if (m_zoomLevel < 6.0) {
        m_gridDensity = 5;   // 中缩放：每5度一条线
    } else {
        m_gridDensity = 1;   // 高缩放：每1度一条线
    }
    
    // 清空现有网格数据
    m_longitudeLines.clear();
    m_latitudeLines.clear();
    
    // 计算当前可见的世界坐标范围
    QMatrix4x4 invView = (getProjectionMatrix() * getViewMatrix()).inverted();
    QVector4D bottomLeftNDC(-1.0f, -1.0f, 0.0f, 1.0f);
    QVector4D topRightNDC(1.0f, 1.0f, 0.0f, 1.0f);
    QVector4D bottomLeftWorld = invView * bottomLeftNDC;
    QVector4D topRightWorld = invView * topRightNDC;
    
    float minX = bottomLeftWorld.x();
    float maxX = topRightWorld.x();
    float minY = bottomLeftWorld.y();
    float maxY = topRightWorld.y();
    
    // 添加经线（垂直线）
    for (int lon = -180; lon <= 180; lon += m_gridDensity) {
        double x = projectLonLat(lon, 0).x();
        
        // 只添加可见范围内的经线
        if (x >= minX && x <= maxX) {
            GridLine line;
            line.start = QVector3D(x, -1.0f, 0.0f);
            line.end = QVector3D(x, 1.0f, 0.0f);
            
            // 本初子午线用特殊颜色
            if (lon == 0) {
                line.color = m_primeMeridianColor;
            } else {
                line.color = m_gridColor;
            }
            
            m_longitudeLines.append(line);
        }
    }
    
    // 添加纬线（水平线）
    for (int lat = -80; lat <= 80; lat += m_gridDensity) {
        double y = latToMercatorY(lat);
        
        // 只添加可见范围内的纬线
        if (y >= minY && y <= maxY) {
            GridLine line;
            line.start = QVector3D(-1.0f, y, 0.0f);
            line.end = QVector3D(1.0f, y, 0.0f);
            
            // 赤道用特殊颜色
            if (lat == 0) {
                line.color = m_equatorColor;
            } else {
                line.color = m_gridColor;
            }
            
            m_latitudeLines.append(line);
        }
    }
    
    // 更新网格VBO数据
    if (m_gridVao.isCreated()) {
        m_gridVao.bind();
        
        // 计算总顶点数（每条线2个顶点）
        int totalLines = m_longitudeLines.size() + m_latitudeLines.size();
        int vertexCount = totalLines * 2;
        
        // 准备顶点数据：位置 + 颜色
        QVector<float> vertexData;
        vertexData.reserve(vertexCount * 6);  // 每个顶点: (x,y,z) + (r,g,b)
        
        // 添加经线数据
        for (const GridLine& line : m_longitudeLines) {
            vertexData << line.start.x() << line.start.y() << line.start.z()
                       << line.color.redF() << line.color.greenF() << line.color.blueF();
            vertexData << line.end.x() << line.end.y() << line.end.z()
                       << line.color.redF() << line.color.greenF() << line.color.blueF();
        }
        
        // 添加纬线数据
        for (const GridLine& line : m_latitudeLines) {
            vertexData << line.start.x() << line.start.y() << line.start.z()
                       << line.color.redF() << line.color.greenF() << line.color.blueF();
            vertexData << line.end.x() << line.end.y() << line.end.z()
                       << line.color.redF() << line.color.greenF() << line.color.blueF();
        }
        
        // 上传到VBO
        m_gridVbo.bind();
        m_gridVbo.allocate(vertexData.constData(), vertexData.size() * sizeof(float));
        
        // 设置顶点属性指针
        glEnableVertexAttribArray(0);  // 位置
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
        
        glEnableVertexAttribArray(1);  // 颜色
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
        
        m_gridVbo.release();
        m_gridVao.release();
    }
}

void MercatorMapWidget::paintGL() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    
    // 更新矩阵
    m_viewMatrix = getViewMatrix();
    m_projectionMatrix = getProjectionMatrix();
    QMatrix4x4 mvp = m_projectionMatrix * m_viewMatrix;
    
    // 使用着色器程序
    m_program->bind();
    m_program->setUniformValue("modelViewProjection", mvp);
    
    // 渲染网格
    if (m_gridVao.isCreated()) {
        glLineWidth(1.0f);
        m_gridVao.bind();
        glDrawArrays(GL_LINES, 0, (m_longitudeLines.size() + m_latitudeLines.size()) * 2);
        m_gridVao.release();
    }
    
    // ========== 修改这里：现代OpenGL方式渲染测试点 ==========
    // renderTestPoints();
    // ====================================================
    
    m_program->release();
}

// void MercatorMapWidget::renderTestPoints() 
// {
//     // 准备测试点数据
//     struct PointVertex {
//         float x, y, z;
//         float r, g, b;
//     };
    
//     QVector<PointVertex> pointVertices;
//     pointVertices.reserve(m_testPoints.size());
    
//     for (const QVector2D& point : m_testPoints) {
//         QVector2D worldPos = projectLonLat(point.x(), point.y());
//         PointVertex vertex;
//         vertex.x = worldPos.x();
//         vertex.y = worldPos.y();
//         vertex.z = 0.0f;
        
//         // 设置颜色
//         if (point.x() == 0 && point.y() == 0) {
//             vertex.r = 1.0f; vertex.g = 1.0f; vertex.b = 0.0f;  // 黄色
//         } else {
//             vertex.r = 1.0f; vertex.g = 0.5f; vertex.b = 0.0f;  // 橙色
//         }
        
//         pointVertices.append(vertex);
//     }
    
//     // 创建点VAO/VBO
//     static QOpenGLVertexArrayObject pointVao;
//     static QOpenGLBuffer pointVbo;
    
//     if (!pointVao.isCreated()) {
//         pointVao.create();
//         pointVbo.create();
//     }
    
//     pointVao.bind();
//     pointVbo.bind();
//     pointVbo.allocate(pointVertices.constData(), pointVertices.size() * sizeof(PointVertex));
    
//     // 设置顶点属性
//     glEnableVertexAttribArray(0);
//     glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PointVertex), (void*)0);
    
//     glEnableVertexAttribArray(1);
//     glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(PointVertex), (void*)(3 * sizeof(float)));
    
//     // 绘制点（使用大点大小）
//     glPointSize(8.0f);
//     glDrawArrays(GL_POINTS, 0, pointVertices.size());
    
//     pointVbo.release();
//     pointVao.release();
// }

// ==================== 交互事件 ====================
void MercatorMapWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_lastMousePos = event->pos();
        m_dragStartViewCenter = m_viewCenter;
    }
    QOpenGLWidget::mousePressEvent(event);
}

void MercatorMapWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragging) {
        QPoint delta = event->pos() - m_lastMousePos;
        
        // 计算屏幕像素移动对应的世界坐标移动
        float scale = std::pow(2.0f, -m_zoomLevel);
        float aspect = static_cast<float>(width()) / height();
        float worldHeight = 2.0f / std::pow(2.0f, m_zoomLevel);
        
        float dx = -delta.x() * scale / width() * worldHeight * aspect;
        float dy = delta.y() * scale / height() * worldHeight;
        
        // 更新视图中心
        m_viewCenter = m_dragStartViewCenter + QVector2D(dx, dy);
        
        // 限制视图范围（保持在有效投影范围内）
        float maxRange = 1.2f;  // 稍微超出[-1,1]范围
        m_viewCenter.setX(qBound(-maxRange, m_viewCenter.x(), maxRange));
        m_viewCenter.setY(qBound(-maxRange, m_viewCenter.y(), maxRange));
        
        updateGridData();
        update();
    }
    QOpenGLWidget::mouseMoveEvent(event);
}

void MercatorMapWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
    }
    QOpenGLWidget::mouseReleaseEvent(event);
}

void MercatorMapWidget::wheelEvent(QWheelEvent* event) {
    QPoint numDegrees = event->angleDelta() / 8;
    
    if (!numDegrees.isNull()) {
        double zoomDelta = numDegrees.y() / 120.0 * 0.5;  // 每次滚轮步进0.5级
        
        // 鼠标位置对应的世界坐标（用于缩放中心）
        QPoint mousePos = event->pos();
        QVector2D mouseWorldBefore = screenToLonLat(mousePos);
        QVector2D mouseWorldPos = projectLonLat(mouseWorldBefore.x(), mouseWorldBefore.y());
        
        // 更新缩放级别（限制在合理范围内）
        double oldZoom = m_zoomLevel;
        m_zoomLevel = qBound(0.5, m_zoomLevel + zoomDelta, 10.0);
        
        // 如果缩放级别有变化，调整视图中心以保持鼠标位置不变
        if (std::abs(m_zoomLevel - oldZoom) > 0.001) {
            QVector2D mouseWorldAfter = projectLonLat(mouseWorldBefore.x(), mouseWorldBefore.y());
            
            // 计算缩放中心偏移
            float scaleFactor = std::pow(2.0f, m_zoomLevel - oldZoom);
            QVector2D offset = (mouseWorldBefore - mouseWorldAfter) * (scaleFactor - 1.0f);
            
            m_viewCenter += offset;
        }
        
        updateGridData();
        update();
    }
    
    event->accept();
}

// ==================== 公共接口 ====================
void MercatorMapWidget::setViewCenter(double lon, double lat) {
    m_viewCenter = projectLonLat(lon, lat);
    updateGridData();
    update();
}

void MercatorMapWidget::setZoomLevel(double level) {
    m_zoomLevel = qBound(0.5, level, 10.0);
    updateGridData();
    update();
}

void MercatorMapWidget::zoomIn() {
    setZoomLevel(m_zoomLevel + 0.5);
}

void MercatorMapWidget::zoomOut() {
    setZoomLevel(m_zoomLevel - 0.5);
}

void MercatorMapWidget::resetView() {
    m_viewCenter = QVector2D(0.0f, 0.0f);
    m_zoomLevel = 2.0f;
    updateGridData();
    update();
}