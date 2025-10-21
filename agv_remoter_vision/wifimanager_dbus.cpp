#include "wifimanager_dbus.h"
#include <QDBusMessage>
#include <QDBusReply>
#include <QDebug>
#include <QNetworkInterface>
#include <QDBusArgument>
#include <QProcess>
#include <QXmlStreamReader>



WifiManagerDBus::WifiManagerDBus(QObject *parent)
    : QObject(parent)
    , m_bus(QDBusConnection::systemBus())
    , m_nmInterface(nullptr)
    , m_settingsInterface(nullptr)
    , m_deviceInterface(nullptr)
    , m_wirelessInterface(nullptr)
{
    m_bus = QDBusConnection::systemBus();
}

WifiManagerDBus::~WifiManagerDBus()
{
    delete m_nmInterface;
    delete m_settingsInterface;
    delete m_wirelessInterface;
}

bool WifiManagerDBus::initialize()
{
    // 检查DBus服务是否可用
    if (!m_bus.isConnected()) {
        qDebug() << "无法连接到系统DBus";
        return false;
    }

    // 创建NetworkManager接口
    m_nmInterface = new QDBusInterface(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.NetworkManager",
        m_bus,
        this
    );

    if (!m_nmInterface->isValid()) {
        qDebug() << "NetworkManager DBus接口无效";
        return false;
    }

    // 创建设置接口
    m_settingsInterface = new QDBusInterface(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager/Settings",
        "org.freedesktop.NetworkManager.Settings",
        m_bus,
        this
    );
    // 添加 Settings 接口有效性检查
    if (!m_settingsInterface->isValid()) {
        qDebug() << "NetworkManager Settings DBus接口无效";
        return false;
    }

    // 获取Wi-Fi设备
    if (!getWifiDevice()) {
        qDebug() << "未找到Wi-Fi设备";
        return false;
    }

    // 连接信号
    bool connected = m_bus.connect(
        "org.freedesktop.NetworkManager",           // 服务名 (Service)
        "/org/freedesktop/NetworkManager",          // 对象路径 (Object Path)
        "org.freedesktop.DBus.Properties",          // 接口名 (Interface) - 关键！
        "PropertiesChanged",                        // 信号名 (Signal)
        this,                                       // 接收者 (Receiver)
        SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)) // 槽函数 (Slot)
    );

    if (!connected) {
        qDebug() << "Failed to connect to D-Bus signal: PropertiesChanged";
        return false; // 可选：如果信号连接失败，是否认为初始化失败？
    }

    // 连接设备特定的信号
    if (m_wirelessInterface && m_wirelessInterface->isValid()) {
        connected = m_bus.connect(
            "org.freedesktop.NetworkManager",
            m_wifiDevicePath,
            "org.freedesktop.NetworkManager.Device.Wireless",
            "AccessPointAdded",
            this,
            SLOT(onAccessPointAdded(QDBusObjectPath))
        );
        
        connected = m_bus.connect(
            "org.freedesktop.NetworkManager",
            m_wifiDevicePath,
            "org.freedesktop.NetworkManager.Device.Wireless",
            "AccessPointRemoved",
            this,
            SLOT(onAccessPointRemoved(QDBusObjectPath))
        );
    }

    onActiveConnectionChanged();
    return true;
}

bool WifiManagerDBus::getWifiDevice()
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.NetworkManager",
        "GetDevices"
    );

    QDBusReply<QList<QDBusObjectPath>> reply = m_bus.call(message);
    if (!reply.isValid()) {
        qDebug() << "获取设备列表失败:" << reply.error().message();
        return false;
    }

    QList<QDBusObjectPath> devices = reply.value();
    qDebug() << "找到" << devices.size() << "个网络设备";
    
    for (const QDBusObjectPath &devicePath : devices) {
        QDBusInterface deviceInterface(
            "org.freedesktop.NetworkManager",
            devicePath.path(),
            "org.freedesktop.NetworkManager.Device",
            m_bus
        );

        if (!deviceInterface.isValid()) {
            continue;
        }

        // 获取设备类型和接口名
        int deviceType = deviceInterface.property("DeviceType").toInt();
        QString interfaceName = deviceInterface.property("Interface").toString();
        
        qDebug() << "检查设备:" << devicePath.path() << "类型:" << deviceType << "接口:" << interfaceName;
        
        if (deviceType == 2) { // NM_DEVICE_TYPE_WIFI
            m_wifiDevicePath = devicePath.path();
            qDebug() << "找到WiFi设备:" << m_wifiDevicePath << "接口:" << interfaceName;
            
                    // 创建设备接口（用于断开连接）
            m_deviceInterface = new QDBusInterface(
                "org.freedesktop.NetworkManager",
                m_wifiDevicePath,
                "org.freedesktop.NetworkManager.Device",
                m_bus,
                this
            );
            // 创建设备接口（用于信号监听）
            if (!m_wirelessInterface) {
                m_wirelessInterface = new QDBusInterface(
                    "org.freedesktop.NetworkManager",
                    m_wifiDevicePath,
                    "org.freedesktop.NetworkManager.Device.Wireless",
                    m_bus,
                    this
                );
                
                if (m_wirelessInterface->isValid()) {
                    // // 连接设备信号
                    // connect(m_wirelessInterface, SIGNAL(AccessPointAdded(QDBusObjectPath)),
                    //         this, SLOT(onAccessPointAdded(QDBusObjectPath)));
                    // connect(m_wirelessInterface, SIGNAL(AccessPointRemoved(QDBusObjectPath)),
                    //         this, SLOT(onAccessPointRemoved(QDBusObjectPath)));
                    qDebug() << "WiFi设备接口创建成功";
                } else {
                    qDebug() << "WiFi设备接口创建失败，但设备路径有效";
                    delete m_wirelessInterface;
                    m_wirelessInterface = nullptr;
                }
            }
            return true;
        }
    }

    qDebug() << "未找到可用的WiFi设备";
    return false;
}

QList<AccessPoint> WifiManagerDBus::getAccessPoints()
{
    QList<AccessPoint> accessPoints;

    if (!m_wirelessInterface || !m_wirelessInterface->isValid()) {
        return accessPoints;
    }

    // 获取所有接入点
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        m_wifiDevicePath,
        "org.freedesktop.NetworkManager.Device.Wireless",
        "GetAccessPoints"
    );

    QDBusReply<QList<QDBusObjectPath>> reply = m_bus.call(message);
    if (!reply.isValid()) {
        qDebug() << "获取接入点失败:" << reply.error().message();
        return accessPoints;
    }

    QList<QDBusObjectPath> apPaths = reply.value();
    for (const QDBusObjectPath &apPath : apPaths) {
        QDBusInterface apInterface(
            "org.freedesktop.NetworkManager",
            apPath.path(),
            "org.freedesktop.NetworkManager.AccessPoint",
            m_bus
        );

        AccessPoint ap;
        ap.path = apPath;
        ap.ssid = QString::fromUtf8(apInterface.property("Ssid").toByteArray());
        ap.macAddress = apInterface.property("HwAddress").toString();
        ap.strength = apInterface.property("Strength").toInt();
        ap.frequency = apInterface.property("Frequency").toInt();
        ap.flags = apInterface.property("Flags").toString();

        // 过滤空SSID
        if (!ap.ssid.isEmpty()) {
            accessPoints.append(ap);
        }
    }

    return accessPoints;
}

bool WifiManagerDBus::requestScan()
{
    if (!m_wirelessInterface || !m_wirelessInterface->isValid()) {
        return false;
    }

    QDBusPendingCall call = m_wirelessInterface->asyncCall("RequestScan", QVariantMap());
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    
    connect(watcher, &QDBusPendingCallWatcher::finished, this, &WifiManagerDBus::onScanFinished);
    
    return true;
}


// 获取连接状态
QString WifiManagerDBus::getConnectionState() const
{
    if (m_activeConnectionPath.isEmpty()) {
        return "disconnected";
    }
    
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.NetworkManager.Connection.Active",
        m_bus
    );

    if (activeInterface.isValid()) {
        uint state = activeInterface.property("State").toUInt();
        // NetworkManager 状态码:
        // 0: 未知, 1: 激活中, 2: 已激活, 3: 取消激活中, 4: 未连接
        switch (state) {
            case 1: return "activating";
            case 2: return "connected";
            case 3: return "deactivating";
            case 4: return "disconnected";
            default: return "unknown";
        }
    }
    
    return "disconnected";
}

// bool WifiManagerDBus::connectToWifi(const QString &ssid, const QString &password)
// {
//     qDebug() << "开始连接WiFi - SSID:" << ssid << "密码:" << password << (isTargetUsingDhcp() ? "使用DHCP" : "使用静态IP");
//     // 测试方便，暂时关闭清除连接
//     // clearAllWifiConnections();
//     if(isTargetUsingDhcp()) {
//         QTimer::singleShot(2000, this, [this, ssid, password]() {
//             proceedWithConnection(ssid, password);
//         });
//         return true;
//     }
//     QString ip = m_targetIpAddress;
//     QString netmask = m_targetNetmask;
//     QString gateway = m_targetGateway;
//     // QString dns = m_targetDns.isEmpty() ? "" : m_targetDns.join(",");
//     QTimer::singleShot(2000, this, [this, ssid, password, ip, netmask, gateway]() {
//         proceedWithConnection(ssid, password, ip, netmask, gateway);
//     });
//     return true;
// }

// void WifiManagerDBus::proceedWithConnection(const QString &ssid, const QString &password,
//                             const QString &ip, const QString &netmask,
//                             const QString &gateway) {

