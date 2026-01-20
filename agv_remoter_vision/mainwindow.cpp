#include "mainwindow.h"
// #include "camerathread.h"
#include "cameramanager.h"
#include "wifimanager_dbus.h"
#include <QTextEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <QMessageBox>
#include <QDebug>
#include <QTimer>
#include <QStatusBar>
#include <QFormLayout>
#include <QGroupBox>
#include <QListWidget>
#include <QListWidgetItem>
#include <QProcess>
#include <QKeySequence>
#include <QShortcut>
#include <QNetworkInterface>  // 确保包含这个头文件
#include <QProcess>
#include <QScreen>
#include <QDialogButtonBox>

// 删除重复的构造函数
// WifiSettingsDialog::WifiSettingsDialog(QWidget *parent)
//     : QDialog(parent)
// {
//     setupUI();
// }

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), 
        m_wifiManager(nullptr),
        m_virtualKeyboard(nullptr),
        m_cameraManager(nullptr),
        // m_currentCameraIndex(-1),
        m_cameraWidget(nullptr),  // 显式初始化为nullptr
        m_wifiWidget(nullptr),    // 显式初始化为nullptr
        m_networkStatusWidget(nullptr), // 显式初始化为nullptr
        m_imageLabel(nullptr),    // 显式初始化为nullptr
        m_cameraSwitchMenu(nullptr), // 显式初始化为nullptr
        // m_cameraActionGroup(nullptr), // 显式初始化为nullptr
        m_nextCameraAction(nullptr),  // 显式初始化为nullptr
        m_prevCameraAction(nullptr),   // 显式初始化为nullptr
        m_stopCameraAction(nullptr)   // 显式初始化为nullptr
{
    // qDebug() << "MainWindow 构造函数开始";
    // 初始化Wi-Fi管理器
    m_wifiManager = new WifiManagerDBus(this);
    if (!m_wifiManager->initialize()) {
        qDebug() << "Wi-Fi管理器初始化失败";
    }

    connect(m_wifiManager, &WifiManagerDBus::errorOccurred,
        this, &MainWindow::onWifiError);
    
    setupUI();
    setupMenuBar();
    setWindowTitle("海康相机图像显示系统");
    
    setupVirtualKeyboard();  // 在UI设置完成后初始化虚拟键盘
    // 全屏显示（适合嵌入式环境）
    // showFullScreen();
    // showMaximized();
    resize(800, 480); // 设置初始窗口大小
    
    // 设置状态栏
    statusBar()->showMessage("就绪");

    // // ✅ 新增：连接状态变化信号，用于更新WiFi信息显示
    // connect(m_wifiManager, &WifiManagerDBus::connectionStateChanged,
    //         this, &MainWindow::updateCurrentWifiInfo);
            
    // ✅ 新增：定时刷新网络状态（每10秒一次）
    QTimer *refreshTimer = new QTimer(this);
    connect(refreshTimer, &QTimer::timeout, this, &MainWindow::refreshNetworkStatus);
    refreshTimer->start(10000); // 10秒

    // 初始化相机管理器
    m_cameraManager = new CameraManager(this);
    // connect(m_cameraManager, &CameraManager::cameraActivated,
    //         this, &MainWindow::onCameraActivated);
    connect(m_cameraManager, &CameraManager::cameraImageReady,
            this, &MainWindow::onCameraImageReady);
    connect(m_cameraManager, &CameraManager::cameraErrorOccurred,
            this, &MainWindow::onCameraErrorOccurred);
    connect(m_cameraManager, &CameraManager::cameraListUpdated,
            this, &MainWindow::onCameraListUpdated);
    
    m_cameraManager->start();
    // 设置相机管理UI
    // setupCameraManagement();
    setupCameraSwitchUI();

    qDebug() << "MainWindow 构造函数完成";
}

MainWindow::~MainWindow()
{
    // m_cameraManager->stopAllCameras();
    // 停止相机 

    // if (m_cameraThread) {
    //     m_cameraThread->stopCamera();
    // }
}

// void MainWindow::setupCameraManagement()
// {
//     // 相机状态定时器
//     QTimer *cameraStatusTimer = new QTimer(this);
//     connect(cameraStatusTimer, &QTimer::timeout, this, &MainWindow::updateCameraStatus);
//     cameraStatusTimer->start(1000); // 1秒刷新一次

//     // 初始化相机列表
//     refreshCameraList();
// }

void MainWindow::setupCameraSwitchUI()
{
    // 创建相机切换菜单
    m_cameraSwitchMenu = menuBar()->addMenu("相机管理");

    // 添加快捷键动作
    m_nextCameraAction = new QAction("下一个相机", this);
    m_nextCameraAction->setShortcut(QKeySequence("Ctrl+N"));
    connect(m_nextCameraAction, &QAction::triggered,
            this, &MainWindow::onNextCamera);
    m_cameraSwitchMenu->addAction(m_nextCameraAction);

    m_prevCameraAction = new QAction("上一个相机", this);
    m_prevCameraAction->setShortcut(QKeySequence("Ctrl+P"));
    connect(m_prevCameraAction, &QAction::triggered,
            this, &MainWindow::onPreviousCamera);
    m_cameraSwitchMenu->addAction(m_prevCameraAction);

    m_stopCameraAction = new QAction("停止采集", this);
    m_stopCameraAction->setShortcut(QKeySequence("Ctrl+T"));
    connect(m_stopCameraAction, &QAction::triggered, 
            this, &MainWindow::onStopCamera);
    m_cameraSwitchMenu->addAction(m_stopCameraAction);

    m_cameraSwitchMenu->addSeparator();

    // 刷新相机列表
    QAction *refreshCameraAction = new QAction("刷新相机列表", this);
    refreshCameraAction->setShortcut(QKeySequence("F5"));
    connect(refreshCameraAction, &QAction::triggered,
            this, &MainWindow::refreshCameraList);
    m_cameraSwitchMenu->addAction(refreshCameraAction);

    // 相机信息动作
    QAction *cameraInfoAction = new QAction("显示相机信息", this);
    connect(cameraInfoAction, &QAction::triggered,
            this, &MainWindow::showCameraInfoDialog);
    m_cameraSwitchMenu->addAction(cameraInfoAction);

    // 相机信息显示标签
    // m_cameraActionGroup = new QActionGroup(this);
    // m_cameraActionGroup->setExclusive(true);
}

void MainWindow::onNextCamera()
{
    if(m_cameraManager && m_cameraManager->getCameraCount() > 1)
    {
        m_cameraManager->switchToNextCamera();
    }
}

void MainWindow::onPreviousCamera()
{
    if(m_cameraManager && m_cameraManager->getCameraCount() > 1)
    {
        m_cameraManager->switchToPreviousCamera();
    }
}

