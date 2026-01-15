#include "cameramanager.h"
#include <QDebug>
#include <QDateTime>
#include <QTextEdit>

QMutex CameraManager::s_sdkMutex;
int CameraManager::s_sdkRefCount = 0;

CameraManager::CameraManager(QObject *parent)
    : QObject(parent),
      m_activeCameraIndex(-1),
      m_sdkInitialized(false)
{
}

CameraManager::~CameraManager()
{
    stopAllCameras();
    // 关闭所有相机
    for (auto it = m_cameras.begin(); it != m_cameras.end(); ++it) {
        disconnectCamera(it.key());
    }
    // 清理SDK
    cleanupSDK();
}

bool CameraManager::initializeAllCameras() 
{
    enumerateCameras();
    return true;
}
QList<CameraDeviceInfo> CameraManager::enumerateCameras()
{
    QList<CameraDeviceInfo> cameraList;

    qDebug() << "枚举相机开始...";
    if (!initializeSDK()) {
        qDebug() << "SDK未初始化，无法枚举相机";
        return cameraList;
    }

    int nRet = MV_CC_EnumDevices(MV_GIGE_DEVICE, &rawDeviceList);
    if (nRet != MV_OK) {
        qDebug() << "枚举相机失败，错误码:" << nRet;
        return cameraList;
    }

    {
        QMutexLocker locker(&m_mutex);
        qDebug() << "获取相机列表锁定成功";

        m_cameras.clear();
        m_cameraStatus.clear();

        qDebug() << QString("检测到 %1 台相机").arg(rawDeviceList.nDeviceNum);

        for (unsigned int i = 0; i < rawDeviceList.nDeviceNum; ++i) {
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
            cameraList.append(cameraInfo);

            qDebug() << QString("检测到相机 %1: %2 (SN: %3, IP: %4)")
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

bool CameraManager::connectCamera(int cameraIndex)
{
    CameraDeviceInfo *cameraInfo = nullptr;
    {
        QMutexLocker locker(&m_mutex);
        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引:" << cameraIndex;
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
            qDebug() << "无法找到相机信息:" << cameraIndex;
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

bool CameraManager::disconnectCamera(int cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);

        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引:" << cameraIndex;
            return false;
        }

        if (m_cameraStatus[cameraIndex] == CAMERA_DISCONNECTED) {
            qDebug() << "相机已断开:" << cameraIndex;
            return true;
        }
    }

    stopAcquisition(cameraIndex);
    closeCamera(cameraIndex);
    updateCameraStatus(cameraIndex, CAMERA_DISCONNECTED);
    return true;
}

bool CameraManager::startAcquisition(int cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);

        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引:" << cameraIndex;
            return false;
        }

        if (m_cameraStatus[cameraIndex] == CAMERA_ACQUIRING) {
            qDebug() << "相机已在采集:" << cameraIndex;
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
                qDebug() << "无效的相机句柄，无法启动采集:" << cameraIndex;
                return false;
            }
            CameraThread *cameraThread = new CameraThread(cameraHandle, cameraIndex, this);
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
                    this, [cameraThread]() {
                        cameraThread->deleteLater();
                    });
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

bool CameraManager::stopAcquisition(int cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);

        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引:" << cameraIndex;
            return false;
        }

        if (m_cameraStatus[cameraIndex] != CAMERA_ACQUIRING) {
            qDebug() << "相机未在采集:" << cameraIndex;
            return true;
        }

        if (!m_cameraThreads.contains(cameraIndex)) {
            qDebug() << "相机线程不存在，无法停止采集:" << cameraIndex;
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

bool CameraManager::startAllCameras()
{
    bool allStarted = true;
    for (int cameraIndex : m_cameras.keys()) {
        if (!startAcquisition(cameraIndex)) {
            allStarted = false;
        }
    }
    return allStarted;
}

bool CameraManager::stopAllCameras()
{
    bool allStopped = true;
    for (int cameraIndex : m_cameras.keys()) {
        if (!stopAcquisition(cameraIndex)) {
            allStopped = false;
        }
    }
    return allStopped;
}

void CameraManager::switchToNextCamera()
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_cameras.isEmpty()) return;
    }

    // 停止当前相机采集
    if (m_activeCameraIndex >= 0 && m_cameraThreads.contains(m_activeCameraIndex)) {
        stopAcquisition(m_activeCameraIndex);
    }

    // 计算下一个相机索引
    QList<int> cameraIndices = m_cameras.keys();
    if (cameraIndices.isEmpty()) {
        m_activeCameraIndex = -1;
        return;
    }

    int currentPos = cameraIndices.indexOf(m_activeCameraIndex);
    int nextIndex = (currentPos + 1) % cameraIndices.size();
    m_activeCameraIndex = cameraIndices[nextIndex];

    // 启动下一个相机采集
    startAcquisition(m_activeCameraIndex);
    emit cameraActivated(m_activeCameraIndex);
}

