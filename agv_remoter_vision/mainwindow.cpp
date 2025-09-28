#include "mainwindow.h"
#include "camerathread.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <QMessageBox>
#include <QDebug>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), m_cameraThread(nullptr)
{
    setupUI();
    setWindowTitle("海康相机图像显示");
    
    // 全屏显示（适合嵌入式环境）
    showFullScreen();
}

MainWindow::~MainWindow()
{
    if (m_cameraThread) {
        m_cameraThread->stopCamera();
    }
}

void MainWindow::setupUI()
{
    QWidget *centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);
    
    // 图像显示区域
    m_imageLabel = new QLabel(this);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setStyleSheet("QLabel { background-color: black; }");
    m_imageLabel->setMinimumSize(640, 480);
    mainLayout->addWidget(m_imageLabel, 1);
    
    // 按钮区域
    QHBoxLayout *buttonLayout = new QHBoxLayout();
    
    m_startButton = new QPushButton("开始采集", this);
    m_stopButton = new QPushButton("停止采集", this);
    m_stopButton->setEnabled(false);
    
    buttonLayout->addWidget(m_startButton);
    buttonLayout->addWidget(m_stopButton);
    buttonLayout->addStretch();
    
    mainLayout->addLayout(buttonLayout);
    
    // 连接信号槽
    connect(m_startButton, &QPushButton::clicked, this, &MainWindow::onStartCamera);
    connect(m_stopButton, &QPushButton::clicked, this, &MainWindow::onStopCamera);
}

void MainWindow::onStartCamera()
{
    if (!m_cameraThread) {
        m_cameraThread = new CameraThread(this);
        connect(m_cameraThread, &CameraThread::newImage, this, &MainWindow::onNewImage);
        connect(m_cameraThread, &CameraThread::cameraError, this, &MainWindow::onCameraError);
    }
    
    if (m_cameraThread->initCamera()) {
        m_cameraThread->start();
        m_startButton->setEnabled(false);
        m_stopButton->setEnabled(true);
    }
}

void MainWindow::onStopCamera()
{
    if (m_cameraThread) {
        m_cameraThread->stopCamera();
        m_startButton->setEnabled(true);
        m_stopButton->setEnabled(false);
    }
}

void MainWindow::onNewImage(const QImage &image)
{
    if (!image.isNull()) {
        // 缩放图像以适应标签大小，保持宽高比
        QPixmap pixmap = QPixmap::fromImage(image);
        pixmap = pixmap.scaled(m_imageLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_imageLabel->setPixmap(pixmap);
    }
}

void MainWindow::onCameraError(const QString &error)
{
    QMessageBox::critical(this, "相机错误", error);
    onStopCamera();
}