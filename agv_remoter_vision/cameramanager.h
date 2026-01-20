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
// #include "camerastatemachine.h"

// 相机设备信息结构
struct CameraDeviceInfo
{
    QString deviceId;
    QString serialNumber;
    QString modelName;
    QString ipAddress;
    uint32_t index;
    MV_CC_DEVICE_INFO *deviceInfo;
};

// 相机状态枚举, 状态包括不可用状态、连接状态、采集状态、错误状态
enum CameraStatus
{
    // CAMERA_UNAVAILABLE = 0,
    CAMERA_DISCONNECTED = 1,
    CAMERA_CONNECTED = 2,
    CAMERA_ACQUIRING,
    CAMERA_ERROR, // 权限不够等错误
};

// 相机线程类 这里负责将采集状态的相机进行图像采集
class CameraThread : public QThread
{
    Q_OBJECT
public:
    CameraThread(void *cameraHandle, uint32_t cameraIndex, QObject *parent = nullptr);
    ~CameraThread();

    void stopAcquisition();
    bool isRunning() const;
    QImage getLastImage() const;
    void *getCameraHandle() const;

signals:
    void newImage(const QImage &image);
    void cameraError(const QString &error);

protected:
    void run() override;

private:
    void *m_cameraHandle;
    uint32_t m_cameraIndex;
    bool m_isAcquiring;
    QWaitCondition m_waitCondition;
    mutable QMutex m_mutex;
    QImage m_lastImage;
    QImage convertToQImage(MV_FRAME_OUT *pFrame);
    QImage convertBayerToQImage(MV_FRAME_OUT *pFrame);
    QImage convertBayerToMonoQImage(MV_FRAME_OUT *pFrame);
};

// 相机管理类
class CameraManager : public QThread
{
    Q_OBJECT

private:
    // 成员变量
    MV_CC_DEVICE_INFO_LIST rawDeviceList;

    QMap<uint32_t, CameraDeviceInfo> m_cameras;
    QMap<uint32_t, CameraThread *> m_cameraThreads;
    QMap<uint32_t, CameraStatus> m_cameraStatus;
    QMap<uint32_t, void *> m_cameraHandles;
    QMap<uint32_t, bool> m_camera_connect_enable;
    QMap<uint32_t, bool> m_camera_acquir_enable;

    // 静态成员变量
    static QMutex s_sdkMutex;
    static uint32_t s_sdkRefCount;
    static bool daemon_thread_run;

    uint32_t m_activeCameraIndex;
    mutable QMutex m_mutex;
    bool m_sdkInitialized;
    

public:
    explicit CameraManager(QObject *parent = nullptr);
    ~CameraManager();

    // 相机枚举
    QList<CameraDeviceInfo> enumerateCameras();

    // 相机控制
    bool set_connect_enable(uint32_t id, bool enable) { if(m_camera_connect_enable.contains(id)) m_camera_connect_enable[id] = enable; }
    bool set_acquir_enable(uint32_t id, bool enable) { if(m_camera_acquir_enable.contains(id)) m_camera_acquir_enable[id] = enable; }

    bool get_connect_enable(uint32_t id) const { return m_camera_connect_enable.value(id, false); }
    bool get_acquir_enable(uint32_t id) const { return m_camera_acquir_enable.value(id, false); }

    bool connectCamera(uint32_t cameraIndex);
    bool disconnectCamera(uint32_t cameraIndex);

    bool startAcquisition(uint32_t cameraIndex);
    bool stopAcquisition(uint32_t cameraIndex);
    bool isAcquisition(uint32_t cameraIndex);

    // 相机切换
    void switchToNextCamera();
    void switchToPreviousCamera();
    void setActiveCamera(uint32_t cameraIndex);
    bool getActiveCameraIndex(uint32_t &id) const;

    // 状态查询
    CameraStatus getCameraStatus(uint32_t cameraIndex) const;
    QString getCameraStatusString(uint32_t cameraIndex) const;
    uint32_t getCameraCount() const;
    bool isCameraAvailable(uint32_t cameraIndex) const;
    QString getCameraName(uint32_t cameraIndex) const;

    // 图像获取
    QImage getCurrentImage();
    bool grabSingleFrame(uint32_t cameraIndex, QImage &image);

    // 状态守护线程
    bool is_daemo_running() const { return daemon_thread_run; }

signals:
    void cameraActivated(uint32_t cameraIndex);
    void cameraImageReady(uint32_t cameraIndex, const QImage &image);
    void cameraErrorOccurred(uint32_t cameraIndex, const QString &error);
    void cameraListUpdated();
    void acquisitionStarted(uint32_t cameraIndex);
    void acquisitionStopped(uint32_t cameraIndex);

protected:
    void run() override;

private slots:
    void onCameraThreadFinished();

private:
    bool initializeSDK();
    void cleanupSDK();
    bool openCamera(CameraDeviceInfo &cameraInfo);
    void closeCamera(uint32_t cameraIndex);
    void updateCameraStatus(uint32_t cameraIndex, CameraStatus status);
    void updateCamera(uint32_t id);
};

#endif // CAMERAMANAGER_H