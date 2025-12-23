#include <QApplication>
#include <QMainWindow>
#include <QVBoxLayout>
#include <QToolBar>
#include <QLabel>
#include <QStatusBar>
#include "MercatorMapWidget.hpp"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(QWidget* parent = nullptr) : QMainWindow(parent) {
        setupUI();
        setupConnections();
    }

private slots:
    void onMapClicked(const QPoint& pos) {
        QVector2D lonLat = m_mapWidget->screenToLonLat(pos);
        QString status = QString("经度: %1°, 纬度: %2°")
                            .arg(lonLat.x(), 0, 'f', 6)
                            .arg(lonLat.y(), 0, 'f', 6);
        statusBar()->showMessage(status, 3000);
    }
    
    void onZoomChanged() {
        m_zoomLabel->setText(QString("缩放级别: %1").arg(m_mapWidget->property("zoomLevel").toDouble(), 0, 'f', 1));
    }

private:
    void setupUI() {
        // 创建地图控件
        m_mapWidget = new MercatorMapWidget(this);
        setCentralWidget(m_mapWidget);
        
        // 创建工具栏
        QToolBar* toolBar = addToolBar("工具");
        
        // 缩放控制
        toolBar->addAction("+", m_mapWidget, &MercatorMapWidget::zoomIn);
        toolBar->addAction("-", m_mapWidget, &MercatorMapWidget::zoomOut);
        toolBar->addAction("重置", m_mapWidget, &MercatorMapWidget::resetView);
        
        toolBar->addSeparator();
        
        // 快速定位按钮
        toolBar->addAction("北京", [this]() { m_mapWidget->setViewCenter(116.4074, 39.9042); });
        toolBar->addAction("伦敦", [this]() { m_mapWidget->setViewCenter(-0.1276, 51.5072); });
        toolBar->addAction("纽约", [this]() { m_mapWidget->setViewCenter(-74.0060, 40.7128); });
        
        toolBar->addSeparator();
        
        // 缩放级别显示
        m_zoomLabel = new QLabel("缩放级别: 2.0", this);
        toolBar->addWidget(m_zoomLabel);
        
        // 状态栏提示
        statusBar()->showMessage("鼠标拖拽移动地图，滚轮缩放。点击地图显示经纬度。");
        
        setWindowTitle("墨卡托投影地图引擎");
        resize(1200, 800);
    }
    
    void setupConnections() {
        // 点击地图显示坐标
        connect(m_mapWidget, &MercatorMapWidget::customContextMenuRequested, 
                this, &MainWindow::onMapClicked);
    }

private:
    MercatorMapWidget* m_mapWidget;
    QLabel* m_zoomLabel;
};

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    
    // 设置OpenGL上下文格式（启用抗锯齿）
    QSurfaceFormat format;
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setSamples(4);  // 4倍多重采样抗锯齿
    QSurfaceFormat::setDefaultFormat(format);
    
    MainWindow window;
    window.show();
    
    return app.exec();
}

#include "main.moc"