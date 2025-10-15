#include "virtualkeyboard.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QSignalMapper>
#include <QApplication>

VirtualKeyboard::VirtualKeyboard(QWidget *parent)
    : QWidget(parent), m_targetEdit(nullptr)
{
    setupUI();
    setWindowTitle("虚拟键盘");
    setFixedSize(600, 250);
    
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