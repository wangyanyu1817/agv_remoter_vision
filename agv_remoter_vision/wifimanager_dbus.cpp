#include "wifimanager_dbus.h"
#include <QDBusMessage>
#include <QDBusReply>
#include <QDebug>
#include <QNetworkInterface>
#include <QDBusArgument>
#include <QProcess>



WifiManagerDBus::WifiManagerDBus(QObject *parent)
    : QObject(parent)
    , m_bus(QDBusConnection::systemBus())
    , m_nmInterface(nullptr)
    , m_settingsInterface(nullptr)
    , m_deviceInterface(nullptr)
{
    m_bus = QDBusConnection::systemBus();
}

WifiManagerDBus::~WifiManagerDBus()
{
    delete m_nmInterface;
    delete m_settingsInterface;
    delete m_deviceInterface;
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
    for (const QDBusObjectPath &devicePath : devices) {
        QDBusInterface deviceInterface(
            "org.freedesktop.NetworkManager",
            devicePath.path(),
            "org.freedesktop.NetworkManager.Device",
            m_bus
        );

        int deviceType = deviceInterface.property("DeviceType").toInt();
        if (deviceType == 2) { // NM_DEVICE_TYPE_WIFI
            m_wifiDevicePath = devicePath.path();
            
            // 创建设备接口
            m_deviceInterface = new QDBusInterface(
                "org.freedesktop.NetworkManager",
                m_wifiDevicePath,
                "org.freedesktop.NetworkManager.Device.Wireless",
                m_bus,
                this
            );
            
            // 连接设备信号
            connect(m_deviceInterface, SIGNAL(AccessPointAdded(QDBusObjectPath)),
                    this, SLOT(onAccessPointAdded(QDBusObjectPath)));
            connect(m_deviceInterface, SIGNAL(AccessPointRemoved(QDBusObjectPath)),
                    this, SLOT(onAccessPointRemoved(QDBusObjectPath)));
            
            return true;
        }
    }

    return false;
}

QList<AccessPoint> WifiManagerDBus::getAccessPoints()
{
    QList<AccessPoint> accessPoints;

    if (!m_deviceInterface || !m_deviceInterface->isValid()) {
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
    if (!m_deviceInterface || !m_deviceInterface->isValid()) {
        return false;
    }

    QDBusPendingCall call = m_deviceInterface->asyncCall("RequestScan", QVariantMap());
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    
    connect(watcher, &QDBusPendingCallWatcher::finished, this, &WifiManagerDBus::onScanFinished);
    
    return true;
}

bool WifiManagerDBus::connectToWifi(const QString &ssid, const QString &password)
{
    if (ssid.isEmpty()) {
        emit errorOccurred("SSID不能为空");
        return false;
    }

    // 查找是否已存在该连接
    QString existingConnection = findConnectionBySsid(ssid);
    QDBusObjectPath connectionPath;

    if (!existingConnection.isEmpty()) {
        // 使用现有连接
        connectionPath = QDBusObjectPath(existingConnection);
    } else {
        // 创建新连接
        connectionPath = createNewConnection(ssid, password);
        if (connectionPath.path().isEmpty()) {
            emit errorOccurred("创建连接失败");
            return false;
        }
    }

    // 激活连接
    QDBusObjectPath devicePath(m_wifiDevicePath);
    return activateConnection(connectionPath, devicePath);
}

QDBusObjectPath WifiManagerDBus::createNewConnection(const QString &ssid, const QString &password)
{
    QVariantMap connectionSettings = createWifiSettings(ssid, password);
    
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager/Settings",
        "org.freedesktop.NetworkManager.Settings",
        "AddConnection"
    );
    
    message << QVariant::fromValue(connectionSettings);
    
    QDBusReply<QDBusObjectPath> reply = m_bus.call(message);
    if (!reply.isValid()) {
        qDebug() << "创建连接失败:" << reply.error().message();
        return QDBusObjectPath();
    }
    
    return reply.value();
}

QVariantMap WifiManagerDBus::createWifiSettings(const QString &ssid, const QString &password)
{
    QVariantMap connection;
    connection["id"] = QString("QtWifi-%1").arg(ssid);
    connection["uuid"] = QUuid::createUuid().toString().remove('{').remove('}');
    connection["type"] = "802-11-wireless";
    
    // 无线设置
    QVariantMap wirelessSettings;
    wirelessSettings["ssid"] = QByteArray(ssid.toUtf8());
    wirelessSettings["mode"] = "infrastructure";
    
    QVariantMap securitySettings;
    if (!password.isEmpty()) {
        securitySettings["key-mgmt"] = "wpa-psk";
        securitySettings["psk"] = password;
    } else {
        securitySettings["key-mgmt"] = "none";
    }
    
    // IPV4设置 (默认DHCP)
    QVariantMap ipv4Settings = createIpv4Config(true);
    
    // 组装连接设置
    QVariantMap settings;
    settings["connection"] = connection;
    settings["802-11-wireless"] = wirelessSettings;
    settings["802-11-wireless-security"] = securitySettings;
    settings["ipv4"] = ipv4Settings;
    settings["ipv6"] = QVariantMap({{"method", "ignore"}});
    
    return settings;
}



