#ifndef CAMERATHREAD_H
#define CAMERATHREAD_H

#include <QThread>
#include <QImage>
#include <QMutex>
#include "MvCameraControl.h"

class CameraThread : public QThread
{
    Q_OBJECT

public:
    explicit CameraThread(QObject *parent = nullptr);
    ~CameraThread();

    bool initCamera();
    void stopCamera();

signals:
    void newImage(const QImage &image);
    void cameraError(const QString &error);

protected:
    void run() override;

private:
    bool m_isRunning;
    QMutex m_mutex;
    void *m_cameraHandle;
    
    bool initializeSDK();
    bool openCamera();
    QImage convertToQImage(MV_FRAME_OUT *pFrame);
    QImage convertBayerToQImage(MV_FRAME_OUT *pFrame);
    QImage convertBayerToMonoQImage(MV_FRAME_OUT *pFrame);
};

#endif // CAMERATHREAD_H