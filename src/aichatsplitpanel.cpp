#include "aichatsplitpanel.h"
#include "aichatwidget.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QStackedWidget>

AiChatSplitPanel::AiChatSplitPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("aiChatSplitPanel"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Тонкая вертикальная линия на стыке двух половин (левая половина — это
    // сам центральный стек). Заменяет собой убранную серую полосу-ручку.
    auto *separator = new QFrame(this);
    separator->setObjectName(QStringLiteral("aiChatSeparator"));
    separator->setFrameShape(QFrame::NoFrame);
    separator->setFixedWidth(1);
    separator->setStyleSheet(QStringLiteral(
        "QFrame#aiChatSeparator { background-color: #cbd5e1; border: none; }"));

    // Правая часть — контейнер под чат.
    m_chatHost = new QWidget(this);
    m_chatHost->setObjectName(QStringLiteral("aiChatHost"));
    m_chatHost->setMinimumWidth(0);
    auto *chatBox = new QVBoxLayout(m_chatHost);
    chatBox->setContentsMargins(0, 0, 0, 0);
    chatBox->setSpacing(0);

    // Стек страниц чата.
    m_stack = new QStackedWidget(m_chatHost);
    m_stack->setObjectName(QStringLiteral("aiChatStack"));
    chatBox->addWidget(m_stack, 1);

    // Страница 0 — интерфейс чата (создаётся сразу).
    // Внутри у него собственный стек этапов: Choose Agent → Connecting →
    // Sessions → Chat, поэтому внешняя заглушка больше не нужна.
    m_chatWidget = new AiChatWidget(m_stack);
    m_stack->addWidget(m_chatWidget);         // индекс 0

    // Проброс запроса настроек наружу (используется окном IDE).
    connect(m_chatWidget, &AiChatWidget::settingsRequested,
            this, &AiChatSplitPanel::settingsRequested);
    connect(m_chatWidget, &AiChatWidget::editorContextRequested,
            this, &AiChatSplitPanel::editorContextRequested);
    connect(m_chatWidget, &AiChatWidget::attachMenuAboutToOpen,
            this, &AiChatSplitPanel::attachMenuAboutToOpen);
    connect(m_chatWidget, &AiChatWidget::providerSelected,
            this, &AiChatSplitPanel::providerSelected);
    connect(m_chatWidget, &AiChatWidget::agentSelected,
            this, &AiChatSplitPanel::agentSelected);
    connect(m_chatWidget, &AiChatWidget::addAgentRequested,
            this, &AiChatSplitPanel::addAgentRequested);
    connect(m_chatWidget, &AiChatWidget::manageAgentsRequested,
            this, &AiChatSplitPanel::manageAgentsRequested);
    connect(m_chatWidget, &AiChatWidget::sessionsRequested,
            this, &AiChatSplitPanel::sessionsRequested);
    connect(m_chatWidget, &AiChatWidget::closeRequested,
            this, &AiChatSplitPanel::closeRequested);
    connect(m_chatWidget, &AiChatWidget::newChatRequested,
            this, &AiChatSplitPanel::newChatRequested);
    connect(m_chatWidget, &AiChatWidget::sendRequested,
            this, &AiChatSplitPanel::sendRequested);
    connect(m_chatWidget, &AiChatWidget::buildRequested,
            this, &AiChatSplitPanel::buildRequested);
    connect(m_chatWidget, &AiChatWidget::modelChanged,
            this, &AiChatSplitPanel::modelChanged);
    connect(m_chatWidget, &AiChatWidget::agentModeChanged,
            this, &AiChatSplitPanel::agentModeChanged);
    connect(m_chatWidget, &AiChatWidget::recentSessionSelected,
            this, &AiChatSplitPanel::recentSessionSelected);
    connect(m_chatWidget, &AiChatWidget::cancelRequested,
            this, &AiChatSplitPanel::cancelRequested);
    connect(m_chatWidget, &AiChatWidget::sessionActivated,
            this, &AiChatSplitPanel::sessionActivated);
    connect(m_chatWidget, &AiChatWidget::sessionDeleteRequested,
            this, &AiChatSplitPanel::sessionDeleteRequested);
    connect(m_chatWidget, &AiChatWidget::newSessionRequested,
            this, &AiChatSplitPanel::newSessionRequested);
    connect(m_chatWidget, &AiChatWidget::newSessionInDirectoryRequested,
            this, &AiChatSplitPanel::newSessionInDirectoryRequested);

    // Основная страница чата — индекс 0.
    m_stack->setCurrentIndex(0);

    // Линия слева, контейнер справа — чтобы линия шла вдоль стыка.
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(separator, 0);
    row->addWidget(m_chatHost, 1);
    root->addLayout(row, 1);
}

AiChatWidget *AiChatSplitPanel::chatWidget() const
{
    return m_chatWidget;
}

void AiChatSplitPanel::deliverEditorContext(const QString &path, const QString &fullText,
                                            const QString &selection, bool wantSelection)
{
    if (m_chatWidget) m_chatWidget->deliverEditorContext(path, fullText, selection, wantSelection);
}
