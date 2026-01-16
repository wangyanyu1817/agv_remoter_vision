#include "mainwindow.h"
#include <QApplication>
#include <QDebug>
#include <QProcess>
#include <QLoggingCategory>

int main(int argc, char *argv[])
{
    // 设置使用linuxfb平台
    qputenv("QT_QPA_PLATFORM", "linuxfb");

    // 方法6: 使用Qt环境变量隐藏光标
    qputenv("QT_QPA_FB_HIDECURSOR", "1");
    // 方法2: 同时使用系统命令确保隐藏
    QProcess::startDetached("sh", QStringList() 
        << "-c" 
        << "echo 0 | sudo tee /sys/class/graphics/fbcon/cursor_blink");

    QApplication a(argc, argv);
    
        // 检查是否有调试参数
    bool debugMode = false;
    for (int i = 1; i < argc; ++i) {
        if (QString(argv[i]) == "--debug" || QString(argv[i]) == "-d") {
            debugMode = true;
        }
    }
    
    debugMode = true;
    // 根据参数设置日志级别
    if (debugMode) {
        // 启用所有日志
        QLoggingCategory::defaultCategory()->setEnabled(QtDebugMsg, true);
    } else {
        // 只显示警告和错误
        QLoggingCategory::defaultCategory()->setEnabled(QtDebugMsg, false);
        QLoggingCategory::defaultCategory()->setEnabled(QtInfoMsg, false);
    }

    MainWindow w;
    w.show();
    
    return a.exec();
}