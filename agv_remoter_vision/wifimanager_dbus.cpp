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
            
            // 创建设备接口（用于信号监听）
            if (!m_deviceInterface) {
                m_deviceInterface = new QDBusInterface(
                    "org.freedesktop.NetworkManager",
                    m_wifiDevicePath,
                    "org.freedesktop.NetworkManager.Device.Wireless",
                    m_bus,
                    this
                );
                
                if (m_deviceInterface->isValid()) {
                    // 连接设备信号
                    connect(m_deviceInterface, SIGNAL(AccessPointAdded(QDBusObjectPath)),
                            this, SLOT(onAccessPointAdded(QDBusObjectPath)));
                    connect(m_deviceInterface, SIGNAL(AccessPointRemoved(QDBusObjectPath)),
                            this, SLOT(onAccessPointRemoved(QDBusObjectPath)));
                    qDebug() << "WiFi设备接口创建成功";
                } else {
                    qDebug() << "WiFi设备接口创建失败，但设备路径有效";
                    delete m_deviceInterface;
                    m_deviceInterface = nullptr;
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
    // return updateConnectionSettings(connectionUuid, settings);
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
    // return updateConnectionSettings(connectionUuid, settings);
}

void WifiManagerDBus::updateConnectionSettings()
{
    if (m_activeConnectionPath.isEmpty()) {
        m_ipv4Method = "auto"; // 默认设为auto
        qDebug() << "updateConnectionSettings: 无活动连接，默认设为auto";
        return;
    }

    qDebug() << "updateConnectionSettings: 开始更新连接设置，活动连接路径:" << m_activeConnectionPath;

    // 获取活动连接的连接设置路径
    QDBusInterface activeInterface(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.DBus.Properties",
        m_bus
    );

    if (!activeInterface.isValid()) {
        qDebug() << "updateConnectionSettings: 活动连接接口无效";
        m_ipv4Method = "auto";
        return;
    }

    // 获取连接设置路径
    QDBusMessage connectionMessage = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        m_activeConnectionPath,
        "org.freedesktop.DBus.Properties",
        "Get"
    );
    connectionMessage << "org.freedesktop.NetworkManager.Connection.Active" << "Connection";
    
    QDBusReply<QDBusVariant> connectionReply = m_bus.call(connectionMessage);
    if (!connectionReply.isValid()) {
        qDebug() << "updateConnectionSettings: 获取连接路径失败:" << connectionReply.error().message();
        m_ipv4Method = "auto";
        return;
    }

    QDBusObjectPath connectionPath = connectionReply.value().variant().value<QDBusObjectPath>();
    if (connectionPath.path().isEmpty()) {
        qDebug() << "updateConnectionSettings: 连接路径为空";
        m_ipv4Method = "auto";
        return;
    }

    qDebug() << "updateConnectionSettings: 连接设置路径:" << connectionPath.path();

    // 获取连接设置
    QDBusMessage getSettingsMsg = QDBusMessage::createMethodCall(
        "org.freedesktop.NetworkManager",
        connectionPath.path(),
        "org.freedesktop.NetworkManager.Settings.Connection",
        "GetSettings"
    );

    QDBusReply<QDBusVariant> settingsReply = m_bus.call(getSettingsMsg);
    if (!settingsReply.isValid()) {
        qDebug() << "updateConnectionSettings: 获取设置失败:" << settingsReply.error().message();
        m_ipv4Method = "auto";
        return;
    }

    // 正确处理 a{sa{sv}} 数据结构
    QDBusArgument dbusArg = settingsReply.value().variant().value<QDBusArgument>();
    QVariantMap settings;
    dbusArg >> settings;
    
    qDebug() << "updateConnectionSettings: 设置键:" << settings.keys();

    // 提取IPv4方法
    if (settings.contains("ipv4")) {
        QVariant ipv4Variant = settings["ipv4"];
        QDBusArgument ipv4Arg = ipv4Variant.value<QDBusArgument>();
        QVariantMap ipv4Settings;
        ipv4Arg >> ipv4Settings;
        
        qDebug() << "updateConnectionSettings: IPv4设置键:" << ipv4Settings.keys();
        
        if (ipv4Settings.contains("method")) {
            m_ipv4Method = ipv4Settings["method"].toString();
            qDebug() << "updateConnectionSettings: 找到IP分配方式:" << m_ipv4Method;
        } else {
            m_ipv4Method = "auto";
            qDebug() << "updateConnectionSettings: 未找到method字段，默认设为auto";
        }
    } else {
        m_ipv4Method = "auto";
        qDebug() << "updateConnectionSettings: 未找到ipv4字段，默认设为auto";
    }
    
    qDebug() << "updateConnectionSettings: 最终IP分配方式:" << m_ipv4Method;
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


void WifiManagerDBus::updateIp4Config()
{
    // 重置缓存
    m_ipAddress.clear();
    m_netmask.clear();
    m_gateway.clear();
    m_dnsList.clear();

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
    qDebug() << "updateIp4Config: D-Bus获取失败，使用系统信息";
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
    qDebug() << "isUsingDhcp: m_ipv4Method =" << m_ipv4Method << ", 结果 =" << result;
    return result;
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

    qDebug() << "无线设备路径:" << m_wifiDevicePath;
    if (!m_wifiDevicePath.isEmpty()) {
        QString signalStrength = getSignalStrength();
        qDebug() << "当前信号强度:" << signalStrength;
    }
}

QString WifiManagerDBus::getCurrentSsid()
{
    qDebug() << "getCurrentSsid: 开始获取当前SSID";
    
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
            qDebug() << "getSsidFromActiveConnection: 获取到SSID:" << ssid;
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
    qDebug() << "getSsidFromConnectionSettings: 从连接设置中查找SSID";
    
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
    
    // 遍历所有连接设置
    QDBusInterface settingsInterface("org.freedesktop.NetworkManager", 
                                   "/org/freedesktop/NetworkManager/Settings",
                                   "org.freedesktop.NetworkManager.Settings",
                                   m_bus);
    
    if (!settingsInterface.isValid()) {
        return "";
    }
    
    QDBusReply<QList<QDBusObjectPath>> connectionsReply = settingsInterface.call("ListConnections");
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
    qDebug() << "getSignalStrength: 开始获取信号强度";
    
    // 确保有无线设备路径
    if (m_wifiDevicePath.isEmpty()) {
        qDebug() << "getSignalStrength: 无线设备路径为空，尝试重新获取设备";
        if (!getWifiDevice()) {
            qDebug() << "getSignalStrength: 无法获取无线设备";
            return "未知";
        }
    }
    
    if (m_wifiDevicePath.isEmpty()) {
        qDebug() << "getSignalStrength: 无线设备路径仍然为空";
        return "未知";
    }
    
    qDebug() << "getSignalStrength: 使用无线设备路径:" << m_wifiDevicePath;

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

    qDebug() << "getSignalStrength: 活动接入点路径:" << activeApPath.path();
    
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
    qDebug() << "getSignalStrength: 原始信号强度:" << strength;
    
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
    qDebug() << "getSignalStrengthFromAccessPoint: 原始信号强度:" << strength;
    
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
    
    qDebug() << "formatSignalStrength: 信号强度:" << strengthText;
    return strengthText;
}

QString WifiManagerDBus::getMacAddress()
{
    qDebug() << "getMacAddress: 开始获取MAC地址";
    
    // 方法1: 从无线设备接口获取
    if (m_deviceInterface && m_deviceInterface->isValid()) {
        QDBusReply<QString> macReply = m_deviceInterface->call("Get", 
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
                qDebug() << "getMacAddress: 从系统接口找到无线网卡:" << interface.name() << "MAC:" << mac;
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
    
    qDebug() << "getMacAddress: 未找到MAC地址";
    return "";
}