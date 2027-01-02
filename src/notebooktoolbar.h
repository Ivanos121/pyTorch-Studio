// notebooktoolbar.h
#ifndef NOTEBOOKTOOLBAR_H
#define NOTEBOOKTOOLBAR_H

// =========================================================================
// NotebookToolbar — закреплённая верхняя панель блокнота (не уезжает при
// прокрутке, потому что живёт ВНЕ QScrollArea).
//
// Зачем отдельный класс: панель — это ~260 строк чистой вёрстки (шесть строк
// виджетов, аккордеон из трёх меню, фильтр ячеек). Держать её внутри
// NotebookWidget значило бы, что контейнер блокнота (load/save/undo/LSP/exec)
// тонет в деталях оформления.
//
// Панель НИЧЕГО не решает сама: она только показывает состояние и эмитит
// запросы. Раньше это были прямые connect'ы на NotebookWidget; теперь —
// сигналы, чтобы панель можно было собрать в тесте отдельно от блокнота.
// =========================================================================

#include <QWidget>

class QAction;
class QActionGroup;
class QVBoxLayout;
class QLabel;
class QMenu;
class QToolButton;

class NotebookToolbar : public QWidget
{
    Q_OBJECT

public:
    explicit NotebookToolbar(QWidget *parent = nullptr);

    // --- Состояние, которое показывает панель ----------------------------
    void setFileName(const QString &fileName);
    void setFilePathToolTip(const QString &path);
    void setKernelText(const QString &text);

    // «▶ Запустить всё» гасится, пока идёт пачка: двойной клик не должен
    // поднимать второй прогон.
    void setRunAllEnabled(bool on);
    void setStopEnabled(bool on);
    void setUndoEnabled(bool on);
    void setRedoEnabled(bool on);
    // ⟳ доступна только при живом ядре.
    void setRestartKernelEnabled(bool on);

    // Синхронизация пунктов меню «Отображение» с моделью.
    void setLimitHeightsChecked(bool on);
    void setSaveOutputsChecked(bool on);

    QLabel *kernelBadge() const { return m_kernelBadge; }

signals:
    // Выполнение
    void runAllRequested();
    void stopRequested();
    // «⟳» — очистить пространство имён ядра (как Restart kernel в Jupyter).
    void restartKernelRequested();

    // История
    void undoRequested();
    void redoRequested();

    // Меню «+ Ячейка»
    void insertCodeCellRequested();
    void insertMarkdownCellRequested();
    void insertAboveRequested();
    void insertBelowRequested();

    // Меню «Отображение»
    void limitHeightsToggled(bool on);
    // Меню «Отображение → Проверять стиль PEP8».
    void pep8StyleToggled(bool on);
    // Меню «Отображение → Показывать пробелы и табы» (вид Json).
    void showSpacesToggled(bool on);
    void expandAllRequested(bool expand);
    void collapseOutputsRequested();
    void clearOutputsRequested();
    void saveOutputsToggled(bool on);

    // Меню «Тесты»
    void runAllTestsRequested();
    void runCellTestsRequested();
    void restartFailedTestsRequested();
    void dryRunRequested();
    void shapeCheckRequested();
    void generateTestTemplateRequested();
    void resetGutterStatusesRequested();

private:
    void buildRunRow();
    QMenu *buildAddCellMenu();
    QMenu *buildDisplayMenu();
    QMenu *buildTestsMenu();

    QVBoxLayout *m_outer = nullptr;

    QLabel      *m_pathLabel = nullptr;
    QLabel      *m_kernelBadge = nullptr;
    QToolButton *m_runAllBtn = nullptr;
    QToolButton *m_stopBtn = nullptr;
    QToolButton *m_restartBtn = nullptr;
    QToolButton *m_undoBtn = nullptr;
    QToolButton *m_redoBtn = nullptr;
    QToolButton *m_displayBtn = nullptr;
    QToolButton *m_testsBtn = nullptr;

    QAction *m_limitAction = nullptr;
    QAction *m_pep8Action = nullptr;
    QAction *m_showSpacesAction = nullptr;
    QAction *m_saveOutputsAction = nullptr;

};

#endif // NOTEBOOKTOOLBAR_H
