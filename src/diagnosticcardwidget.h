#pragma once
#include <QWidget>
#include <QVector>
#include <QPoint>
#include <QPointer>
#include "types.h"

class QLabel;
class QPushButton;
class QVBoxLayout;
class CodeEditor;

// Всплывающая карточка проблемы: вид, код, сообщение, позиция + быстрые исправления.
class DiagnosticCardWidget : public QWidget {
    Q_OBJECT
public:
    explicit DiagnosticCardWidget(QWidget* parent = nullptr);
    ~DiagnosticCardWidget() override;

    void setIssue(const DiagnosticIssue& issue);
    void setFixes(const QStringList& titles);
    QVector<int> selectedFixIndexes() const;

    // Показывает карточку возле указанной глобальной точки экрана
    void popupAt(const QPoint& globalPos);

    // Закрывает и удаляет карточку (безопасно при повторном вызове)
    static void dismiss(QPointer<DiagnosticCardWidget>& card);

signals:
    void fixRequested(int index);
    void fixAllRequested();
    void dismissed();

protected:
    void hideEvent(QHideEvent* event) override;

private:
    QLabel* m_badge = nullptr;
    QLabel* m_code = nullptr;
    QLabel* m_message = nullptr;
    QLabel* m_location = nullptr;
    QVBoxLayout* m_fixesLayout = nullptr;
    QWidget* m_fixesBox = nullptr;
    QLabel* m_noFixes = nullptr;

    QVector<QPushButton*> m_fixButtons;
    QVector<char> m_fixChecked;

    void buildLayout();
    void applyStyles();
    void clearFixes();
    void repositionToScreen();
};
