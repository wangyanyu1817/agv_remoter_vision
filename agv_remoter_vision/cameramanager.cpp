#include "cameramanager.h"
#include <QDebug>
#include <QDateTime>
#include <QTextEdit>
#include <QTimer>

QMutex CameraManager::s_sdkMutex;
uint32_t CameraManager::s_sdkRefCount = 0;
bool CameraManager::daemon_thread_run = false;


CameraManager::CameraManager(QObject *parent)
    : QThread(parent),
      m_activeCameraIndex(-1),
      m_sdkInitialized(false)
{
}

CameraManager::~CameraManager()
{
    // 关闭所有相机
    for (auto it = m_cameras.begin(); it != m_cameras.end(); ++it) {
        disconnectCamera(it.key());
    }
    // 清理SDK
    cleanupSDK();
}


QList<CameraDeviceInfo> CameraManager::enumerateCameras()
{
    QList<CameraDeviceInfo> cameraList;

    qDebug() << "枚举相机开始...";
    if (!initializeSDK()) {
        qCritical() << "SDK未初始化，无法枚举相机";
        return cameraList;
    }

    uint32_t nRet = MV_CC_EnumDevices(MV_GIGE_DEVICE, &rawDeviceList);
    if (nRet != MV_OK) {
        qCritical() << "枚举相机失败，错误码:" << nRet;
        return cameraList;
    }

    {
        QMutexLocker locker(&m_mutex);
        qDebug() << "获取相机列表锁定成功";

        m_cameras.clear();
        m_cameraStatus.clear();
        m_camera_connect_enable.clear();
        m_camera_acquir_enable.clear();

        qDebug() << QString("检测到 %1 台相机").arg(rawDeviceList.nDeviceNum);

        for (uint32_t i = 0; i < rawDeviceList.nDeviceNum; ++i) {
            CameraDeviceInfo cameraInfo;
            cameraInfo.index = i;
            cameraInfo.deviceId = QString("Camera+%1").arg(i);

            MV_GIGE_DEVICE_INFO *pNetInfo = &rawDeviceList.pDeviceInfo[i]->SpecialInfo.stGigEInfo;
            cameraInfo.ipAddress = QString("%1.%2.%3.%4")
                .arg((pNetInfo->nCurrentIp & 0xFF000000) >> 24)
                .arg((pNetInfo->nCurrentIp & 0x00FF0000) >> 16)
                .arg((pNetInfo->nCurrentIp & 0x0000FF00) >> 8)
                .arg(pNetInfo->nCurrentIp & 0x000000FF);
            cameraInfo.serialNumber = QString::fromLocal8Bit(
                (char*)pNetInfo->chSerialNumber);
            cameraInfo.modelName = QString::fromLocal8Bit(
                (char*)pNetInfo->chModelName);

            cameraInfo.deviceInfo = rawDeviceList.pDeviceInfo[i];
            m_cameras.insert(i, cameraInfo);
            m_cameraStatus.insert(i, CAMERA_DISCONNECTED);
            m_camera_connect_enable.insert(i, false);
            m_camera_acquir_enable.insert(i, false);
            cameraList.append(cameraInfo);

            qInfo() << QString("检测到相机 %1: %2 (SN: %3, IP: %4)")
                            .arg(i)
                            .arg(cameraInfo.modelName)
                            .arg(cameraInfo.serialNumber)
                            .arg(cameraInfo.ipAddress);
        }
    }
    qDebug() << "相机枚举完成。 触发 cameraListUpdated 信号。";
    emit cameraListUpdated();
    return cameraList;
}

bool CameraManager::connectCamera(uint32_t cameraIndex)
{
    CameraDeviceInfo *cameraInfo = nullptr;
    {
        QMutexLocker locker(&m_mutex);
        if (!m_cameras.contains(cameraIndex)) {
            qCritical() << "无效的相机索引:" << cameraIndex;
            return false;
        }
        if (m_cameraStatus[cameraIndex] == CAMERA_CONNECTED ||
            m_cameraStatus[cameraIndex] == CAMERA_ACQUIRING) {
            qDebug() << "相机已连接或正在采集:" << cameraIndex;
            return true;
        }
        auto cameraIt = m_cameras.find(cameraIndex);
        if (cameraIt != m_cameras.end()) {
            cameraInfo = &cameraIt.value();
        } else {
            qCritical() << "无法找到相机信息:" << cameraIndex;
            return false;
        }
    }

    if (true != openCamera(*cameraInfo)) {
        updateCameraStatus(cameraIndex, CAMERA_ERROR);
        return false;
    }

    updateCameraStatus(cameraIndex, CAMERA_CONNECTED);
    return true;
}

