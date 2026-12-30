#ifndef AICONNECTINGPAGE_H
#define AICONNECTINGPAGE_H

#include <QWidget>

class QLabel;
class QPushButton;
class QToolButton;
class QPlainTextEdit;

// Вращающийся индикатор «штрихи по кругу»: рисуем сами (без ресурсов),
// чтобы не зависеть от иконок темы.
class AiSpinnerWidget : public QWidget {
    Q_OBJECT
public:
    explicit AiSpinnerWidget(QWidget *parent = nullptr);
    void setAngle(int angle);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    int m_angle = 0;
};

// ---------------------------------------------------------------------------
//  Экран «Connecting to <Агент>» (второй скриншот).
//
//  Показывает вращающийся индикатор, имя агента, кнопку Cancel и
//  раскрываемый «Server Output» с построчным логом транспорта.
//  Чистый UI: всё управление — через публичные методы; отмена — сигналом
//  cancelRequested().
// ---------------------------------------------------------------------------
class AiConnectingPage : public QWidget {
    Q_OBJECT

public:
    explicit AiConnectingPage(QWidget *parent = nullptr);

    // Имя агента в заголовке: «Connecting to OpenCode (RouterAI)».
    void setAgentLabel(const QString &label);
    // Дописать строку в «Server Output».
    void appendLog(const QString &line);
    // Очистить лог (перед новым подключением).
    void clearLog();
    // Состояние: true — идёт подключение (спиннер и Cancel активны).
    void setConnecting(bool connecting, const QString &agentLabel = QString());

signals:
    void cancelRequested();

protected:
    void timerEvent(QTimerEvent *event) override;

private:
    void buildUi();

    AiSpinnerWidget *m_spinner       = nullptr;
    QLabel          *m_title         = nullptr;   // «Connecting to …»
    QPushButton     *m_btnCancel     = nullptr;
    QToolButton     *m_btnToggle     = nullptr;   // «⌄ Server Output»
    QPushButton     *m_chkHideInput  = nullptr;   // «Hide Input»
    QPlainTextEdit  *m_output        = nullptr;
    QWidget         *m_outputHost    = nullptr;

    QString m_agentLabel;
    int     m_spinTimer = 0;
    int     m_spinAngle = 0;
    bool    m_connecting = false;
};

#endif // AICONNECTINGPAGE_H
