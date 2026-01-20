
#ifndef CAMERASTATEMACHINE_H
#define CAMERASTATEMACHINE_H

#include <QObject>
#include <QList>
#include "MvCamera.h"
#include "MvErrorDefine.h"
#include "CameraParams.h"
#include "MvCamera.h"

// 相机设备信息结构
struct CameraDeviceInfo
{
    QString deviceId;
    QString serialNumber;
    QString modelName;
    QString ipAddress;
    int index;
    MV_CC_DEVICE_INFO *deviceInfo;
};

// 相机状态枚举, 状态包括不可用状态、连接状态、采集状态、错误状态
enum CameraState
{
    CAMERA_UNAVAILABLE = 0,
    CAMERA_DISCONNECT = 1,
    CAMERA_CONNECT = 2,
};

enum CameraTargetStatus
{
    CAMERA_TARGET_UNAVAILABLE = 0,
    CAMERA_TARGET_DISCONNECT = 1,
    CAMERA_TARGET_CONNECT = 2,
    CAMERA_TARGET_ACQUIRING = 4,
};

// 相机状态机类
// 相机状态中保存上次状态，当前状态，前端通过接口设置的目标状态，在状态机中调用所有handle，在handle中处理，进入状态，保持状态，退出状态
class CameraStateMachine : public QObject
{
    Q_OBJECT

public:
    CameraStateMachine(int cameraIndex, CameraDeviceInfo deviceInfo, QObject *parent = nullptr);
    ~CameraStateMachine();

    int getCameraIndex() const;
    void printState() const {
        QString last_state;
        QString cur_state;
        QString target_state;

        getPreState(last_state);
        getState(cur_state);
        getTargetState(target_state);

        qDebug() << QString("相机 %1, 上一次状态 %2, 当前状态 %3, 目标状态 %4").arg(m_cameraIndex).arg(last_state).arg(cur_state).arg(target_state);
    }
    void getPreState(CameraState &state) const { state = m_lastState; }
    void getPreState(int &state) const { state = (int)m_lastState; }
    void getPreState(QString &state) const {
        switch(m_lastState) {
        case CAMERA_UNAVAILABLE:
            state = QString("unavailable");
            break;
        case CAMERA_DISCONNECT:
            state = QString("disconnect");
            break;
        case CAMERA_CONNECT:
            state = QString("connect");
            break;
        default:
            state = QString("unkown");
        }
    }
    void getState(CameraState &state) const { state = m_currentState; }
    void getState(int &state) const { state = (int)m_currentState; }
    void getState(QString &state) const {
        switch(m_currentState) {
        case CAMERA_UNAVAILABLE:
            state = QString("unavailable");
            break;
        case CAMERA_DISCONNECT:
            state = QString("disconnect");
            break;
        case CAMERA_CONNECT:
            state = QString("connect");
            break;
        default:
            state = QString("unkown");
        }
    }
    bool incState() {
        int temp;

        if (m_currentState < CAMERA_UNAVAILABLE) {
            qCritical() << QString("m_currentState %1, outofrange").arg((int)m_currentState);
            return false;
        }
        if (m_currentState >= CAMERA_CONNECT) {
            qDebug() << "incState failed. max is CAMERA CONNECT";
            return false;
        }
        m_lastState = m_currentState;

        getState(temp);
        temp++;

        m_currentState = (CameraState)temp;

        return true;
    }
    bool decState() {
        int temp;

        m_lastState = m_currentState;
        if (m_currentState <= CAMERA_UNAVAILABLE) {
            qCritical() << QString("m_currentState %1, outofrange").arg((int)m_currentState);
            return false;
        }
        if (m_currentState > CAMERA_CONNECT) {
            qDebug() << "decrease failed. max is CAMERA CONNECT";
            return false;
        }
        m_lastState = m_currentState;

        getState(temp);
        temp--;
        
        m_currentState = (CameraState)(temp);
        return true;
    }
    void getTargetState(CameraTargetStatus& state) const { state = m_targetState; }
    void getTargetState(int &state) const { state = (int)m_targetState; }
    void getTargetState(QString &state) const {
        switch (m_currentState)
        {
        case CAMERA_TARGET_UNAVAILABLE:
            state = QString("target_unavailable");
            break;
        case CAMERA_TARGET_DISCONNECT:
            state = QString("target_disconnnect");
            break;
        case CAMERA_TARGET_CONNECT:
            state = QString("target_connect");
            break;
        case CAMERA_TARGET_ACQUIRING:
            state = QString("target_acquiring");
            break;
        default:
            state = QString("unkown");
            break;
        }
    }

    CameraState getCurrentState() const
    {
        return m_currentState;
    };

    // void setCurrentState(CameraState newState)
    // {
    //     CameraState previousState = m_currentState;
    //     m_currentState = newState;
    //     if (m_currentState == m_targetState && previousState != m_targetState)
    //     {
    //         emit stateChanged(m_cameraIndex, newState);
    //     }
    // }

    void setTargetState(CameraTargetStatus targetState)
    {
        if (m_targetState == targetState)
        {
            return;
        }
        m_targetState = targetState;
        updateStateMachine();
    }

    bool is_state_transitioning() const
    {
        bool isTransitioning = (m_currentState != m_lastState);
        return isTransitioning;
    }

    bool is_acquiring() const { return acquiring; }

signals:
    void stateChanged(int cameraIndex, CameraState last_state, CameraState newState, CameraTargetStatus target_state);

public slots:
    void updateStateMachine();

private: // member
    CameraState m_lastState;
    CameraState m_currentState;
    CameraTargetStatus m_targetState;
    bool acquiring;

    int m_cameraIndex;

    CameraDeviceInfo m_deviceInfo;

private: // method
    bool handleUnavailableState();
    bool handleDisconnectedState();
    bool handleConnectedState();
    bool handleAcquiringState();
    bool handleErrorState();
};
#endif