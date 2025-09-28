#include "mainwindow.h"
#include <QApplication>
#include <QDebug>

int main(int argc, char *argv[])
{
    // 设置使用linuxfb平台
    qputenv("QT_QPA_PLATFORM", "linuxfb");
    
    QApplication a(argc, argv);
    
    MainWindow w;
    w.show();
    
    return a.exec();
}