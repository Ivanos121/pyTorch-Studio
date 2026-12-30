#include "aipromptwidget.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGraphicsDropShadowEffect>
#include <QTimer>
#include <QShortcut>

namespace {
// Единая высота строки ввода: поле и кнопки обязаны совпадать по высоте,
// поэтому она задаётся явно, а не набирается из разных padding.
constexpr int kRowHeight = 32;

// Границы окна. Окно растёт по содержимому (новые сообщения — новые строки,
// «Включить локальную» — ещё одна кнопка), но не вырождается и не разрастается
// на весь экран.
constexpr int kMinWidth  = 540;
constexpr int kMaxWidth  = 720;
constexpr int kMinHeight = 116;
constexpr int kMaxHeight = 220;
} // namespace

AiPromptWidget::AiPromptWidget(QWidget *parent)
    : QWidget(parent)
{
    // 1. Конфигурация всплывающего окна
    setWindowFlags(Qt::SubWindow | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumSize(kMinWidth, kMinHeight);
    setMaximumSize(kMaxWidth, kMaxHeight);

    // Тень окна в стиле Plasma
    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(16);
    shadow->setColor(QColor(0, 0, 0, 45));
    shadow->setOffset(0, 4);
    this->setGraphicsEffect(shadow);

    setStyleSheet(
        "AiPromptWidget {"
        "   background-color: #fcfcfc;"
        "   border: 1px solid #bcbebf;"
        "   border-radius: 8px;"
        "}"
        );

    // 2. Элементы ввода
    m_promptEdit = new QLineEdit(this);
    m_promptEdit->setPlaceholderText("Введите техническое задание для ИИ...");
    m_promptEdit->setClearButtonEnabled(true);
    m_promptEdit->setFixedHeight(kRowHeight);
    m_promptEdit->setStyleSheet(
        "QLineEdit {"
        "   background-color: #ffffff;"
        "   color: #232629;"
        "   border: 1px solid #bcbebf;"
        "   border-radius: 4px;"
        "   padding: 0px 10px;"
        "   font-family: 'Segoe UI', Arial, sans-serif;"
        "   font-size: 13px;"
        "}"
        "QLineEdit:focus {"
        "   border: 1px solid #3daee9;"
        "}"
        "QLineEdit:disabled {"
        "   background-color: #f5f6f7;"
        "   color: #7f8c8d;"
        "}"
        );

    m_sendButton = new QPushButton("Отправить", this);
    m_sendButton->setCursor(Qt::PointingHandCursor);
    m_sendButton->setFixedHeight(kRowHeight);
    m_sendButton->setStyleSheet(
        "QPushButton {"
        "   background-color: #3daee9;"
        "   color: #ffffff;"
        "   font-weight: 600;"
        "   font-size: 12px;"
        "   border: 1px solid #2980b9;"
        "   padding: 0px 14px;"
        "   border-radius: 4px;"
        "}"
        "QPushButton:hover { background-color: #40b3ee; }"
        "QPushButton:pressed { background-color: #2a9cd8; }"
        "QPushButton:disabled {"
        "   background-color: #d1d5db;"
        "   border-color: #c4c7cb;"
        "   color: #898f94;"
        "}"
        );

    m_cancelButton = new QPushButton("Отмена", this);
    m_cancelButton->setCursor(Qt::PointingHandCursor);
    m_cancelButton->setFixedHeight(kRowHeight);
    m_cancelButton->setStyleSheet(
        "QPushButton {"
        "   background-color: #eff0f1;"
        "   color: #232629;"
        "   font-weight: 500;"
        "   font-size: 12px;"
        "   border: 1px solid #bcbebf;"
        "   padding: 0px 12px;"
        "   border-radius: 4px;"
        "}"
        "QPushButton:hover { background-color: #e4e5e6; border-color: #3daee9; color: #1b1e20; }"
        "QPushButton:pressed { background-color: #d8dada; }"
        );

    // 2.1. Кнопка «Включить локальную» — третья в ряду, видна только когда
    //      внешняя модель недоступна (см. showLocalModelOffer()).
    m_localButton = new QPushButton("Включить локальную", this);
    m_localButton->setCursor(Qt::PointingHandCursor);
    m_localButton->setFixedHeight(kRowHeight);
    m_localButton->setStyleSheet(
        "QPushButton {"
        "   background-color: #f59e0b;"
        "   color: #ffffff;"
        "   font-weight: 600;"
        "   font-size: 12px;"
        "   border: 1px solid #d97706;"
        "   padding: 0px 12px;"
        "   border-radius: 4px;"
        "}"
        "QPushButton:hover { background-color: #fbbf24; }"
        "QPushButton:pressed { background-color: #d97706; }"
        "QPushButton:disabled {"
        "   background-color: #d1d5db;"
        "   border-color: #c4c7cb;"
        "   color: #898f94;"
        "}"
        );
    m_localButton->hide();
    connect(m_localButton, &QPushButton::clicked, this, [this]() {
        this->setLocalModelButtonEnabled(false);
        emit this->localModelRequested();
    });

    // 3. Тонкая полоса прогресса генерации (Breeze).
    //    До первого токена — бегущая (0..0): модель ещё думает, объём ответа
    //    неизвестен. С первым токеном переключается на реальную шкалу
    //    «сгенерировано / ~ожидается», см. updateTokenCount().
    m_progressBar = new QProgressBar(this);
    m_progressBar->setFixedHeight(5);
    m_progressBar->setTextVisible(false);
    m_progressBar->setRange(0, 0); // Режим бесконечной анимации до первого токена
    m_progressBar->setStyleSheet(
        "QProgressBar {"
        "   background-color: #e2e8f0;"
        "   border: none;"
        "   border-radius: 2px;"
        "}"
        "QProgressBar::chunk {"
        "   background-color: #3daee9;"
        "   border-radius: 2px;"
        "}"
        );
    m_progressBar->hide(); // Скрыта по умолчанию

    // Метка статуса: многострочная — ошибка должна показываться целиком.
    m_statusLabel = new QLabel("Ожидание ввода...", this);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_statusLabel->setMinimumHeight(30);
    m_statusLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::MinimumExpanding);
    m_statusLabel->setStyleSheet(
        "QLabel {"
        "   color: #64748b;"
        "   font-size: 11px;"
        "   font-family: 'JetBrains Mono', monospace;"
        "   padding-left: 2px;"
        "}"
        );

    // 4. Компоновка макетов
    QHBoxLayout *inputLayout = new QHBoxLayout();
    inputLayout->setSpacing(8);
    inputLayout->setAlignment(Qt::AlignVCenter);
    inputLayout->addWidget(m_promptEdit, 1);
    inputLayout->addWidget(m_sendButton);
    inputLayout->addWidget(m_localButton);
    inputLayout->addWidget(m_cancelButton);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 10, 12, 10);
    mainLayout->setSpacing(6);
    mainLayout->addLayout(inputLayout);
    mainLayout->addWidget(m_progressBar); // Располагается прямо между вводом и текстом статуса
    mainLayout->addWidget(m_statusLabel, 1);

    // 5. Таймер анимации точек
    m_dotsTimer = new QTimer(this);
    connect(m_dotsTimer, &QTimer::timeout, this, [this]() {
        m_dotsCount = (m_dotsCount + 1) % 4;
        QString dots = QString(".").repeated(m_dotsCount);
        m_statusLabel->setText(m_baseStatusText + dots);
    });

    // Замените submitAction, чтобы он вызывал startGenerationStream, а не старый busyIndicator:
    auto submitAction = [this]() {
        QString text = m_promptEdit->text().trimmed();
        if (!text.isEmpty()) {
            startGenerationStream();
            emit promptSubmitted(text);
        }
    };

    connect(m_promptEdit, &QLineEdit::returnPressed, this, submitAction);
    connect(m_sendButton, &QPushButton::clicked, this, submitAction);

    connect(m_cancelButton, &QPushButton::clicked, this, [this]() {
        stopBusyIndicator();
        emit cancelRequested();
        this->close();
        this->deleteLater();
    });

    m_promptEdit->setFocus();

    QShortcut *escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escShortcut, &QShortcut::activated, this, [this]() {
        emit cancelRequested();
        this->close();
        this->deleteLater();
    });
}