void MainWindow::onCameraSelected(int cameraIndex)
{
    qDebug() << Q_FUNC_INFO << QString("尝试切换到相机 %1").arg(cameraIndex);
    
    // 参数检查
    if (cameraIndex < 0) {
        qWarning() << "无效的相机索引:" << cameraIndex;
        return;
    }
    
    if (!m_cameraManager) {
        qWarning() << "相机管理器未初始化";
        QMessageBox::critical(this, "错误", "相机管理器未初始化");
        return;
    }
    
    // 检查相机是否存在
    int cameraCount = m_cameraManager->getCameraCount();
    if (cameraIndex >= cameraCount) {
        qWarning() << QString("相机索引 %1 超出范围 (共 %2 个相机)").arg(cameraIndex).arg(cameraCount);
        QMessageBox::warning(this, "错误", 
            QString("相机 %1 不存在").arg(cameraIndex));
        return;
    }
    
    // // 如果已经是当前相机，不需要切换
    // if (cameraIndex == m_currentCameraIndex) {
    //     qDebug() << "已是当前相机，无需切换";
    //     return;
    // }

    // // 断开当前相机连接（如果有）
    // if (m_currentCameraIndex >= 0) {
    //     m_cameraManager->disconnectCamera(m_currentCameraIndex);
    // }
    // // 尝试连接相机
    // m_cameraManager->connectCamera(cameraIndex);
    // // 检查相机连接状态
    // CameraStatus status = m_cameraManager->getCameraStatus(cameraIndex);
    // if (status != CAMERA_CONNECTED) {
    //     qDebug() << QString("相机 %1 未连接，无法切换").arg(cameraIndex);
    //     QMessageBox::warning(this, "错误", 
    //         QString("相机 %1 未连接，无法切换").arg(cameraIndex));
    //     return;
    // }
    
    // // 切换到新相机
    // m_cameraManager->setActiveCamera(cameraIndex);
    if (m_cameraManager->get_connect_enable(cameraIndex) != true) {
        m_cameraManager->set_connect_enable(cameraIndex, true);
    } else {
        m_cameraManager->set_connect_enable(cameraIndex, false);
    }
    // m_currentCameraIndex = cameraIndex;
    // 更新菜单选中状态
    updateCameraMenuSelection(cameraIndex);
}

void MainWindow::checkObjectPointers()
{
    qDebug() << "=== 对象指针检查 ===";
    qDebug() << "m_cameraManager:" << (m_cameraManager ? "有效" : "null");
    qDebug() << "m_cameraSwitchMenu:" << (m_cameraSwitchMenu ? "有效" : "null");
    // qDebug() << "m_cameraActionGroup:" << (m_cameraActionGroup ? "有效" : "null");
    // qDebug() << "m_currentCameraIndex:" << m_currentCameraIndex;
    qDebug() << "=== 检查结束 ===";
}

void MainWindow::onCameraImageReady(int cameraIndex, const QImage &image)
{
    // qDebug() << Q_FUNC_INFO << QString("相机 %1 图像就绪，大小: %2x%3")
    //             .arg(cameraIndex)
    //             .arg(image.width())
    //             .arg(image.height());
    // qDebug() << Q_FUNC_INFO << " enter";
    // qDebug() << "相机索引:" << cameraIndex << ", 当前激活相机索引:" << m_currentCameraIndex;
    // 仅显示当前激活相机的图像
    // if (cameraIndex == m_currentCameraIndex) {
    //     if (!image.isNull()) {
    //         onNewImage(image);
    //     }
    // }
    if (!image.isNull()) {
        onNewImage(image);
    }
}

void MainWindow::onCameraErrorOccurred(int cameraIndex, const QString &error)
{
    QMessageBox::warning(this, "相机错误",
                         QString("相机 %1 出现错误：%2").arg(cameraIndex).arg(error));
    // if (cameraIndex == m_currentCameraIndex) {
    //     m_cameraManager->switchToNextCamera();
    // }
    // m_cameraManager->switchToNextCamera();
}

void MainWindow::refreshCameraList()
{
    qDebug() << Q_FUNC_INFO << "1. 刷新相机列表";
    if (!m_cameraManager) return;
    qDebug() << "2. 调用 enumerateCameras";
    m_cameraManager->enumerateCameras();
}

void MainWindow::updateCameraMenu()
{
    qDebug() << Q_FUNC_INFO << "更新相机菜单";
    if (!m_cameraSwitchMenu || !m_cameraManager) return;

    // 清空旧相机列表
    qDebug() << "清空旧相机列表";
    QList<QAction*> actions = m_cameraSwitchMenu->actions();
    foreach (QAction *action, actions) {
        if (action->data().isValid()) {
            m_cameraSwitchMenu->removeAction(action);
            // m_cameraActionGroup->removeAction(action);
            delete action;  
        }
    }

    // 添加新相机列表
    qDebug() << "添加新相机列表";
    int cameraCount = m_cameraManager->getCameraCount();
    if (cameraCount == 0) {
        QAction *noCameraAction = new QAction("未检测到相机", this);
        noCameraAction->setData(-1);
        noCameraAction->setCheckable(false);
        noCameraAction->setEnabled(false);
        m_cameraSwitchMenu->addAction(noCameraAction);
        return;
    }

    m_cameraSwitchMenu->addSeparator();

    for (int i = 0; i < cameraCount; ++i) {
        qDebug() << QString("创建相机菜单项: 相机 %1").arg(i);
        QString cameraName = m_cameraManager->getCameraName(i);
        QAction *cameraAction = new QAction(cameraName, this);
        cameraAction->setData(i);
        cameraAction->setCheckable(true);
        connect(cameraAction, &QAction::triggered, [this, i]() {
            onCameraSelected(i);
        });
        m_cameraSwitchMenu->addAction(cameraAction);
    }
    qDebug() << Q_FUNC_INFO << " exit";
}


void MainWindow::updateCameraMenuSelection(int cameraIndex)
{
    // 更新所有动作的选中状态
    QList<QAction*> actions = m_cameraSwitchMenu->actions();
    for (QAction *action : actions) {
        if (action->data().isValid() == false) {
            continue;
        }
        int idx = action->data().toInt();
        bool check = ( (m_cameraManager->get_connect_enable(idx)) ? true : false);
        action->setChecked(check);
    }
}

void MainWindow::updateCameraInfoDisplay()
{
    uint32_t activeIndex;
    qDebug() << Q_FUNC_INFO << "更新相机信息显示";
    if (!m_cameraManager ) return;

    int cameraCount = m_cameraManager->getCameraCount();
    qDebug() << QString("相机数量: %1").arg(cameraCount);
    bool ret = m_cameraManager->getActiveCameraIndex(activeIndex);
    

    if (cameraCount == 0) {
        statusBar()->showMessage("未检测到相机");
    } else if (cameraCount == 1) {
        QString cameraName = m_cameraManager->getCameraName(activeIndex);
        statusBar()->showMessage(
            QString("相机 1/1: %1")
            .arg(cameraName)
        );
    } else if (cameraCount > 1) {
        qDebug() << "多台相机连接，更新状态栏显示";
        QString cameraName = m_cameraManager->getCameraName(activeIndex);
        statusBar()->showMessage(
            QString("相机 %1/%2: %3")
            .arg(activeIndex + 1)
            .arg(cameraCount)
            .arg(cameraName)
        );
    } else {
        qDebug() << Q_FUNC_INFO << "未知相机状态";
        statusBar()->showMessage("未知相机状态");
    }

    updateCameraMenu();
    qDebug() << Q_FUNC_INFO << " exit";
}

void MainWindow::updateCameraStatus()
{
    if (!m_cameraManager) return;

    for (int i = 0; i < m_cameraManager->getCameraCount(); ++i) {
        QString status = m_cameraManager->getCameraStatusString(i);
        qDebug() << QString("相机 %1 状态: %2").arg(i).arg(status);
    }
}

