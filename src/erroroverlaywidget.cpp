#include "erroroverlaywidget.h"
#include "codeeditor.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QEnterEvent>

ErrorOverlayWidget::ErrorOverlayWidget(QWidget *parentEditor)
    : QWidget(parentEditor)
{
    // Компоновка элементов в одну линию
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 2, 6, 2);
    layout->setSpacing(4);

    m_iconLabel = new QLabel(this);
    m_textLabel = new QLabel(this);

    m_btnPrev = new QToolButton(this);
    m_btnPrev->setText("▲");
    m_btnPrev->setArrowType(Qt::NoArrow);
    m_btnPrev->setCursor(Qt::PointingHandCursor);

    m_btnNext = new QToolButton(this);
    m_btnNext->setText("▼");
    m_btnNext->setArrowType(Qt::NoArrow);
    m_btnNext->setCursor(Qt::PointingHandCursor);

    layout->addWidget(m_iconLabel);
    layout->addWidget(m_textLabel);
    layout->addWidget(m_btnPrev);
    layout->addWidget(m_btnNext);

    // Кнопки по умолчанию скрыты, пока курсор не наведен
    m_btnPrev->hide();
    m_btnNext->hide();

    applyStyles();

    // Настройка сигналов
    connect(m_btnNext, &QToolButton::clicked, this, &ErrorOverlayWidget::navigateNext);
    connect(m_btnPrev, &QToolButton::clicked, this, &ErrorOverlayWidget::navigatePrev);

    updateVisuals();
}

void ErrorOverlayWidget::applyStyles()
{
    this->setStyleSheet(
        "ErrorOverlayWidget {"
        "    background-color: rgba(245, 246, 247, 0.95);"
        "    border: 1px solid #c8c9cb;"
        "    border-radius: 4px;"
        "}"
        "QLabel {"
        "    background: transparent;"
        "}"
        "QToolButton {"
        "    background: transparent;"
        "    border: 1px solid transparent;"
        "    border-radius: 2px;"
        "    color: #494c4e !important;"
        "    font-size: 9px;"
        "    padding: 1px 3px;"
        "}"
        "QToolButton:hover {"
        "    color: #000000 !important;"
        "    background-color: rgba(61, 174, 233, 0.25);"
        "    border: 1px solid #3daee9;"
        "}"
        "QToolButton:pressed {"
        "    background-color: rgba(61, 174, 233, 0.45);"
        "}"
        );
}

void ErrorOverlayWidget::updateData(const std::vector<DiagnosticIssue>& issues)
{
    m_issues = issues;
    if (m_issues.empty()) {
        m_currentIndex = -1;
    } else if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_issues.size())) {
        m_currentIndex = 0;
    }
    updateVisuals();
}

void ErrorOverlayWidget::updateVisuals()
{
    if (m_issues.empty()) {
        m_iconLabel->setText("");
        m_textLabel->setText("No issues");
        m_btnPrev->setEnabled(false);
        m_btnNext->setEnabled(false);
        this->adjustSize();
        return;
    }

    int errors = 0;
    int warnings = 0;
    for (const auto &issue : m_issues) {
        if (issue.isError) {
            errors++;
        } else {
            warnings++;
        }
    }

    // ВЫСТАВЛЯЕМ ПРАВИЛЬНЫЙ ЗНАЧОК И ЦВЕТ
    if (errors > 0) {
        // Красный значок для ошибок
        m_iconLabel->setText("⛔");
        m_textLabel->setStyleSheet("color: #d9534f; font-weight: bold; font-size: 11px;");
    } else {
        // ЖЕЛТЫЙ ТРЕУГОЛЬНИК для предупреждений
        m_iconLabel->setText("<span style='color: #e5a50a; font-size: 13px;'>▲</span>");
        m_textLabel->setStyleSheet("color: #232629; font-weight: 500; font-size: 11px;");
    }

    // Текстовая сводка
    QString text;
    if (errors > 0 && warnings > 0) {
        text = QString("%1 Errors, %2 Warnings").arg(errors).arg(warnings);
    } else if (errors > 0) {
        text = QString("%1 Errors").arg(errors);
    } else {
        text = QString("%1 Warnings").arg(warnings);
    }

    // Индекс текущей проблемы при навигации
    if (m_currentIndex >= 0 && (m_btnNext->isVisible() || m_btnPrev->isVisible())) {
        text += QString(" (%1/%2)").arg(m_currentIndex + 1).arg(m_issues.size());
    }

    m_textLabel->setText(text);
    m_btnPrev->setEnabled(true);
    m_btnNext->setEnabled(true);

    this->adjustSize();

    if (CodeEditor *editor = qobject_cast<CodeEditor*>(this->parentWidget())) {
        editor->updateOverlayPosition();
    }
}

void ErrorOverlayWidget::enterEvent(QEnterEvent *event)
{
    Q_UNUSED(event);
    if (!m_issues.empty()) {
        m_btnPrev->show();
        m_btnNext->show();
        updateVisuals();
    }
}

void ErrorOverlayWidget::leaveEvent(QEvent *event)
{
    Q_UNUSED(event);
    m_btnPrev->hide();
    m_btnNext->hide();
    updateVisuals();
}

void ErrorOverlayWidget::navigateNext()
{
    if (m_issues.empty()) return;
    m_currentIndex = (m_currentIndex + 1) % static_cast<int>(m_issues.size());
    jumpToCurrent();
}

void ErrorOverlayWidget::navigatePrev()
{
    if (m_issues.empty()) return;
    m_currentIndex = (m_currentIndex - 1 + static_cast<int>(m_issues.size())) % static_cast<int>(m_issues.size());
    jumpToCurrent();
}

void ErrorOverlayWidget::jumpToCurrent()
{
    if (m_currentIndex >= 0 && m_currentIndex < static_cast<int>(m_issues.size())) {
        const auto &issue = m_issues[m_currentIndex];
        emit jumpToRequested(issue.line, issue.column);
        updateVisuals();
    }
}