#include "virtualkeyboard.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QSignalMapper>
#include <QApplication>
#include <QDebug>
#include <QMouseEvent>
VirtualKeyboard::VirtualKeyboard(QWidget *parent)
    : QWidget(parent), m_targetEdit(nullptr), m_dragging(false)
{
    setupUI();
    setWindowTitle("虚拟键盘 - 触摸拖拽");
    setFixedSize(600, 250);
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    
    // 启用触摸跟踪
    setAttribute(Qt::WA_AcceptTouchEvents);
    
    // 设置样式
    setStyleSheet(
        "VirtualKeyboard {"
        "    background-color: #f0f0f0;"
        "    border: 2px solid #cccccc;"
        "    border-radius: 10px;"
        "}"
        "QPushButton {"
        "    background-color: #ffffff;"
        "    border: 1px solid #cccccc;"
        "    border-radius: 5px;"
        "    font-size: 16px;"
        "}"
        "QPushButton:pressed {"
        "    background-color: #e0e0e0;"
        "}"
    );
    
    qDebug() << "虚拟键盘已创建，支持触摸拖拽";
}

void VirtualKeyboard::setupUI()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    
    // 第一行：数字
    QHBoxLayout *row1Layout = new QHBoxLayout();
    QStringList row1 = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (const QString &key : row1) {
        QPushButton *button = new QPushButton(key, this);
        button->setFixedSize(50, 40);
        button->setStyleSheet("QPushButton { font-size: 16px; }");
        // 使用 Lambda 表达式替代 QSignalMapper
        connect(button, &QPushButton::clicked, [this, key]() {
            onKeyPressed(key);
        });
        row1Layout->addWidget(button);
    }
    row1Layout->addStretch();
    
    // 第二行：字母
    QHBoxLayout *row2Layout = new QHBoxLayout();
    QStringList row2 = {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"};
    for (const QString &key : row2) {
        QPushButton *button = new QPushButton(key, this);
        button->setFixedSize(50, 40);
        button->setStyleSheet("QPushButton { font-size: 16px; }");
        connect(button, &QPushButton::clicked, [this, key]() {
            onKeyPressed(key);
        });
        row2Layout->addWidget(button);
    }
    row2Layout->addStretch();
    
    // 第三行：字母
    QHBoxLayout *row3Layout = new QHBoxLayout();
    QStringList row3 = {"a", "s", "d", "f", "g", "h", "j", "k", "l"};
    for (const QString &key : row3) {
        QPushButton *button = new QPushButton(key, this);
        button->setFixedSize(50, 40);
        button->setStyleSheet("QPushButton { font-size: 16px; }");
        connect(button, &QPushButton::clicked, [this, key]() {
            onKeyPressed(key);
        });
        row3Layout->addWidget(button);
    }
    row3Layout->addStretch();
    
    // 第四行：字母和符号
    QHBoxLayout *row4Layout = new QHBoxLayout();
    QStringList row4 = {"z", "x", "c", "v", "b", "n", "m", ".", "-", "_", "@"};
    for (const QString &key : row4) {
        QPushButton *button = new QPushButton(key, this);
        button->setFixedSize(50, 40);
        button->setStyleSheet("QPushButton { font-size: 16px; }");
        connect(button, &QPushButton::clicked, [this, key]() {
            onKeyPressed(key);
        });
        row4Layout->addWidget(button);
    }
    row4Layout->addStretch();
    
    // 功能键行（保持不变）
    QHBoxLayout *funcLayout = new QHBoxLayout();
    
    QPushButton *backspaceBtn = new QPushButton("退格", this);
    backspaceBtn->setFixedSize(80, 40);
    backspaceBtn->setStyleSheet("QPushButton { font-size: 14px; background-color: #ff6b6b; color: white; }");
    connect(backspaceBtn, &QPushButton::clicked, this, &VirtualKeyboard::onBackspacePressed);
    
    QPushButton *spaceBtn = new QPushButton("空格", this);
    spaceBtn->setFixedSize(120, 40);
    spaceBtn->setStyleSheet("QPushButton { font-size: 14px; }");
    connect(spaceBtn, &QPushButton::clicked, this, &VirtualKeyboard::onSpacePressed);
    
    QPushButton *enterBtn = new QPushButton("确定", this);
    enterBtn->setFixedSize(80, 40);
    enterBtn->setStyleSheet("QPushButton { font-size: 14px; background-color: #4ecdc4; color: white; }");
    connect(enterBtn, &QPushButton::clicked, this, &VirtualKeyboard::onEnterPressed);
    
    QPushButton *closeBtn = new QPushButton("关闭", this);
    closeBtn->setFixedSize(80, 40);
    closeBtn->setStyleSheet("QPushButton { font-size: 14px; background-color: #95a5a6; color: white; }");
    connect(closeBtn, &QPushButton::clicked, this, &VirtualKeyboard::onClosePressed);
    
    funcLayout->addWidget(backspaceBtn);
    funcLayout->addWidget(spaceBtn);
    funcLayout->addWidget(enterBtn);
    funcLayout->addWidget(closeBtn);
    funcLayout->addStretch();
    
    mainLayout->addLayout(row1Layout);
    mainLayout->addLayout(row2Layout);
    mainLayout->addLayout(row3Layout);
    mainLayout->addLayout(row4Layout);
    mainLayout->addLayout(funcLayout);
}

// 触摸屏按下事件
void VirtualKeyboard::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragPosition = event->globalPos() - frameGeometry().topLeft();
        event->accept();
        
        qDebug() << "触摸按下，开始拖拽";
    }
}

// 触摸屏移动事件
void VirtualKeyboard::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        QPoint newPos = event->globalPos() - m_dragPosition;
        move(newPos);
        event->accept();
        
        qDebug() << "触摸移动，新位置:" << newPos;
    }
}

// 触摸屏释放事件
void VirtualKeyboard::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        event->accept();
        
        qDebug() << "触摸释放，结束拖拽";
    }
}

void VirtualKeyboard::setTargetLineEdit(QLineEdit *target)
{
    m_targetEdit = target;
}

void VirtualKeyboard::onKeyPressed(const QString &key)
{
    if (m_targetEdit) {
        m_targetEdit->insert(key);
    }
}

void VirtualKeyboard::onBackspacePressed()
{
    if (m_targetEdit) {
        m_targetEdit->backspace();
    }
}

void VirtualKeyboard::onSpacePressed()
{
    if (m_targetEdit) {
        m_targetEdit->insert(" ");
    }
}

void VirtualKeyboard::onEnterPressed()
{
    hide();
}

void VirtualKeyboard::onClosePressed()
{
    hide();
}