void MainWindow::showCameraInfoDialog()
{
    if (!m_cameraManager) return;

    QDialog infoDialog(this);
    infoDialog.setWindowTitle("相机信息");
    infoDialog.resize(400, 300);

    QVBoxLayout *layout = new QVBoxLayout(&infoDialog);
    QTextEdit *infoTextEdit = new QTextEdit(&infoDialog);
    infoTextEdit->setReadOnly(true);

    QString infoText;
    int cameraCount = m_cameraManager->getCameraCount();
    if (cameraCount == 0) {
        infoText = "未检测到相机";
    } else {
        for (int i = 0; i < cameraCount; ++i) {
            QString cameraName = m_cameraManager->getCameraName(i);
            QString status = m_cameraManager->getCameraStatusString(i);
            infoText += QString("相机 %1: %2\n状态: %3\n\n")
                    .arg(i)
                    .arg(cameraName)
                    .arg(status);
        }
    }

    infoTextEdit->setText(infoText);
    layout->addWidget(infoTextEdit);

    // 添加按钮区域
    QDialogButtonBox *buttonBox = new QDialogButtonBox(&infoDialog);
    QPushButton *okButton = buttonBox->addButton(QDialogButtonBox::Ok);
    okButton->setText("确定");
    
    layout->addWidget(buttonBox);

    // 连接按钮信号
    QObject::connect(buttonBox, &QDialogButtonBox::accepted, &infoDialog, &QDialog::accept);

    infoDialog.exec();
}

void MainWindow::setupCameraView()
{
    m_cameraWidget = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(m_cameraWidget);
    layout->setContentsMargins(10, 10, 10, 10); // 设置边距
    layout->setSpacing(10);
    
    // 图像显示区域
    m_imageLabel = new QLabel(this);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setStyleSheet("QLabel { background-color: black; border: 2px solid #cccccc; }");
    // m_imageLabel->setMinimumSize(800, 600);
    m_imageLabel->setMinimumSize(600, 400); // 减小最小尺寸
    m_imageLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    
    // 设置初始提示文本
    m_imageLabel->setText("请从菜单栏选择【相机】->【开始采集】来启动相机");
    m_imageLabel->setStyleSheet("QLabel { background-color: black; color: white; font-size: 16px; border: 1px solid #cccccc; }");
    
    layout->addWidget(m_imageLabel);
    
    m_stackedWidget->addWidget(m_cameraWidget);
}


void MainWindow::setupWifiView()
{
    qDebug() << "开始设置 WiFi 视图";
    m_wifiWidget = new QWidget(this);
    QHBoxLayout *mainLayout = new QHBoxLayout(m_wifiWidget);
    mainLayout->setContentsMargins(10, 10, 10, 10);
    mainLayout->setSpacing(15);
    m_wifiWidget->setMinimumSize(600, 400); // 设置最小尺寸
    
    // // 标题
    // QLabel *titleLabel = new QLabel("WiFi 网络设置", this);
    // titleLabel->setAlignment(Qt::AlignCenter);
    // titleLabel->setStyleSheet("font-size: 24px; font-weight: bold; margin: 10px;");
    // mainLayout->addWidget(titleLabel);
    
    // WiFi 列表区域
    QGroupBox *wifiListGroup = new QGroupBox("可用网络", this);
    wifiListGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    QVBoxLayout *wifiListLayout = new QVBoxLayout(wifiListGroup);
    wifiListLayout->setContentsMargins(8, 15, 8, 8);
    wifiListLayout->setSpacing(8);
    
    m_wifiList = new QListWidget(this);
    m_wifiList->setStyleSheet("QListWidget { font-size: 14px; }");
    m_wifiList->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        // m_wifiList->setMaximumHeight(120); // 限制列表高度
    connect(m_wifiList, &QListWidget::itemClicked, this, &MainWindow::onWifiListClicked);
    
    QHBoxLayout *wifiButtonLayout = new QHBoxLayout();
    m_scanButton = new QPushButton("扫描网络", this);
    m_refreshButton = new QPushButton("刷新", this);
    m_clearWifiButton = new QPushButton("清除WiFi", this);
    m_disconnectButton = new QPushButton("断开连接", this);

    // // 设置按钮样式 - 使用更小的按钮
    // QString smallButtonStyle = "QPushButton { font-size: 12px; padding: 6px 12px; }";
    // m_scanButton->setStyleSheet(smallButtonStyle);
    // m_refreshButton->setStyleSheet(smallButtonStyle);
    
    connect(m_scanButton, &QPushButton::clicked, this, &MainWindow::onScanWifi);
    connect(m_refreshButton, &QPushButton::clicked, this, &MainWindow::onRefreshWifiList);
    
    wifiButtonLayout->addWidget(m_scanButton);
    wifiButtonLayout->addWidget(m_refreshButton);
    wifiButtonLayout->addStretch();
    
    wifiListLayout->addWidget(m_wifiList);
    wifiListLayout->addLayout(wifiButtonLayout);
    
    // 按钮区域
    QHBoxLayout *buttonLayout = new QHBoxLayout();
    QHBoxLayout *disconnect_buttonLayout = new QHBoxLayout();
    m_connectButton = new QPushButton("连接", this);
    m_backButton = new QPushButton("返回", this);
    
    m_connectButton->setStyleSheet("QPushButton { font-size: 16px; background-color: #4CAF50; color: white; padding: 8px; }");
    m_backButton->setStyleSheet("QPushButton { font-size: 16px; background-color: #f44336; color: white; padding: 8px; }");
    m_clearWifiButton->setStyleSheet("QPushButton { font-size: 16px; background-color: #087211ff; color: white; padding: 8px; }");
    m_disconnectButton->setStyleSheet("QPushButton { font-size: 16px; background-color: #7e0d13ff; color: white; padding: 8px; }");
    
    connect(m_connectButton, &QPushButton::clicked, this, &MainWindow::onConnectWifi);
    connect(m_backButton, &QPushButton::clicked, this, &MainWindow::onShowCameraView);
    connect(m_clearWifiButton, &QPushButton::clicked, this, &MainWindow::onClearWifiSettings);
    connect(m_disconnectButton, &QPushButton::clicked, this, &MainWindow::onDisconnectWifi);

    buttonLayout->addWidget(m_connectButton);
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_backButton);
    disconnect_buttonLayout->addWidget(m_clearWifiButton);
    disconnect_buttonLayout->addStretch();
    disconnect_buttonLayout->addWidget(m_disconnectButton);

    // 连接设置区域
    QGroupBox *connectGroup = new QGroupBox("连接设置", this);
    connectGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    QFormLayout *connectLayout = new QFormLayout(connectGroup);
    connectLayout->setContentsMargins(8, 15, 8, 8);
    connectLayout->setVerticalSpacing(8);
    connectLayout->setHorizontalSpacing(10);
    
    m_wifiNameEdit = new QLineEdit(this);
    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    
    m_dhcpCheckBox = new QCheckBox("使用DHCP自动获取IP", this);
    m_dhcpCheckBox->setChecked(true);

    connect(m_dhcpCheckBox, &QCheckBox::toggled, this, &MainWindow::onDhcpToggled);
    
    m_ipEdit = new QLineEdit(this);
    // m_ipEdit->setPlaceholderText("例如: 192.168.1.100");
    m_ipEdit->setText("192.168.221.3");
    m_ipEdit->setEnabled(false);
    
    m_netmaskEdit = new QLineEdit(this);
    // m_netmaskEdit->setPlaceholderText("例如: 255.255.255.0");
    m_netmaskEdit->setText("255.255.255.0");
    m_netmaskEdit->setEnabled(false);
    
    m_gatewayEdit = new QLineEdit(this);
    // m_gatewayEdit->setPlaceholderText("例如: 192.168.1.1");
    m_gatewayEdit->setText("192.168.221.155");
    m_gatewayEdit->setEnabled(false);

    
    connectLayout->addRow("WiFi名称:", m_wifiNameEdit);
    connectLayout->addRow("密码:", m_passwordEdit);
    connectLayout->addRow(m_dhcpCheckBox);
    connectLayout->addRow("IP地址:", m_ipEdit);
    connectLayout->addRow("子网掩码:", m_netmaskEdit);
    connectLayout->addRow("网关:", m_gatewayEdit);
    connectLayout->addRow(buttonLayout);
    // connectLayout->addRow(); // 空行分隔
    connectLayout->addRow(disconnect_buttonLayout);
    
    // 添加到主布局
    mainLayout->addWidget(wifiListGroup);
    mainLayout->addWidget(connectGroup);
    // mainLayout->addLayout(buttonLayout);
    
    m_stackedWidget->addWidget(m_wifiWidget);
    
    // 设置控件样式
    QFont font;
    font.setPointSize(14);
    m_wifiNameEdit->setFont(font);
    m_passwordEdit->setFont(font);
    m_dhcpCheckBox->setFont(font);
    m_ipEdit->setFont(font);
    m_netmaskEdit->setFont(font);
    m_gatewayEdit->setFont(font);
    m_scanButton->setFont(font);
    m_refreshButton->setFont(font);
    m_connectButton->setFont(font);
    m_backButton->setFont(font);
    qDebug() << "WiFi 视图设置完成";
}

