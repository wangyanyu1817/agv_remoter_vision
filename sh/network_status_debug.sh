#!/bin/bash
# network_status_debug.sh - 调试NetworkManager D-Bus网络状态信息

echo "=== NetworkManager D-Bus 网络状态调试 ==="
echo

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# 1. 基本NetworkManager信息
echo -e "${BLUE}1. NetworkManager 基本信息:${NC}"
echo "服务状态:"
dbus-send --system --dest=org.freedesktop.DBus --type=method_call --print-reply /org/freedesktop/DBus org.freedesktop.DBus.ListNames | grep -q "org.freedesktop.NetworkManager" && echo -e "${GREEN}✓ NetworkManager服务运行中${NC}" || echo -e "${RED}✗ NetworkManager服务未运行${NC}"

echo
echo -e "${BLUE}2. 活动连接信息:${NC}"
echo "活动连接路径:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager ActiveConnections

echo
echo "主连接路径:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager PrimaryConnection

echo
echo -e "${BLUE}3. 网络状态:${NC}"
STATE=$(gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager State 2>/dev/null | grep -o "[0-9]*" | head -1)
case $STATE in
    20) STATE_DESC="未连接" ;;
    30) STATE_DESC="正在连接" ;;
    40) STATE_DESC="本地连接" ;;
    50) STATE_DESC="受限连接" ;;
    60) STATE_DESC="正在激活" ;;
    70) STATE_DESC="已激活" ;;
    80) STATE_DESC="正在取消激活" ;;
    90) STATE_DESC="已取消激活" ;;
    100) STATE_DESC="连接失败" ;;
    *) STATE_DESC="未知状态 ($STATE)" ;;
esac
echo "网络状态: $STATE - $STATE_DESC"

echo
echo -e "${BLUE}4. 详细活动连接信息:${NC}"
ACTIVE_CONN=$(gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager ActiveConnections 2>/dev/null | grep -o "'[^']*'" | head -1 | tr -d "'")

if [ -n "$ACTIVE_CONN" ] && [ "$ACTIVE_CONN" != "/" ]; then
    echo "活动连接路径: $ACTIVE_CONN"
    
    # 获取连接ID (SSID)
    echo "连接ID (SSID):"
    gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$ACTIVE_CONN" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.Connection.Active Id 2>/dev/null || echo "无法获取连接ID"
    
    # 获取连接状态
    echo "连接状态:"
    gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$ACTIVE_CONN" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.Connection.Active State 2>/dev/null || echo "无法获取连接状态"
    
    # 获取连接类型
    echo "连接类型:"
    gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$ACTIVE_CONN" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.Connection.Active Type 2>/dev/null || echo "无法获取连接类型"
    
    # 获取连接设置路径
    echo "连接设置路径:"
    SETTINGS_PATH=$(gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$ACTIVE_CONN" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.Connection.Active Connection 2>/dev/null | grep -o "'[^']*'" | head -1 | tr -d "'")
    echo "$SETTINGS_PATH"
    
    # 如果获取到设置路径，查看详细设置
    if [ -n "$SETTINGS_PATH" ] && [ "$SETTINGS_PATH" != "/" ]; then
        echo
        echo -e "${BLUE}5. 连接设置信息:${NC}"
        echo "获取连接设置..."
        gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$SETTINGS_PATH" --method org.freedesktop.NetworkManager.Settings.Connection.GetSettings 2>/dev/null | head -20
    fi
else
    echo -e "${YELLOW}无活动连接${NC}"
fi

echo
echo -e "${BLUE}6. 所有连接设置:${NC}"
echo "所有保存的连接:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager/Settings --method org.freedesktop.NetworkManager.Settings.ListConnections 2>/dev/null

echo
echo -e "${BLUE}7. 设备信息:${NC}"
echo "所有网络设备:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.NetworkManager.GetDevices 2>/dev/null

echo
echo -e "${BLUE}8. 无线接入点信息:${NC}"
# 查找无线设备
WIFI_DEVICE=$(gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.NetworkManager.GetDevices 2>/dev/null | grep -o "'[^']*'" | while read path; do
    TYPE=$(gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$path" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.Device DeviceType 2>/dev/null | grep -o "[0-9]*" | head -1)
    if [ "$TYPE" = "2" ]; then
        echo "$path"
        break
    fi
done)

if [ -n "$WIFI_DEVICE" ]; then
    echo "无线设备路径: $WIFI_DEVICE"
    echo "接入点列表:"
    gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$WIFI_DEVICE" --method org.freedesktop.NetworkManager.Device.Wireless.GetAccessPoints 2>/dev/null | head -10
else
    echo -e "${YELLOW}未找到无线设备${NC}"
fi

echo
echo -e "${BLUE}9. IP配置信息:${NC}"
# 查找活动的IP4配置
IP4_CONFIG=$(gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$ACTIVE_CONN" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.Connection.Active Ip4Config 2>/dev/null | grep -o "'[^']*'" | head -1 | tr -d "'")

if [ -n "$IP4_CONFIG" ] && [ "$IP4_CONFIG" != "/" ]; then
    echo "IP4配置路径: $IP4_CONFIG"
    echo "IP地址:"
    gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$IP4_CONFIG" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.IP4Config Addresses 2>/dev/null || echo "无法获取IP地址"
    
    echo "网关:"
    gdbus call --system --dest org.freedesktop.NetworkManager --object-path "$IP4_CONFIG" --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager.IP4Config Gateway 2>/dev/null || echo "无法获取网关"
else
    echo -e "${YELLOW}无IP4配置信息${NC}"
fi

echo
echo -e "${BLUE}10. 系统网络信息 (备用):${NC}"
echo "IP地址:"
ip -4 addr show wlan0 2>/dev/null | grep "inet " | awk '{print $2}' || echo "无法获取IP地址"

echo "网关:"
ip route show default 2>/dev/null | grep "wlan0" | awk '{print $3}' || echo "无法获取网关"

echo
echo -e "${GREEN}=== 调试完成 ===${NC}"