void AiPromptWidget::startBusyIndicator(const QString &busyMessage)
{
    setInputsEnabled(false);
    m_baseStatusText = busyMessage;
    m_dotsCount = 0;

    m_statusLabel->setText(busyMessage);
    m_statusLabel->setStyleSheet("color: #0284c7; font-size: 11px; font-weight: bold; font-family: 'JetBrains Mono', monospace;");

    m_progressBar->show();
    m_dotsTimer->start(350); // Плавное мигание каждые 350 мс
}

void AiPromptWidget::stopBusyIndicator(const QString &finalMessage)
{
    if (m_dotsTimer && m_dotsTimer->isActive()) {
        m_dotsTimer->stop();
    }

    if (m_progressBar) {
        m_progressBar->hide();
    }

    setInputsEnabled(true);
    setStatusText(finalMessage);
}

void AiPromptWidget::setStatusText(const QString &text)
{
    if (!m_statusLabel) return;

    // Совместимость: прежний код передаёт строки без тона. Выводим как Info.
    this->showMessage(text, MessageKind::Info);
}

// Единая точка вывода: цвет по тону, текст целиком, окно подрастает.
void AiPromptWidget::showMessage(const QString &text, MessageKind kind)
{
    if (!m_statusLabel) return;

    if (m_dotsTimer && m_dotsTimer->isActive()) m_dotsTimer->stop();

    m_statusLabel->setText(text);
    m_statusLabel->setToolTip(text);

    QString css = "font-size: 11px; font-family: 'JetBrains Mono', monospace; padding-left: 2px;";
    QString chunkColor = "#3daee9";
    switch (kind) {
    case MessageKind::Busy:
        css += " color: #0284c7; font-weight: bold;";
        if (m_progressBar) {
            m_progressBar->setStyleSheet(
                "QProgressBar { background-color: #e2e8f0; border: none; border-radius: 2px; }"
                "QProgressBar::chunk { background-color: #3daee9; border-radius: 2px; }");
            m_progressBar->setRange(0, 0);
            m_progressBar->show();
        }
        break;
    case MessageKind::Success:
        css += " color: #15803d; font-weight: bold;";
        chunkColor = "#34a853";
        break;
    case MessageKind::Warning:
        css += " color: #b45309; font-weight: bold;";
        chunkColor = "#f59e0b";
        break;
    case MessageKind::Error:
        css += " color: #dc2626; font-weight: bold;";
        chunkColor = "#dc2626";
        break;
    case MessageKind::Info:
    default:
        css += " color: #64748b;";
        break;
    }
    m_statusLabel->setStyleSheet(QStringLiteral("QLabel { %1 }").arg(css));

    if (kind != MessageKind::Busy && m_progressBar && !m_progressBar->isVisibleTo(this)) {
        // Шкала скрыта — многострочный текст получает всё место.
        m_progressBar->hide();
    }
    if (kind == MessageKind::Busy || kind == MessageKind::Success) {
        if (m_progressBar) {
            m_progressBar->setStyleSheet(
                QStringLiteral("QProgressBar { background-color: #e2e8f0; border: none; border-radius: 2px; }")
                + QStringLiteral("QProgressBar::chunk { background-color: %1; border-radius: 2px; }").arg(chunkColor));
            m_progressBar->show();
        }
    }

    this->adjustSizeToContent();
    emit this->messageShown(text, int(kind));
}