void MainWindow::setupMenuBar()
{
    // 创建菜单栏
    QMenuBar *menuBar = new QMenuBar(this);
    setMenuBar(menuBar);
    
    // 相机菜单
    m_cameraMenu = menuBar->addMenu("视图");
    
    QAction *cameraViewAction = new QAction("相机视图", this);
    cameraViewAction->setShortcut(QKeySequence("Ctrl+1"));
    connect(cameraViewAction, &QAction::triggered, this, &MainWindow::onShowCameraView);
    
    m_cameraMenu->addAction(cameraViewAction);
    m_cameraMenu->addSeparator();
    
    // 网络菜单（合并所有网络相关功能）
    m_networkMenu = menuBar->addMenu("网络");
    
    m_wifiSettingsAction = new QAction("网络设置", this);
    m_wifiSettingsAction->setShortcut(QKeySequence("Ctrl+2"));
    connect(m_wifiSettingsAction, &QAction::triggered, this, &MainWindow::onShowWifiSettings);
    
    m_networkStatusAction = new QAction("网络状态", this);  // 新增
    m_networkStatusAction->setShortcut(QKeySequence("Ctrl+3"));
    connect(m_networkStatusAction, &QAction::triggered, this, &MainWindow::onShowNetworkStatus);
    
    m_networkMenu->addAction(m_wifiSettingsAction);
    m_networkMenu->addAction(m_networkStatusAction);
    m_networkMenu->addSeparator();
    
    // // 相机控制菜单
    // QMenu *cameraControlMenu = menuBar->addMenu("相机");
    
    // m_startCameraAction = new QAction("开始采集", this);
    // m_startCameraAction->setShortcut(QKeySequence("Ctrl+S"));
    // connect(m_startCameraAction, &QAction::triggered, this, &MainWindow::onStartCamera);
    
    // m_stopCameraAction = new QAction("停止采集", this);
    // m_stopCameraAction->setShortcut(QKeySequence("Ctrl+T"));
    // m_stopCameraAction->setEnabled(false);
    // connect(m_stopCameraAction, &QAction::triggered, this, &MainWindow::onStopCamera);
    
    // cameraControlMenu->addAction(m_startCameraAction);
    // cameraControlMenu->addAction(m_stopCameraAction);
    
    // 系统菜单
    m_systemMenu = menuBar->addMenu("系统");
    
    m_exitAction = new QAction("退出", this);
    m_exitAction->setShortcut(QKeySequence("Ctrl+Q"));
    connect(m_exitAction, &QAction::triggered, this, &MainWindow::onExitApplication);
    
    m_systemMenu->addAction(m_exitAction);
    
    // 设置菜单栏样式
    menuBar->setStyleSheet(
        "QMenuBar {"
        "    background-color: #2c3e50;"
        "    color: white;"
        "    font-size: 16px;"
        "    font-weight: bold;"
        "}"
        "QMenuBar::item {"
        "    background-color: #2c3e50;"
        "    color: white;"
        "    padding: 8px 16px;"
        "}"
        "QMenuBar::item:selected {"
        "    background-color: #3498db;"
        "}"
        "QMenu {"
        "    background-color: #34495e;"
        "    color: white;"
        "    border: 1px solid #7f8c8d;"
        "    font-size: 14px;"
        "}"
        "QMenu::item {"
        "    padding: 8px 32px 8px 16px;"
        "}"
        "QMenu::item:selected {"
        "    background-color: #3498db;"
        "}"
    );
}

void MainWindow::setupUI()
{
        // qDebug() << "开始设置 UI";
    QWidget *centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setContentsMargins(5, 5, 5, 5); // 减小边距
    mainLayout->setSpacing(5); // 减小间距

    // 1. 创建 QStackedWidget
    m_stackedWidget = new QStackedWidget(this);
    m_stackedWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    
    // 2. 将 QStackedWidget 添加到主布局中，占据主要空间
    mainLayout->addWidget(m_stackedWidget);
    
    // 3. 调用 setupCameraView 和 setupWifiView 来创建两个视图并添加到 stackedWidget
    setupCameraView();  // 这个函数会调用 m_stackedWidget->addWidget(m_cameraWidget);
    setupWifiView();    // 这个函数会调用 m_stackedWidget->addWidget(m_wifiWidget);
    setupNetworkStatusView();    // 新增：网络状态视图
       // 默认显示相机视图
    m_stackedWidget->setCurrentWidget(m_cameraWidget); 
    // qDebug() << "UI 设置完成";
}



void MainWindow::onStartOneCamera(uint32_t id)
{
    if (!m_cameraManager) {
        qCritical() << "manager is nullptr";
        return;
    }
    m_cameraManager->set_connect_enable(id, true);
}
void MainWindow::onStartCamera()
{
    if (!m_cameraManager) {
        return;
    }

    uint32_t count = m_cameraManager->getCameraCount();
    for (uint32_t id = 0; id < count; id++) {
        m_cameraManager->set_connect_enable(id, true);
    }
    // int activeIndex = m_cameraManager->getActiveCameraIndex();
    // if (activeIndex < 0) {
    //     QMessageBox::warning(this, "警告", "未选择相机");
    //     return;
    // }
    // if (m_cameraManager->startAcquisition(activeIndex)) {
    //     m_startCameraAction->setEnabled(false);
    //     m_stopCameraAction->setEnabled(true);
    //     statusBar()->showMessage(QString("相机 %1 采集运行中...").arg(activeIndex));
        
    //     // 清除提示文本
    //     m_imageLabel->setText("");
    //     m_imageLabel->setStyleSheet("QLabel { background-color: black; border: 2px solid #cccccc; }");
    // } else {
    //     QMessageBox::critical(this, "错误", "相机启动采集失败");
    // }
}


void MainWindow::onStopOneCamera(uint32_t id) {
    m_cameraManager->set_connect_enable(id, false);
    statusBar()->showMessage(QString("相机 已断开"));
}

