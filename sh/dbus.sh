#!/bin/bash
echo "=== NetworkManager 调试信息 ==="
echo

echo "1. 活动连接:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager ActiveConnections

echo
echo "2. 主连接:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager PrimaryConnection

echo
echo "3. 网络状态:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager --method org.freedesktop.DBus.Properties.Get org.freedesktop.NetworkManager State

echo
echo "4. 所有连接设置:"
gdbus call --system --dest org.freedesktop.NetworkManager --object-path /org/freedesktop/NetworkManager/Settings --method org.freedesktop.NetworkManager.Settings.ListConnections