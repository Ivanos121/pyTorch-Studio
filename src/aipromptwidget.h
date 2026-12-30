#pragma once

#include <QWidget>
#include <QLineEdit>
#include <QWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QProgressBar>
#include <QElapsedTimer>

class AiPromptWidget : public QWidget {
    Q_OBJECT // МАКРОС ОБЯЗАТЕЛЕН: регистрирует класс в метаобъектной системе Qt

public:
    // Тон сообщения под полем ввода: определяет цвет и поведение шкалы.
    enum class MessageKind {
        Info,     // нейтральное ожидание ввода
        Busy,     // идёт запрос/загрузка — шкала активности
        Success,  // готово — зелёный
        Warning,  // нужно действие пользователя — жёлтый
        Error     // отказ — красный, текст целиком
    };

    explicit AiPromptWidget(QWidget *parent = nullptr);
    void setStatusText(const QString &text);
    void setInputsEnabled(bool enabled);
    void startBusyIndicator(const QString &busyMessage = "Генерация кода PyTorch");
    void stopBusyIndicator(const QString &finalMessage = "Готово");
    QLineEdit* lineEdit() const { return m_promptEdit; }
    void startGenerationStream();
    void updateTokenCount(int totalTokens, double tokensPerSec);
    void finishGenerationStream(int totalTokens);
    // Ожидаемый объём ответа в токенах (для шкалы прогресса). API целевой
    // размер не сообщает, поэтому это оценка, уточняемая по скорости.
    void setEstimatedTotal(int tokens);

    // Единая точка вывода сообщений под полем ввода. Текст показывается
    // целиком (многострочно), окно подрастает по содержимому.
    void showMessage(const QString &text, MessageKind kind);

    // Оферта «включить локальную модель»: третья кнопка в ряду ввода.
    void showLocalModelOffer(const QString &modelName);
    void hideLocalModelOffer();
    void setLocalModelButtonEnabled(bool enabled);

signals:
    // Сигнал, который мы связываем на строке 3726
    void promptSubmitted(const QString &text);
    void cancelRequested();
    // Любое сообщение попапа — его дублирует IDE (D-Bus-уведомление).
    void messageShown(const QString &text, int kind);
    // Нажата кнопка «Включить локальную модель».
    void localModelRequested();

private:
    // Подогнать размер окна под содержимое (в безопасных границах).
    void adjustSizeToContent();

    QLineEdit    *m_promptEdit{nullptr};
    QPushButton  *m_sendButton{nullptr};
    QPushButton  *m_cancelButton{nullptr};
    QPushButton  *m_localButton{nullptr};
    QLabel       *m_statusLabel{nullptr};
    QProgressBar *m_progressBar{nullptr};

    // Таймер для анимации статуса (...)
    QTimer       *m_dotsTimer{nullptr};
    QString       m_baseStatusText;
    int           m_dotsCount{0};
    int m_tokenCounter{0};
    int m_estimatedTotal{0};   // 0 — ещё не оценено (бегущая полоса)
    QElapsedTimer m_streamTimer;
};