void MainWindow::onStopCamera()
{
    qDebug() << Q_FUNC_INFO << " enter";
    if (!m_cameraManager) {
        return;
    }

    // int activeIndex = m_cameraManager->getActiveCameraIndex();
    // if (activeIndex < 0) {
    //     QMessageBox::warning(this, "警告", "未选择相机");
    //     return;
    // }

    // m_cameraManager->disconnectCamera(activeIndex);
    // m_currentCameraIndex = -1;
    // updateCameraMenuSelection(m_currentCameraIndex);
    uint32_t count = m_cameraManager->getCameraCount();
    for (uint32_t id = 0; id < count; id++) {
        m_cameraManager->set_acquir_enable(id, false);
        m_cameraManager->set_connect_enable(id, false);
    }

    // statusBar()->showMessage(QString("相机 %1 已停止").arg(activeIndex));
    m_imageLabel->setText("请从菜单栏选择【相机】->【开始采集】来启动相机");
    m_imageLabel->setStyleSheet("QLabel { background-color: black; color: white; font-size: 16px; border: 1px solid #cccccc; }");
    qDebug() << Q_FUNC_INFO << " exit";
}

void MainWindow::onNewImage(const QImage &image)
{
    // qDebug() << Q_FUNC_INFO << " enter";
    if (!image.isNull()) {
        // 缩放图像以适应标签大小，保持宽高比
        QPixmap pixmap = QPixmap::fromImage(image);
        pixmap = pixmap.scaled(m_imageLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        m_imageLabel->setPixmap(pixmap);
    }
}

void MainWindow::onCameraListUpdated()
{
    // 这里根据当前相机索引更新显示
    updateCameraInfoDisplay();
}

void MainWindow::onCameraError(const QString &error)
{
    QMessageBox::critical(this, "相机错误", error);
    onStopCamera();
    statusBar()->showMessage("相机错误: " + error);
}

void MainWindow::onShowCameraView()
{
    m_stackedWidget->setCurrentWidget(m_cameraWidget);
    statusBar()->showMessage("相机视图");

    // 隐藏虚拟键盘
    if (m_virtualKeyboard && m_virtualKeyboard->isVisible()) {
        m_virtualKeyboard->hide();
    }
}

void MainWindow::onExitApplication()
{
    // 确认退出
    QMessageBox::StandardButton reply;
    reply = QMessageBox::question(this, "确认退出", "确定要退出应用程序吗？",
                                QMessageBox::Yes | QMessageBox::No);
    
    if (reply == QMessageBox::Yes) {
        // // 停止相机
        // m_cameraManager->stopAllCameras();
        // if (m_cameraThread) {
        //     m_cameraThread->stopCamera();
        // }
        // QApplication::quit();
        // QProcess::exec("poweroff"); // 关机命令
    }
}


void MainWindow::onScanWifi()
{
    if (m_wifiManager->requestScan()) {
        statusBar()->showMessage("正在扫描WiFi网络...");
        // 3秒后刷新列表
        QTimer::singleShot(3000, this, &MainWindow::refreshWifiList);
    } else {
        QMessageBox::warning(this, "警告", "WiFi扫描失败");
    }
}

void MainWindow::onRefreshWifiList()
{
    refreshWifiList();
}

void MainWindow::refreshWifiList()
{
    m_wifiList->clear();
    QList<AccessPoint> accessPoints = m_wifiManager->getAccessPoints();
    
    for (const AccessPoint &ap : accessPoints) {
        QString itemText = QString("%1 (%2%) - %3")
                              .arg(ap.ssid)
                              .arg(ap.strength)
                              .arg(ap.macAddress);
        QListWidgetItem *item = new QListWidgetItem(itemText);
        m_wifiList->addItem(item);
    }
    
    statusBar()->showMessage(QString("找到 %1 个WiFi网络").arg(accessPoints.size()));
}

void MainWindow::onWifiListClicked(QListWidgetItem *item)
{
    QString text = item->text();
    // 提取SSID（第一个空格前的部分）
    int spaceIndex = text.indexOf(' ');
    if (spaceIndex > 0) {
        QString ssid = text.left(spaceIndex);
        m_wifiNameEdit->setText(ssid);
    }
}

void MainWindow::onConnectWifi()
{
    applyWifiSettings();
}

void MainWindow::onDhcpToggled(bool enabled)
{
    m_ipEdit->setEnabled(!enabled);
    m_netmaskEdit->setEnabled(!enabled);
    m_gatewayEdit->setEnabled(!enabled);
}

void MainWindow::applyWifiSettings()
{
    QString wifiName = m_wifiNameEdit->text().trimmed();
    QString password = m_passwordEdit->text();
    
    if (wifiName.isEmpty()) {
        QMessageBox::warning(this, "警告", "请输入 Wi-Fi 名称");
        return;
    }

    // 显示连接进度
    statusBar()->showMessage("正在连接Wi-Fi: " + wifiName);

    m_wifiManager->setTargetNetworkConfig(m_ipEdit->text().trimmed(),
                                          m_netmaskEdit->text().trimmed(),
                                          m_gatewayEdit->text().trimmed(),
                                          m_dhcpCheckBox->isChecked() ? "auto" : "manual");

    // 使用DBus连接Wi-Fi
    if (m_wifiManager->connectToWifi(wifiName, password)) {
        // 等待更长时间让连接建立，然后配置IP
        QTimer::singleShot(5000, this, [this, wifiName, password]() {
            // 强制刷新连接信息
            m_wifiManager->refreshAllInfo();
            
            // 再次检查连接状态
            QTimer::singleShot(2000, this, [this, wifiName, password]() {
                ConnectionInfo activeInfo = m_wifiManager->getActiveConnectionInfo();
                QString currentSsid = m_wifiManager->getCurrentSsid();
                
                qDebug() << "连接检查 - 活动连接UUID:" << activeInfo.uuid;
                qDebug() << "连接检查 - 当前SSID:" << currentSsid;
                qDebug() << "连接检查 - 目标SSID:" << wifiName;
                
                if (activeInfo.uuid.isEmpty() || currentSsid != wifiName) {
                    QMessageBox::warning(this, "警告", 
                        "Wi-Fi连接可能失败\n"
                        "请检查密码是否正确或信号强度");
                    statusBar()->showMessage("Wi-Fi连接失败");
                    return;
                }
                
                // 连接成功，进行IP配置
                configureIpAfterConnection(activeInfo.uuid, wifiName);
            });
        });
    } else {
        QMessageBox::critical(this, "错误", "Wi-Fi 连接失败，请检查网络设置");
        statusBar()->showMessage("Wi-Fi连接失败");
    }
}

// 新增辅助函数：连接成功后配置IP
void MainWindow::configureIpAfterConnection(const QString &connectionUuid, const QString &wifiName)
{
    if (m_dhcpCheckBox->isChecked()) {
        if (m_wifiManager->configureDhcp(connectionUuid)) {
            QMessageBox::information(this, "成功", 
                QString("网络配置完成！\n"
                       "Wi-Fi: %1\n"
                       "IP分配方式: DHCP").arg(wifiName));
            statusBar()->showMessage("网络配置完成 - DHCP模式");
            
            // 刷新网络状态显示
            refreshNetworkStatus();
        } else {
            QMessageBox::warning(this, "警告", 
                "Wi-Fi连接成功，但DHCP配置失败\n"
                "网络可能无法正常访问");
            statusBar()->showMessage("DHCP配置失败");
        }
    } else {
        QString ip = m_ipEdit->text().trimmed();
        QString netmask = m_netmaskEdit->text().trimmed();
        QString gateway = m_gatewayEdit->text().trimmed();
        
        if (ip.isEmpty() || netmask.isEmpty() || gateway.isEmpty()) {
            QMessageBox::warning(this, "警告", "请填写完整的静态 IP 信息");
            statusBar()->showMessage("静态IP信息不完整");
            return;
        }
        
        if (m_wifiManager->configureStaticIp(connectionUuid, ip, netmask, gateway)) {
            QMessageBox::information(this, "成功", 
                QString("网络配置完成！\n"
                       "Wi-Fi: %1\n"
                       "IP地址: %2\n"
                       "网关: %3").arg(wifiName).arg(ip).arg(gateway));
            statusBar()->showMessage("网络配置完成 - 静态IP: " + ip);
            
            // 刷新网络状态显示
            refreshNetworkStatus();
        } else {
            QMessageBox::warning(this, "警告", 
                "Wi-Fi连接成功，但静态IP配置失败\n"
                "网络可能无法正常访问");
            statusBar()->showMessage("静态IP配置失败");
        }
    }
}

void MainWindow::setupNetworkStatusView()
{
    m_networkStatusWidget = new QWidget(this);
    QVBoxLayout *mainLayout = new QVBoxLayout(m_networkStatusWidget);
    mainLayout->setContentsMargins(15, 15, 15, 15);
    mainLayout->setSpacing(10);
    
    m_networkStatusWidget->setMinimumSize(600, 400);
    // 标题
    QLabel *titleLabel = new QLabel("网络状态信息", this);
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setStyleSheet(
        "QLabel {"
        "    font-size: 24px;"
        "    font-weight: bold;"
        "    color: #2c3e50;"
        "    margin: 20px;"
        "}"
    );
    
    // 网络状态信息区域
    QGroupBox *statusGroup = new QGroupBox("当前网络连接状态", this);
    statusGroup->setStyleSheet(
        "QGroupBox {"
        "    font-size: 18px;"
        "    font-weight: bold;"
        "    color: #34495e;"
        "    border: 2px solid #bdc3c7;"
        "    border-radius: 10px;"
        "    margin-top: 10px;"
        "    padding-top: 15px;"
        "}"
        "QGroupBox::title {"
        "    subcontrol-origin: margin;"
        "    left: 10px;"
        "    padding: 0 10px 0 10px;"
        "}"
    );
    
    QFormLayout *formLayout = new QFormLayout(statusGroup);
    formLayout->setLabelAlignment(Qt::AlignRight);
    formLayout->setVerticalSpacing(15);
    formLayout->setHorizontalSpacing(20);
    
    // 创建状态标签
    m_statusSsidLabel = createStatusLabel();
    m_statusIpLabel = createStatusLabel();
    m_statusNetmaskLabel = createStatusLabel();
    m_statusGatewayLabel = createStatusLabel();
    m_statusDhcpLabel = createStatusLabel();
    m_statusMacLabel = createStatusLabel();
    m_statusSignalLabel = createStatusLabel();
    
    // 设置标签样式 - 连接状态特殊样式
    m_statusSsidLabel->setStyleSheet(
        "QLabel {"
        "    background-color: #ecf0f1;"
        "    border: 2px solid #bdc3c7;"
        "    border-radius: 8px;"
        "    padding: 12px;"
        "    min-width: 250px;"
        "    font-size: 16px;"
        "    font-weight: bold;"
        "    color: #e74c3c;"  // 默认红色（未连接）
        "}"
    );
    
    formLayout->addRow("WiFi名称:", m_statusSsidLabel);
    formLayout->addRow("IP地址:", m_statusIpLabel);
    formLayout->addRow("子网掩码:", m_statusNetmaskLabel);
    formLayout->addRow("网关:", m_statusGatewayLabel);
    formLayout->addRow("IP分配方式:", m_statusDhcpLabel);
    formLayout->addRow("MAC地址:", m_statusMacLabel);
    formLayout->addRow("信号强度:", m_statusSignalLabel);
    
    // 按钮区域
    QHBoxLayout *buttonLayout = new QHBoxLayout();
    m_refreshStatusButton = new QPushButton("刷新状态", this);
    m_backStatusButton = new QPushButton("返回", this);
    
    // 设置按钮样式
    QString buttonStyle = 
        "QPushButton {"
        "    font-size: 16px;"
        "    font-weight: bold;"
        "    border: none;"
        "    border-radius: 8px;"
        "    padding: 12px 24px;"
        "    min-width: 120px;"
        "}"
        "QPushButton:hover {"
        "    opacity: 0.9;"
        "}";
    
    m_refreshStatusButton->setStyleSheet(buttonStyle + 
        "QPushButton {"
        "    background-color: #3498db;"
        "    color: white;"
        "}");
    
    m_backStatusButton->setStyleSheet(buttonStyle + 
        "QPushButton {"
        "    background-color: #e74c3c;"
        "    color: white;"
        "}");
    
    connect(m_refreshStatusButton, &QPushButton::clicked, this, &MainWindow::refreshNetworkStatus);
    connect(m_backStatusButton, &QPushButton::clicked, this, &MainWindow::onShowCameraView);
    
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_refreshStatusButton);
    buttonLayout->addWidget(m_backStatusButton);

    // 添加到主布局
    mainLayout->addWidget(titleLabel);
    mainLayout->addWidget(statusGroup);
    mainLayout->addStretch();
    mainLayout->addLayout(buttonLayout);
    mainLayout->addStretch();
    
    m_stackedWidget->addWidget(m_networkStatusWidget);
    
    // 初始刷新网络状态
    QTimer::singleShot(1000, this, &MainWindow::refreshNetworkStatus);
}

