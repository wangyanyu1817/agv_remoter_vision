#ifndef VIRTUALKEYBOARD_H
#define VIRTUALKEYBOARD_H

#include <QWidget>

class QLineEdit;
class QPushButton;
class QHBoxLayout;
class QVBoxLayout;
class QStackedLayout;

class VirtualKeyboard : public QWidget
{
    Q_OBJECT

public:
    explicit VirtualKeyboard(QWidget *parent = nullptr);
    void setTargetLineEdit(QLineEdit *target);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private slots:
    void onKeyPressed(const QString &key);
    void onBackspacePressed();
    void onSpacePressed();
    void onEnterPressed();
    void onClosePressed();
    void switchToNextPage();

private:
    void setupUI();
    void createLowercasePage();
    void createUppercasePage();
    void createSymbolsPage();
    void updatePageButtonText();
    
    QLineEdit *m_targetEdit;
    QPoint m_dragPosition;
    bool m_dragging;
    
    QStackedLayout *m_stackedLayout;
    QWidget *m_lowercasePage;
    QWidget *m_uppercasePage;
    QWidget *m_symbolsPage;
    
    QPushButton *m_pageSwitchButton;
    int m_currentPageIndex;
};

#endif // VIRTUALKEYBOARD_H