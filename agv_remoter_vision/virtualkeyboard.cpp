#include "virtualkeyboard.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStackedLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QApplication>
#include <QDebug>
#include <QMouseEvent>
#include <QStyle>

VirtualKeyboard::VirtualKeyboard(QWidget *parent)
    : QWidget(parent), m_targetEdit(nullptr), m_dragging(false),
      m_stackedLayout(nullptr), m_lowercasePage(nullptr), 
      m_uppercasePage(nullptr), m_symbolsPage(nullptr),
      m_pageSwitchButton(nullptr), m_currentPageIndex(0)
{
    setupUI();
    setWindowTitle("虚拟键盘");
    setFixedSize(400, 250);
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    
    setAttribute(Qt::WA_AcceptTouchEvents);
    
    setStyleSheet(
        "VirtualKeyboard {"
        "    background-color: #f5f5f5;"
        "    border: 2px solid #cccccc;"
        "    border-radius: 8px;"
        "}"
        "QPushButton {"
        "    background-color: #ffffff;"
        "    border: 1px solid #cccccc;"
        "    border-radius: 4px;"
        "    font-size: 14px;"
        "    min-width: 30px;"
        "    min-height: 35px;"
        "}"
        "QPushButton:pressed {"
        "    background-color: #e0e0e0;"
        "}"
        "QPushButton.page-button {"
        "    background-color: #4ecdc4;"
        "    color: white;"
        "    font-weight: bold;"
        "}"
        "QPushButton.function-button {"
        "    background-color: #95a5a6;"
        "    color: white;"
        "}"
    );
}

void VirtualKeyboard::setupUI()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(5);
    mainLayout->setContentsMargins(8, 8, 8, 8);

    // 创建堆叠布局用于多页面切换
    m_stackedLayout = new QStackedLayout();
    
    // 创建三个页面
    m_lowercasePage = new QWidget();
    m_uppercasePage = new QWidget();
    m_symbolsPage = new QWidget();
    
    createLowercasePage();
    createUppercasePage();
    createSymbolsPage();
    
    m_stackedLayout->addWidget(m_lowercasePage);
    m_stackedLayout->addWidget(m_uppercasePage);
    m_stackedLayout->addWidget(m_symbolsPage);
    
    mainLayout->addLayout(m_stackedLayout);
    
    // 页面切换和功能按钮行
    QHBoxLayout *buttonLayout = new QHBoxLayout();
    
    // 页面切换按钮（循环切换）
    m_pageSwitchButton = new QPushButton("小写", this);
    m_pageSwitchButton->setFixedSize(70, 30);
    m_pageSwitchButton->setProperty("page-button", true);
    connect(m_pageSwitchButton, &QPushButton::clicked, this, &VirtualKeyboard::switchToNextPage);
    
    // 功能按钮
    QPushButton *spaceBtn = new QPushButton("空格", this);
    spaceBtn->setFixedSize(70, 30);
    spaceBtn->setProperty("function-button", true);
    connect(spaceBtn, &QPushButton::clicked, this, &VirtualKeyboard::onSpacePressed);
    
    QPushButton *backspaceBtn = new QPushButton("退格", this);
    backspaceBtn->setFixedSize(70, 30);
    backspaceBtn->setProperty("function-button", true);
    connect(backspaceBtn, &QPushButton::clicked, this, &VirtualKeyboard::onBackspacePressed);
    
    QPushButton *enterBtn = new QPushButton("确定", this);
    enterBtn->setFixedSize(70, 30);
    enterBtn->setProperty("function-button", true);
    connect(enterBtn, &QPushButton::clicked, this, &VirtualKeyboard::onEnterPressed);
    
    QPushButton *closeBtn = new QPushButton("关闭", this);
    closeBtn->setFixedSize(70, 30);
    closeBtn->setProperty("function-button", true);
    connect(closeBtn, &QPushButton::clicked, this, &VirtualKeyboard::onClosePressed);
    
    buttonLayout->addWidget(m_pageSwitchButton);
    buttonLayout->addWidget(spaceBtn);
    buttonLayout->addWidget(backspaceBtn);
    buttonLayout->addWidget(enterBtn);
    buttonLayout->addWidget(closeBtn);
    
    mainLayout->addLayout(buttonLayout);
    
    // 默认显示小写页面
    switchToNextPage(); // 这会切换到小写页面
}