//     qDebug() << "使用 nmcli 一次性连接 WiFi...";
//     QProcess process;
//     // 使用 device wifi connect 命令，一次性完成连接
//     QStringList args;
//     args << "device" << "wifi" << "connect" << ssid
//          << "password" << password
//          << "ifname" << "wlan0";
//     // 如果提供了静态IP参数，则添加
//     if(!ip.isEmpty() && !netmask.isEmpty() && !gateway.isEmpty()) {
//         QString ipConfig = QString("%1/%2").arg(ip).arg(netmaskToPrefix(netmask));
//         args << "ipv4.method" << "manual"
//              << "ipv4.addresses" << ipConfig
//              << "ipv4.gateway" << gateway;
//         // if (!dns.isEmpty()) {
//         //     args << "ipv4.dns" << dns;
//         // }
//     } else {
//         qDebug() << "ip netmask gateway未提供，使用DHCP获取IP地址";
//         args << "ipv4.method" << "auto";
//     }
//     qDebug() << "执行命令: nmcli" << args.join(" ");
//     process.start("nmcli", args);
//     process.waitForFinished(15000); // 等待15秒，连接需要时间
//     if (process.exitCode() == 0) {
//         qDebug() << "nmcli 连接成功";
//         // 检查连接结果
//         QTimer::singleShot(3000, this, [this, ssid]() {
//             checkConnectionResult(ssid);
//         });
//     } else {
//         QString errorOutput = process.readAllStandardError();
//         QString stdOutput = process.readAllStandardOutput();
//         QString error = QString("nmcli 连接失败: %1\n输出: %2").arg(errorOutput).arg(stdOutput);
//         qDebug() << error;
//         emit errorOccurred(error);
//         emit connectionActivated(false, error);
//     }
// }

// void WifiManagerDBus::proceedWithConnection(const QString &ssid, const QString &password)
// {
//     qDebug() << "使用 nmcli 一次性连接 WiFi...";
    
//     QProcess process;
    
//     // 使用 device wifi connect 命令，一次性完成连接
//     QStringList args;
//     args << "device" << "wifi" << "connect" << ssid
//          << "password" << password
//          << "ifname" << "wlan0";
    
//     qDebug() << "执行命令: nmcli" << args.join(" ");
//     process.start("nmcli", args);
//     process.waitForFinished(15000); // 等待15秒，连接需要时间
    
//     if (process.exitCode() == 0) {
//         qDebug() << "nmcli 连接成功";
//         emit connectionActivated(true, "连接成功");
//     } else {
//         QString errorOutput = process.readAllStandardError();
//         QString stdOutput = process.readAllStandardOutput();
//         QString error = QString("nmcli 连接失败: %1\n输出: %2").arg(errorOutput).arg(stdOutput);
//         qDebug() << error;
//         emit errorOccurred(error);
//         emit connectionActivated(false, error);
//     }
// }
bool WifiManagerDBus::connectToWifi(const QString &ssid, const QString &password)
{
    qDebug() << "开始连接WiFi - SSID:" << ssid << "密码:" << password << (isTargetUsingDhcp() ? "使用DHCP" : "使用静态IP");
    // 测试方便，暂时关闭清除连接
    // clearAllWifiConnections();
    // 1. 首先断开当前连接
    if (!disconnectCurrentWifi()) {
        qDebug() << "断开当前连接失败，但仍继续尝试新连接";
    }
    if(isTargetUsingDhcp()) {
        QTimer::singleShot(2000, this, [this, ssid, password]() {
            setupDhcpConnection(ssid, password);
        });
        return true;
    }
    QString ip = m_targetIpAddress;
    QString netmask = m_targetNetmask;
    QString gateway = m_targetGateway;
    // QString dns = m_targetDns.isEmpty() ? "" : m_targetDns.join(",");
    QTimer::singleShot(2000, this, [this, ssid, password, ip, netmask, gateway]() {
        setupStaticIpConnection(ssid, password, ip, netmask, gateway);
    });
    return true;
}
void WifiManagerDBus::setupDhcpConnection(const QString &ssid, const QString &password)
{
    qDebug() << "设置DHCP连接:" << ssid;
    
    QProcess process;
    QStringList args;
    args << "device" << "wifi" << "connect" << ssid
         << "password" << password
         << "ifname" << "wlan0";
    
    qDebug() << "执行DHCP连接命令: nmcli" << args.join(" ");
    process.start("nmcli", args);
    process.waitForFinished(15000);
    
    if (process.exitCode() == 0) {
        qDebug() << "nmcli DHCP连接成功";
        emit connectionActivated(true, "DHCP连接成功");
    } else {
        QString errorOutput = process.readAllStandardError();
        QString stdOutput = process.readAllStandardOutput();
        QString error = QString("nmcli DHCP连接失败: %1\n输出: %2").arg(errorOutput).arg(stdOutput);
        qDebug() << error;
        emit errorOccurred(error);
        emit connectionActivated(false, error);
    }
}
void WifiManagerDBus::setupStaticIpConnection(const QString &ssid, const QString &password,
                                             const QString &ip, const QString &netmask,
                                             const QString &gateway)
{
    qDebug() << "设置静态IP连接:" << ssid << "IP:" << ip << "网关:" << gateway;
    
    QProcess process;
    
    // 步骤1: 删除可能存在的同名连接
    QStringList deleteArgs;
    deleteArgs << "connection" << "delete" << ssid;
    process.start("nmcli", deleteArgs);
    process.waitForFinished(3000);
    // 忽略删除错误，因为连接可能不存在
    
    // 步骤2: 创建WiFi连接（先使用DHCP）
    QStringList createArgs;
    createArgs << "connection" << "add"
               << "type" << "wifi"
               << "con-name" << ssid
               << "ifname" << "wlan0"
               << "ssid" << ssid
               << "wifi-sec.key-mgmt" << "wpa-psk"
               << "wifi-sec.psk" << password
               << "autoconnect" << "false";
    
    qDebug() << "创建连接命令: nmcli" << createArgs.join(" ");
    process.start("nmcli", createArgs);
    process.waitForFinished(5000);
    
    if (process.exitCode() != 0) {
        QString error = QString("创建连接失败: %1").arg(QString(process.readAllStandardError()));
        qDebug() << error;
        emit errorOccurred(error);
        emit connectionActivated(false, error);
        return;
    }
    
    qDebug() << "连接创建成功，配置静态IP...";
    
    // 步骤3: 修改连接配置为静态IP
    QString prefix = QString::number(netmaskToPrefix(netmask));
    QString ipWithPrefix = QString("%1/%2").arg(ip).arg(prefix);
    
    QStringList modifyArgs;
    modifyArgs << "connection" << "modify" << ssid
               << "ipv4.method" << "manual"
               << "ipv4.addresses" << ipWithPrefix;
    
    if (!gateway.isEmpty()) {
        modifyArgs << "ipv4.gateway" << gateway;
    }
    
    // if (!dns.isEmpty()) {
    //     modifyArgs << "ipv4.dns" << dns;
    // }
    
    // 添加其他必要的IP配置
    modifyArgs << "ipv4.ignore-auto-dns" << "true"
               << "ipv4.never-default" << "false"
               << "ipv4.may-fail" << "false";
    
    qDebug() << "配置静态IP命令: nmcli" << modifyArgs.join(" ");
    process.start("nmcli", modifyArgs);
    process.waitForFinished(5000);
    
    if (process.exitCode() != 0) {
        QString error = QString("配置静态IP失败: %1").arg(QString(process.readAllStandardError()));
        qDebug() << error;
        emit errorOccurred(error);
        emit connectionActivated(false, error);
        return;
    }
    
    qDebug() << "静态IP配置成功，激活连接...";
    
    // 步骤4: 激活连接
    activateConnectionWithNmcli(ssid);
}
void WifiManagerDBus::activateConnectionWithNmcli(const QString &ssid)
{
    QProcess process;
    QStringList args;
    args << "connection" << "up" << ssid
         << "ifname" << "wlan0";
    
    qDebug() << "激活连接命令: nmcli" << args.join(" ");
    process.start("nmcli", args);
    process.waitForFinished(15000);
    
    if (process.exitCode() == 0) {
        qDebug() << "nmcli 静态IP连接成功";
        emit connectionActivated(true, "静态IP连接成功");
    } else {
        QString errorOutput = process.readAllStandardError();
        QString stdOutput = process.readAllStandardOutput();
        QString error = QString("nmcli 静态IP连接失败: %1\n输出: %2").arg(errorOutput).arg(stdOutput);
        qDebug() << error;
        emit errorOccurred(error);
        emit connectionActivated(false, error);
    }
}
void WifiManagerDBus::clearAllWifiConnections()
{
    qDebug() << "清除 WiFi 连接...";
    
    QProcess process;
    QStringList args;
    
    // // 方法1：使用 nmcli 按类型删除
    // args << "connection" << "delete" << ssid;
    // process.start("nmcli", args);
    // process.waitForFinished(3000);
    
    // if (process.exitCode() != 0) {
    //     qDebug() << "批量删除失败，尝试逐个删除...";
        
    //     // 方法2：逐个删除
    //     deleteWifiConnectionsOneByOne();
    // } else {
    //     qDebug() << "成功批量删除所有 WiFi 连接";
    // }
    deleteWifiConnectionsOneByOne();
}
void WifiManagerDBus::deleteWifiConnectionsOneByOne()
{
    QProcess process;
    QStringList args;
    
    // 获取所有连接名称
    args << "-t" << "-f" << "NAME" << "connection" << "show";
    process.start("nmcli", args);
    process.waitForFinished(3000);
    
    if (process.exitCode() == 0) {
        QString output = process.readAllStandardOutput();
        QStringList connections = output.split('\n', QString::SkipEmptyParts);
        
        foreach (const QString &connectionName, connections) {
            if (connectionName.trimmed().isEmpty()) continue;
            
            // 检查连接类型
            QProcess typeProcess;
            QStringList typeArgs;
            typeArgs << "-t" << "-f" << "802-11-wireless" << "connection" << "show" << connectionName;
            typeProcess.start("nmcli", typeArgs);
            typeProcess.waitForFinished(2000);
            
            if (typeProcess.exitCode() == 0) {
                QString typeOutput = typeProcess.readAllStandardOutput().trimmed();
                if (typeOutput == "wifi" || typeOutput == "802-11-wireless") {
                    qDebug() << "删除 WiFi 连接:" << connectionName;
                    
                    QProcess deleteProcess;
                    QStringList deleteArgs;
                    deleteArgs << "connection" << "delete" << connectionName;
                    deleteProcess.start("nmcli", deleteArgs);
                    deleteProcess.waitForFinished(2000);
                    
                    if (deleteProcess.exitCode() == 0) {
                        qDebug() << "成功删除:" << connectionName;
                    } else {
                        qDebug() << "删除失败:" << connectionName;
                    }
                }
            }
        }
    }
}
// / 在实现文件中实现
bool WifiManagerDBus::disconnectCurrentWifi()
{
    qDebug() << "开始断开当前WiFi连接...";
    
    QProcess process;
    
    // 方法1: 使用 device disconnect 命令
    QStringList args;
    args << "device" << "disconnect" << "wlan0";
    
    qDebug() << "执行断开连接命令: nmcli" << args.join(" ");
    process.start("nmcli", args);
    process.waitForFinished(5000);
    
    if (process.exitCode() == 0) {
        qDebug() << "成功断开当前WiFi连接";
        
        // 更新连接状态
        m_activeConnectionPath.clear();
        emit connectionStateChanged("disconnected");
        
        return true;
    } else {
        QString errorOutput = process.readAllStandardError();
        qDebug() << "断开连接失败:" << errorOutput;
        
        // 方法2: 备选方案 - 删除当前活动连接
        return forceDisconnectByDeletingConnections();
    }
}

