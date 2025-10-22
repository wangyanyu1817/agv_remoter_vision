#include "mainwindow.h"
#include <QApplication>
#include <QDebug>
#include <QProcess>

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
    
    MainWindow w;
    w.show();
    
    return a.exec();
}