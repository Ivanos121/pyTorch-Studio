#pragma once
#include <QWidget>
#include <QLabel>
#include <QToolButton>
#include <QHBoxLayout>
#include "types.h"

// Простая структура для хранения координат ошибок, прилетающих от pylsp
// struct DiagnosticIssue {
//     int line = 0;
//     int column = 0;
//     QString message;
//     bool isError = true; // true = Error, false = Warning
// };

class ErrorOverlayWidget : public QWidget {
    Q_OBJECT
public:
    explicit ErrorOverlayWidget(QWidget* parentEditor);

    void updateData(const std::vector<DiagnosticIssue>& issues);
    void navigateNext();
    void navigatePrev();

signals:
    void jumpToRequested(int line, int column);

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    std::vector<DiagnosticIssue> m_issues;
    int m_currentIndex = -1;

    QLabel* m_iconLabel;
    QLabel* m_textLabel;
    QToolButton* m_btnPrev;
    QToolButton* m_btnNext;

    void applyStyles();
    void updateVisuals();
    void jumpToCurrent();
};