void CameraManager::switchToPreviousCamera()
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_cameras.isEmpty()) return;
    }

    // 停止当前相机采集
    if (m_activeCameraIndex >= 0 && m_cameraThreads.contains(m_activeCameraIndex)) {
        stopAcquisition(m_activeCameraIndex);
    }

    // 计算上一个相机索引
    QList<int> cameraIndices = m_cameras.keys();
    if (cameraIndices.isEmpty()) {
        m_activeCameraIndex = -1;
        return;
    }

    int currentPos = cameraIndices.indexOf(m_activeCameraIndex);
    int prevIndex = (currentPos - 1 + cameraIndices.size()) % cameraIndices.size();
    m_activeCameraIndex = cameraIndices[prevIndex];

    // 启动上一个相机采集
    startAcquisition(m_activeCameraIndex);
    emit cameraActivated(m_activeCameraIndex);
}

void CameraManager::setActiveCamera(int cameraIndex)
{
    {
        QMutexLocker locker(&m_mutex);
        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引:" << cameraIndex;
            return;
        }
    }

    // 停止当前相机采集
    if (m_activeCameraIndex >= 0 && m_cameraThreads.contains(m_activeCameraIndex)) {
        stopAcquisition(m_activeCameraIndex);
    }

    m_activeCameraIndex = cameraIndex;
    startAcquisition(m_activeCameraIndex);
    emit cameraActivated(m_activeCameraIndex);
}

int CameraManager::getActiveCameraIndex() const
{
    QMutexLocker locker(&m_mutex);
    return m_activeCameraIndex;
}

CameraStatus CameraManager::getCameraStatus(int cameraIndex) const
{
    QMutexLocker locker(&m_mutex);
    return m_cameraStatus.value(cameraIndex, CAMERA_DISCONNECTED);
}

QString CameraManager::getCameraStatusString(int cameraIndex) const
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

QString CameraManager::getCameraName(int cameraIndex) const
{
    QMutexLocker locker(&m_mutex);
    if (m_cameras.contains(cameraIndex)) {
        return m_cameras[cameraIndex].modelName;
    }
    return QString();
}

int CameraManager::getCameraCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_cameras.size();
}

bool CameraManager::isCameraAvailable(int cameraIndex) const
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
        qDebug() << "首次初始化SDK...";
        int nRet = MV_CC_Initialize();
        if (nRet != MV_OK) {
            qDebug() << "初始化SDK失败，错误码:" << nRet;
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
            qDebug() << "引用计数为0，释放SDK资源...";
            MV_CC_Finalize();
            m_sdkInitialized = false;
        }
    }
    qDebug() << "SDK清理完成。当前引用计数:" << s_sdkRefCount;
}

bool CameraManager::openCamera(CameraDeviceInfo &cameraInfo)
{
    void* cameraHandle = nullptr;
    short int nRet;
    nRet = MV_CC_IsDeviceAccessible((MV_CC_DEVICE_INFO*)cameraInfo.deviceInfo, MV_ACCESS_Exclusive);
    if (nRet != true) {
        qDebug() << QString("相机不可访问，错误码: 0x%1").arg(nRet, 0, 16);
        return false;
    }
    nRet = MV_CC_CreateHandle(&cameraHandle, (const MV_CC_DEVICE_INFO*)cameraInfo.deviceInfo);
    if (nRet != MV_OK) {
        qDebug() << QString("创建相机句柄失败，错误码: 0x%1").arg(nRet, 0, 16);
        return false;
    }

    qDebug() << QString("打开相机 %1...").arg(cameraInfo.index);
    nRet = MV_CC_OpenDevice(cameraHandle);
    if (nRet != MV_OK) {
        qDebug() << QString("打开相机失败，错误码: 0x%1").arg(nRet, 0, 16);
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
        qDebug() << QString("设置触发模式失败，错误码: 0x%1").arg(nRet, 0, 16);
    }
    {
        QMutexLocker locker(&m_mutex);
        m_cameraHandles.insert(cameraInfo.index, cameraHandle);
    }
    qDebug() << QString("相机 %1 打开成功。").arg(cameraInfo.index);
    return true;
}

void CameraManager::closeCamera(int cameraIndex)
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

