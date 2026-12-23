#pragma once
#include <QWidget>
#include <QLabel>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVector>
#include <vector>
#include <QEnterEvent>
#include <QEvent>
#include <QMouseEvent>
#include "types.h"

class CodeEditor;

// Компактная плашка диагностики в правом верхнем углу редактора.
// Вид: [значок ошибки][N] [значок предупреждения][M] [▲][▼]
class ErrorOverlayWidget : public QWidget {
    Q_OBJECT
public:
    explicit ErrorOverlayWidget(QWidget* parentEditor);

    void updateData(const std::vector<DiagnosticIssue>& issues);

    bool isEmpty() const { return m_issues.empty(); }

signals:
    // Запрос перехода к позиции проблемы (0-based строка/колонка)
    void jumpToRequested(int line, int column);
    // Пользователь запросил карточку с описанием и быстрыми исправлениями
    void diagnosticActivated(const DiagnosticIssue& issue);
    // Нужно перепозиционировать плашку (например, после смены размера)
    void geometryDirty();

public slots:
    void navigateNext();
    void navigatePrev();
    void closeCard();
    void showCardForCurrent();

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    std::vector<DiagnosticIssue> m_issues;
    QVector<int> m_order;      // индексы m_issues в порядке строк документа
    int m_currentIndex = -1;   // индекс в m_issues (не в m_order)
    bool m_cardRequested = false; // карточка открыта навигацией, а не hover

    QLabel* m_errorIcon = nullptr;
    QLabel* m_errorCount = nullptr;
    QLabel* m_warnIcon = nullptr;
    QLabel* m_warnCount = nullptr;
    QLabel* m_separator = nullptr;
    QToolButton* m_btnPrev = nullptr;
    QToolButton* m_btnNext = nullptr;

    void buildLayout();
    void applyStyles();
    void rebuildOrder();
    void updateVisuals();
    void refreshCard();
    int orderPositionOf(int issueIndex) const;
    void step(int delta);
    void emitCurrent();
};