bool WifiManagerDBus::forceDisconnectByDeletingConnections()
{
    qDebug() << "使用强制断开连接方法...";
    
    // 获取当前连接的SSID
    QString currentSsid = getCurrentSsid();
    if (!currentSsid.isEmpty()) {
        qDebug() << "当前连接SSID:" << currentSsid;
        
        // 删除该连接
        QProcess process;
        QStringList args;
        args << "connection" << "delete" << currentSsid;
        
        process.start("nmcli", args);
        process.waitForFinished(3000);
        
        if (process.exitCode() == 0) {
            qDebug() << "通过删除连接强制断开成功";
            m_activeConnectionPath.clear();
            emit connectionStateChanged("disconnected");
            return true;
        }
    }
    
    // 方法3: 最终手段 - 清除所有WiFi连接
    clearAllWifiConnections();
    m_activeConnectionPath.clear();
    emit connectionStateChanged("disconnected");
    
    return true;
}
// 检查连接结果
void WifiManagerDBus::checkConnectionResult(const QString &expectedSsid)
{
    refreshAllInfo();
    QString currentSsid = getCurrentSsid();
    
    if (currentSsid == expectedSsid) {
        qDebug() << "✅ WiFi 连接完全成功!";
        qDebug() << "   当前连接:" << currentSsid;
        qDebug() << "   IP 地址:" << getIpAddress();
        emit connectionActivated(true, "连接成功");
    } else {
        qDebug() << "❌ 连接失败";
        qDebug() << "   当前连接:" << currentSsid;
        emit connectionActivated(false, "连接失败");
    }
}

QDBusMessage WifiManagerDBus::buildConnectionSettings(const QString &ssid, const QString &password)
{
    // 构建符合 a{sa{sv}} 格式的设置
    QMap<QString, QVariantMap> connectionSettings;
    
    // connection 部分
    QVariantMap connection;
    connection["id"] = ssid;
    connection["type"] = "802-11-wireless";
    connection["autoconnect"] = false;
    connection["uuid"] = QUuid::createUuid().toString().remove('{').remove('}');
    connectionSettings["connection"] = connection;
    
    // 802-11-wireless 部分
    QVariantMap wireless;
    QByteArray ssidBytes = ssid.toUtf8();
    QVariantList ssidList;
    for (char c : ssidBytes) {
        ssidList.append(static_cast<quint8>(c));
    }
    wireless["ssid"] = ssidList;
    wireless["mode"] = "infrastructure";
    connectionSettings["802-11-wireless"] = wireless;
    
    // 802-11-wireless-security 部分
    QVariantMap security;
    security["key-mgmt"] = "wpa-psk";
    security["auth-alg"] = "open";
    security["psk"] = password;
    connectionSettings["802-11-wireless-security"] = security;
    
    // ipv4 部分
    QVariantMap ipv4;
    ipv4["method"] = "auto";
    connectionSettings["ipv4"] = ipv4;
    
    // ipv6 部分
    QVariantMap ipv6;
    ipv6["method"] = "auto";
    connectionSettings["ipv6"] = ipv6;
    
    // 使用 QDBusMessage 直接调用
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager/Settings",
        "org.freedesktop.NetworkManager.Settings",
        "AddConnection"
    );
    
    // 手动构建参数
    QDBusArgument arg;
    arg.beginMap(qMetaTypeId<QString>(), qMetaTypeId<QVariantMap>());
    
    for (auto it = connectionSettings.constBegin(); it != connectionSettings.constEnd(); ++it) {
        arg << it.key() << it.value();
    }
    
    arg.endMap();
    
    message << QVariant::fromValue(arg);

    return message;
}


// 断开当前连接
bool WifiManagerDBus::disconnectActiveConnection()
{
    qDebug() << "=== 开始断开连接 ===";
    
    if (m_activeConnectionPath.isEmpty()) {
        qDebug() << "没有活动的连接需要断开";
        return true;
    }

    // 方法1: 使用 DeactivateConnection（推荐）- 使用成员变量 m_nmInterface
    qDebug() << "尝试使用DeactivateConnection...";
    if (m_nmInterface && m_nmInterface->isValid()) {
        QDBusReply<void> reply = m_nmInterface->call("DeactivateConnection", 
                                                 QVariant::fromValue(QDBusObjectPath(m_activeConnectionPath)));
        if (reply.isValid()) {
            qDebug() << "✅ 通过DeactivateConnection成功断开连接";
            m_activeConnectionPath.clear();
            emit connectionStateChanged("disconnected");
            return true;
        } else {
            qDebug() << "❌ DeactivateConnection失败:" << reply.error().message();
        }
    }

    // 方法2: 使用设备接口断开（如果接口类型正确）
    if (m_deviceInterface && m_deviceInterface->isValid() && 
        m_deviceInterface->interface() == "org.freedesktop.NetworkManager.Device") {
        qDebug() << "尝试使用设备接口断开连接...";
        QDBusReply<void> reply = m_deviceInterface->call("Disconnect");
        if (reply.isValid()) {
            qDebug() << "✅ 通过设备接口成功断开连接";
            m_activeConnectionPath.clear();
            emit connectionStateChanged("disconnected");
            return true;
        } else {
            qDebug() << "❌ 设备接口Disconnect失败:" << reply.error().message();
        }
    }

    // 方法3: 备选方案 - 直接使用设备路径
    qDebug() << "尝试直接使用设备路径...";
    if (!m_wifiDevicePath.isEmpty()) {
        QDBusInterface deviceInterface(
            "org.freedesktop.NetworkManager",
            m_wifiDevicePath,
            "org.freedesktop.NetworkManager.Device",
            m_bus
        );

        if (deviceInterface.isValid()) {
            QDBusReply<void> reply = deviceInterface.call("Disconnect");
            if (reply.isValid()) {
                qDebug() << "✅ 通过设备路径接口成功断开连接";
                m_activeConnectionPath.clear();
                emit connectionStateChanged("disconnected");
                return true;
            } else {
                qDebug() << "❌ 设备路径接口Disconnect失败:" << reply.error().message();
            }
        }
    }

    // qDebug() << "成功断开连接";
    return true;
}

// 检查 WiFi 连接状态
bool WifiManagerDBus::isWifiConnected() const
{
    return !m_activeConnectionPath.isEmpty();
}

// QDBusObjectPath WifiManagerDBus::createNewConnection(const QString &ssid, const QString &password)
// {
//     if (!m_settingsInterface || !m_settingsInterface->isValid()) {
//         qDebug() << "Settings接口无效";
//         return QDBusObjectPath(); 
//     }
    
//     QVariantMap connectionSettings = createWifiSettings(ssid, password);
    
//     // 使用 QDBusInterface 的 call 方法，它会自动处理类型转换
//     QDBusReply<QDBusObjectPath> reply = m_settingsInterface->call(
//         "AddConnection", 
//         QVariant::fromValue(connectionSettings)
//     );
    
//     if (!reply.isValid()) {
//         qDebug() << "创建连接失败:" << reply.error().message();
//         qDebug() << "错误详情:" << reply.error().name() << "-" << reply.error().message();
//         return QDBusObjectPath();
//     }
    
//     qDebug() << "成功创建连接:" << reply.value().path();
//     return reply.value();
// }

void WifiManagerDBus::debugSettings(const QVariantMap &settings)
{
    qDebug() << "=== 连接设置调试信息 ===";
    for (auto it = settings.constBegin(); it != settings.constEnd(); ++it) {
        qDebug() << "键:" << it.key() << "类型:" << it.value().typeName();
        
        if (it.value().type() == QVariant::Map) {
            QVariantMap subMap = it.value().toMap();
            qDebug() << "  子项:" << subMap;
        } else if (it.value().canConvert<QDBusArgument>()) {
            QDBusArgument arg = it.value().value<QDBusArgument>();
            QVariantMap subMap;
            arg >> subMap;
            qDebug() << "  子项:" << subMap;
        } else {
            qDebug() << "  值:" << it.value();
        }
    }
    qDebug() << "=========================";
}

// bool WifiManagerDBus::activateConnection(const QDBusObjectPath &connectionPath, const QDBusObjectPath &devicePath)
bool WifiManagerDBus::activateConnection(const QDBusObjectPath &connectionPath)
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.NetworkManager",
        "ActivateConnection"
    );
    
    message << QVariant::fromValue(connectionPath)
            << QVariant::fromValue(m_wifiDevicePath.isEmpty() ? QDBusObjectPath("/") : QDBusObjectPath(m_wifiDevicePath))
            << QVariant::fromValue(QDBusObjectPath("/"));
    
    QDBusReply<QDBusObjectPath> reply = m_bus.call(message);
    if (!reply.isValid()) {
        qDebug() << "激活连接失败:" << reply.error().message();
        return false;
    }
    
    m_activeConnectionPath = reply.value().path();
    return true;
}

