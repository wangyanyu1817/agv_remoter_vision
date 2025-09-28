#include "camerathread.h"
#include <QDebug>

CameraThread::CameraThread(QObject *parent)
    : QThread(parent), m_isRunning(false), m_cameraHandle(nullptr)
{
}

CameraThread::~CameraThread()
{
    stopCamera();
}

bool CameraThread::initCamera()
{
    m_isRunning = true;
    
    if (!initializeSDK()) {
        emit cameraError("SDK初始化失败");
        return false;
    }
    
    if (!openCamera()) {
        emit cameraError("相机打开失败");
        MV_CC_Finalize();
        return false;
    }
    
    return true;
}

void CameraThread::stopCamera()
{
    m_mutex.lock();
    m_isRunning = false;
    m_mutex.unlock();
    
    wait(); // 等待线程结束
}

bool CameraThread::initializeSDK()
{
    int nRet = MV_CC_Initialize();
    if (nRet != MV_OK) {
        qDebug() << "Initialize SDK fail! nRet:" << QString::number(nRet, 16);
        return false;
    }
    return true;
}

bool CameraThread::openCamera()
{
    MV_CC_DEVICE_INFO_LIST stDeviceList;
    memset(&stDeviceList, 0, sizeof(MV_CC_DEVICE_INFO_LIST));
    
    // 枚举设备
    int nRet = MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &stDeviceList);
    if (nRet != MV_OK || stDeviceList.nDeviceNum == 0) {
        qDebug() << "未找到相机设备";
        return false;
    }
    
    // 使用第一个设备
    nRet = MV_CC_CreateHandle(&m_cameraHandle, stDeviceList.pDeviceInfo[0]);
    if (nRet != MV_OK) {
        qDebug() << "创建相机句柄失败";
        return false;
    }
    
    // 打开设备
    nRet = MV_CC_OpenDevice(m_cameraHandle);
    if (nRet != MV_OK) {
        qDebug() << "打开相机失败";
        MV_CC_DestroyHandle(m_cameraHandle);
        m_cameraHandle = nullptr;
        return false;
    }

    // // 设置拜耳插值质量为"均衡"（效果和性能平衡）
    // MV_CC_SetBayerCvtQuality(m_cameraHandle, 1);

    // // 可选：启用平滑滤波
    // MV_CC_SetBayerFilterEnable(m_cameraHandle, true);

    // // 可选：设置Gamma值（1.0为线性，通常1.8-2.2视觉效果更好）
    // MV_CC_SetBayerGammaValue(m_cameraHandle, 2.2f);

    // 设置连续采集模式
    nRet = MV_CC_SetEnumValue(m_cameraHandle, "TriggerMode", 0);
    if (nRet != MV_OK) {
        qDebug() << "设置触发模式失败";
    }
    
    // 开始取流
    nRet = MV_CC_StartGrabbing(m_cameraHandle);
    if (nRet != MV_OK) {
        qDebug() << "开始取流失败";
        MV_CC_CloseDevice(m_cameraHandle);
        MV_CC_DestroyHandle(m_cameraHandle);
        m_cameraHandle = nullptr;
        return false;
    }
    
    return true;
}

void CameraThread::run()
{
    MV_FRAME_OUT stImageInfo = {0};
    
    while (true) {
        m_mutex.lock();
        if (!m_isRunning) {
            m_mutex.unlock();
            break;
        }
        m_mutex.unlock();
        
        // 获取图像缓冲区
        int nRet = MV_CC_GetImageBuffer(m_cameraHandle, &stImageInfo, 1000);
        if (nRet == MV_OK) {
            // 转换为QImage并发送信号
            QImage image = convertToQImage(&stImageInfo);
            if (!image.isNull()) {
                emit newImage(image);
            }
            
            // 释放缓冲区
            MV_CC_FreeImageBuffer(m_cameraHandle, &stImageInfo);
        }
        
        msleep(1); // 稍微让出CPU
    }
    
    // 清理资源
    if (m_cameraHandle) {
        MV_CC_StopGrabbing(m_cameraHandle);
        MV_CC_CloseDevice(m_cameraHandle);
        MV_CC_DestroyHandle(m_cameraHandle);
        m_cameraHandle = nullptr;
    }
    
    MV_CC_Finalize();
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
// // 新增的拜耳格式转换函数
// QImage CameraThread::convertBayerToQImage(MV_FRAME_OUT *pFrame)
// {
//     int width = pFrame->stFrameInfo.nWidth;
//     int height = pFrame->stFrameInfo.nHeight;
    
//     // 方法1：简单转换为灰度图像（快速但不彩色）
//     QImage image(width, height, QImage::Format_Grayscale8);
    
//     const uchar* bayerData = (const uchar*)pFrame->pBufAddr;
//     for (int y = 0; y < height; ++y) {
//         uchar* scanLine = image.scanLine(y);
//         for (int x = 0; x < width; ++x) {
//             // 直接使用拜耳数据作为灰度值
//             scanLine[x] = bayerData[y * width + x];
//         }
//     }
//     return image;
// }