// Оферта локальной модели: третья кнопка появляется в ряду ввода.
void AiPromptWidget::showLocalModelOffer(const QString &modelName)
{
    if (!m_localButton) return;

    m_localButton->setText(modelName.isEmpty()
                               ? QStringLiteral("Включить локальную")
                               : QStringLiteral("Включить %1").arg(modelName));
    m_localButton->setEnabled(true);
    m_localButton->show();
    this->adjustSizeToContent();
}

void AiPromptWidget::hideLocalModelOffer()
{
    if (!m_localButton) return;
    m_localButton->hide();
    this->adjustSizeToContent();
}

void AiPromptWidget::setLocalModelButtonEnabled(bool enabled)
{
    if (m_localButton) m_localButton->setEnabled(enabled);
}

// Подгонка окна под содержимое в безопасных границах. Позицию не трогаем:
// её выставляет тот, кто показывает попап (нейро_программа, по центру окна).
void AiPromptWidget::adjustSizeToContent()
{
    if (!this->layout()) return;

    this->layout()->activate();
    QSize hint = this->layout()->totalSizeHint();
    // Многострочный статус может потребовать больше места, чем сообщает
    // sizeHint лайаута — учитываем высоту подсказки содержимого.
    const int extraMargins = 12 * 2;
    const int h = qBound(kMinHeight, hint.height() + extraMargins, kMaxHeight);
    const int w = qBound(kMinWidth, qMax(hint.width() + extraMargins, width()), kMaxWidth);
    this->setFixedSize(w, h);
}

void AiPromptWidget::setInputsEnabled(bool enabled)
{
    if (m_promptEdit) m_promptEdit->setEnabled(enabled);
    if (m_sendButton) m_sendButton->setEnabled(enabled);
    // Оферта локальной модели активна только в «спокойном» состоянии.
    if (m_localButton && m_localButton->isVisible()) m_localButton->setEnabled(enabled);
}