void WifiManagerDBus::onActiveConnectionChanged()
{
    // 使用成员变量 m_nmInterface
    if (!m_nmInterface || !m_nmInterface->isValid()) {
        qDebug() << "onActiveConnectionChanged: NetworkManager D-Bus 接口无效";
        m_activeConnectionPath = "";
        Q_EMIT connectionStateChanged("disconnected");
        return;
    }

    // 获取 ActiveConnections 属性
    QVariant variant = m_nmInterface->property("ActiveConnections");

    // 检查属性是否有效
    if (!variant.isValid()) {
        qDebug() << "onActiveConnectionChanged: 获取 ActiveConnections 失败 -"
                 << m_nmInterface->lastError().message();
        m_activeConnectionPath = "";
        Q_EMIT connectionStateChanged("disconnected");
        return;
    }

    // 检查类型是否匹配
    int expectedTypeId = qMetaTypeId<QList<QDBusObjectPath>>();
    if (variant.userType() != expectedTypeId) {
        qDebug() << "onActiveConnectionChanged: ActiveConnections 类型错误，"
                 << "期望:" << QMetaType::typeName(expectedTypeId)
                 << "实际:" << variant.typeName();
        m_activeConnectionPath = "";
        Q_EMIT connectionStateChanged("disconnected");
        return;
    }

    // 安全提取 QList<QDBusObjectPath>
    QList<QDBusObjectPath> activePaths = variant.value<QList<QDBusObjectPath>>();

    // 根据连接状态更新 m_activeConnectionPath 和信号
    if (activePaths.isEmpty()) {
        // ✅ 无活动连接
        m_activeConnectionPath = "";
        qDebug() << "onActiveConnectionChanged: 无活动连接";
        Q_EMIT connectionStateChanged("disconnected");
    } else {
        // ✅ 存在活动连接，取第一个（主连接）
        m_activeConnectionPath = activePaths.first().path();
        // qDebug() << "onActiveConnectionChanged: 活动连接路径更新为" << m_activeConnectionPath;
        // ✅ 更新配置缓存
        updateConnectionSettings(); // 获取 method
        updateIp4Config();                // 获取 IP、掩码、网关
        Q_EMIT connectionStateChanged("connected");
    }
}


void WifiManagerDBus::onPropertiesChanged(const QString &ifaceName, const QVariantMap &changedProps, const QStringList &invalidatedProps)
{
    Q_UNUSED(invalidatedProps)
    
    if (ifaceName == "org.freedesktop.NetworkManager") {
        if (changedProps.contains("State")) {
            uint state = changedProps["State"].toUInt();
            emit connectionStateChanged(QString::number(state));
        }
    }

    if (ifaceName == "org.freedesktop.NetworkManager") {
        if (changedProps.contains("ActiveConnections")) {
            // ✅ 触发刷新
            onActiveConnectionChanged();
        }
    }
}

void WifiManagerDBus::onScanFinished()
{
    emit scanFinished(true);
}

bool WifiManagerDBus::isAvailable() const
{
    return m_nmInterface && m_nmInterface->isValid();
}

ConnectionInfo WifiManagerDBus::getActiveConnectionInfo() const
{
    ConnectionInfo info;
    
    if (m_activeConnectionPath.isEmpty()) {
        return info;
    }
    
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.NetworkManager.Connection.Active",
        m_bus
    );
    
    info.state = activeInterface.property("State").toString();
    info.uuid = activeInterface.property("Uuid").toString();
    
    // 获取连接ID
    QDBusObjectPath connectionPath = activeInterface.property("Connection").value<QDBusObjectPath>();
    QDBusInterface connectionInterface(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        m_bus
    );
    
    QVariantMap settings = connectionInterface.property("Settings").toMap();
    if (settings.contains("connection")) {
        QVariantMap connectionSettings = settings["connection"].toMap();
        info.name = connectionSettings["id"].toString();
        info.type = connectionSettings["type"].toString();
    }
    
    return info;
}


bool WifiManagerDBus::configureDhcp(const QString &connectionUuid)
{
    if (connectionUuid.isEmpty()) {
        // 如果没有指定UUID，使用活动连接
        ConnectionInfo activeInfo = getActiveConnectionInfo();
        if (activeInfo.uuid.isEmpty()) {
            emit errorOccurred("没有活动的连接可配置");
            return false;
        }
        return configureDhcp(activeInfo.uuid);
    }

    // 获取连接路径
    QDBusObjectPath connectionPath = getConnectionPathByUuid(connectionUuid);
    if (connectionPath.path().isEmpty()) {
        emit errorOccurred("找不到指定的连接: " + connectionUuid);
        return false;
    }

    // 获取当前设置
    QDBusMessage getSettingsMsg = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        "GetSettings"
    );

    QDBusReply<QVariantMap> reply = m_bus.call(getSettingsMsg);
    if (!reply.isValid()) {
        qDebug() << "获取连接设置失败:" << reply.error().message();
        emit errorOccurred("获取连接设置失败: " + reply.error().message());
        return false;
    }

    QVariantMap settings = reply.value();

    // 创建DHCP配置
    QVariantMap ipv4Settings = createIpv4Config(true); // true表示使用DHCP
    
    // 更新IPv4设置
    settings["ipv4"] = ipv4Settings;

    // 更新连接设置
    return updateConnectionSettings(connectionUuid, settings);
}

bool WifiManagerDBus::configureStaticIp(const QString &connectionUuid, const QString &ip, 
                                       const QString &netmask, const QString &gateway, const QString &dns)
{
    if (connectionUuid.isEmpty()) {
        emit errorOccurred("连接UUID不能为空");
        return false;
    }

    // 验证IP地址格式
    QHostAddress ipAddr(ip);
    QHostAddress gatewayAddr(gateway);
    QHostAddress netmaskAddr(netmask);
    
    if (ipAddr.isNull() || ipAddr.protocol() != QAbstractSocket::IPv4Protocol) {
        emit errorOccurred("IP地址格式不正确: " + ip);
        return false;
    }
    
    if (gatewayAddr.isNull() || gatewayAddr.protocol() != QAbstractSocket::IPv4Protocol) {
        emit errorOccurred("网关地址格式不正确: " + gateway);
        return false;
    }
    
    if (netmaskAddr.isNull() || netmaskAddr.protocol() != QAbstractSocket::IPv4Protocol) {
        emit errorOccurred("子网掩码格式不正确: " + netmask);
        return false;
    }

    // 获取连接路径
    QDBusObjectPath connectionPath = getConnectionPathByUuid(connectionUuid);
    if (connectionPath.path().isEmpty()) {
        emit errorOccurred("找不到指定的连接: " + connectionUuid);
        return false;
    }

    // 获取当前设置
    QDBusMessage getSettingsMsg = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        "GetSettings"
    );

    QDBusReply<QVariantMap> reply = m_bus.call(getSettingsMsg);
    if (!reply.isValid()) {
        qDebug() << "获取连接设置失败:" << reply.error().message();
        emit errorOccurred("获取连接设置失败: " + reply.error().message());
        return false;
    }

    QVariantMap settings = reply.value();

    // 创建静态IP配置
    QVariantMap ipv4Settings = createIpv4Config(false, ip, netmask, gateway, dns);
    
    // 更新IPv4设置
    settings["ipv4"] = ipv4Settings;

    // 更新连接设置
    return updateConnectionSettings(connectionUuid, settings);
}

bool WifiManagerDBus::updateConnectionSettings(const QDBusObjectPath &connectionPath, const QVariantMap &newSettings)
{
    QDBusMessage updateMessage = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        "Update"
    );
    
    // 注意：Update方法需要特定格式的参数
    updateMessage << QVariant::fromValue(newSettings);
    
    QDBusReply<void> reply = m_bus.call(updateMessage);
    if (!reply.isValid()) {
        qDebug() << "更新连接设置失败:" << reply.error().message();
        emit errorOccurred("更新连接设置失败: " + reply.error().message());
        return false;
    }
    
    qDebug() << "连接设置更新成功";
    return true;
}

bool WifiManagerDBus::updateConnectionSettings(const QString &connectionUuid, const QVariantMap &newSettings)
{
    QDBusObjectPath connectionPath = getConnectionPathByUuid(connectionUuid);
    if (connectionPath.path().isEmpty()) {
        emit errorOccurred("找不到指定的连接: " + connectionUuid);
        return false;
    }
    
    return updateConnectionSettings(connectionPath, newSettings);
}

void WifiManagerDBus::updateConnectionSettings()
{
    if (m_activeConnectionPath.isEmpty()) {
        m_ipv4Method = "auto";
        return;
    }

    // 获取活动连接的连接设置路径
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.NetworkManager.Connection.Active",
        m_bus
    );

    if (!activeInterface.isValid()) {
        m_ipv4Method = "auto";
        return;
    }

    // 获取连接设置路径
    QDBusObjectPath connectionPath = activeInterface.property("Connection").value<QDBusObjectPath>();
    if (connectionPath.path().isEmpty()) {
        m_ipv4Method = "auto";
        return;
    }

    // 获取连接设置
    QDBusMessage getSettingsMsg = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        "GetSettings"
    );

    QDBusReply<QVariantMap> reply = m_bus.call(getSettingsMsg);
    if (!reply.isValid()) {
        m_ipv4Method = "auto";
        return;
    }

    QVariantMap settings = reply.value();
    
    // 提取IPv4方法
    if (settings.contains("ipv4")) {
        QVariantMap ipv4Settings = settings["ipv4"].toMap();
        if (ipv4Settings.contains("method")) {
            m_ipv4Method = ipv4Settings["method"].toString();
        } else {
            m_ipv4Method = "auto";
        }
    } else {
        m_ipv4Method = "auto";
    }
}