bool CameraManager::disconnectCamera(uint32_t cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);

        if (!m_cameras.contains(cameraIndex)) {
            qCritical() << "无效的相机索引:" << cameraIndex;
            return false;
        }

        if (m_cameraStatus[cameraIndex] == CAMERA_DISCONNECTED) {
            qInfo() << "相机已断开:" << cameraIndex;
            return true;
        }
    }
    // stopAcquisition(cameraIndex);
    closeCamera(cameraIndex);
    updateCameraStatus(cameraIndex, CAMERA_DISCONNECTED);
    return true;
}

bool CameraManager::startAcquisition(uint32_t cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);

        if (!m_cameras.contains(cameraIndex)) {
            qCritical() << "无效的相机索引:" << cameraIndex;
            return false;
        }

        if (m_cameraStatus[cameraIndex] == CAMERA_ACQUIRING) {
            qCritical() << "相机已在采集:" << cameraIndex;
            return true;
        }

        if (m_cameraStatus[cameraIndex] == CAMERA_DISCONNECTED) {
            if (!connectCamera(cameraIndex)) {
                return false;
            }
            qDebug() << "相机未连接，尝试连接:" << cameraIndex;
        }

        // 创建并启动相机线程
        if (!m_cameraThreads.contains(cameraIndex)) {
            void* cameraHandle = m_cameraHandles.value(cameraIndex, nullptr);
            if (!cameraHandle) {
                qCritical() << "无效的相机句柄，无法启动采集:" << cameraIndex;
                return false;
            }
            CameraThread *cameraThread = new CameraThread(cameraHandle, cameraIndex );
            m_cameraThreads.insert(cameraIndex, cameraThread);

            connect(cameraThread, &CameraThread::newImage, this,
                    [this, cameraIndex](const QImage &image) {
                        emit cameraImageReady(cameraIndex, image);
                    });
            connect(cameraThread, &CameraThread::cameraError,
                    this, [this, cameraIndex](const QString &error) {
                        emit cameraErrorOccurred(cameraIndex, error);
                        updateCameraStatus(cameraIndex, CAMERA_ERROR);
                    });
            connect(cameraThread, &QThread::finished,
                    cameraThread, &QObject::deleteLater);
        }

        CameraThread *thread = m_cameraThreads[cameraIndex];
        if (!thread->isRunning()) {
            thread->start();
        }
    }
    updateCameraStatus(cameraIndex, CAMERA_ACQUIRING);
    emit acquisitionStarted(cameraIndex);
    return true;
}

bool CameraManager::stopAcquisition(uint32_t cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);

        if (!m_cameras.contains(cameraIndex)) {
            qCritical() << "无效的相机索引:" << cameraIndex;
            return false;
        }

        if (m_cameraStatus[cameraIndex] != CAMERA_ACQUIRING) {
            qCritical() << "相机未在采集:" << cameraIndex;
            return true;
        }

        if (!m_cameraThreads.contains(cameraIndex)) {
            qInfo() << "相机线程不存在，无法停止采集:" << cameraIndex;
            return true;
        }
    }
    CameraThread *thread = m_cameraThreads[cameraIndex];
    thread->stopAcquisition();
    thread->wait();
    m_cameraThreads.remove(cameraIndex);
    updateCameraStatus(cameraIndex, CAMERA_CONNECTED);
    emit acquisitionStopped(cameraIndex);
    return true;
}

bool CameraManager::isAcquisition(uint32_t id) {
    bool acquistion_enable = false;

    if (m_cameraThreads.contains(id) == true && m_cameraThreads[id]->isRunning() == true) {
        acquistion_enable = true;
    }
    return acquistion_enable;
}


void CameraManager::switchToNextCamera()
{
    uint32_t id, new_id, cnt;
    {
        QMutexLocker locker(&m_mutex);
        if (m_cameras.isEmpty()) return;
    }

    cnt = getCameraCount();

    if (getActiveCameraIndex(id)) {
        new_id = (id + 1) % cnt;
        set_acquir_enable(id, false);
        set_acquir_enable(new_id, true);
    } else {
        if (getCameraCount() >= 1) {
            for (size_t i = 0; i < cnt; i++) {
                if (get_connect_enable(i) == true) {
                    set_acquir_enable(0, true);
                }
            } 
        }
    }
}