// 辅助函数：创建状态标签
QLabel* MainWindow::createStatusLabel()
{
    QLabel *label = new QLabel("-", this);
    label->setStyleSheet(
        "QLabel {"
        "    background-color: #ecf0f1;"
        "    border: 2px solid #bdc3c7;"
        "    border-radius: 8px;"
        "    padding: 12px;"
        "    min-width: 250px;"
        "    font-size: 16px;"
        "    font-weight: bold;"
        "    color: #2c3e50;"
        "}"
    );
    return label;
}

void MainWindow::onShowNetworkStatus()
{
    m_stackedWidget->setCurrentWidget(m_networkStatusWidget);
    statusBar()->showMessage("网络状态界面");
    refreshNetworkStatus(); // 刷新网络状态信息
}

void MainWindow::refreshNetworkStatus()
{
    if (!m_wifiManager) {
        qDebug() << "Wi-Fi 管理器未初始化";
        // 设置默认显示值
        m_statusSsidLabel->setText("WiFi管理器未初始化");
        m_statusIpLabel->setText("-");
        m_statusNetmaskLabel->setText("-");
        m_statusGatewayLabel->setText("-");
        m_statusDhcpLabel->setText("-");
        m_statusMacLabel->setText("-");
        m_statusSignalLabel->setText("-");
        return;
    }
    
    // qDebug() << "=== 开始刷新网络状态 ===";
        // 强制刷新所有信息
    m_wifiManager->refreshAllInfo();
    
    // 获取当前连接信息
    QString currentSsid = m_wifiManager->getCurrentSsid();
    QString ipAddress = m_wifiManager->getIpAddress();
    QString netmask = m_wifiManager->getNetmask();
    QString gateway = m_wifiManager->getGateway();
    bool isDhcp = m_wifiManager->isUsingDhcp();
    
    // 获取MAC地址和信号强度
    QString macAddress = m_wifiManager->getMacAddress();
    QString signalStrength = m_wifiManager->getSignalStrength();
    
    // qDebug() << "获取到的网络状态:";
    // qDebug() << "  SSID:" << currentSsid;
    // qDebug() << "  IP:" << ipAddress;
    // qDebug() << "  掩码:" << netmask;
    // qDebug() << "  网关:" << gateway;
    // qDebug() << "  DHCP:" << isDhcp;
    // qDebug() << "  MAC:" << macAddress;
    // qDebug() << "  信号:" << signalStrength;
    
    // 更新显示
    if (currentSsid.isEmpty()) {
        m_statusSsidLabel->setText("未连接");
        m_statusSsidLabel->setStyleSheet(
            "QLabel {"
            "    background-color: #ecf0f1;"
            "    border: 2px solid #bdc3c7;"
            "    border-radius: 8px;"
            "    padding: 12px;"
            "    min-width: 250px;"
            "    font-size: 16px;"
            "    font-weight: bold;"
            "    color: #e74c3c;"  // 红色表示未连接
            "}"
        );
    } else {
        m_statusSsidLabel->setText(currentSsid);
        m_statusSsidLabel->setStyleSheet(
            "QLabel {"
            "    background-color: #ecf0f1;"
            "    border: 2px solid #bdc3c7;"
            "    border-radius: 8px;"
            "    padding: 12px;"
            "    min-width: 250px;"
            "    font-size: 16px;"
            "    font-weight: bold;"
            "    color: #27ae60;"  // 绿色表示已连接
            "}"
        );
    }
    
    // 设置其他标签的文本，如果为空则显示"未获取"
    auto setLabelText = [](QLabel* label, const QString& text) {
        if (text.isEmpty()) {
            label->setText("未获取");
            label->setStyleSheet(
                "QLabel {"
                "    background-color: #ecf0f1;"
                "    border: 2px solid #bdc3c7;"
                "    border-radius: 8px;"
                "    padding: 12px;"
                "    min-width: 250px;"
                "    font-size: 16px;"
                "    font-weight: bold;"
                "    color: #95a5a6;"  // 灰色表示未获取
                "}"
            );
        } else {
            label->setText(text);
            label->setStyleSheet(
                "QLabel {"
                "    background-color: #ecf0f1;"
                "    border: 2px solid #bdc3c7;"
                "    border-radius: 8px;"
                "    padding: 12px;"
                "    min-width: 250px;"
                "    font-size: 16px;"
                "    font-weight: bold;"
                "    color: #2c3e50;"  // 正常颜色
                "}"
            );
        }
    };
    
    setLabelText(m_statusIpLabel, ipAddress);
    setLabelText(m_statusNetmaskLabel, netmask);
    setLabelText(m_statusGatewayLabel, gateway);
    
    // DHCP状态特殊处理
    if (isDhcp) {
        m_statusDhcpLabel->setText("DHCP自动分配");
        m_statusDhcpLabel->setStyleSheet(
            "QLabel {"
            "    background-color: #d4edda;"
            "    border: 2px solid #c3e6cb;"
            "    border-radius: 8px;"
            "    padding: 12px;"
            "    min-width: 250px;"
            "    font-size: 16px;"
            "    font-weight: bold;"
            "    color: #155724;"
            "}"
        );
    } else {
        m_statusDhcpLabel->setText("静态IP");
        m_statusDhcpLabel->setStyleSheet(
            "QLabel {"
            "    background-color: #fff3cd;"
            "    border: 2px solid #ffeaa7;"
            "    border-radius: 8px;"
            "    padding: 12px;"
            "    min-width: 250px;"
            "    font-size: 16px;"
            "    font-weight: bold;"
            "    color: #856404;"
            "}"
        );
    }
    
    setLabelText(m_statusMacLabel, macAddress);
    setLabelText(m_statusSignalLabel, signalStrength);
    
    // qDebug() << "=== 网络状态刷新完成 ===";
}