QDBusObjectPath WifiManagerDBus::getConnectionPathByUuid(const QString &uuid) const 
{
    // 使用成员变量 m_settingsInterface
    if (!m_settingsInterface || !m_settingsInterface->isValid()) {
        qDebug() << "Settings接口无效";
        return QDBusObjectPath();
    }

    QDBusReply<QList<QDBusObjectPath>> reply = m_settingsInterface->call("ListConnections");
    if (!reply.isValid()) {
        return QDBusObjectPath();
    }

    QList<QDBusObjectPath> connections = reply.value();
    for (const QDBusObjectPath &connectionPath : connections) {
        QDBusInterface connectionInterface(
            "org.freedesktop.NetworkManager",
            connectionPath.path(),
            "org.freedesktop.NetworkManager.Settings.Connection",
            m_bus
        );

        QVariantMap settings = connectionInterface.property("Settings").toMap();
        if (settings.contains("connection")) {
            QVariantMap connectionSettings = settings["connection"].toMap();
            QString connectionUuid = connectionSettings["uuid"].toString();
            if (connectionUuid == uuid) {
                return connectionPath;
            }
        }
    }

    return QDBusObjectPath();
}

QString WifiManagerDBus::getConnectionUuidByPath(const QString &connectionPath)
{
    QDBusInterface connectionInterface(
        "org.freedesktop.NetworkManager",
        connectionPath,
        "org.freedesktop.NetworkManager.Settings.Connection",
        m_bus
    );

    QVariantMap settings = connectionInterface.property("Settings").toMap();
    if (settings.contains("connection")) {
        QVariantMap connectionSettings = settings["connection"].toMap();
        return connectionSettings["uuid"].toString();
    }

    return QString();
}

QVariantMap WifiManagerDBus::createIpv4Config(bool useDhcp, const QString &ip, 
                                             const QString &netmask, const QString &gateway, const QString &dns)
{
    QVariantMap ipv4Settings;
    
    if (useDhcp) {
        ipv4Settings["method"] = "auto";
    } else {
        ipv4Settings["method"] = "manual";
        
        if (!ip.isEmpty() && !netmask.isEmpty()) {
            // 正确的地址格式：数组的数组
            QVariantList addresses;
            QVariantList addressEntry;
            
            // 每个地址条目是 [地址, 前缀, 网关]
            QHostAddress ipAddr(ip);
            QHostAddress netmaskAddr(netmask);
            
            addressEntry << QVariant::fromValue(ipAddr.toIPv4Address())
                        << netmaskToPrefix(netmask)
                        << QVariant::fromValue(QHostAddress(gateway).toIPv4Address());
            addresses.append(QVariant(addressEntry));
            
            ipv4Settings["addresses"] = addresses;
        }
        
        if (!gateway.isEmpty()) {
            ipv4Settings["gateway"] = gateway;
        }
        
        if (!dns.isEmpty()) {
            QVariantList dnsList;
            if (dns.contains(',')) {
                QStringList dnsServers = dns.split(',', QString::SkipEmptyParts);
                for (const QString &dnsServer : dnsServers) {
                    dnsList.append(dnsServer.trimmed());
                }
            } else {
                dnsList.append(dns);
            }
            ipv4Settings["dns"] = dnsList;
        }
        
        ipv4Settings["ignore-auto-dns"] = !dns.isEmpty();
        ipv4Settings["never-default"] = false;
    }
    
    return ipv4Settings;
}

// 添加获取所有连接的方法
QList<ConnectionInfo> WifiManagerDBus::getConnections()
{
    QList<ConnectionInfo> connections;
    
    // 使用成员变量 m_settingsInterface
    if (!m_settingsInterface || !m_settingsInterface->isValid()) {
        qDebug() << "Settings接口无效";
        return connections;
    }

    QDBusReply<QList<QDBusObjectPath>> reply = m_settingsInterface->call("ListConnections");
    if (!reply.isValid()) {
        return connections;
    }

    QList<QDBusObjectPath> connectionPaths = reply.value();
    for (const QDBusObjectPath &connectionPath : connectionPaths) {
        ConnectionInfo info;
        info.path = connectionPath;
        
        QDBusInterface connectionInterface(
            "org.freedesktop.NetworkManager",
            connectionPath.path(),
            "org.freedesktop.NetworkManager.Settings.Connection",
            m_bus
        );

        QVariantMap settings = connectionInterface.property("Settings").toMap();
        if (settings.contains("connection")) {
            QVariantMap connectionSettings = settings["connection"].toMap();
            info.name = connectionSettings["id"].toString();
            info.uuid = connectionSettings["uuid"].toString();
            info.type = connectionSettings["type"].toString();
        }
        
        connections.append(info);
    }
    
    return connections;
}
 
QString WifiManagerDBus::findConnectionBySsid(const QString &ssid)
{
    // 使用成员变量 m_settingsInterface
    if (!m_settingsInterface || !m_settingsInterface->isValid()) {
        qDebug() << "Settings接口无效";
        return QString();
    }

    QDBusReply<QList<QDBusObjectPath>> reply = m_settingsInterface->call("ListConnections");
    if (!reply.isValid()) {
        qDebug() << "获取连接列表失败:" << reply.error().message();
        return QString();
    }

    QList<QDBusObjectPath> connections = reply.value();
    for (const QDBusObjectPath &connectionPath : connections) {
        QDBusInterface connectionInterface(
            "org.freedesktop.NetworkManager",
            connectionPath.path(),
            "org.freedesktop.NetworkManager.Settings.Connection",
            m_bus
        );

        // 获取连接设置
        QDBusMessage getSettingsMsg = QDBusMessage::createMethodCall(
            "org.freedesktop.NetworkManager",
            connectionPath.path(),
            "org.freedesktop.NetworkManager.Settings.Connection",
            "GetSettings"
        );

        QDBusReply<QVariantMap> settingsReply = m_bus.call(getSettingsMsg);
        if (!settingsReply.isValid()) {
            continue;
        }

        QVariantMap settings = settingsReply.value();
        
        // 检查无线设置
        if (settings.contains("802-11-wireless")) {
            QVariantMap wirelessSettings = settings["802-11-wireless"].toMap();
            if (wirelessSettings.contains("ssid")) {
                QByteArray ssidBytes = wirelessSettings["ssid"].toByteArray();
                QString connectionSsid = QString::fromUtf8(ssidBytes);
                
                if (connectionSsid == ssid) {
                    return connectionPath.path();
                }
            }
        }
    }

    return QString();
}

void WifiManagerDBus::onConnectionAdded(const QDBusObjectPath &connectionPath)
{
    qDebug() << "连接已添加:" << connectionPath.path();
    emit connectionAdded(connectionPath.path());
}

void WifiManagerDBus::onConnectionRemoved(const QDBusObjectPath &connectionPath)
{
    qDebug() << "连接已移除:" << connectionPath.path();
    emit connectionRemoved(connectionPath.path());
}

// 如果还有 onAccessPointAdded 和 onAccessPointRemoved 也需要实现
void WifiManagerDBus::onAccessPointAdded(const QDBusObjectPath &path)
{
    qDebug() << "接入点已添加:" << path.path();
    emit accessPointAdded(path);
}

void WifiManagerDBus::onAccessPointRemoved(const QDBusObjectPath &path)
{
    qDebug() << "接入点已移除:" << path.path();
    emit accessPointRemoved(path);
}


void WifiManagerDBus::updateIp4Config()
{
    // 重置缓存
    m_ipAddress.clear();
    m_netmask.clear();
    m_gateway.clear();
    // m_dnsList.clear();

    if (m_activeConnectionPath.isEmpty()) {
        qDebug() << "updateIp4Config: 无活动连接，使用系统信息";
        updateNetworkInfoFromSystem();
        return;
    }

    // 方法1: 从D-Bus IP4配置获取
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.NetworkManager.Connection.Active",
        m_bus
    );

    if (activeInterface.isValid()) {
        QDBusReply<QDBusObjectPath> ip4ConfigReply = activeInterface.call("Get", 
                                                                        "org.freedesktop.NetworkManager.Connection.Active", 
                                                                        "Ip4Config");
        if (ip4ConfigReply.isValid()) {
            QDBusObjectPath ip4ConfigPath = ip4ConfigReply.value();
            if (!ip4ConfigPath.path().isEmpty() && ip4ConfigPath.path() != "/") {
                qDebug() << "updateIp4Config: IP4配置路径:" << ip4ConfigPath.path();
                
                QDBusInterface ip4Interface(
                    "org.freedesktop.NetworkManager",
                    ip4ConfigPath.path(),
                    "org.freedesktop.NetworkManager.IP4Config",
                    m_bus
                );

                // 获取地址信息
                QDBusReply<QList<uint>> addressesReply = ip4Interface.call("Get", 
                                                                         "org.freedesktop.NetworkManager.IP4Config", 
                                                                         "Addresses");
                if (addressesReply.isValid()) {
                    QList<uint> addresses = addressesReply.value();
                    if (!addresses.isEmpty() && addresses.size() >= 3) {
                        // 转换IP地址 (大端序)
                        uint ip = addresses[0];
                        m_ipAddress = QString("%1.%2.%3.%4")
                                     .arg((ip >> 24) & 0xFF)
                                     .arg((ip >> 16) & 0xFF)
                                     .arg((ip >> 8) & 0xFF)
                                     .arg(ip & 0xFF);
                        
                        // 转换子网掩码前缀
                        uint prefix = addresses[1];
                        m_netmask = prefixToNetmask(prefix);
                        
                        qDebug() << "updateIp4Config: 从D-Bus获取IP:" << m_ipAddress << "掩码:" << m_netmask;
                    }
                }

                // 获取网关
                QDBusReply<QString> gatewayReply = ip4Interface.call("Get", 
                                                                   "org.freedesktop.NetworkManager.IP4Config", 
                                                                   "Gateway");
                if (gatewayReply.isValid()) {
                    m_gateway = gatewayReply.value();
                    qDebug() << "updateIp4Config: 从D-Bus获取网关:" << m_gateway;
                }
                
                if (!m_ipAddress.isEmpty() && !m_gateway.isEmpty()) {
                    return; // 成功从D-Bus获取，直接返回
                }
            }
        }
    }

    // 方法2: 使用系统命令作为备选
    // qDebug() << "updateIp4Config: D-Bus获取失败，使用系统信息";
    updateNetworkInfoFromSystem();
}