void CameraManager::switchToPreviousCamera()
{
    uint32_t id, new_id, cnt;

    {
        QMutexLocker locker(&m_mutex);
        if (m_cameras.isEmpty()) return;
    }

    cnt = getCameraCount();

    if (getActiveCameraIndex(id)) {
        new_id = (id - 1 + cnt) % cnt;
        set_acquir_enable(id, false);
        set_acquir_enable(new_id, true);
    } else {
        if (cnt >= 1) {
            for (size_t i = 0; i < cnt; i++) {
                if (get_connect_enable(i) == true) {
                    set_acquir_enable(0, true);
                }
            } 
        }
    }
}

void CameraManager::setActiveCamera(uint32_t cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);
        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引:" << cameraIndex;
            return;
        }
        for(auto it = m_camera_acquir_enable.begin(); it != m_camera_acquir_enable.end(); it++) {
            m_camera_acquir_enable[it.key()] = false;
        }
        set_acquir_enable(cameraIndex, true);
    }
}

bool CameraManager::getActiveCameraIndex(uint32_t &id) const
{
    QMutexLocker locker(&m_mutex);
    for (uint32_t i = 0; i < getCameraCount(); i++) {
        if (get_acquir_enable(i) == true) {
            id = i; 
            return true;
        }
    }
    qDebug() << Q_FUNC_INFO << ": no active camera";
    id = 0;
    return false;
}

CameraStatus CameraManager::getCameraStatus(uint32_t cameraIndex) const
{
    QMutexLocker locker(&m_mutex);
    return m_cameraStatus.value(cameraIndex, CAMERA_DISCONNECTED);
}

QString CameraManager::getCameraStatusString(uint32_t cameraIndex) const
{
    QMutexLocker locker(&m_mutex);
    CameraStatus status = m_cameraStatus.value(cameraIndex, CAMERA_DISCONNECTED);
    switch (status) {
        case CAMERA_DISCONNECTED:
            return "未连接";
        case CAMERA_CONNECTED:
            return "已连接";
        case CAMERA_ACQUIRING:
            return "采集中";
        case CAMERA_ERROR:
            return "错误";
        default:
            return "未知状态";
    }
}

QString CameraManager::getCameraName(uint32_t cameraIndex) const
{
    QMutexLocker locker(&m_mutex);
    if (m_cameras.contains(cameraIndex)) {
        return m_cameras[cameraIndex].modelName;
    }
    return QString();
}

uint32_t CameraManager::getCameraCount() const
{
    return m_cameras.size();
}

bool CameraManager::isCameraAvailable(uint32_t cameraIndex) const
{
    QMutexLocker locker(&m_mutex);
    if (m_cameras.contains(cameraIndex)) {
        if (MV_CC_IsDeviceAccessible((_MV_CC_DEVICE_INFO_*)m_cameras[cameraIndex].deviceInfo, MV_ACCESS_Control) == MV_OK) {
            return true;
        }
    }
    return false;
}

bool CameraManager::initializeSDK()
{
    qDebug() << "初始化相机SDK...";
    QMutexLocker locker(&s_sdkMutex);
    if (s_sdkRefCount == 0) {
        qInfo() << "首次初始化SDK...";
        uint32_t nRet = MV_CC_Initialize();
        if (nRet != MV_OK) {
            qCritical() << "初始化SDK失败，错误码:" << nRet;
            return false;
        }
        qDebug() << "SDK初始化成功。";
        m_sdkInitialized = true;
    }
    qDebug() << "增加SDK引用计数。当前计数:" << s_sdkRefCount + 1;
    ++s_sdkRefCount;
    return true;
}

void CameraManager::cleanupSDK()
{
    qDebug() << "清理相机SDK...";
    QMutexLocker locker(&s_sdkMutex);
    if (s_sdkRefCount > 0) {
        qDebug() << "减少SDK引用计数。当前计数:" << s_sdkRefCount - 1;
        --s_sdkRefCount;
        if (s_sdkRefCount == 0 && m_sdkInitialized) {
            qInfo() << "引用计数为0，释放SDK资源...";
            MV_CC_Finalize();
            m_sdkInitialized = false;
        }
    }
    qDebug() << "SDK清理完成。当前引用计数:" << s_sdkRefCount;
}

