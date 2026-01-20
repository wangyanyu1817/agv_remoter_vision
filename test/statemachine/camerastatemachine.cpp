
#include "camerastatemachine.h"

CameraStateMachine::CameraStateMachine(int cameraIndex, CameraDeviceInfo deviceInfo, QObject *parent)
    : QObject(parent),
      m_cameraIndex(cameraIndex),
      m_currentState(CAMERA_DISCONNECT),
      m_targetState(CAMERA_TARGET_DISCONNECT),
      m_deviceInfo(deviceInfo),
      {}

CameraStateMachine::~CameraStateMachine() {
}

void CameraStateMachine::updateStateMachine() {
    CameraState next_status;
    int enumState = (int) CAMERA_UNAVAILABLE;
    QString current_state;
    QString target_state;

    if (is_state_transitioning()) {
        qDebug() << "相机" << m_cameraIndex << "状态机正在过渡中，当前状态:" << getState(current_state)
                 << "目标状态:" << getState(target_state);
    } else {
        qDebug() << "相机" << m_cameraIndex << "状态机无状态过渡，当前状态:" << getState(current_state)
                 << "目标状态:" << getState(target_state);
        return;
    }


    // 检查相机当前状态
    next_status = (MV_CC_IsDeviceAccessible(m_deviceInfo.deviceInfo, MV_ACCESS_Exclusive) != MV_OK) ? (CAMERA_UNAVAILABLE) \
                : (MV_CC_IsDeviceConnected(m_deviceInfo.deviceInfo) != MV_OK) ? (CAMERA_DISCONNECT) \
                : (CAMERA_CONNECT);

    
    if (next_status == m_currentState) {
        return;
    } else if (m_currentState > next_status) {
        enumState = (int)m_currentState;
        m_currentState = (CameraState)(enumState - 1);
        
    } else if (m_currentState < next_status) {
        enumState = (int)m_currentState;
        m_currentState = (CameraState)(enumState + 1);
    }

    // 更新采集状态
    acquiring = ((m_currentState == CAMERA_CONNECT && m_targetState == CAMERA_TARGET_ACQUIRING) ? true : false);

    if (m_currentState == CAMERA_CONNECT || m_lastState == CAMERA_CONNECT) {
        handleConnectedState();
    }
    if (m_currentState == CAMERA_DISCONNECT || m_lastState == CAMERA_DISCONNECT) {
        handleDisconnectedState();
    }
}

bool CameraStateMachine::handleDisconnectedState() {
    // // 处理断开连接状态的逻辑
    // // 1. 停止相机采集线程
    // if (m_cameraThread && m_cameraThread->isRunning()) {
    //     m_cameraThread->stopAcquisition();
    //     m_cameraThread->wait();
    // }
    // if (m_cameraManager) {
    //     if (m_cameraManager->CameraState(m_cameraIndex) != CAMERA_DISCONNECT) {
    //         // 重新连接
    //     } else {
    //         m_cameraManager->disconnectCamera(m_cameraIndex);
    //     }
    // }
}

bool CameraStateMachine::handleConnectedState() {
    // 处理连接状态的逻辑
}

bool CameraStateMachine::handleAcquiringState() {
    // // 处理采集状态的逻辑
    // if (m_cameraThread && !m_cameraThread->isRunning()) {
    //     m_cameraThread->start();
    // }
    // setCurrentState(CAMERA_ACQUIRING);
}

bool CameraStateMachine::handleErrorState() {
    // // 处理错误状态的逻辑
    // if (m_cameraThread && m_cameraThread->isRunning()) {
    //     m_cameraThread->stopAcquisition();
    //     m_cameraThread->wait();
    // }
    // if (m_cameraManager) {
    //     m_cameraManager->closeCamera(m_cameraIndex);
    // }
    // setCurrentState(CAMERA_ERROR);
}