void WifiManagerDBus::updateNetworkInfoFromSystem()
{
    // 获取所有网络接口信息
    QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    
    for (const QNetworkInterface &interface : interfaces) {
        // 只关注无线接口
        if (interface.name().startsWith("wlan") || interface.name().startsWith("wl")) {
            QList<QNetworkAddressEntry> addresses = interface.addressEntries();
            
            for (const QNetworkAddressEntry &entry : addresses) {
                if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                    m_ipAddress = entry.ip().toString();
                    m_netmask = entry.netmask().toString();
                    break;
                }
            }
            
            // 获取网关（通过路由表）
            getGatewayFromRoute();
            break;
        }
    }
    
    // 如果上面没找到，尝试ip命令作为备选
    if (m_ipAddress.isEmpty()) {
        getNetworkInfoFromIpCommand();
    }
}

void WifiManagerDBus::getGatewayFromRoute()
{
    QProcess process;
    process.start("ip", {"route", "show", "default"});
    process.waitForFinished(3000);
    
    QString output = process.readAllStandardOutput();
    QStringList lines = output.split('\n', QString::SkipEmptyParts);
    
    for (const QString &line : lines) {
        if (line.contains("via") && (line.contains("wlan") || line.contains("wl"))) {
            QStringList parts = line.split(' ', QString::SkipEmptyParts);
            for (int i = 0; i < parts.size() - 1; ++i) {
                if (parts[i] == "via") {
                    m_gateway = parts[i + 1];
                    return;
                }
            }
        }
    }
}

void WifiManagerDBus::getNetworkInfoFromIpCommand()
{
    QProcess process;
    process.start("ip", {"-4", "-o", "addr", "show"});
    process.waitForFinished(3000);
    
    QString output = process.readAllStandardOutput();
    QStringList lines = output.split('\n', QString::SkipEmptyParts);
    
    for (const QString &line : lines) {
        if (line.contains("wlan") || line.contains("wl")) {
            // 示例: 3: wlan0    inet 192.168.1.100/24 brd 192.168.1.255 scope global wlan0
            QRegExp regex("inet (\\d+\\.\\d+\\.\\d+\\.\\d+)/(\\d+)");
            if (regex.indexIn(line) != -1) {
                m_ipAddress = regex.cap(1);
                int prefix = regex.cap(2).toInt();
                m_netmask = prefixToNetmask(prefix);
                break;
            }
        }
    }
}


// ✅ 获取 IP 地址（直接返回缓存）
QString WifiManagerDBus::getIpAddress() const
{
    return m_ipAddress;
}

// ✅ 获取子网掩码（直接返回缓存）
QString WifiManagerDBus::getNetmask() const
{
    return m_netmask;
}

// ✅ 获取网关（直接返回缓存）
QString WifiManagerDBus::getGateway() const
{
    return m_gateway;
}

// ✅ 是否使用 DHCP（直接返回缓存）
bool WifiManagerDBus::isUsingDhcp() const
{
    bool result = (m_ipv4Method == "auto");
    // qDebug() << "isUsingDhcp: m_ipv4Method =" << m_ipv4Method << ", 结果 =" << result;
    return result;
}

// set_taget_ip_address
void WifiManagerDBus::setTargetIpAddress(const QString &ip)
{
    m_targetIpAddress = ip;
}

// set_target_netmask
void WifiManagerDBus::setTargetNetmask(const QString &netmask)
{
    m_targetNetmask = netmask;
}

// set_target_gateway
void WifiManagerDBus::setTargetGateway(const QString &gateway)
{
    m_targetGateway = gateway;
}

// set_target_dns
void WifiManagerDBus::setTargetDns(const QString &dns)
{
    // m_targetDns = dns;
}

// set_target_use_dhcp
void WifiManagerDBus::setTargetUseDhcp(const QString &useDhcp)
{
    m_targetIpv4Method = useDhcp;
}
void WifiManagerDBus::getTargetUseDhcp(QString &useDhcp) const
{
    useDhcp = m_targetIpv4Method;
}

void WifiManagerDBus::getTargetNetworkConfig(QString &ip, QString &netmask, QString &gateway, QString &useDhcp) const
{
    ip = m_targetIpAddress;
    netmask = m_targetNetmask;
    gateway = m_targetGateway;
    // dns = m_targetDns;
    useDhcp = m_targetIpv4Method;
}
void WifiManagerDBus::setTargetNetworkConfig(const QString &ip, const QString &netmask, const QString &gateway, const QString &useDhcp)
{
    m_targetIpAddress = ip;
    m_targetNetmask = netmask;
    m_targetGateway = gateway;
    // m_targetDns = dns;
    m_targetIpv4Method = useDhcp;
}
void WifiManagerDBus::clearTargetNetworkConfig()
{
    m_targetIpAddress.clear();
    m_targetNetmask.clear();
    m_targetGateway.clear();
    // m_targetDns.clear();
    m_targetIpv4Method = "auto";
}

bool WifiManagerDBus::isTargetUsingDhcp() const
{
    return m_targetIpv4Method == "auto";
}

int WifiManagerDBus::netmaskToPrefix(const QString &netmask)
{
    QHostAddress address(netmask);
    if (address.isNull()) {
        return 24; // 默认24位掩码
    }
    
    quint32 ipv4 = address.toIPv4Address();
    int prefix = 0;
    for (int i = 31; i >= 0; i--) {
        if (ipv4 & (1 << i)) {
            prefix++;
        } else {
            break;
        }
    }
    return prefix;
}

QString WifiManagerDBus::prefixToNetmask(uint prefix)
{
    if (prefix == 0) return "0.0.0.0";
    if (prefix > 32) prefix = 32;

    quint32 mask = 0xFFFFFFFF << (32 - prefix);
    QHostAddress addr;
    addr.setAddress(mask);
    return addr.toString();
}
void WifiManagerDBus::refreshAllInfo()
{
    // qDebug() << "强制刷新所有网络信息";
    onActiveConnectionChanged();  // 触发主动连接变更检查
    updateIp4Config();            // 强制更新IP配置

    // qDebug() << "无线设备路径:" << m_wifiDevicePath;
    if (!m_wifiDevicePath.isEmpty()) {
        QString signalStrength = getSignalStrength();
        // qDebug() << "当前信号强度:" << signalStrength;
    }
}

QString WifiManagerDBus::getCurrentSsid()
{
    // qDebug() << "getCurrentSsid: 开始获取当前SSID";
    
    // 方法1: 直接从活动连接获取ID（最简单直接的方法）
    if (!m_activeConnectionPath.isEmpty()) {
        QString ssid = getSsidFromActiveConnection(m_activeConnectionPath);
        if (!ssid.isEmpty()) {
            return ssid;
        }
    }
    
    // 方法2: 从主连接获取
    QString ssid = getSsidFromPrimaryConnection();
    if (!ssid.isEmpty()) {
        return ssid;
    }
    
    // 方法3: 从连接设置中查找
    return getSsidFromConnectionSettings();
}

// 统一的从活动连接获取SSID的方法
QString WifiManagerDBus::getSsidFromActiveConnection(const QString &connectionPath)
{
    if (connectionPath.isEmpty()) {
        return "";
    }
    
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        connectionPath,
        "org.freedesktop.DBus.Properties",
        m_bus
    );
    
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath,
        "org.freedesktop.DBus.Properties",
        "Get"
    );
    message << "org.freedesktop.NetworkManager.Connection.Active" << "Id";
    
    QDBusReply<QDBusVariant> reply = m_bus.call(message);
    if (reply.isValid()) {
        QString ssid = reply.value().variant().toString();
        if (!ssid.isEmpty() && ssid != "Wired connection") {
            // qDebug() << "getSsidFromActiveConnection: 获取到SSID:" << ssid;
            return ssid;
        }
    }
    
    return "";
}

// 从主连接获取SSID
QString WifiManagerDBus::getSsidFromPrimaryConnection()
{
    if (!m_nmInterface || !m_nmInterface->isValid()) {
        return "";
    }

    QDBusReply<QDBusObjectPath> primaryReply = m_nmInterface->call("Get", 
                                                                 "org.freedesktop.NetworkManager", 
                                                                 "PrimaryConnection");
    if (!primaryReply.isValid()) {
        return "";
    }

    QDBusObjectPath primaryPath = primaryReply.value();
    if (primaryPath.path().isEmpty() || primaryPath.path() == "/") {
        return "";
    }

    return getSsidFromActiveConnection(primaryPath.path());
}

// 从连接设置中获取SSID
QString WifiManagerDBus::getSsidFromConnectionSettings()
{
    // qDebug() << "getSsidFromConnectionSettings: 从连接设置中查找SSID";
    
    // 如果有活动连接，优先使用活动连接的设置路径
    if (!m_activeConnectionPath.isEmpty()) {
        QDBusInterface activeInterface(
            "org.freedesktop.NetworkManager",
            m_activeConnectionPath,
            "org.freedesktop.DBus.Properties",
            m_bus
        );
        
        if (activeInterface.isValid()) {
            QDBusMessage message = QDBusMessage::createMethodCall(
                "org.freedesktop.NetworkManager",
                m_activeConnectionPath,
                "org.freedesktop.DBus.Properties",
                "Get"
            );
            message << "org.freedesktop.NetworkManager.Connection.Active" << "Connection";
            
            QDBusReply<QDBusVariant> reply = m_bus.call(message);
            if (reply.isValid()) {
                QDBusObjectPath connectionPath = reply.value().variant().value<QDBusObjectPath>();
                QString ssid = getSsidFromConnectionSettingsPath(connectionPath.path());
                if (!ssid.isEmpty()) {
                    return ssid;
                }
            }
        }
    }
    
    // 遍历所有连接设置 - 使用成员变量 m_settingsInterface
    if (!m_settingsInterface || !m_settingsInterface->isValid()) {
        qDebug() << "Settings接口无效";
        return "";
    }
    
    QDBusReply<QList<QDBusObjectPath>> connectionsReply = m_settingsInterface->call("ListConnections");
    if (!connectionsReply.isValid()) {
        return "";
    }
    
    QList<QDBusObjectPath> connections = connectionsReply.value();
    qDebug() << "getSsidFromConnectionSettings: 找到" << connections.size() << "个连接设置";
    
    for (const QDBusObjectPath &connectionPath : connections) {
        QString ssid = getSsidFromConnectionSettingsPath(connectionPath.path());
        if (!ssid.isEmpty()) {
            qDebug() << "getSsidFromConnectionSettings: 找到SSID:" << ssid;
            return ssid;
        }
    }
    
    return "";
}

