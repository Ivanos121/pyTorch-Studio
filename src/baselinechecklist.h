// baselinechecklist.h
#ifndef BASELINECHECKLIST_H
#define BASELINECHECKLIST_H

// =========================================================================
// BaselineChecklist — окно ручной приёмки `.py`-режима.
//
// Зачем отдельное окно, а не markdown-файл: 20 пунктов надо пройти В ЖИВОМ
// приложении (фолдинг, миникарта, hover, автодополнение), и держать рядом
// открытый .md неудобно. Окно живёт поверх IDE, отмечает пройденное и умеет
// подготовить состояние под отдельный пункт — например, для №6 («плашка
// ошибок») вставляет заведомо сломанную строку в открытый файл.
//
// Запуск: меню «Справка» → «Приёмка .py-режима» (только в debug-сборке).
// =========================================================================

#include <QDialog>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QVBoxLayout;

class BaselineChecklist : public QDialog
{
    Q_OBJECT

public:
    // path — файл, над которым идёт приёмка (для «подготовить ошибку»).
    explicit BaselineChecklist(const QString &path, QWidget *parent = nullptr);

    // Сколько пунктов отмечено / всего.
    int checkedCount() const;
    int totalCount() const;

signals:
    // В активный редактор надо вставить сломанную строку `import` (пункт 6).
    void injectBrokenImportRequested(const QString &path);
    // Открыть файл ещё раз начиная с начала (пункты 1/20 ускоряются).
    void reopenFileRequested(const QString &path);

private:
    struct Item {
        int number;
        QString text;
        QString howTo;
    };

    void buildUi();
    void updateProgress();

    QString         m_path;
    QVBoxLayout    *m_listLayout = nullptr;
    QLabel         *m_progress = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QVector<QCheckBox *> m_boxes;
};

#endif // BASELINECHECKLIST_H