void AiPromptWidget::startGenerationStream()
{
    m_tokenCounter = 0;
    m_estimatedTotal = 0;
    m_streamTimer.restart();
    this->hideLocalModelOffer();

    // Объём ответа ещё неизвестен — бегущая полоса и статус «занято».
    this->showMessage(QStringLiteral("⚡ Ожидание первого токена..."), MessageKind::Busy);
    setInputsEnabled(false);
    if (m_progressBar) m_progressBar->setValue(0);
}

void AiPromptWidget::setEstimatedTotal(int tokens)
{
    m_estimatedTotal = qMax(1, tokens);
}

void AiPromptWidget::updateTokenCount(int totalTokens, double tokensPerSec)
{
    m_tokenCounter = totalTokens;

    // Оценка «сколько ещё»: API не сообщает целевой размер, поэтому берём
    // число сгенерированного плюс прогноз на пару секунд вперёд. Оценка не
    // может быть меньше уже полученного — иначе шкала «откатывается».
    if (m_estimatedTotal <= 0 || m_estimatedTotal < totalTokens) {
        m_estimatedTotal = qMax(totalTokens, totalTokens + qMax(32, int(tokensPerSec * 2.0)));
    }

    if (m_progressBar) {
        // Без скорости (транспорт не отдаёт токены) шкала не может быть
        // точной, но стоять на месте она не должна: берём 0..1024 и двигаем
        // значение по объёму принятого текста (дальше — «хвост» до конца).
        if (tokensPerSec <= 0.1) {
            constexpr int kCharScaleMax = 1024;
            if (m_progressBar->maximum() != kCharScaleMax)
                m_progressBar->setRange(0, kCharScaleMax);
            m_progressBar->setValue(qMin(totalTokens, kCharScaleMax));
        } else {
            if (m_progressBar->maximum() != m_estimatedTotal)
                m_progressBar->setRange(0, m_estimatedTotal);
            m_progressBar->setValue(qMin(totalTokens, m_estimatedTotal));
        }
    }

    if (m_statusLabel) {
        // Оставшееся время считаем только когда скорость известна.
        QString text;
        if (tokensPerSec <= 0.1) {
            // Транспорт не отдаёт токены — показываем объём принятого текста
            // (chars): прогресс всё равно виден, «осталось» неизвестно.
            text = QStringLiteral("⚡ Получено %1 символов...").arg(totalTokens);
        } else if (tokensPerSec > 0.1) {
            const int remainingTokens = qMax(0, m_estimatedTotal - totalTokens);
            const int etaSeconds = int(remainingTokens / tokensPerSec);
            text = QString("⚡ %1 / ~%2 ток. · %3 т/с · осталось ~%4 с")
                       .arg(totalTokens)
                       .arg(m_estimatedTotal)
                       .arg(tokensPerSec, 0, 'f', 1)
                       .arg(etaSeconds);
        }

        m_statusLabel->setText(text);
        m_statusLabel->setStyleSheet("color: #0284c7; font-size: 11px; font-weight: bold; font-family: 'JetBrains Mono', monospace;");
        m_statusLabel->repaint(); // Немедленно обновляем текст на экране
    }
}

void AiPromptWidget::finishGenerationStream(int totalTokens)
{
    setInputsEnabled(true);
    this->hideLocalModelOffer();

    // Доводим шкалу до конца и перекрашиваем в «успех».
    if (m_progressBar) {
        m_progressBar->setRange(0, qMax(1, totalTokens));
        m_progressBar->setValue(qMax(1, totalTokens));
        m_progressBar->setStyleSheet(
            "QProgressBar { background-color: #e2e8f0; border: none; border-radius: 2px; }"
            "QProgressBar::chunk { background-color: #34a853; border-radius: 2px; }"
            );
    }

    const qint64 elapsedMs = m_streamTimer.elapsed();
    const double totalSec = elapsedMs > 0 ? (elapsedMs / 1000.0) : 1.0;
    const double avgSpeed = totalTokens / totalSec;
    this->showMessage(QStringLiteral("✔ Готово: %1 токенов за %2 с (%3 т/с)")
                          .arg(totalTokens)
                          .arg(totalSec, 0, 'f', 1)
                          .arg(avgSpeed, 0, 'f', 1),
                      MessageKind::Success);

    // Автоматически закрываем окно через 1.5 секунды после завершения
    QTimer::singleShot(1500, this, [this]() {
        this->close();
        this->deleteLater();
    });
}