// 从具体连接设置路径获取SSID
QString WifiManagerDBus::getSsidFromConnectionSettingsPath(const QString &settingsPath)
{
    if (settingsPath.isEmpty()) {
        return "";
    }
    
    QDBusInterface settingsInterface("org.freedesktop.NetworkManager", 
                                   settingsPath,
                                   "org.freedesktop.NetworkManager.Settings.Connection",
                                   m_bus);
    
    if (!settingsInterface.isValid()) {
        return "";
    }

    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        settingsPath,
        "org.freedesktop.NetworkManager.Settings.Connection",
        "GetSettings"
    );
    
    QDBusReply<QDBusVariant> reply = m_bus.call(message);
    if (!reply.isValid()) {
        return "";
    }

    // 正确处理 a{sa{sv}} 数据结构
    QDBusArgument dbusArg = reply.value().variant().value<QDBusArgument>();
    QVariantMap settings;
    dbusArg >> settings;
    
    // 查找802-11-wireless设置
    if (settings.contains("802-11-wireless")) {
        QVariant wirelessVariant = settings["802-11-wireless"];
        QDBusArgument wirelessArg = wirelessVariant.value<QDBusArgument>();
        QVariantMap wirelessSettings;
        wirelessArg >> wirelessSettings;
        
        if (wirelessSettings.contains("ssid")) {
            QVariant ssidVariant = wirelessSettings["ssid"];
            
            // 处理字节数组类型的SSID
            if (ssidVariant.type() == QVariant::ByteArray) {
                QByteArray ssidData = ssidVariant.toByteArray();
                return QString::fromUtf8(ssidData);
            }
            // 处理列表类型的SSID（字节列表）
            else if (ssidVariant.type() == QVariant::List) {
                QVariantList ssidList = ssidVariant.toList();
                QByteArray ssidData;
                for (const QVariant &byteVar : ssidList) {
                    if (byteVar.canConvert<int>()) {
                        ssidData.append(static_cast<char>(byteVar.toInt()));
                    }
                }
                return QString::fromUtf8(ssidData);
            }
            // 直接字符串
            else {
                return ssidVariant.toString();
            }
        }
    }
    
    return "";
}

QString WifiManagerDBus::getSignalStrength()
{
    // qDebug() << "getSignalStrength: 开始获取信号强度";
    
    // 确保有无线设备路径
    if (m_wifiDevicePath.isEmpty()) {
        // qDebug() << "getSignalStrength: 无线设备路径为空，尝试重新获取设备";
        if (!getWifiDevice()) {
            qDebug() << "getSignalStrength: 无法获取无线设备";
            return "未知";
        }
    }
    
    if (m_wifiDevicePath.isEmpty()) {
        qDebug() << "getSignalStrength: 无线设备路径仍然为空";
        return "未知";
    }
    
    // qDebug() << "getSignalStrength: 使用无线设备路径:" << m_wifiDevicePath;

    // 方法1: 使用 D-Bus Properties 接口获取活动接入点
    QDBusInterface deviceInterface(
        "org.freedesktop.NetworkManager",
        m_wifiDevicePath,
        "org.freedesktop.DBus.Properties",
        m_bus
    );
    
    if (!deviceInterface.isValid()) {
        qDebug() << "getSignalStrength: 设备Properties接口无效";
        return "未知";
    }

    // 获取活动接入点
    QDBusMessage apMessage = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        m_wifiDevicePath,
        "org.freedesktop.DBus.Properties",
        "Get"
    );
    apMessage << "org.freedesktop.NetworkManager.Device.Wireless" << "ActiveAccessPoint";
    
    QDBusReply<QDBusVariant> apReply = m_bus.call(apMessage);
    if (!apReply.isValid()) {
        qDebug() << "getSignalStrength: 获取活动接入点失败:" << apReply.error().message();
        return "未知";
    }

    QDBusObjectPath activeApPath = apReply.value().variant().value<QDBusObjectPath>();
    if (activeApPath.path().isEmpty() || activeApPath.path() == "/") {
        qDebug() << "getSignalStrength: 无活动接入点";
        return "无连接";
    }

    // qDebug() << "getSignalStrength: 活动接入点路径:" << activeApPath.path();
    
    // 获取信号强度
    QDBusMessage strengthMessage = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        activeApPath.path(),
        "org.freedesktop.DBus.Properties",
        "Get"
    );
    strengthMessage << "org.freedesktop.NetworkManager.AccessPoint" << "Strength";
    
    QDBusReply<QDBusVariant> strengthReply = m_bus.call(strengthMessage);
    if (!strengthReply.isValid()) {
        qDebug() << "getSignalStrength: 获取信号强度失败:" << strengthReply.error().message();
        
        // 方法2: 尝试直接使用接入点接口
        return getSignalStrengthFromAccessPoint(activeApPath.path());
    }

    int strength = strengthReply.value().variant().toInt();
    // qDebug() << "getSignalStrength: 原始信号强度:" << strength;
    
    return formatSignalStrength(strength);
}

// 备用方法：直接使用接入点接口获取信号强度
QString WifiManagerDBus::getSignalStrengthFromAccessPoint(const QString &apPath)
{
    qDebug() << "getSignalStrengthFromAccessPoint: 使用备用方法获取信号强度，路径:" << apPath;
    
    QDBusInterface apInterface(
        "org.freedesktop.NetworkManager",
        apPath,
        "org.freedesktop.NetworkManager.AccessPoint",
        m_bus
    );
    
    if (!apInterface.isValid()) {
        qDebug() << "getSignalStrengthFromAccessPoint: 接入点接口无效";
        return "未知";
    }
    
    // 直接获取属性
    QVariant strengthVariant = apInterface.property("Strength");
    if (!strengthVariant.isValid()) {
        qDebug() << "getSignalStrengthFromAccessPoint: 无法获取Strength属性";
        return "未知";
    }
    
    int strength = strengthVariant.toInt();
    // qDebug() << "getSignalStrengthFromAccessPoint: 原始信号强度:" << strength;
    
    return formatSignalStrength(strength);
}

// 信号强度格式化
QString WifiManagerDBus::formatSignalStrength(int strength)
{
    if (strength <= 0) {
        return "无信号";
    }
    
    QString strengthText;
    if (strength >= 80) {
        strengthText = "极好(" + QString::number(strength) + "%)";
    } else if (strength >= 60) {
        strengthText = "良好(" + QString::number(strength) + "%)";
    } else if (strength >= 40) {
        strengthText = "一般(" + QString::number(strength) + "%)";
    } else if (strength >= 20) {
        strengthText = "较差(" + QString::number(strength) + "%)";
    } else {
        strengthText = "极差(" + QString::number(strength) + "%)";
    }
    
    // qDebug() << "formatSignalStrength: 信号强度:" << strengthText;
    return strengthText;
}

QString WifiManagerDBus::getMacAddress()
{
    // qDebug() << "getMacAddress: 开始获取MAC地址";
    
    // 方法1: 从无线设备接口获取
    if (m_wirelessInterface && m_wirelessInterface->isValid()) {
        QDBusReply<QString> macReply = m_wirelessInterface->call("Get", 
                                                              "org.freedesktop.NetworkManager.Device", 
                                                              "HwAddress");
        if (macReply.isValid()) {
            QString mac = macReply.value();
            if (!mac.isEmpty()) {
                qDebug() << "getMacAddress: 从设备接口获取MAC:" << mac;
                return mac;
            }
        }
    }
    
    // 方法2: 从设备路径获取
    if (!m_wifiDevicePath.isEmpty()) {
        QDBusInterface deviceInterface(
            "org.freedesktop.NetworkManager",
            m_wifiDevicePath,
            "org.freedesktop.NetworkManager.Device",
            m_bus
        );
        
        if (deviceInterface.isValid()) {
            QString mac = deviceInterface.property("HwAddress").toString();
            if (!mac.isEmpty()) {
                qDebug() << "getMacAddress: 从设备路径获取MAC:" << mac;
                return mac;
            }
        }
    }
    
    // 方法3: 使用系统网络接口
    QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &interface : interfaces) {
        // 查找无线网卡
        if (interface.name().startsWith("wlan") || 
            interface.name().startsWith("wl") || 
            interface.type() == QNetworkInterface::Wifi) {
            
            QString mac = interface.hardwareAddress();
            if (!mac.isEmpty() && mac != "00:00:00:00:00:00") {
                // qDebug() << "getMacAddress: 从系统接口找到无线网卡:" << interface.name() << "MAC:" << mac;
                return mac;
            }
        }
    }
    
    // 方法4: 备选方案：使用ip命令获取
    QProcess process;
    process.start("ip", {"link", "show"});
    process.waitForFinished(3000);
    QString output = process.readAllStandardOutput();
    
    QStringList lines = output.split('\n');
    for (const QString &line : lines) {
        if (line.contains("wlan") || line.contains("wl")) {
            QRegExp macRegex("([0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2})");
            if (macRegex.indexIn(line) != -1) {
                QString mac = macRegex.cap(1);
                qDebug() << "getMacAddress: 通过ip命令找到MAC:" << mac;
                return mac;
            }
        }
    }
    
    // qDebug() << "getMacAddress: 未找到MAC地址";
    return "";
}