void CameraManager::updateCameraStatus(int cameraIndex, CameraStatus status)
{
    int nRet;
    QString camerastate_current = getCameraStatusString(cameraIndex);
    QString camerastate_new = (status == CAMERA_DISCONNECTED) ? "未连接" :
                             (status == CAMERA_CONNECTED) ? "已连接" :
                             (status == CAMERA_ACQUIRING) ? "采集中" :
                             (status == CAMERA_ERROR) ? "错误" : "未知状态";
    qDebug() << Q_FUNC_INFO << QString("检查相机 %1 连接状态...").arg(cameraIndex);
    nRet = MV_CC_IsDeviceConnected(m_cameraHandles.value(cameraIndex, nullptr));
    if (nRet != true) {
        status = CAMERA_DISCONNECTED;
    }
    qDebug() << Q_FUNC_INFO << "检查相机信息";
    {
        QMutexLocker locker(&m_mutex);
        if (!m_cameras.contains(cameraIndex)) {
            qDebug() << "无效的相机索引，无法更新状态:" << cameraIndex;
            return;
        }
        qDebug() << Q_FUNC_INFO << "更新相机状态";
        qDebug() << QString("相机 %1 状态更新: %2 -> %3")
                        .arg(cameraIndex)
                        .arg(camerastate_current)
                        .arg(camerastate_new);
        m_cameraStatus.insert(cameraIndex, status);

    }
    qDebug() << Q_FUNC_INFO << "end";
}

CameraThread::CameraThread(void* cameraHandle, int cameraIndex, QObject *parent)
    : QThread(parent),
      m_cameraHandle(cameraHandle),
      m_cameraIndex(cameraIndex),
      m_isAcquiring(false)
{
}

CameraThread::~CameraThread()
{
    stopAcquisition();
    wait();
}

void CameraManager::onCameraThreadFinished()
{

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

    // 开始采集
    int nRet = MV_CC_StartGrabbing(m_cameraHandle);
    if (nRet != MV_OK) {
        qDebug() << QString("相机 %1 开始采集失败，错误码: %2")
                        .arg(m_cameraIndex)
                        .arg(nRet);
        QMutexLocker locker(&m_mutex);
        m_isAcquiring = false;
        return;
    }
    // locker.unlock();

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
            // QImage image = convertToQImage(&stImageInfo);
            QImage image = convertBayerToQImage(&stImageInfo);
            if (!image.isNull()) {
                {
                    QMutexLocker locker(&m_mutex);
                    m_lastImage = image.copy();
                }
                emit newImage(image);
            }
            MV_CC_FreeImageBuffer(m_cameraHandle, &stImageInfo);
        } else {
            qDebug() << QString("相机 %1 获取图像失败，错误码: %2")
                            .arg(m_cameraIndex)
                            .arg(nRet);
        }

        msleep(1);
    }

    MV_CC_StopGrabbing(m_cameraHandle);
    QMutexLocker locker(&m_mutex);
    m_isAcquiring = false;
}
QImage CameraThread::convertToQImage(MV_FRAME_OUT *pFrame)
{
    if (!pFrame || !pFrame->pBufAddr) {
        return QImage();
    }
    
    int width = pFrame->stFrameInfo.nWidth;
    int height = pFrame->stFrameInfo.nHeight;
    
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
        qDebug() << "不支持的像素格式:" << pFrame->stFrameInfo.enPixelType;
        return QImage();
    }
}

// 使用SDK进行拜耳转换
QImage CameraThread::convertBayerToQImage(MV_FRAME_OUT *pFrame)
{
    int width = pFrame->stFrameInfo.nWidth;
    int height = pFrame->stFrameInfo.nHeight;
    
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
    int nRet = MV_CC_ConvertPixelTypeEx(m_cameraHandle, &stConvertParam);
    if (MV_OK != nRet) {
        qDebug() << "拜耳转换失败:" << nRet;
        
        // 失败时回退到灰度显示
        return convertBayerToMonoQImage(pFrame);
    }
    
    // 创建QImage（注意：SDK输出的是RGB格式）
    return QImage(rgbBuffer.data(), width, height, width * 3, QImage::Format_RGB888);
}
// 备用方案：转换为灰度图像
QImage CameraThread::convertBayerToMonoQImage(MV_FRAME_OUT *pFrame)
{
    int width = pFrame->stFrameInfo.nWidth;
    int height = pFrame->stFrameInfo.nHeight;
    
    QImage image(width, height, QImage::Format_Grayscale8);
    const uchar* bayerData = (const uchar*)pFrame->pBufAddr;
    
    for (int y = 0; y < height; ++y) {
        uchar* scanLine = image.scanLine(y);
        for (int x = 0; x < width; ++x) {
            scanLine[x] = bayerData[y * width + x];
        }
    }
    return image;
}