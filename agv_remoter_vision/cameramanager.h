#ifndef CAMERAMANAGER_H
#define CAMERAMANAGER_H

#include <QThread>
#include <QObject>
#include <QList>
#include <QMap>
#include <QMutex>
#include <QImage>
#include <QWaitCondition>
#include "MvCameraControl.h"
#include "MvErrorDefine.h"
#include "CameraParams.h"

// 相机设备信息结构
struct CameraDeviceInfo {
    QString deviceId;
    QString serialNumber;
    QString modelName;
    QString ipAddress;
    int index;
    void* deviceInfo;
};

// 相机状态枚举
enum CameraStatus {
    CAMERA_DISCONNECTED,
    CAMERA_CONNECTED,
    CAMERA_ACQUIRING,
    CAMERA_ERROR
};
// 相机线程类
class CameraThread : public QThread {
    Q_OBJECT
public:
    CameraThread(void* cameraHandle, int cameraIndex, QObject *parent = nullptr);
    ~CameraThread();
    
    void stopAcquisition();
    bool isRunning() const;
    QImage getLastImage() const;
    void* getCameraHandle() const;
    
signals:
    void newImage(const QImage &image);
    void cameraError(const QString &error);

protected:
    void run() override;
    
private:
    void* m_cameraHandle;
    int m_cameraIndex;
    bool m_isAcquiring;
    QWaitCondition m_waitCondition;  
    mutable QMutex m_mutex;
    QImage m_lastImage;
    QImage convertToQImage(MV_FRAME_OUT *pFrame);
    QImage convertBayerToQImage(MV_FRAME_OUT *pFrame);
    QImage convertBayerToMonoQImage(MV_FRAME_OUT *pFrame);
};

// 相机管理类
class CameraManager : public QObject
{
    Q_OBJECT

public:
    explicit CameraManager(QObject *parent = nullptr);
    ~CameraManager();

    // 相机枚举与管理
    QList<CameraDeviceInfo> enumerateCameras();
    bool initializeAllCameras();
    
    // 相机控制
    bool connectCamera(int cameraIndex);
    bool disconnectCamera(int cameraIndex);
    bool startAcquisition(int cameraIndex);
    bool stopAcquisition(int cameraIndex);
    bool startAllCameras();
    bool stopAllCameras();
    
    // 相机切换
    void switchToNextCamera();
    void switchToPreviousCamera();
    void setActiveCamera(int cameraIndex);
    int getActiveCameraIndex() const;
    
    // 状态查询
    CameraStatus getCameraStatus(int cameraIndex) const;
    QString getCameraStatusString(int cameraIndex) const;
    int getCameraCount() const;
    bool isCameraAvailable(int cameraIndex) const;
    QString getCameraName(int cameraIndex) const;
    
    // 图像获取
    QImage getCurrentImage();
    bool grabSingleFrame(int cameraIndex, QImage &image);
    
signals:
    void cameraActivated(int cameraIndex);
    void cameraImageReady(int cameraIndex, const QImage &image);
    void cameraErrorOccurred(int cameraIndex, const QString &error);
    void cameraListUpdated();
    void acquisitionStarted(int cameraIndex);
    void acquisitionStopped(int cameraIndex);

private slots:
    void onCameraThreadFinished();

private:


    // 私有方法
    bool initializeSDK();
    void cleanupSDK();
    bool openCamera(CameraDeviceInfo &cameraInfo);
    void closeCamera(int cameraIndex);
    void updateCameraStatus(int cameraIndex, CameraStatus status);
    
    // 成员变量
    QMap<int, CameraDeviceInfo> m_cameras;
    QMap<int, CameraThread*> m_cameraThreads;
    QMap<int, CameraStatus> m_cameraStatus;
    QMap<int, void*> m_cameraHandles;
    
    // 静态成员变量
    static QMutex s_sdkMutex;
    static int s_sdkRefCount;

    int m_activeCameraIndex;
    mutable QMutex m_mutex;
    bool m_sdkInitialized;
    MV_CC_DEVICE_INFO_LIST rawDeviceList;
};

#endif // CAMERAMANAGER_H