// void errorOccurred(const QString &errorMessage)
// {
//     qDebug() << "错误:" << errorMessage;
//     // emit errorOccurred(errorMessage);
// }
void WifiManagerDBus::debugDeviceInterface()
{
    qDebug() << "=== 设备接口调试信息 ===";
    
    if (m_wirelessInterface && m_wirelessInterface->isValid()) {
        qDebug() << "✅ 设备接口有效";
        qDebug() << "接口路径:" << m_wirelessInterface->path();
        qDebug() << "接口名:" << m_wirelessInterface->interface();
        qDebug() << "服务:" << m_wirelessInterface->service();
        
        // 检查设备基本信息
        uint state = m_wirelessInterface->property("State").toUInt();
        qDebug() << "设备状态:" << state << getDeviceStateString(state);
        
        QString interfaceName = m_wirelessInterface->property("Interface").toString();
        qDebug() << "网络接口名:" << interfaceName;
        
        // 检查设备类型
        uint deviceType = m_wirelessInterface->property("DeviceType").toUInt();
        qDebug() << "设备类型:" << deviceType << getDeviceTypeString(deviceType);
        
    } else {
        qDebug() << "❌ 设备接口无效或未初始化";
        qDebug() << "设备路径:" << m_wifiDevicePath;
    }

    // 使用DBus内省来获取所有可用方法
    // debugIntrospectMethods();
    
    // 检查活动连接状态
    debugActiveConnectionInfo();
    
    qDebug() << "=========================";
}

void WifiManagerDBus::debugIntrospectMethods()
{
    qDebug() << "--- 内省分析 ---";
    
    QString devicePath = m_wifiDevicePath;
    if (devicePath.isEmpty()) {
        qDebug() << "设备路径为空，无法进行内省";
        return;
    }

    // 内省 Device 接口
    QDBusInterface deviceIntrospect(
        "org.freedesktop.NetworkManager",
        devicePath,
        "org.freedesktop.DBus.Introspectable",
        m_bus
    );
    
    if (deviceIntrospect.isValid()) {
        QDBusReply<QString> reply = deviceIntrospect.call("Introspect");
        if (reply.isValid()) {
            QString xmlData = reply.value();
            parseIntrospectionXml(xmlData, "Device接口");
        } else {
            qDebug() << "Device接口内省失败:" << reply.error().message();
        }
    }

    // 内省 Device.Wireless 接口
    QDBusInterface wirelessIntrospect(
        "org.freedesktop.NetworkManager",
        devicePath,
        "org.freedesktop.DBus.Introspectable",
        m_bus
    );
    
    if (wirelessIntrospect.isValid()) {
        QDBusReply<QString> reply = wirelessIntrospect.call("Introspect");
        if (reply.isValid()) {
            QString xmlData = reply.value();
            parseIntrospectionXml(xmlData, "Wireless接口");
        } else {
            qDebug() << "Wireless接口内省失败:" << reply.error().message();
        }
    }
}

void WifiManagerDBus::parseIntrospectionXml(const QString &xmlData, const QString &interfaceName)
{
    qDebug() << "分析" << interfaceName << "的可用方法:";
    
    // 简单解析XML查找方法
    QXmlStreamReader xml(xmlData);
    
    while (!xml.atEnd()) {
        xml.readNext();
        
        if (xml.isStartElement() && xml.name() == "method") {
            QString methodName = xml.attributes().value("name").toString();
            qDebug() << "  📌 方法:" << methodName;
            
            // 读取参数信息
            while (!(xml.isEndElement() && xml.name() == "method")) {
                xml.readNext();
                if (xml.isStartElement() && xml.name() == "arg") {
                    QString direction = xml.attributes().value("direction").toString();
                    QString type = xml.attributes().value("type").toString();
                    QString argName = xml.attributes().value("name").toString();
                    
                    if (direction == "in") {
                        qDebug() << "     输入参数:" << argName << "类型:" << type;
                    } else if (direction == "out") {
                        qDebug() << "     输出参数:" << argName << "类型:" << type;
                    }
                }
            }
        }
    }
    
    if (xml.hasError()) {
        qDebug() << "XML解析错误:" << xml.errorString();
    }
}

void WifiManagerDBus::debugActiveConnectionInfo()
{
    qDebug() << "--- 活动连接信息 ---";
    
    if (m_activeConnectionPath.isEmpty()) {
        qDebug() << "无活动连接";
        return;
    }
    
    qDebug() << "活动连接路径:" << m_activeConnectionPath;
    
    // 内省活动连接接口
    QDBusInterface activeIntrospect(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.DBus.Introspectable",
        m_bus
    );
    
    if (activeIntrospect.isValid()) {
        QDBusReply<QString> reply = activeIntrospect.call("Introspect");
        if (reply.isValid()) {
            QString xmlData = reply.value();
            parseIntrospectionXml(xmlData, "ActiveConnection接口");
        }
    }
    
    // 检查活动连接的属性
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.NetworkManager.Connection.Active",
        m_bus
    );
    
    if (activeInterface.isValid()) {
        QString connectionId = activeInterface.property("Id").toString();
        QString connectionUuid = activeInterface.property("Uuid").toString();
        uint connectionState = activeInterface.property("State").toUInt();
        QString connectionType = activeInterface.property("Type").toString();
        
        qDebug() << "连接名称:" << connectionId;
        qDebug() << "UUID:" << connectionUuid;
        qDebug() << "状态:" << connectionState << getConnectionStateString(connectionState);
        qDebug() << "类型:" << connectionType;
        
        // 检查是否有Disconnect方法
        QDBusMessage checkMethod = QDBusMessage::createMethodCall(
            "org.freedesktop.NetworkManager",
            m_activeConnectionPath,
            "org.freedesktop.DBus.Introspectable",
            "Introspect"
        );
        
        QDBusReply<QString> methodReply = m_bus.call(checkMethod);
        if (methodReply.isValid() && methodReply.value().contains("method name=\"Disconnect\"")) {
            qDebug() << "✅ ActiveConnection接口包含Disconnect方法";
        } else {
            qDebug() << "❌ ActiveConnection接口不包含Disconnect方法";
        }
    }
}

// 辅助方法：设备状态转字符串
QString WifiManagerDBus::getDeviceStateString(uint state)
{
    switch (state) {
        case 0: return "未知";
        case 10: return "未管理";
        case 20: return "不可用";
        case 30: return "断开连接";
        case 40: return "准备中";
        case 50: return "需要认证";
        case 60: return "配置中";
        case 70: return "已连接";
        case 80: return "断开中";
        case 90: return "失败";
        case 100: return "需要更多信息";
        default: return QString("未知状态(%1)").arg(state);
    }
}

// 辅助方法：设备类型转字符串
QString WifiManagerDBus::getDeviceTypeString(uint type)
{
    switch (type) {
        case 1: return "以太网";
        case 2: return "WiFi";
        case 5: return "蓝牙";
        case 6: return "OLPC";
        case 7: return "WiMAX";
        case 8: return "调制解调器";
        case 9: return "InfiniBand";
        case 10: return "Bond";
        case 11: return "VLAN";
        case 12: return "ADSL";
        case 13: return "Bridge";
        case 14: return "Generic";
        case 15: return "Team";
        case 16: return "TUN";
        case 17: return "IPTunnel";
        case 18: return "MACVLAN";
        case 19: return "VXLAN";
        case 20: return "Veth";
        default: return QString("未知类型(%1)").arg(type);
    }
}

// 辅助方法：连接状态转字符串
QString WifiManagerDBus::getConnectionStateString(uint state)
{
    switch (state) {
        case 0: return "未知";
        case 1: return "激活中";
        case 2: return "已激活";
        case 3: return "取消激活中";
        case 4: return "未连接";
        default: return QString("未知状态(%1)").arg(state);
    }
}

void WifiManagerDBus::debugConnectionSettings()
{
    // 使用正确的类型签名
    QDBusInterface settingsInterface("org.freedesktop.NetworkManager", 
                                    "/org/freedesktop/NetworkManager/Settings/3",
                                    "org.freedesktop.NetworkManager.Settings.Connection",
                                    m_bus);
    
    // 手动调用并指定正确的返回类型
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager/Settings/3",
        "org.freedesktop.NetworkManager.Settings.Connection",
        "GetSettings"
    );
    QDBusMessage reply = QDBusConnection::systemBus().call(message);

    if (reply.type() == QDBusMessage::ReplyMessage) {
        if (!reply.arguments().isEmpty()) {
            // 手动解析 a{sa{sv}} 类型
            const QDBusArgument &dbusArg = reply.arguments().at(0).value<QDBusArgument>();
            QMap<QString, QVariantMap> settings;
            dbusArg >> settings;
            
            qDebug() << "=== 现有连接设置结构 ===";
            for (auto it = settings.constBegin(); it != settings.constEnd(); ++it) {
                qDebug() << "Section:" << it.key();
                const QVariantMap &section = it.value();
                for (auto innerIt = section.constBegin(); innerIt != section.constEnd(); ++innerIt) {
                    qDebug() << "  " << innerIt.key() << ":" << innerIt.value() << "Type:" << innerIt.value().typeName();
                }
            }
            qDebug() << "========================";
            
            // 保存这个结构用于后续创建新连接
            // m_templateSettings = settings;
            
        } else {
            qDebug() << "获取设置失败: 空回复";
        }
    } else {
        qDebug() << "获取设置失败:" << reply.errorMessage();
    }
}
void WifiManagerDBus::debugConnectionSettings(const QVariantMap &settings)
{
    qDebug() << "=== 详细设置结构分析 ===";
    for (auto it = settings.constBegin(); it != settings.constEnd(); ++it) {
        qDebug() << "Key:" << it.key() << "Type:" << it.value().typeName();
        if (it.value().canConvert<QVariantMap>()) {
            QVariantMap innerMap = it.value().toMap();
            qDebug() << "  Inner map with" << innerMap.size() << "items";
            for (auto innerIt = innerMap.constBegin(); innerIt != innerMap.constEnd(); ++innerIt) {
                qDebug() << "    " << innerIt.key() << ":" << innerIt.value() << "Type:" << innerIt.value().typeName();
            }
        }
    }
    qDebug() << "========================";
}