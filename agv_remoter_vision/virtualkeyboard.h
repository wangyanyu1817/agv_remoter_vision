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

private:
    void setupUI();
    
    QLineEdit *m_targetEdit;
    QPoint m_dragPosition;
    bool m_dragging;
    // QSignalMapper *m_signalMapper;
};

#endif // VIRTUALKEYBOARD_H