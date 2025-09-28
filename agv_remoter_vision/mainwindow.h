#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QLabel>
#include <QPushButton>

class CameraThread;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onStartCamera();
    void onStopCamera();
    void onNewImage(const QImage &image);
    void onCameraError(const QString &error);

private:
    void setupUI();
    
    QLabel *m_imageLabel;
    QPushButton *m_startButton;
    QPushButton *m_stopButton;
    CameraThread *m_cameraThread;
};

#endif // MAINWINDOW_H