// // 获取MAC地址
// QString MainWindow::getMacAddress()
// {
//     QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
//     for (const QNetworkInterface &interface : interfaces) {
//         // 查找无线网卡
//         if (interface.name().startsWith("wlan") || 
//             interface.name().startsWith("wl") || 
//             interface.type() == QNetworkInterface::Wifi) {
            
//             QString mac = interface.hardwareAddress();
//             if (!mac.isEmpty() && mac != "00:00:00:00:00:00") {
//                 qDebug() << "找到无线网卡:" << interface.name() << "MAC:" << mac;
//                 return mac;
//             }
//         }
//     }
    
//     // 备选方案：使用ip命令获取
//     QProcess process;
//     process.start("ip", {"link", "show"});
//     process.waitForFinished(3000);
//     QString output = process.readAllStandardOutput();
    
//     QStringList lines = output.split('\n');
//     for (const QString &line : lines) {
//         if (line.contains("wlan") || line.contains("wl")) {
//             QRegExp macRegex("([0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2})");
//             if (macRegex.indexIn(line) != -1) {
//                 QString mac = macRegex.cap(1);
//                 qDebug() << "通过ip命令找到MAC:" << mac;
//                 return mac;
//             }
//         }
//     }
    
//     qDebug() << "未找到MAC地址";
//     return "";
// }

// QString MainWindow::getSignalStrength()
// {
//     if (!m_wifiManager) {
//         return "未知";
//     }
    
//     // 检查是否有连接
//     QString currentSsid = m_wifiManager->getCurrentSsid();
//     if (currentSsid.isEmpty()) {
//         // 即使SSID为空，如果有IP地址也说明有连接
//         QString ipAddress = m_wifiManager->getIpAddress();
//         if (!ipAddress.isEmpty() && ipAddress != "未获取") {
//             return "信号未知"; // 有连接但无法获取SSID
//         }
//         return "无连接";
//     }
    
//     // 尝试从接入点列表中获取信号强度
//     QList<AccessPoint> accessPoints = m_wifiManager->getAccessPoints();
//     for (const AccessPoint &ap : accessPoints) {
//         if (ap.ssid == currentSsid) {
//             // 根据信号强度值返回描述
//             if (ap.strength >= 80) return "极好(" + QString::number(ap.strength) + "%)";
//             else if (ap.strength >= 60) return "良好(" + QString::number(ap.strength) + "%)";
//             else if (ap.strength >= 40) return "一般(" + QString::number(ap.strength) + "%)";
//             else if (ap.strength >= 20) return "较差(" + QString::number(ap.strength) + "%)";
//             else return "极差(" + QString::number(ap.strength) + "%)";
//         }
//     }
    
//     // 备选方案：使用iwconfig命令
//     QProcess process;
//     process.start("iwconfig", {"wlan0"});
//     process.waitForFinished(3000);
//     QString output = process.readAllStandardOutput();
    
//     if (output.contains("Signal level")) {
//         QRegExp signalRegex("Signal level=(-?\\d+) dBm");
//         if (signalRegex.indexIn(output) != -1) {
//             int signalLevel = signalRegex.cap(1).toInt();
//             // 将dBm转换为百分比（近似）
//             int percentage = qMax(0, qMin(100, (signalLevel + 100) * 2));
//             return QString("%1%").arg(percentage);
//         }
//     }
    
//     return "信号未知";
// }

