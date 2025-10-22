#!/bin/bash

# 等待系统完全启动
sleep 5

# 停止getty服务
echo "Stopping getty services..."
sudo systemctl stop getty@tty1.service 2>/dev/null || true

# 禁用帧缓冲控制台
echo "Disabling framebuffer console..."
echo 0 | sudo tee /sys/class/graphics/fb0/console 2>/dev/null || true

# 隐藏光标
echo "Hiding cursor..."
echo 0 | sudo tee /sys/class/graphics/fbcon/cursor_blink 2>/dev/null || true

# 清空帧缓冲
echo "Clearing framebuffer..."
sudo dd if=/dev/zero of=/dev/fb0 bs=1M count=1 2>/dev/null || true

# 等待显示稳定
sleep 2

# 启动Qt应用
echo "Starting Qt application..."
cd /home/orangepi/agv_remoter_vision
source ./qt_start.sh
exec ./agv_remoter_vision