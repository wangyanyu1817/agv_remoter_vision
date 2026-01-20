#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QLabel>
#include <QPushButton>
#include <QDialog>
#include <QLineEdit>
#include <QCheckBox>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QStackedWidget>
#include <QListWidget>
#include <QGroupBox>
#include <QApplication>
#include <QEvent>
#include "wifimanager_dbus.h"
#include "virtualkeyboard.h"  // 添加虚拟键盘头文件
#include "cameramanager.h"


class CameraThread;
class WifiManagerDBus;  // 前向声明

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onStartCamera();
    void onStartOneCamera(uint32_t id);
    void onStopCamera();
    void onStopOneCamera(uint32_t id);
    void onNewImage(const QImage &image);
    void onCameraError(const QString &error);
    void onShowWifiSettings();
    void onShowCameraView();
    void onShowNetworkStatus();  // 新增：显示网络状态视图
    void onExitApplication();
    void onScanWifi();
    void onConnectWifi();
    void onWifiListClicked(QListWidgetItem *item);
    void onDhcpToggled(bool enabled);
    void onRefreshWifiList();
    void updateCurrentWifiInfo(const QString &state);
    void onWifiError(const QString &errorMessage);
    void onClearWifiSettings(); // 
    void onDisconnectWifi(); // 新增：断开WiFi连接
    // void onLineEditFocused();  // 新增：处理输入框焦点事件
    // void onSettingsClicked();

    // 多相机相关槽函数
    void onNextCamera();
    void onPreviousCamera();
    void onCameraSelected(int cameraIndex);
    // void onCameraActivated(int cameraIndex);
    void updateCameraMenuSelection(int cameraIndex);
    void onCameraImageReady(int cameraIndex, const QImage &image);
    void onCameraErrorOccurred(int cameraIndex, const QString &error);
    void onCameraListUpdated();
    void updateCameraStatus();
    void refreshCameraList();

private:
    // 菜单栏相关
    QMenu *m_cameraMenu;
    QMenu *m_networkMenu;
    QMenu *m_systemMenu;
    QAction *m_startCameraAction;
    // QAction *m_stopCameraAction;
    QAction *m_wifiSettingsAction;
    QAction *m_networkStatusAction; // 新增：网络状态动作
    QAction *m_exitAction;

    // 主界面组件
    QStackedWidget *m_stackedWidget;
    QWidget *m_cameraWidget;
    QWidget *m_wifiWidget;
    QWidget *m_networkStatusWidget; // 新增：网络状态视图
    
    // 相机视图组件
    QLabel *m_imageLabel;
    // CameraThread *m_cameraThread;
    // 多相机管理相关
    QList<int> m_cameraList;
    // int m_currentCameraIndex;
    CameraManager *m_cameraManager;
    
    // 相机切换UI
    QMenu *m_cameraSwitchMenu;
    // QActionGroup *m_cameraActionGroup;
    QAction *m_nextCameraAction;
    QAction *m_prevCameraAction;
    QAction *m_stopCameraAction;
    // QLabel *m_cameraInfoLabel;
    // QPushButton *m_nextCameraBtn;
    // QPushButton *m_prevCameraBtn;
    
    // 相机状态
    QTimer *m_cameraStatusTimer;

    // WiFi视图组件
    QListWidget *m_wifiList;
    QLineEdit *m_wifiNameEdit;
    QLineEdit *m_passwordEdit;
    QCheckBox *m_dhcpCheckBox;
    QLineEdit *m_ipEdit;
    QLineEdit *m_netmaskEdit;
    QLineEdit *m_gatewayEdit;
    QPushButton *m_scanButton;
    QPushButton *m_connectButton;
    QPushButton *m_refreshButton;
    QPushButton *m_backButton;
    QPushButton *m_clearWifiButton; // 新增：清除WiFi按钮
    QPushButton *m_disconnectButton; // 新增：断开连接按钮

    // 网络状态视图组件
    QLabel *m_statusSsidLabel;
    QLabel *m_statusIpLabel;
    QLabel *m_statusNetmaskLabel;
    QLabel *m_statusGatewayLabel;
    QLabel *m_statusDhcpLabel;
    QLabel *m_statusMacLabel;       // 新增：MAC地址显示
    QLabel *m_statusSignalLabel;    // 新增：信号强度显示
    QPushButton *m_refreshStatusButton;
    QPushButton *m_backStatusButton;

    WifiManagerDBus *m_wifiManager;
    VirtualKeyboard *m_virtualKeyboard;  // 新增：虚拟键盘指针

    void setupUI();
    void setupMenuBar();
    void setupCameraView();
    void setupWifiView();
    void setupNetworkStatusView();  // 新增：设置网络状态视图
    void refreshNetworkStatus();    // 新增：刷新网络状态信息
    void refreshWifiList();
    void applyWifiSettings();
    void configureIpAfterConnection(const QString &connectionUuid, const QString &wifiName);

    // 新增：辅助方法声明
    // QString getMacAddress();
    // QString getSignalStrength();
    QLabel* createStatusLabel();
    // QLabel* createStatusLabel(const QString &text);
    void setupVirtualKeyboard();  // 新增：设置虚拟键盘
    bool eventFilter(QObject *obj, QEvent *event) override;
    
    // 多相机相关私有函数
    void setupCameraManagement();
    void setupCameraSwitchUI();
    void updateCameraInfoDisplay();
    void createCameraSwitchMenu();
    void updateCameraMenu();
    void showCameraInfoDialog();
    void checkObjectPointers();
};

#endif // MAINWINDOW_H