void MainWindow::onShowWifiSettings()
{
    // qDebug() << "进入 onShowWifiSettings()";
    m_stackedWidget->setCurrentWidget(m_wifiWidget);
    statusBar()->showMessage("网络设置界面");
    // updateCurrentWifiInfo(""); // 每次进入都刷新
    refreshWifiList();
    // refreshNetworkStatus(); // 新增：刷新网络状态显示

    // 如果虚拟键盘正在显示，确保它位于正确的位置
    if (m_virtualKeyboard && m_virtualKeyboard->isVisible()) {
        QWidget *currentFocus = QApplication::focusWidget();
        QLineEdit *currentLineEdit = qobject_cast<QLineEdit*>(currentFocus);
        if (currentLineEdit) {
            QPoint globalPos = currentLineEdit->mapToGlobal(QPoint(0, currentLineEdit->height()));
            m_virtualKeyboard->move(globalPos);
        }
    }
    // qDebug() << "onShowWifiSettings() 完成";
}

void MainWindow::updateCurrentWifiInfo(const QString &state)
{
    // Q_UNUSED(state)
    
    // if (!m_wifiManager) {
    //     qDebug() << "Wi-Fi 管理器未初始化";
    //     return;
    // }
    
    // // 获取当前活动连接信息
    // ConnectionInfo info = m_wifiManager->getActiveConnectionInfo();

    // if (info.uuid.isEmpty()) {
    //     // 未连接
    //     m_wifiNameEdit->setText("未连接");
    //     m_passwordEdit->clear();
    //     m_ipEdit->clear();
    //     m_netmaskEdit->clear();
    //     m_gatewayEdit->clear();
    //     m_dhcpCheckBox->setChecked(true);
    //     m_ipEdit->setEnabled(false);
    //     m_netmaskEdit->setEnabled(false);
    //     m_gatewayEdit->setEnabled(false);
    // } else {
    //     // 设置 Wi-Fi 名称
    //     m_wifiNameEdit->setText(info.name);

    //     // 获取 IP 地址信息
    //     QString ip = m_wifiManager->getIpAddress();
    //     QString netmask = m_wifiManager->getNetmask();
    //     QString gateway = m_wifiManager->getGateway();

    //     m_ipEdit->setText(ip);
    //     m_netmaskEdit->setText(netmask);
    //     m_gatewayEdit->setText(gateway);

    //     // 根据连接类型设置 DHCP 复选框
    //     bool isDhcp = m_wifiManager->isUsingDhcp();
    //     m_dhcpCheckBox->setChecked(isDhcp);
    //     m_ipEdit->setEnabled(!isDhcp);
    //     m_netmaskEdit->setEnabled(!isDhcp);
    //     m_gatewayEdit->setEnabled(!isDhcp);
    // }
}

// 新增：设置虚拟键盘
void MainWindow::setupVirtualKeyboard()
{
    // qDebug() << "开始设置虚拟键盘";
    m_virtualKeyboard = new VirtualKeyboard(this);
    m_virtualKeyboard->hide();  // 初始隐藏
    
    // 为所有需要虚拟键盘的输入框安装事件过滤器
    m_passwordEdit->installEventFilter(this);
    m_ipEdit->installEventFilter(this);
    m_netmaskEdit->installEventFilter(this);
    m_gatewayEdit->installEventFilter(this);
    m_wifiNameEdit->installEventFilter(this);
    // qDebug() << "虚拟键盘设置完成";
}


// 新增：事件过滤器，用于捕获输入框的焦点事件
bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::FocusIn) {
        // qDebug() << "焦点进入事件，对象:" << obj;
        
        QLineEdit *lineEdit = qobject_cast<QLineEdit*>(obj);
        if (lineEdit && m_virtualKeyboard) {
            // qDebug() << "找到 QLineEdit，显示虚拟键盘";
            
            // 设置当前目标输入框
            m_virtualKeyboard->setTargetLineEdit(lineEdit);
            
            // 显示虚拟键盘
            if (!m_virtualKeyboard->isVisible()) {
                // 计算虚拟键盘位置（在输入框左下方，避免超出屏幕右边界）
                QPoint globalPos = lineEdit->mapToGlobal(QPoint(0, lineEdit->height() + 5));
                
                // 获取屏幕尺寸
                QScreen *screen = QApplication::primaryScreen();
                QRect screenGeometry = screen->geometry();
                
                // 调整位置，确保键盘不会超出屏幕右边界
                int keyboardWidth = 600; // 虚拟键盘宽度
                if (globalPos.x() + keyboardWidth > screenGeometry.width()) {
                    globalPos.setX(screenGeometry.width() - keyboardWidth - 10); // 留出10像素边距
                }
                
                // 确保键盘不会超出屏幕下边界
                int keyboardHeight = 250; // 虚拟键盘高度
                if (globalPos.y() + keyboardHeight > screenGeometry.height()) {
                    globalPos.setY(screenGeometry.height() - keyboardHeight - 10);
                }
                
                m_virtualKeyboard->move(globalPos);
                m_virtualKeyboard->show();
                m_virtualKeyboard->raise();  // 确保在最前面
                qDebug() << "虚拟键盘已显示，位置:" << globalPos;
            }
        } else {
            if (!lineEdit) {
                qDebug() << "对象不是 QLineEdit";
            }
            if (!m_virtualKeyboard) {
                qDebug() << "虚拟键盘未初始化";
            }
        }
    }
    else if (event->type() == QEvent::FocusOut) {
        qDebug() << "焦点离开事件，对象:" << obj;
        // 可以在这里添加逻辑来决定何时隐藏键盘
        // 目前我们让键盘保持显示，直到用户主动关闭
    }
    
    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::onWifiError(const QString &errorMessage)
{
    qDebug() << "WiFi错误:" << errorMessage;
    QMessageBox::warning(this, "网络错误", errorMessage);
    statusBar()->showMessage("错误: " + errorMessage);
}

void MainWindow::onClearWifiSettings()
{
    if (!m_wifiManager) {
        QMessageBox::warning(this, "警告", "Wi-Fi 管理器未初始化");
        return;
    }
    
    // 确认清除
    QMessageBox::StandardButton reply;
    reply = QMessageBox::question(this, "确认清除", 
                "确定要清除所有已保存的Wi-Fi设置吗？",
                QMessageBox::Yes | QMessageBox::No);
    
    m_wifiManager->clearAllWifiConnections();
    // if (reply == QMessageBox::Yes) {
    //     if (m_wifiManager->clearAllWifiConnections()) {
    //         QMessageBox::information(this, "成功", "已清除所有Wi-Fi连接");
    //         statusBar()->showMessage("已清除Wi-Fi连接");
    //         // 刷新列表和状态
    //         refreshWifiList();
    //         refreshNetworkStatus();
    //     } else {
    //         QMessageBox::warning(this, "失败", "清除Wi-Fi设置失败");
    //         statusBar()->showMessage("清除Wi-Fi设置失败");
    //     }
    // }
}
void MainWindow::onDisconnectWifi(){
    if (!m_wifiManager) {
        QMessageBox::warning(this, "警告", "Wi-Fi 管理器未初始化");
        return;
    }
    
    // 确认断开连接
    QMessageBox::StandardButton reply;
    reply = QMessageBox::question(this, "确认断开", 
                "确定要断开当前的Wi-Fi连接吗？",
                QMessageBox::Yes | QMessageBox::No);
    
    if (reply == QMessageBox::Yes) {
        if (m_wifiManager->disconnectCurrentWifi()) {
            QMessageBox::information(this, "成功", "已断开Wi-Fi连接");
            statusBar()->showMessage("已断开Wi-Fi连接");
            // 刷新列表和状态
            refreshWifiList();
            refreshNetworkStatus();
        } else {
            QMessageBox::warning(this, "失败", "断开Wi-Fi连接失败");
            statusBar()->showMessage("断开Wi-Fi连接失败");
        }
    }
}