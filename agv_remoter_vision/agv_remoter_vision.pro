QT += core gui widgets dbus network # 添加dbus模块


TARGET = agv_remoter_vision
TEMPLATE = app

# 设置C++标准
CONFIG += c++11

# 添加GDB调试支持
CONFIG += debug
CONFIG += separate_debug_info  # 可选：分离调试信息到单独文件
CONFIG += gdb_index            # 可选：为GDB创建索引，加快调试速度

# 根据你的Makefile配置库路径
# 使用相对路径或环境变量
MVCAM_INCLUDE = $$(MVCAM_COMMON_RUNENV)/../../include
MVCAM_LIB = $$(MVCAM_COMMON_RUNENV)/aarch64

# 如果环境变量未设置，使用相对路径（根据你的实际路径调整）
isEmpty(MVCAM_COMMON_RUNENV) {
    MVCAM_INCLUDE = /opt/MVS/include
    MVCAM_LIB = /opt/MVS/lib/aarch64
}

# 包含路径
INCLUDEPATH += $$MVCAM_INCLUDE

# 库路径和库文件
LIBS += -L$$MVCAM_LIB
LIBS += -lMvCameraControl
LIBS += -lpthread

# 设置运行时库路径（相当于-Wl,-rpath）
QMAKE_LFLAGS += -Wl,-rpath=$$MVCAM_LIB

# 设置linuxfb平台
DEFINES += QT_QPA_PLATFORM=linuxfb

# 调试信息
CONFIG += debug
QMAKE_CXXFLAGS += -g

# 源文件 - 修正文件名
SOURCES += \
    main.cpp \
    mainwindow.cpp \
    wifimanager_dbus.cpp \
    virtualkeyboard.cpp \
    cameramanager.cpp

HEADERS += \
    mainwindow.h \
    wifimanager_dbus.h \
    virtualkeyboard.h \
    cameramanager.h

# 复制MvCameraControl.h到项目目录（或者使用原始路径）
# 如果直接使用SDK的头文件，确保INCLUDEPATH设置正确