bool WifiManagerDBus::activateConnection(const QDBusObjectPath &connectionPath, const QDBusObjectPath &devicePath)
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.NetworkManager",
        "ActivateConnection"
    );
    
    message << QVariant::fromValue(connectionPath)
            << QVariant::fromValue(devicePath)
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
    // 创建 NetworkManager D-Bus 接口
    QDBusInterface nmInterface(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.NetworkManager",
        m_bus
    );

    // 检查接口是否有效
    if (!nmInterface.isValid()) {
        qDebug() << "onActiveConnectionChanged: NetworkManager D-Bus 接口无效 -"
                 << nmInterface.lastError().message();
        m_activeConnectionPath = "";
        Q_EMIT connectionStateChanged("disconnected");
        return;
    }

    // 获取 ActiveConnections 属性
    QVariant variant = nmInterface.property("ActiveConnections");

    // 检查属性是否有效
    if (!variant.isValid()) {
        qDebug() << "onActiveConnectionChanged: 获取 ActiveConnections 失败 -"
                 << nmInterface.lastError().message();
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
        qDebug() << "onActiveConnectionChanged: 活动连接路径更新为" << m_activeConnectionPath;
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

void WifiManagerDBus::updateConnectionSettings()
{
    if (m_activeConnectionPath.isEmpty()) {
        m_ipv4Method = "";
        return;
    }

    // 获取活动连接的UUID
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.NetworkManager.Connection.Active",
        m_bus
    );

    if (!activeInterface.isValid()) {
        return;
    }

    QDBusObjectPath connectionPath = activeInterface.property("Connection").value<QDBusObjectPath>();
    QString connectionUuid = getConnectionUuidByPath(connectionPath.path());
    
    if (connectionUuid.isEmpty()) {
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
        return;
    }

    QVariantMap settings = reply.value();
    
    // 提取IPv4方法
    if (settings.contains("ipv4")) {
        QVariantMap ipv4Settings = settings["ipv4"].toMap();
        m_ipv4Method = ipv4Settings["method"].toString();
    } else {
        m_ipv4Method = "auto"; // 默认
    }
}

bool WifiManagerDBus::updateConnectionSettings(const QString &connectionUuid, const QVariantMap &newSettings)
{
    QDBusObjectPath connectionPath = getConnectionPathByUuid(connectionUuid);
    if (connectionPath.path().isEmpty()) {
        return false;
    }

    // 更新连接设置
    QDBusMessage updateMsg = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        "Update"
    );

    updateMsg << QVariant::fromValue(newSettings);

    QDBusReply<void> updateReply = m_bus.call(updateMsg);
    if (!updateReply.isValid()) {
        qDebug() << "更新连接设置失败:" << updateReply.error().message();
        emit errorOccurred("更新连接设置失败: " + updateReply.error().message());
        return false;
    }

    // 重新激活连接使新设置生效
    QDBusObjectPath devicePath(m_wifiDevicePath);
    return activateConnection(connectionPath, devicePath);
}

QDBusObjectPath WifiManagerDBus::getConnectionPathByUuid(const QString &uuid) const 
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager/Settings",
        "org.freedesktop.NetworkManager.Settings",
        "ListConnections"
    );

    QDBusReply<QList<QDBusObjectPath>> reply = m_bus.call(message);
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
        // 清除手动设置的地址
        ipv4Settings["addresses"] = QVariantList();
        ipv4Settings["gateway"] = "";
    } else {
        ipv4Settings["method"] = "manual";
        
        if (!ip.isEmpty() && !netmask.isEmpty()) {
            QVariantList addresses;
            QVariantMap address;
            address["address"] = ip;
            address["prefix"] = netmaskToPrefix(netmask);
            addresses.append(address);
            
            ipv4Settings["addresses"] = addresses;
        }
        
        if (!gateway.isEmpty()) {
            ipv4Settings["gateway"] = gateway;
        }
        
        if (!dns.isEmpty()) {
            QStringList dnsList;
            if (dns.contains(',')) {
                dnsList = dns.split(',', QString::SkipEmptyParts);  // 修改这里
            } else {
                dnsList.append(dns);
            }
            ipv4Settings["dns"] = dnsList;
        }
        
        // 设置可能需要的其他参数
        ipv4Settings["ignore-auto-dns"] = true;
        ipv4Settings["never-default"] = false;
    }
    
    return ipv4Settings;
}