bool CameraManager::openCamera(CameraDeviceInfo &cameraInfo)
{
    void* cameraHandle = nullptr;
    MVCC_INTVALUE height_ret;
    MVCC_INTVALUE width_ret;
    MVCC_FLOATVALUE frame_rate_ret;
    MVCC_ENUMVALUE gamma_selector_ret;

    int nRet;
    uint32_t height = 480;
    uint32_t width = 800;
    float frame_rate = 20.0;
    uint32_t gamma_value = 100;

    nRet = MV_CC_IsDeviceAccessible((MV_CC_DEVICE_INFO*)cameraInfo.deviceInfo, MV_ACCESS_Exclusive);
    if (nRet != true) {
        qCritical() << QString("相机不可访问，错误码: 0x%1").arg(nRet, 0, 16);
        return false;
    }
    nRet = MV_CC_CreateHandle(&cameraHandle, (const MV_CC_DEVICE_INFO*)cameraInfo.deviceInfo);
    if (nRet != MV_OK) {
        qCritical() << QString("创建相机句柄失败，错误码: 0x%1").arg(nRet, 0, 16);
        return false;
    }

    qDebug() << QString("打开相机 %1...").arg(cameraInfo.index);
    nRet = MV_CC_OpenDevice(cameraHandle);
    if (nRet != MV_OK) {
        qCritical() << QString("打开相机失败，错误码: 0x%1").arg(nRet, 0, 16);
        MV_CC_DestroyHandle(cameraHandle);
        return false;
    }

    // // 设置取流策略为最新图像优先 设备返回不支持
    // nRet = MV_CC_SetGrabStrategy(cameraHandle, MV_GrabStrategy_LatestImagesOnly);
    // if (nRet != MV_OK) {
    //     qDebug() << QString("设置取流策略失败，错误码: 0x%1").arg(nRet, 0, 16);
    // }
    
    // 设置触发模式为连续采集
    qDebug() << QString("设置相机 %1 触发模式为连续采集...").arg(cameraInfo.index);
    nRet = MV_CC_SetEnumValue(cameraHandle, "TriggerMode", 0);
    if (nRet != MV_OK) {
        qCritical() << QString("设置触发模式失败，错误码: 0x%1").arg(nRet, 0, 16);
    }
    {
        QMutexLocker locker(&m_mutex);
        m_cameraHandles.insert(cameraInfo.index, cameraHandle);
    }

    // 设置并读取高度
    nRet = MV_CC_SetHeight(cameraHandle, height);
    if (nRet != MV_OK) {
        qCritical() << QString("读取相机 %1 高度失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
    } else {
        nRet = MV_CC_GetHeight(cameraHandle, &height_ret);
        if (nRet != MV_OK) {
            qCritical() << QString("读取相机 %1 高度失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
        }
        if(height_ret.nCurValue != height) {
            qCritical() << QString("相机 %1 高度设置值与读取值不符，设置值: %2, 读取值: %3")
                            .arg(cameraInfo.index)
                            .arg(height)
                            .arg(height_ret.nCurValue);
        }
        qInfo() << QString("相机 %1 高度: %2").arg(cameraInfo.index).arg(height);
    }

    // 设置并读取宽度
    nRet = MV_CC_SetWidth(cameraHandle, width);
    if (nRet != MV_OK) {
        qCritical() << QString("读取相机 %1 宽度失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
    } else {
        nRet = MV_CC_GetWidth(cameraHandle, &width_ret);
        if (nRet != MV_OK) {
            qCritical() << QString("读取相机 %1 宽度失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
        }
        if(width_ret.nCurValue != width) {
            qCritical() << QString("相机 %1 宽度设置值与读取值不符，设置值: %2, 读取值: %3")
                            .arg(cameraInfo.index)
                            .arg(width)
                            .arg(width_ret.nCurValue);
        }
        qInfo() << QString("相机 %1 宽度: %2").arg(cameraInfo.index).arg(width);
    }

    // 设置帧率
    nRet = MV_CC_SetFrameRate(cameraHandle, frame_rate);
    if (nRet != MV_OK) {
        qCritical() << QString("设置相机 %1 帧率失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
    } else {
        nRet = MV_CC_GetFrameRate(cameraHandle, &frame_rate_ret);
        if (nRet != MV_OK) {
            qCritical() << QString("读取相机 %1 帧率失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
        }
        if(frame_rate_ret.fCurValue != frame_rate) {
            qCritical() << QString("相机 %1 帧率设置值与读取值不符，设置值: %2, 读取值: %3")
                            .arg(cameraInfo.index)
                            .arg(frame_rate)
                            .arg(frame_rate_ret.fCurValue);
        }
        qInfo() << QString("相机 %1 帧率: %2").arg(cameraInfo.index).arg(frame_rate);
    }

    // GammaENable
    nRet = MV_CC_SetBoolValue(cameraHandle, "GammaEnable", true);
    if (nRet != MV_OK) {
        qCritical() << QString("设置相机 %1 Gamma使能失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
    } else {
        qInfo() << QString("相机 %1 Gamma使能设置成功。").arg(cameraInfo.index);
    }

    // 设置Gamma类型
    nRet = MV_CC_SetGammaSelector(cameraHandle, MV_GAMMA_SELECTOR_SRGB);
    if (nRet != MV_OK) {
        qCritical() << QString("设置相机 %1 Gamma类型失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
    } else {
        nRet = MV_CC_GetGammaSelector(cameraHandle, &gamma_selector_ret);
        if (nRet != MV_OK) {
            qCritical() << QString("读取相机 %1 Gamma类型失败，错误码: 0x%2").arg(cameraInfo.index).arg(nRet, 0, 16);
        }
        if(gamma_selector_ret.nCurValue != MV_GAMMA_SELECTOR_SRGB) {
            qCritical() << QString("相机 %1 Gamma类型设置值与读取值不符，设置值: %2, 读取值: %3")
                            .arg(cameraInfo.index)
                            .arg(MV_GAMMA_SELECTOR_SRGB)
                            .arg(gamma_selector_ret.nCurValue);
        }
        qInfo() << QString("相机 %1 Gamma类型: %2").arg(cameraInfo.index).arg(gamma_selector_ret.nCurValue);
    }

    int nPacketSize = MV_CC_GetOptimalPacketSize(cameraHandle);
    if (nPacketSize > 0)
    {
        nRet = MV_CC_SetIntValueEx(cameraHandle,"GevSCPSPacketSize",nPacketSize);
        if(nRet != MV_OK) {
            qWarning() << QString("Warning: Set Packet Size fail nRet [0x%1]!\n").arg(nRet, 0, 16);
        }
    } else {
        qWarning() << QString("Warning: Get Packet Size fail nRet [0x%1]!\n").arg(nPacketSize, 0, 16);
    }
    
    qInfo() << QString("相机 %1 打开成功。").arg(cameraInfo.index);
    return true;
}

void CameraManager::closeCamera(uint32_t cameraIndex)
{
    if (!m_cameraHandles.contains(cameraIndex)) {
        return;
    }

    void* cameraHandle = m_cameraHandles.value(cameraIndex);
    if (cameraHandle) {
        MV_CC_CloseDevice(cameraHandle);
        MV_CC_DestroyHandle(cameraHandle);
    }
    m_cameraHandles.remove(cameraIndex);
}

void CameraManager::updateCameraStatus(uint32_t cameraIndex, CameraStatus status)
{
    uint32_t nRet;
    QString camerastate_current = getCameraStatusString(cameraIndex);
    QString camerastate_new = (status == CAMERA_DISCONNECTED) ? "未连接" :
                             (status == CAMERA_CONNECTED) ? "已连接" :
                             (status == CAMERA_ACQUIRING) ? "采集中" :
                             (status == CAMERA_ERROR) ? "错误" : "未知状态";
    // qDebug() << Q_FUNC_INFO << QString("检查相机 %1 连接状态...").arg(cameraIndex);
    nRet = MV_CC_IsDeviceConnected(m_cameraHandles.value(cameraIndex, nullptr));
    if (nRet != true) {
        status = CAMERA_DISCONNECTED;
    }
    // qDebug() << Q_FUNC_INFO << "检查相机信息";
    {
        QMutexLocker locker(&m_mutex);
        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引，无法更新状态:" << cameraIndex;
            return;
        }
        // qDebug() << Q_FUNC_INFO << "更新相机状态";
        qDebug() << QString("相机 %1 状态更新: %2 -> %3")
                        .arg(cameraIndex)
                        .arg(camerastate_current)
                        .arg(camerastate_new);
        m_cameraStatus.insert(cameraIndex, status);

    }
    // qDebug() << Q_FUNC_INFO << "end";
}

CameraThread::CameraThread(void* cameraHandle, uint32_t cameraIndex, QObject *parent)
    : QThread(parent),
      m_cameraHandle(cameraHandle),
      m_cameraIndex(cameraIndex),
      m_isAcquiring(false),
      m_lastImage(QImage())
{
}

void CameraManager::onCameraThreadFinished()
{

}

void CameraManager::updateCamera(uint32_t id)
{
    // qDebug() << Q_FUNC_INFO << QString(": camera id %1 enter").arg(id);
    if (m_cameraHandles.contains(id) == false || MV_CC_IsDeviceConnected(m_cameraHandles[id]) == false) { // 实际没有连接相机
        // qDebug() << Q_FUNC_INFO << ": camera state disconnect";
        if (isAcquisition(id) == true) {
            stopAcquisition(id);
            qDebug() << Q_FUNC_INFO << QString("相机停止采集 id: %1").arg(id);
        }
        if (m_camera_connect_enable[id] == true) { // 需要连接相机， 重连
            switch (getCameraStatus(id))
            {
            case CAMERA_ACQUIRING:
            case CAMERA_ERROR:
            case CAMERA_CONNECTED:
                qDebug() << Q_FUNC_INFO << QString("相机断开连接 id: %1").arg(id);
                disconnectCamera(id);
                break;
            case CAMERA_DISCONNECTED:
                break;
            default:
                qCritical() << Q_FUNC_INFO << QString("unkown state %1").arg(getCameraStatus(id));
            }
            qDebug() << Q_FUNC_INFO << QString("相机重连 id: %1").arg(id);
            qDebug() << Q_FUNC_INFO << QString("相机开始连接 id: %1").arg(id);
            connectCamera(id);
        }
    } else { // 相机已经连接了
        // qDebug() << Q_FUNC_INFO << ": camera state connect";
        if (m_camera_connect_enable[id] == false) {
            if (isAcquisition(id) == true) { // 没有采集
                qDebug() << Q_FUNC_INFO << QString("相机停止采集 id: %1").arg(id);
                stopAcquisition(id);
            }
            qDebug() << Q_FUNC_INFO << QString("相机断开连接 id: %1").arg(id);
            disconnectCamera(id);
            return;
        }
        if (m_camera_acquir_enable[id] == true) { // 需要采集
            if (isAcquisition(id) == false) { // 没有采集
                qDebug() << Q_FUNC_INFO << QString("相机开始采集 id: %1").arg(id);
                startAcquisition(id);
            }
        } else {
            if (isAcquisition(id) == true) {
                qDebug() << Q_FUNC_INFO << QString("相机停止采集 id: %1").arg(id);
                stopAcquisition(id);
            }
        }
    }
    // qDebug() << Q_FUNC_INFO << ": exit";

}

void CameraManager::run()
{
    {
        QMutexLocker locker(&m_mutex);
        daemon_thread_run = true;
    }

    while(daemon_thread_run) {
        for (uint32_t id: m_cameras.keys()) {
            updateCamera(id);
        }
        QThread::msleep(1000);
    }
    daemon_thread_run = false;
}

CameraThread::~CameraThread()
{
    stopAcquisition();
    wait();
}

void CameraThread::stopAcquisition()
{
    QMutexLocker locker(&m_mutex);
    m_isAcquiring = false;
    m_waitCondition.wakeAll();
}

bool CameraThread::isRunning() const
{
    QMutexLocker locker(&m_mutex);
    return m_isAcquiring;
}

QImage CameraThread::getLastImage() const
{
    QMutexLocker locker(&m_mutex);
    return m_lastImage;
}

void* CameraThread::getCameraHandle() const
{
    return m_cameraHandle;
}

void CameraThread::run()
{
    {
        QMutexLocker locker(&m_mutex);
        m_isAcquiring = true;
    }

    qInfo() << QString("相机 %1 采集线程启动...").arg(m_cameraIndex);
    // 开始采集
    uint32_t nRet = MV_CC_StartGrabbing(m_cameraHandle);
    if (nRet != MV_OK) {
        qCritical() << QString("相机 %1 开始采集失败，错误码: %2")
                        .arg(m_cameraIndex)
                        .arg(nRet);
        QMutexLocker locker(&m_mutex);
        m_isAcquiring = false;
        return;
    }

    MV_FRAME_OUT stImageInfo = {0};

    while (true) {
        {
            QMutexLocker locker(&m_mutex);
            if (!m_isAcquiring) {
                break;
            }
        }

        // 获取图像
        nRet = MV_CC_GetImageBuffer(m_cameraHandle, &stImageInfo, 1000);
        if (nRet == MV_OK) {
            QImage image = convertToQImage(&stImageInfo);
            // QImage image = convertBayerToQImage(&stImageInfo);
            // 添加安全检查
            if (!image.isNull()) {
                {
                    QMutexLocker locker(&m_mutex);
                    if (!m_lastImage.isNull()) {
                        m_lastImage = QImage(); // 清空旧图像
                    }
                    m_lastImage = image;
                }
                emit newImage(image);
            } else {
                qWarning() << QString("相机 %1 转换的图像无效或为空")
                                .arg(m_cameraIndex);
            }
            // MV_CC_FreeImageBuffer(m_cameraHandle, &stImageInfo);
        } else {
            qWarning() << QString("相机 %1 获取图像失败，错误码: 0x%2")
                            .arg(m_cameraIndex)
                            .arg(nRet, 0, 16);
        }
        MV_CC_FreeImageBuffer(m_cameraHandle, &stImageInfo);
        MV_CC_ClearImageBuffer(m_cameraHandle);

        QThread::msleep(3); // 避免过度占用CPU
    }

    MV_CC_StopGrabbing(m_cameraHandle);
    QMutexLocker locker(&m_mutex);
    m_isAcquiring = false;
    qInfo() << QString("相机 %1 采集线程结束。").arg(m_cameraIndex);
}
QImage CameraThread::convertToQImage(MV_FRAME_OUT *pFrame)
{
    if (!pFrame || !pFrame->pBufAddr) {
        return QImage();
    }
    
    uint32_t width = pFrame->stFrameInfo.nWidth;
    uint32_t height = pFrame->stFrameInfo.nHeight;
    
    // 根据像素格式进行转换
    switch (pFrame->stFrameInfo.enPixelType) {
    case PixelType_Gvsp_Mono8: // 8位灰度
        return QImage((uchar*)pFrame->pBufAddr, width, height, width, QImage::Format_Grayscale8);
        
    case PixelType_Gvsp_RGB8_Packed: // 24位RGB
        return QImage((uchar*)pFrame->pBufAddr, width, height, width * 3, QImage::Format_RGB888);
        
    case PixelType_Gvsp_BGR8_Packed: // 24位BGR
    {
        QImage bgrImage((uchar*)pFrame->pBufAddr, width, height, width * 3, QImage::Format_RGB888);
        return bgrImage.rgbSwapped();
    }
        
    // 添加拜耳格式处理
    case PixelType_Gvsp_BayerRG8:   // 拜耳RG8
    case PixelType_Gvsp_BayerGB8:   // 拜耳GB8  
    case PixelType_Gvsp_BayerGR8:   // 拜耳GR8
    case PixelType_Gvsp_BayerBG8:   // 拜耳BG8
    {
        return convertBayerToQImage(pFrame);
    }
        
    default:
        qWarning() << "不支持的像素格式:" << pFrame->stFrameInfo.enPixelType;
        return QImage();
    }
}

// QImage CameraThread::convertBayerToQImage(MV_FRAME_OUT *pFrame)
// {
//     // 详细的参数检查
//     if (!pFrame) {
//         qDebug() << "pFrame 为空指针";
//         return QImage();
//     }
    
//     if (!pFrame->pBufAddr) {
//         qDebug() << "图像缓冲区为空";
//         return QImage();
//     }
    
//     int width = pFrame->stFrameInfo.nWidth;
//     int height = pFrame->stFrameInfo.nHeight;
    
//     if (width <= 0 || height <= 0) {
//         qDebug() << "无效的图像尺寸:" << width << "x" << height;
//         return QImage();
//     }
    
//     if (pFrame->stFrameInfo.nFrameLen <= 0) {
//         qDebug() << "无效的帧长度:" << pFrame->stFrameInfo.nFrameLen;
//         return QImage();
//     }
    
//     // 计算需要的缓冲区大小
//     int requiredBufferSize = width * height * 3; // RGB24
    
//     // 分配RGB缓冲区 - 使用栈上数组或智能指针
//     uchar* rgbBuffer = new uchar[requiredBufferSize];
//     if (!rgbBuffer) {
//         qDebug() << "内存分配失败，大小:" << requiredBufferSize;
//         return convertBayerToMonoQImage(pFrame);
//     }
    
//     // 清零缓冲区
//     memset(rgbBuffer, 0, requiredBufferSize);
    
//     // 设置转换参数
//     MV_CC_PIXEL_CONVERT_PARAM_EX stConvertParam = {0};
//     stConvertParam.nWidth = width;
//     stConvertParam.nHeight = height;
//     stConvertParam.pSrcData = pFrame->pBufAddr;
//     stConvertParam.nSrcDataLen = pFrame->stFrameInfo.nFrameLen;
//     stConvertParam.enSrcPixelType = pFrame->stFrameInfo.enPixelType;
//     stConvertParam.enDstPixelType = PixelType_Gvsp_RGB8_Packed; // 转换为RGB24
//     stConvertParam.pDstBuffer = rgbBuffer;
//     stConvertParam.nDstBufferSize = requiredBufferSize;
    
//     // 执行转换
//     int nRet = MV_CC_ConvertPixelTypeEx(m_cameraHandle, &stConvertParam);
//     if (MV_OK != nRet) {
//         qDebug() << "拜耳转换失败，错误码(hex):" << QString("0x%1").arg(nRet, 0, 16);
        
//         // 清理内存
//         delete[] rgbBuffer;
        
//         // 回退到灰度显示
//         return convertBayerToMonoQImage(pFrame);
//     }
    
//     // 创建QImage并管理内存
//     // 注意：QImage不会复制数据，它直接使用rgbBuffer
//     // 我们需要确保在QImage销毁时清理内存
//     QImage image(rgbBuffer, width, height, width * 3, QImage::Format_RGB888);
    
//     // 检查图像是否有效
//     if (image.isNull() ) {
//         qDebug() << "创建的QImage无效";
//         delete[] rgbBuffer;
//         return QImage();
//     }
    
//     // 返回一个深度拷贝，这样QImage会管理自己的内存
//     QImage result = image.copy();
    
//     // 释放我们分配的内存
//     delete[] rgbBuffer;
    
//     return result;
// }
// 使用SDK进行拜耳转换
QImage CameraThread::convertBayerToQImage(MV_FRAME_OUT *pFrame)
{
    uint32_t width = pFrame->stFrameInfo.nWidth;
    uint32_t height = pFrame->stFrameInfo.nHeight;
    
    // 分配RGB缓冲区
    QVector<uchar> rgbBuffer(width * height * 3);
    
    // 设置转换参数
    MV_CC_PIXEL_CONVERT_PARAM_EX stConvertParam = {0};
    stConvertParam.nWidth = width;
    stConvertParam.nHeight = height;
    stConvertParam.pSrcData = pFrame->pBufAddr;
    stConvertParam.nSrcDataLen = pFrame->stFrameInfo.nFrameLen;
    stConvertParam.enSrcPixelType = pFrame->stFrameInfo.enPixelType;
    stConvertParam.enDstPixelType = PixelType_Gvsp_RGB8_Packed; // 转换为RGB24
    stConvertParam.pDstBuffer = rgbBuffer.data();
    stConvertParam.nDstBufferSize = rgbBuffer.size();
    
    // 执行转换
    uint32_t nRet = MV_CC_ConvertPixelTypeEx(m_cameraHandle, &stConvertParam);
    if (MV_OK != nRet) {
        qWarning() << "拜耳转换失败:" << QString("0x%1").arg(nRet, 0, 16);
        
        // 失败时回退到灰度显示
        return convertBayerToMonoQImage(pFrame);
    }
    
    // 创建QImage（注意：SDK输出的是RGB格式）
    return QImage(rgbBuffer.data(), width, height, width * 3, QImage::Format_RGB888);
}

// 备用方案：转换为灰度图像
QImage CameraThread::convertBayerToMonoQImage(MV_FRAME_OUT *pFrame)
{
    uint32_t width = pFrame->stFrameInfo.nWidth;
    uint32_t height = pFrame->stFrameInfo.nHeight;
    
    QImage image(width, height, QImage::Format_Grayscale8);
    const uchar* bayerData = (const uchar*)pFrame->pBufAddr;
    
    for (uint32_t y = 0; y < height; ++y) {
        uchar* scanLine = image.scanLine(y);
        for (uint32_t x = 0; x < width; ++x) {
            scanLine[x] = bayerData[y * width + x];
        }
    }
    return image;
}