void VirtualKeyboard::createLowercasePage()
{
    QVBoxLayout *layout = new QVBoxLayout(m_lowercasePage);
    layout->setSpacing(5);
    layout->setContentsMargins(0, 0, 0, 0);

    // 第一行：QWERTYUIOP
    QHBoxLayout *row1 = new QHBoxLayout();
    QStringList row1Keys = {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"};
    for (const QString &key : row1Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row1->addWidget(btn);
    }
    row1->addStretch();
    layout->addLayout(row1);

    // 第二行：ASDFGHJKL
    QHBoxLayout *row2 = new QHBoxLayout();
    QStringList row2Keys = {"a", "s", "d", "f", "g", "h", "j", "k", "l"};
    for (const QString &key : row2Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row2->addWidget(btn);
    }
    row2->addStretch();
    layout->addLayout(row2);

    // 第三行：ZXCVBNM
    QHBoxLayout *row3 = new QHBoxLayout();
    QStringList row3Keys = {"z", "x", "c", "v", "b", "n", "m"};
    for (const QString &key : row3Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row3->addWidget(btn);
    }
    row3->addStretch();
    layout->addLayout(row3);
}

void VirtualKeyboard::createUppercasePage()
{
    QVBoxLayout *layout = new QVBoxLayout(m_uppercasePage);
    layout->setSpacing(5);
    layout->setContentsMargins(0, 0, 0, 0);

    // 第一行：QWERTYUIOP（大写）
    QHBoxLayout *row1 = new QHBoxLayout();
    QStringList row1Keys = {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"};
    for (const QString &key : row1Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row1->addWidget(btn);
    }
    row1->addStretch();
    layout->addLayout(row1);

    // 第二行：ASDFGHJKL（大写）
    QHBoxLayout *row2 = new QHBoxLayout();
    QStringList row2Keys = {"A", "S", "D", "F", "G", "H", "J", "K", "L"};
    for (const QString &key : row2Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row2->addWidget(btn);
    }
    row2->addStretch();
    layout->addLayout(row2);

    // 第三行：ZXCVBNM（大写）
    QHBoxLayout *row3 = new QHBoxLayout();
    QStringList row3Keys = {"Z", "X", "C", "V", "B", "N", "M"};
    for (const QString &key : row3Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row3->addWidget(btn);
    }
    row3->addStretch();
    layout->addLayout(row3);
}

void VirtualKeyboard::createSymbolsPage()
{
    QVBoxLayout *layout = new QVBoxLayout(m_symbolsPage);
    layout->setSpacing(5);
    layout->setContentsMargins(0, 0, 0, 0);

    // 第一行：数字 1-5 和常用符号
    QHBoxLayout *row1 = new QHBoxLayout();
    QStringList row1Keys = {"1", "2", "3", "4", "5", "!", "@", "#", "$", "%"};
    for (const QString &key : row1Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row1->addWidget(btn);
    }
    row1->addStretch();
    layout->addLayout(row1);

    // 第二行：数字 6-0 和常用符号
    QHBoxLayout *row2 = new QHBoxLayout();
    QStringList row2Keys = {"6", "7", "8", "9", "0", "^", "&", "*", "(", ")"};
    for (const QString &key : row2Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row2->addWidget(btn);
    }
    row2->addStretch();
    layout->addLayout(row2);

    // 第三行：其他符号
    QHBoxLayout *row3 = new QHBoxLayout();
    QStringList row3Keys = {"-", "_", "=", "+", "[", "]", "{", "}", ";", ":"};
    for (const QString &key : row3Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row3->addWidget(btn);
    }
    row3->addStretch();
    layout->addLayout(row3);

    // 第四行：更多符号
    QHBoxLayout *row4 = new QHBoxLayout();
    QStringList row4Keys = {"\"", "'", ",", ".", "/", "?", "\\", "|", "<", ">"};
    for (const QString &key : row4Keys) {
        QPushButton *btn = new QPushButton(key, this);
        btn->setFixedSize(35, 35);
        connect(btn, &QPushButton::clicked, [this, key]() { onKeyPressed(key); });
        row4->addWidget(btn);
    }
    row4->addStretch();
    layout->addLayout(row4);
}

void VirtualKeyboard::switchToNextPage()
{
    // 循环切换页面：小写 -> 大写 -> 符号 -> 小写
    m_currentPageIndex = (m_currentPageIndex + 1) % 3;
    
    switch (m_currentPageIndex) {
    case 0:
        m_stackedLayout->setCurrentWidget(m_lowercasePage);
        break;
    case 1:
        m_stackedLayout->setCurrentWidget(m_uppercasePage);
        break;
    case 2:
        m_stackedLayout->setCurrentWidget(m_symbolsPage);
        break;
    }
    
    updatePageButtonText();
}

void VirtualKeyboard::updatePageButtonText()
{
    QString buttonText;
    switch (m_currentPageIndex) {
    case 0:
        buttonText = "小写";
        break;
    case 1:
        buttonText = "大写";
        break;
    case 2:
        buttonText = "符号";
        break;
    }
    
    m_pageSwitchButton->setText(buttonText);
    m_pageSwitchButton->style()->polish(m_pageSwitchButton); // 刷新样式
}

// 其他成员函数保持不变...
void VirtualKeyboard::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragPosition = event->globalPos() - frameGeometry().topLeft();
        event->accept();
    }
}

void VirtualKeyboard::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        QPoint newPos = event->globalPos() - m_dragPosition;
        move(newPos);
        event->accept();
    }
}

void VirtualKeyboard::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        event->accept();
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