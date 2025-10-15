#ifndef VIRTUALKEYBOARD_H
#define VIRTUALKEYBOARD_H

#include <QWidget>

class QLineEdit;
class QPushButton;
class QSignalMapper;

class VirtualKeyboard : public QWidget
{
    Q_OBJECT

public:
    explicit VirtualKeyboard(QWidget *parent = nullptr);
    void setTargetLineEdit(QLineEdit *target);

private slots:
    void onKeyPressed(const QString &key);
    void onBackspacePressed();
    void onSpacePressed();
    void onEnterPressed();
    void onClosePressed();

private:
    void setupUI();
    
    QLineEdit *m_targetEdit;
    // QSignalMapper *m_signalMapper;
};

#endif // VIRTUALKEYBOARD_H