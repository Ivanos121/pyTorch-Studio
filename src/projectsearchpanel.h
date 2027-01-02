// projectsearchpanel.h
#ifndef PROJECTSEARCHPANEL_H
#define PROJECTSEARCHPANEL_H

// =========================================================================
// ProjectSearchPanel — содержимое дока «Поиск по проекту».
//
// Вёрстка повторяет утверждённый макет (1.png / search_panel_mockup.html),
// сверху вниз:
//   1. шапка: 🔍 «Поиск по проекту» + [→] [⟳] [✕]
//   2. строка запроса (QLineEdit) + флаги Aa / \b / .*
//   3. чипы-фильтры показа: все / .py / .ipynb / STM32 C/H
//   4. сводка «N совпадений · M файлов» + индикатор прогресса
//   5. дерево «файл → строки» (SearchResultModel + SearchResultDelegate)
//   6. мини-предпросмотр выбранного совпадения
//
// Панель НЕ ищет сама: она просит обход у ProjectSearchWorker и показывает
// то, что пришло. Переход в редактор — сигнал revealRequested, его ловит
// Neuro_programm (панель не знает про CodeEditor и NotebookWidget).
//
// Ctrl+F (поиск внутри файла) НЕ затрагивается: это отдельный виджет
// search_panel, который при сплите переезжает внутрь редактора. Здесь всё
// своё, поэтому конфликта «кто чей родитель» нет.
// =========================================================================

#include <QPersistentModelIndex>
#include <QWidget>

#include "projectsearch.h"

class QLabel;
class QLineEdit;
class QProgressBar;
class QTimer;
class QToolButton;
class QTreeView;
class ProjectSearchWorker;
class SearchResultModel;
class SearchResultDelegate;

class ProjectSearchPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ProjectSearchPanel(QWidget *parent = nullptr);
    ~ProjectSearchPanel() override;

    // Корень проекта. Пустой — панель подсказывает, что проект не открыт.
    void setProjectRoot(const QString &root);
    QString projectRoot() const { return m_root; }

    // Показать панель и перевести фокус в поле запроса.
    // selectedText непустой — подставляется в запрос (как Ctrl+Shift+F по выделению).
    void activate(const QString &selectedText = QString());

    // Перезапустить поиск по текущему запросу (⟳ и автообновление).
    void restartSearch();

    // Задать запрос программно (поле в строке меню / внешний вызов) и сразу
    // запустить поиск. Пустой запрос просто очищает поле без запуска.
    void setQuery(const QString &text);
    QString query() const;

    // Перейти к следующему (direction > 0) или предыдущему (< 0) совпадению.
    void goToNextMatch(int direction = 1);

    // Тема: делегат перерисовывается под светлую/тёмную палитру.
    void setDarkTheme(bool dark);

signals:
    // Перейти к совпадению: путь, строка 0-based, колонки, id ячейки .ipynb.
    void revealRequested(const QString &path, int line0, int startCol, int endCol,
                        const QString &cellId);
    // Запрос закрыть док (кнопка ✕).
    void closeRequested();
    // Пользователь правил запрос в самой панели: поле в строке меню
    // синхронизирует своё содержимое (если фокус не в нём).
    void queryChanged(const QString &text);

private slots:
    void onQueryChanged();
    void onFlagsChanged();
    void onSearchClicked();
    void onTreeActivated(const QModelIndex &proxyIndex);
    void onTreeCurrentChanged(const QModelIndex &proxyIndex);
    void onWorkerFiles(quint64 generation, const QVector<ProjectSearch::FileResult> &results);
    void onWorkerProgress(quint64 generation, int filesScanned, int matchesFound);
    void onWorkerFinished(quint64 generation, const ProjectSearch::Stats &stats);
    void onWorkerFailed(quint64 generation, const QString &message);

private:
    void buildUi();
    void applyThemeToWidgets();
    void syncChips();    void updateSummary();
    void updatePreview(const QModelIndex &proxyIndex);
    void focusNextMatch(int direction);
    ProjectSearch::Query currentQuery() const;
    bool isExtensionAllowed(const QString &path) const;

    // --- виджеты ---
    QLineEdit    *m_input = nullptr;
    QToolButton  *m_btnMatchCase = nullptr;
    QToolButton  *m_btnWholeWord = nullptr;
    QToolButton  *m_btnRegex = nullptr;
    QToolButton  *m_btnSearch = nullptr;
    QToolButton  *m_btnRefresh = nullptr;
    QToolButton  *m_btnClose = nullptr;
    QToolButton  *m_chipPy = nullptr;
    QToolButton  *m_chipNb = nullptr;
    QToolButton  *m_chipC  = nullptr;
    QLabel       *m_summary = nullptr;
    QProgressBar *m_progress = nullptr;
    QTreeView    *m_tree = nullptr;
    QWidget      *m_previewBox = nullptr;
    QLabel       *m_previewTitle = nullptr;
    QLabel       *m_previewWhere = nullptr;
    QLabel       *m_previewBody = nullptr;

    // --- модель/данные ---
    SearchResultModel    *m_model = nullptr;
    SearchResultDelegate *m_delegate = nullptr;
    ProjectSearchWorker  *m_worker = nullptr;
    QTimer               *m_debounce = nullptr;

    QString  m_root;
    quint64  m_activeGeneration = 0;
    int      m_matchesFound = 0;
    int      m_filesMatched = 0;
    bool     m_dark = false;
    QVector<QPersistentModelIndex> m_matchOrder; // плоский порядок для F3
    int      m_matchCursor = -1;
};

#endif // PROJECTSEARCHPANEL_H