// 添加获取所有连接的方法
QList<ConnectionInfo> WifiManagerDBus::getConnections()
{
    QList<ConnectionInfo> connections;
    
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager/Settings",
        "org.freedesktop.NetworkManager.Settings",
        "ListConnections"
    );

    QDBusReply<QList<QDBusObjectPath>> reply = m_bus.call(message);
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
    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager/Settings",
        "org.freedesktop.NetworkManager.Settings",
        "ListConnections"
    );

    QDBusReply<QList<QDBusObjectPath>> reply = m_bus.call(message);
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
QString WifiManagerDBus::getCurrentSsid() const
{
    if (m_activeConnectionPath.isEmpty()) {
        qDebug() << "getCurrentSsid: 无活动连接路径";
        return "";
    }

    // 直接通过活动连接获取连接信息
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.NetworkManager.Connection.Active",
        m_bus
    );

    if (!activeInterface.isValid()) {
        qDebug() << "getCurrentSsid: 活动连接接口无效";
        return "";
    }

    // 获取连接路径
    QDBusObjectPath connectionPath = activeInterface.property("Connection").value<QDBusObjectPath>();
    if (connectionPath.path().isEmpty()) {
        qDebug() << "getCurrentSsid: 连接路径为空";
        return "";
    }

    qDebug() << "getCurrentSsid: 连接路径:" << connectionPath.path();

    // 直接获取连接设置
    QDBusInterface connectionInterface(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        m_bus
    );

    QDBusMessage getSettingsMsg = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        "GetSettings"
    );

    QDBusReply<QVariantMap> reply = m_bus.call(getSettingsMsg);
    if (!reply.isValid()) {
        qDebug() << "getCurrentSsid: 获取设置失败:" << reply.error().message();
        return "";
    }

    QVariantMap settings = reply.value();
    qDebug() << "getCurrentSsid: 设置键:" << settings.keys();

    if (settings.contains("802-11-wireless")) {
        QVariantMap wireless = settings["802-11-wireless"].toMap();
        qDebug() << "getCurrentSsid: 无线设置:" << wireless.keys();
        
        if (wireless.contains("ssid")) {
            QByteArray ssidBytes = wireless["ssid"].toByteArray();
            QString ssid = QString::fromUtf8(ssidBytes);
            qDebug() << "getCurrentSsid: 找到SSID:" << ssid;
            return ssid;
        } else {
            qDebug() << "getCurrentSsid: 无线设置中未找到ssid字段";
        }
    } else {
        qDebug() << "getCurrentSsid: 设置中未找到802-11-wireless字段";
        
        // 尝试其他可能的字段名
        if (settings.contains("wifi")) {
            qDebug() << "getCurrentSsid: 找到wifi字段";
            QVariantMap wifi = settings["wifi"].toMap();
            if (wifi.contains("ssid")) {
                QByteArray ssidBytes = wifi["ssid"].toByteArray();
                QString ssid = QString::fromUtf8(ssidBytes);
                qDebug() << "getCurrentSsid: 从wifi字段找到SSID:" << ssid;
                return ssid;
            }
        }
    }
    
    qDebug() << "getCurrentSsid: 未找到SSID信息";
    return "";
}

QString WifiManagerDBus::getCurrentSsidFromActiveConnection()
{
    if (m_activeConnectionPath.isEmpty()) {
        return "";
    }

    // 方法2：通过活动连接的特定属性获取SSID
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.DBus.Properties",
        m_bus
    );

    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.DBus.Properties",
        "Get"
    );
    
    message << "org.freedesktop.NetworkManager.Connection.Active" << "Id";

    QDBusReply<QDBusVariant> reply = m_bus.call(message);
    if (reply.isValid()) {
        QString connectionName = reply.value().variant().toString();
        qDebug() << "getCurrentSsidFromActiveConnection: 连接名称:" << connectionName;
        
        // 如果连接名称看起来像SSID，直接返回
        if (!connectionName.isEmpty() && connectionName != "Wired connection") {
            return connectionName;
        }
    }

    return "";
}

