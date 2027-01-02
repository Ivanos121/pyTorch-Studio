// notebookheaderbar.h
#ifndef NOTEBOOKHEADERBAR_H
#define NOTEBOOKHEADERBAR_H

// =========================================================================
// Вторая строка общего заголовка приложения (макет, скриншот 2.png):
//
//   [+ Ячейка ▾] [Код · expand_more ▾] [Ошибки: 1] [Предупр.: 2]
//   [Диагностика (4) ▾] .................................. [Все (10) ▾]
//
// Панель живёт в главном окне над центральной областью и «перевешивается»
// на активный NotebookWidget через attachTo(). Сама она ничего не решает —
// только показывает сводку и эмитит запросы.
//
// «Ошибки» и «Предупр.» — пилюли-кнопки: клик открывает список проблем
// соответствующего вида. При нуле они серые и неактивные (счётчик на месте,
// раскладка не прыгает).
//
// «Диагностика (N)» — не список, а ФИЛЬТР видимости ячеек по критерию
// проблемы: все / только с ошибками / только с предупреждениями / только
// проблемные. Работает через тот же механизм, что и фильтр «Все (N)» в конце
// строки.
// =========================================================================

#include <QWidget>

class QLabel;
class QToolButton;
class QMenu;
class QActionGroup;
class NotebookHeaderDataSource;

class NotebookHeaderBar : public QWidget
{
    Q_OBJECT

public:
    // Критерий видимости карточек. Значения совпадают с NotebookWidget::Filter,
    // чтобы главное окно передавало их без пересчёта.
    enum class Filter { All, Failed, Passed, Stale };
    Q_ENUM(Filter)

    // Режим содержимого, общий на весь блокнот. Значения совпадают с
    // CellWidget::ViewMode: переключатель здесь ОДИН на все карточки,
    // комбобоксы в их шапках при этом только показывают режим.
    enum class ViewMode { Code, Json };
    Q_ENUM(ViewMode)

    explicit NotebookHeaderBar(QWidget *parent = nullptr);

    // Подключиться к блокноту: подписи, счётчики и меню начинают отражать
    // его состояние. nullptr — «нет открытого блокнота».
    void attachTo(NotebookHeaderDataSource *notebook);
    void detach();

    // Фильтр, выбранный пользователем в этой панели (для тестов и синхронизации).
    Filter filter() const { return m_filter; }
    QToolButton *diagnosticsButton() const { return m_diagBtn; }
    QToolButton *filterButton() const { return m_filterBtn; }
    QToolButton *errorsPill() const { return m_errorsPill; }
    QToolButton *warningsPill() const { return m_warningsPill; }

signals:
    void addCellRequested();          // добавить код-ячейку
    void addCellAboveRequested();     // код выше активной
    void addMarkdownCellRequested();  // текст ниже активной

    // Пользователь выбрал критерий видимости в «Диагностика» / «Все (N)».
    void filterRequested(NotebookHeaderBar::Filter filter);
    // Клик по пилюле проблем: показать список. "" — сбросить ограничение вида.
    void problemsPicked(bool errorsOnly);
    // Пользователь выбрал режим содержимого — он применяется ко ВСЕМ ячейкам.
    void viewModeRequested(NotebookHeaderBar::ViewMode mode);
    // Пункт меню «Ошибки»/«Предупр.»: перейти к ячейке с проблемой.
    void cellPickedRequested(int index);

public slots:
    // Сводка по документу: счётчики проблем (пилюли).
    void setDiagnosticsSummary(int errors, int warnings);
    // Имя активной ячейки для подписи «Код · …».
    void setActiveCellName(const QString &name);
    // Отметить в меню, какой режим сейчас действует (пришёл из блокнота).
    void setNotebookViewMode(int mode);
    // Список проблем для меню пилюль: уже готовое меню строит блокнот.
    void setProblemsMenu(QMenu *menu);
    // Подпись фильтра «Все (10)» и число видимых карточек.
    void setFilterText(Filter filter, int visibleCount);
    // То же из блокнота: enum приходит числом (значения enum'ов совпадают).
    void setFilterSummary(int filter, int visibleCount);
    // Счётчик «Диагностика (N)»: N = ошибки + предупреждения.
    void setProblemsCount(int count);

private:
    void buildUi();
    QMenu *buildFilterMenu();

    QToolButton *m_addCellBtn = nullptr;
    // «Код ▾» — единственный переключатель режима на весь блокнот.
    QToolButton *m_nameBtn = nullptr;
    QActionGroup *m_viewModeGroup = nullptr;
    QToolButton *m_errorsPill = nullptr;
    QToolButton *m_warningsPill = nullptr;
    QToolButton *m_diagBtn = nullptr;
    QToolButton *m_filterBtn = nullptr;
    QActionGroup *m_filterGroup = nullptr;

    Filter m_filter = Filter::All;
    int    m_problems = 0;

    // Что сейчас показано во всех ячейках и какая ячейка активна — только
    // для подписи кнопки режима и её подсказки.
    int     m_viewMode = int(ViewMode::Code);
    QString m_activeCellName;

    QMetaObject::Connection m_summaryConn;
    QMetaObject::Connection m_nameConn;
    QMetaObject::Connection m_menuConn;
    QMetaObject::Connection m_filterConn;
};

#endif // NOTEBOOKHEADERBAR_H
