#ifndef WIFIMANAGER_DBUS_H
#define WIFIMANAGER_DBUS_H

#include <QObject>
#include <QDBusConnection>
#include <QDBusArgument>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusObjectPath>
#include <QTimer>
#include <QHostAddress>
#include <QUuid>

struct AccessPoint {
    QString ssid;
    QString macAddress;
    int strength;
    int frequency;
    QString flags;
    QDBusObjectPath path;
};

struct ConnectionInfo {
    QString name;
    QString uuid;
    QString type;
    QString state;
    QDBusObjectPath path;
};

class WifiManagerDBus : public QObject
{
    Q_OBJECT

public:
    explicit WifiManagerDBus(QObject *parent = nullptr);
    ~WifiManagerDBus();

    // 基础功能
    bool initialize();
    bool isAvailable() const;
    
    // Wi-Fi 扫描和管理
    QList<AccessPoint> getAccessPoints();
    bool requestScan();
    
    // 连接管理
    bool connectToWifi(const QString &ssid, const QString &password);
    bool disconnectActiveConnection();
    ConnectionInfo getActiveConnectionInfo() const;
    QList<ConnectionInfo> getConnections();
    
    // IP 配置
    bool configureDhcp(const QString &connectionUuid = "");
    bool configureStaticIp(const QString &connectionUuid, const QString &ip, 
                          const QString &netmask, const QString &gateway, const QString &dns = "");
    
    // 连接状态
    bool isWifiConnected() const;
    QString getConnectionState() const;

    QString getIpAddress() const;
    QString getNetmask() const;
    QString getGateway() const;
    bool isUsingDhcp() const;

    void setTargetIpAddress(const QString &ip);
    void setTargetNetmask(const QString &netmask);
    void setTargetGateway(const QString &gateway);
    void setTargetDns(const QString &dns);
    void setTargetUseDhcp(const QString &useDhcp);
    void getTargetUseDhcp(QString &useDhcp) const;
    void getTargetNetworkConfig(QString &ip, QString &netmask, QString &gateway, QString &useDhcp) const;
    bool isTargetUsingDhcp() const;
    void setTargetNetworkConfig(const QString &ip, const QString &netmask, const QString &gateway, const QString &useDhcp);
    void clearTargetNetworkConfig();

    void refreshAllInfo();  // 强制刷新所有信息

    QString getCurrentSsid();
    QString getSignalStrength();
    QString getMacAddress();  // 新增：获取MAC地址

    void clearAllWifiConnections();
    bool disconnectCurrentWifi();

signals:
    void scanFinished(bool success);
    void connectionStateChanged(const QString &state);
    void connectionAdded(const QString &connectionPath);
    void connectionRemoved(const QString &connectionPath);
    void accessPointAdded(const QDBusObjectPath &path);
    void accessPointRemoved(const QDBusObjectPath &path);
    void errorOccurred(const QString &errorMessage);
    void connectionActivated(bool success, const QString &message);

private slots:
    void onPropertiesChanged(const QString &ifaceName, const QVariantMap &changedProps, const QStringList &invalidatedProps);
    void onScanFinished();
    void onConnectionAdded(const QDBusObjectPath &connectionPath);
    void onConnectionRemoved(const QDBusObjectPath &connectionPath);

    void onAccessPointAdded(const QDBusObjectPath &path);
    void onAccessPointRemoved(const QDBusObjectPath &path);
    void onActiveConnectionChanged();

private:
    QDBusConnection m_bus;
    QDBusInterface *m_nmInterface;
    QDBusInterface *m_settingsInterface;
    QDBusInterface *m_deviceInterface;
    QDBusInterface *m_wirelessInterface;    // Device.Wireless 接口（用于扫描）

    
    QString m_wifiDevicePath;
    QString m_activeConnectionPath;

    QString m_ipv4Method;     // DHCP or manual
    QString m_ipAddress;      // ✅ 缓存 IP
    QString m_netmask;        // ✅ 缓存子网掩码
    QString m_gateway;        // ✅ 缓存网关
    QStringList m_dnsList;    // ✅ 可选：缓存 DNS

    QString m_targetIpv4Method;     // DHCP or manual
    QString m_targetIpAddress;      // ✅ 缓存 IP
    QString m_targetNetmask;        // ✅ 缓存子网掩码
    QString m_targetGateway;        // ✅ 缓存网关
    // QStringList m_targetDns;    // ✅ 可选：缓存 DNS


    // 内部方法
    bool getWifiDevice();
    QString findConnectionBySsid(const QString &ssid);
    // QDBusObjectPath createNewConnection(const QString &ssid, const QString &password);
    // bool activateConnection(const QDBusObjectPath &connectionPath, const QDBusObjectPath &devicePath);
    bool activateConnection(const QDBusObjectPath &connectionPath);
    // QVariantMap createWifiSettings(const QString &ssid, const QString &password);
    QVariantMap createIpv4Config(bool useDhcp, const QString &ip = "", const QString &netmask = "", 
                                const QString &gateway = "", const QString &dns = "");
    void updateIp4Config();
    int netmaskToPrefix(const QString &netmask);
    QString prefixToNetmask(uint prefix);
    QString getConnectionUuidByPath(const QString &connectionPath);
    void updateConnectionSettings(); // 新增：更新当前活动连接的设置缓存
    bool updateConnectionSettings(const QDBusObjectPath &connectionPath, const QVariantMap &newSettings);
    bool updateConnectionSettings(const QString &connectionUuid, const QVariantMap &newSettings);
    QDBusObjectPath getConnectionPathByUuid(const QString &uuid) const;

    void updateNetworkInfoFromSystem();
    void getGatewayFromRoute();
    void getNetworkInfoFromRoute();
    void getNetworkInfoFromIpCommand();

    QString getSsidFromActiveConnection(const QString &connectionPath);
    QString getSsidFromPrimaryConnection();
    QString getSsidFromConnectionSettings();
    QString getSsidFromConnectionSettingsPath(const QString &settingsPath);

    QString getSignalStrengthFromAccessPoint(const QString &apPath);
    QString formatSignalStrength(int strength);

    // void proceedWithConnection(const QString &ssid, const QString &password);
    // void proceedWithConnection(const QString &ssid, const QString &password,
    //                             const QString &ip, const QString &netmask,
    //                             const QString &gateway); 
    void setupDhcpConnection(const QString &ssid, const QString &password);
    void setupStaticIpConnection(const QString &ssid, const QString &password,
                                                const QString &ip, const QString &netmask,
                                                const QString &gateway);
    QDBusMessage buildConnectionSettings(const QString &ssid, const QString &password);

    QString getConnectionStateString(uint state);
    QString getDeviceTypeString(uint type);
    QString getDeviceStateString(uint state);

    void deleteWifiConnectionsOneByOne();
    bool forceDisconnectByDeletingConnections();
    void activateConnectionWithNmcli(const QString &ssid);
    void checkConnectionResult(const QString &expectedSsid);

        // 调试输出
    void debugSettings(const QVariantMap &settings);
    void debugDeviceInterface();
    void debugActiveConnectionInfo();
    void parseIntrospectionXml(const QString &xmlData, const QString &interfaceName);
    void debugIntrospectMethods();
    void debugConnectionSettings();
    void debugConnectionSettings(const QVariantMap &settings);
};

#endif // WIFIMANAGER_DBUS_H