void WifiManagerDBus::updateIp4Config()
{
    // 重置缓存
    m_ipAddress.clear();
    m_netmask.clear();
    m_gateway.clear();
    m_dnsList.clear();

    // 直接使用系统命令，避免D-Bus复杂性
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

// void WifiManagerDBus::updateIp4Config()
// {
//     // 重置缓存
//     m_ipAddress.clear();
//     m_netmask.clear();
//     m_gateway.clear();
//     m_dnsList.clear();

//     if (m_activeConnectionPath.isEmpty()) {
//         return;
//     }

//     QDBusInterface activeInterface(
//         "org.freedesktop.NetworkManager",
//         m_activeConnectionPath,
//         "org.freedesktop.NetworkManager.Connection.Active",
//         m_bus
//     );

//     if (!activeInterface.isValid()) {
//         qDebug() << "updateIp4Config: ActiveConnection 接口无效";
//         return;
//     }

//     // 获取 Ip4Config 路径
//     QDBusMessage call = QDBusMessage::createMethodCall(
//         "org.freedesktop.NetworkManager",
//         m_activeConnectionPath,
//         "org.freedesktop.DBus.Properties",
//         "Get"
//     );
//     call << "org.freedesktop.NetworkManager.Connection.Active" << "Ip4Config";

//     QDBusReply<QDBusVariant> reply = m_bus.call(call);
//     if (!reply.isValid()) {
//         qDebug() << "updateIp4Config: 获取 Ip4Config 失败" << reply.error().message();
//         return;
//     }

//     QDBusObjectPath ip4configPath = qdbus_cast<QDBusObjectPath>(reply.value().variant());
//     if (ip4configPath.path() == "/" || ip4configPath.path().isEmpty()) {
//         qDebug() << "updateIp4Config: Ip4Config 路径无效";
//         return;
//     }

//     // 访问 IP4Config 接口
//     QDBusInterface ip4configInterface(
//         "org.freedesktop.NetworkManager",
//         ip4configPath.path(),
//         "org.freedesktop.NetworkManager.IP4Config",
//         m_bus
//     );

//     if (!ip4configInterface.isValid()) {
//         qDebug() << "updateIp4Config: IP4Config 接口无效" << ip4configInterface.lastError().message();
//         return;
//     }

//     // ✅ 1. 尝试使用 AddressData（新版本 NM）
//     QVariant addrDataVariant = ip4configInterface.property("AddressData");
//     if (addrDataVariant.isValid() && addrDataVariant.canConvert<QList<QVariantMap>>()) {
//         QList<QVariantMap> addrDataList = addrDataVariant.value<QList<QVariantMap>>();
//         if (!addrDataList.isEmpty()) {
//             QVariantMap firstAddr = addrDataList.first();
//             if (firstAddr.contains("address")) {
//                 m_ipAddress = firstAddr["address"].toString();
//             }
//             if (firstAddr.contains("prefix")) {
//                 m_netmask = prefixToNetmask(firstAddr["prefix"].toUInt());
//             }
//         }
//     }

//     // // ✅ 2. 回退到 Addresses（旧版本 NM）- 使用 D-Bus 调用替代属性获取
//     // if (m_ipAddress.isEmpty()) {
//     //     QDBusMessage addressesCall = QDBusMessage::createMethodCall(
//     //         "org.freedesktop.NetworkManager",
//     //         ip4configPath.path(),
//     //         "org.freedesktop.DBus.Properties",
//     //         "Get"
//     //     );
//     //     addressesCall << "org.freedesktop.NetworkManager.IP4Config" << "Addresses";
        
//     //     QDBusReply<QDBusVariant> addressesReply = m_bus.call(addressesCall);
//     //     if (addressesReply.isValid()) {
//     //         QDBusArgument dbusArg = addressesReply.value().variant().value<QDBusArgument>();
//     //         QList<QList<uint>> addressesList;
//     //         dbusArg >> addressesList;
            
//     //         if (!addressesList.isEmpty()) {
//     //             QList<uint> tuple = addressesList.first();
//     //             if (tuple.size() >= 3) {
//     //                 QHostAddress addr(tuple[0]);
//     //                 m_ipAddress = addr.toString();
//     //                 m_netmask = prefixToNetmask(tuple[1]);
//     //                 QHostAddress gw(tuple[2]);
//     //                 m_gateway = gw.toString();
//     //             }
//     //         }
//     //     }
//     // }

//     // // ✅ 3. 获取网关（如果上面没获取到）
//     // if (m_gateway.isEmpty()) {
//     //     QVariant gatewayVariant = ip4configInterface.property("Gateway");
//     //     if (gatewayVariant.isValid()) {
//     //         m_gateway = gatewayVariant.toString();
//     //     }
//     // }

//     // // ✅ 4. 获取 DNS（可选）
//     // QVariant dnsVariant = ip4configInterface.property("Nameservers");
//     // if (dnsVariant.isValid() && dnsVariant.canConvert<QList<QHostAddress>>()) {
//     //     QList<QHostAddress> dnsList = dnsVariant.value<QList<QHostAddress>>();
//     //     for (const QHostAddress &dns : dnsList) {
//     //         m_dnsList.append(dns.toString());
//     //     }
//     // }

//     qDebug() << "IP 配置已缓存:" << m_ipAddress << m_netmask << m_gateway;
// }

// wifimanager_dbus.cpp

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
    return m_ipv4Method == "auto";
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
    qDebug() << "强制刷新所有网络信息";
    onActiveConnectionChanged();  // 触发主动连接变更检查
    updateIp4Config();            // 强制更新IP配置
}