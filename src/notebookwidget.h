// notebookwidget.h
#ifndef NOTEBOOKWIDGET_H
#define NOTEBOOKWIDGET_H

// =========================================================================
// NotebookWidget — контейнер редактора .ipynb (Multi-editor Notebook UI).
//
// Композиция (не наследование): NotebookWidget кладётся на страницу стека
// так же, как раньше клали CodeEditor (objectName = путь файла, чтобы
// «уже открыт»/fileComboBox продолжали работать без правок).
//
// Компоновка:
//   QVBoxLayout (0 margins)
//     ├─ TopToolbar (НЕ прокручивается): ▶ Запустить всё, ■ Стоп,
//     │   ↶ ↷ Undo/Redo, меню «+ Ячейка», «Отображение», «Тесты»,
//     │   метка «Все» (счётчик) + переключатель порога высоты.
//     └─ QScrollArea(setWidgetResizable)
//          └─ m_container (VBox) со списком CellWidget + addStretch().
//
// Ответственность:
//   * загрузка/сохранение .ipynb через NotebookDocument;
//   * построение CellWidget'ов по документу и синхронизация с моделью;
//   * единый QUndoStack для структурных правок (см. notebookcommands.h)
//     + проброс Ctrl+Z/Ctrl+Y в активный CodeEditor (у него свой undo);
//   * VirtualDocumentManager::rebuild/updateCell на каждое изменение;
//   * синхронизация LSP через NotebookLspBridge (overlay-файлы ячеек);
//   * приём диагностик от моста и раскладка их по ячейкам;
//   * меню «Отображение» (порог высоты, развернуть все, свернуть/очистить
//     выводы, «Сохранять выводы в .ipynb»);
//   * меню «Тесты» — сигналы, которые наполняет NotebookExecutor;
//   * хоткеи: Ctrl+S (проброс в Neuro_programm), Ctrl+Enter (запуск ячейки),
//     Shift+Enter (запуск + следующая), Alt+Enter (запуск + новая ниже).
// =========================================================================

#include <QJsonArray>
#include <QPointer>

class QProcess;
#include <QWidget>

#include "notebookcommands.h"
#include "viewportanchor.h"
#include "notebookdocument.h"
#include "notebookexecutor.h"    // NotebookExecutor::Mode
#include "notebooklspbridge.h"   // NotebookLspBridge::CellDiagnostic
#include "notebookheaderdatasource.h"  // Common-интерфейс для NotebookHeaderBar
#include "indentationguard.h"    // страж отступов при сохранении
#include "syntaxcheck.h"        // проверка ячеек перед сохранением
#include "astcheck.h"           // точная проверка перед запуском
#include "runcopy.h"            // копия в out/ перед запуском
#include "nbformatcheck.h"      // проверка схемы Jupyter
#include "virtualdocumentmanager.h"

class CellWidget;
class CodeEditor;
class NotebookNotifier;
class NotebookRunRouter;
class NotebookToolbar;
class QLabel;
class QMenu;
class QScrollArea;
class QToolButton;
class QKeyEvent;
class QUndoStack;
class QVBoxLayout;
class QActionGroup;
class QTimer;

// Период тихого автосохранения в кэш. Минута — компромисс: чаще дергало бы
// диск на каждом наборе, реже — теряло бы слишком много при падении.
constexpr int kAutosaveIntervalMs = 60 * 1000;

class NotebookWidget : public QWidget,
                       public NotebookCommandTarget,
                       public NotebookHeaderDataSource
{
    Q_OBJECT

public:
    explicit NotebookWidget(const QString &filePath, QWidget *parent = nullptr);
    ~NotebookWidget() override;

    // --- Документ ---------------------------------------------------------
    // Загрузка .ipynb. Возвращает false и lastError() при ошибке; при успехе
    // строит все карточки. Вызывается из конструктора и из reload().
    bool load();
    // Запись блокнота на диск. Путь — тот же, откуда читали.
    // Незатронутые ячейки пишутся дословным срезом: «открыл → сохранил»
    // не меняет файл ни на байт.
    bool save();
    // Запись в ДРУГОЙ файл («Сохранить как»): срезы и бэкап переезжают на
    // новый путь, текущий файл остаётся целым.
    bool saveAs(const QString &path);
    // Бэкап .ipynb.bak (один раз за сессию) + запись по любому пути.
    bool saveDocumentTo(const QString &path);

    // «Сохранить перед запуском»: исполнитель читает overlay-файлы, а не
    // память, поэтому без записи на диск запустился бы старый код.
    bool saveBeforeRun();

    // --- Проверка схемы Jupyter (nbformat) -------------------------------
    // По требованию: пункт меню «Проверить блокнот». Возвращает результат и
    // дополнительно сообщает о нём сигналом nbformatChecked (для D-Bus).
    NbFormatCheck::Result checkNbFormatNow();
    // Фоновая проверка при открытии: не блокирует UI (процесс python живёт
    // 1–2 с на холодном импорте nbformat).
    void startBackgroundNbFormatCheck();

    // --- Автосохранение в кэш -------------------------------------------
    // Раз в kAutosaveIntervalMs, только при наличии правок и только в
    // ~/.cache/.../nb_autosave/<hash>/<имя>.ipynb. Оригинал не затрагивается:
    // пользователь не должен узнать, что файл «сам сохранился».
    void setAutosaveEnabled(bool on);
    bool isAutosaveEnabled() const { return m_autosaveEnabled; }
    // Путь кэш-копии для текущего файла (пустая строка, если недоступен).
    QString autosavePath() const;
    // Записать кэш-копию прямо сейчас (тест и «сохранить сейчас»).
    bool autosaveToCache();
    bool isModified() const { return m_document.isModified(); }
    QString filePath() const { return m_document.filePath(); }
    void setFilePath(const QString &path);
    QString lastError() const { return m_lastError; }
    bool isLoaded() const { return m_loaded; }

    // Интерпретатор для ячеек (из настроек проекта). Должен быть вызван до
    // первого запуска; после старта ядра смена игнорируется.
    bool setPythonInterpreter(const QString &pythonPath);

    // --- Управление состоянием экспорта выводов --------------------------
    // Сохранять ли outputs/execution_count в .ipynb (галочка «Отображение»).
    // По умолчанию true: сохранение не должно молча выбрасывать данные —
    // открыл блокнот с графиками, нажал Ctrl+S, графики на месте.
    void setSaveOutputs(bool save) { m_saveOutputs = save; }
    bool saveOutputs() const { return m_saveOutputs; }

    // --- Доступ к виджетам для интеграции --------------------------------
    CellWidget *cellWidget(int index) const;
    CellWidget *activeCell() const;
    CodeEditor  *activeEditor() const;     // первый CodeEditor активной ячейки
    int          activeCellIndex() const;
    QWidget     *scrollArea() const;
    // Указатель на мост LSP (может понадобиться Neuro_programm).
    NotebookLspBridge *lspBridge() const { return m_lspBridge; }

    // --- Операции, ожидаемые от Neuro_programm / из меню -----------------
    void runAll();                 // ▶ Запустить всё (через NotebookExecutor)
    void stopExecution();          // ■ Стоп: SIGINT ядру
    void runCell(CellWidget *cell);
    void insertCellAbove();        // «+ Ячейка» выше текущей
    void insertCellBelow();
    void insertCell(CellType type); // в позицию после активной
    // Публичные обёртки для панели заголовка окна (NotebookHeaderBar):
    // «+ Ячейка» стоит в общем заголовке, а не в панели блокнота.
    void insertCodeCellHere()   { insertCell(CellType::Code); }

    // Режим содержимого ВСЕХ ячеек («Код» / «Json»). Заказчик: «кнопка Код
    // работает со всеми ячейками сразу, остальные — каждая со своей».
    // Значение запоминается и применяется к карточкам, созданным позже.
    void setAllViewModes(int mode);
    int  allViewModes() const { return m_allViewMode; }
    void insertMarkdownCellHere() { insertCell(CellType::Markdown); }
    void deleteActiveCell();
    void moveActiveCellUp();
    void moveActiveCellDown();

    // «Уже открыт» проверяется в Neuro_programm по objectName — напоминание.
    QString notebookPath() const { return m_document.filePath(); }

    // Раскладка диагностики (диагностика моста → конкретная ячейка).
    void applyDiagnosticsToCell(const QString &cellId,
                                const QVector<NotebookLspBridge::CellDiagnostic> &diagnostics);
    void applyVerdictToCell(const QString &cellId, int errors, int warnings,
                            const QString &firstMessage, int firstLine1Based,
                            const QString &firstCode, int firstSeverity);

    // Хост LSP (Neuro_programm) узнаёт о мосте, чтобы перехватывать
    // publishDiagnostics для overlay-файлов ячеек. Вызывается из
    // Neuro_programm после создания виджета; слабая ссылка там — QPointer.
    void registerWithHost();

    // Прокрутить блокнот к ячейке и поставить фокус в её редактор.
    void scrollToCell(const QString &cellId);

    // Перейти к совпадению глобального поиска: прокрутить к ячейке и
    // поставить курсор с выделением [startCol, endCol) в нужной строке.
    // line0 — локальный номер строки ячейки (0-based), как его отдаёт
    // ProjectSearch::findInText.
    void revealInCell(const QString &cellId, int line0, int startCol, int endCol);

    // --- NotebookCommandTarget (структурные undo) ------------------------
    int  insertCellAt(int index, CellType type, const QString &source,
                      const QJsonArray &outputs) override;
    bool removeCellAt(int index, CellType *type, QString *source,
                      QJsonArray *outputs) override;
    int  moveCellFromTo(int from, int to) override;
    bool changeCellTypeAt(int index, CellType type) override;
    void rebuildAfterStructuralChange() override;
    void syncWidgetsToModel(int anchorIndex = -1) override;
    void markModified() override;
    int  cellCount() const override { return int(m_cells.size()); }

    // Является ли этот objectName/путь путём блокнота.
    static bool isNotebookPath(const QString &path);

    // Фильтр видимости ячеек. Кнопки живут в общем заголовке окна
    // (NotebookHeaderBar: «Все (N)» и «Диагностика (N)»), а сам механизм —
    // здесь: скрыть/показать карточки и посчитать видимые.
    enum class NotebookFilter { All, Failed, Passed, Stale };
    static_assert(int(NotebookFilter::All) == int(NotebookHeaderDataSource::Filter::All),
                  "Значения фильтров должны совпадать");

    // Сменить фильтр извне (общий заголовок окна).
    int visibleCellCount() const override;
    NotebookHeaderDataSource::Filter notebookFilter() const override
    {
        return NotebookHeaderDataSource::Filter(int(m_filter));
    }

signals:
    // Проброс «документ изменён/сохранён» в главное окно.
    void modificationChanged(bool modified);
    // Запрос сохранения текущего активного файла (Ctrl+S из ячейки).
    void saveRequested();
    // Запрос запуска. NotebookWidget подписан на собственные сигналы,
    // чтобы меню/шорткаты и исполнитель не дублировали логику.
    void runAllRequested();
    void runCellRequested(const QString &cellId);
    void stopRequested();
    // Меню «Тесты»: "" означает «весь блокнот».
    void runTestsRequested(const QString &cellId);     // "" = все
    void dryRunRequested();
    void shapeCheckRequested(const QString &cellId);
    // (внутренние слоты меню «Тесты», не публичный API)

    // Курсор/фокус переносится — главное окно может обновить статусбар.
    void activeCellChanged(const QString &cellId);
    // Клик по системному уведомлению: хост должен показать страницу.
    void revealCellRequested(const QString &cellId);
    // Пакетный прогон завершён (total, failed).
    void batchFinished(int total, int failed);
    // Итог записи .ipynb на диск — для системного уведомления (D-Bus).
    // Пустой error = успех. Автосохранение в кэш сигнал НЕ шлёт: раз в
    // минуту всплывающих окон быть не должно.
    void saveFinished(bool ok, const QString &path, const QString &error);
    // Итог проверки схемы nbformat (открытие/меню/перед запуском).
    void nbformatChecked(bool ok, const QString &path, const QString &summary);
    void sourceEdited(const QString &cellId);          // для LSP didChange

    // --- Сводка для общего заголовка приложения (NotebookHeaderBar) ------
    void diagnosticsSummaryChanged(int errors, int warnings);
    void activeCellNameChanged(const QString &name);
    // Меню для пилюль «Ошибки»/«Предупр.»: пункты-переходы к ячейкам.
    // Сводка для пилюль и фильтра в общем заголовке окна
    // (NotebookHeaderBar подписывается на них по именам метаобъекта).
    void problemsMenuChanged(QMenu *menu);
    void filterSummaryChanged(int filter, int visibleCount);
    // Режим содержимого сменился (для заголовка окна: подпись кнопки).
    void viewModeChanged(int mode);

private slots:
    void onCellSourceEdited(const QString &cellId, const QString &text);
    // Правка JSON-вида: ячейка применила source/metadata/outputs сама,
    // здесь только помечаем документ изменённым.
    void onCellJsonEdited(const QString &cellId);
    void onCellRunRequested(const QString &cellId);
    void onCellMoveUpRequested(const QString &cellId);
    void onCellMoveDownRequested(const QString &cellId);
    void onCellDeleteRequested(const QString &cellId);
    void undoFromToolbar();
    void redoFromToolbar();

private:
    void buildUi();
    void buildToolbar();
    void connectCellWidget(CellWidget *cell);

    // Исполнитель ячеек: соединения сигналов и пакетный запуск.
    void connectExecutor();
    void rebuildWidgets();                // полное пересоздание из m_document
    void rebuildFromIndex(int fromIndex); // пересоздать хвост (для скорости)
    void refreshCellIndices();            // «Блок N», кнопки вверх/вниз
    void refreshTitle();
    void refreshUndoButtons();

    CellWidget *createCellWidget(int index);
    CellWidget *widgetForCellId(const QString &cellId) const;

public:
    // Панель блокнота отдаётся в главное окно (общий двухстрочный заголовок):
    // виджет сохраняет все подключения, меняется только место в layout.
    NotebookToolbar *releaseToolbar() { return m_toolbar; }

    // Сводка по документу (для панели над центральной областью).
    int errorCount() const override { return m_errorCount; }
    int warningCount() const override { return m_warningCount; }
    // «expand_more» — имя первого объявления активной ячейки.
    QString activeCellName() const override;
    // Пункты меню проблем для пилюль «Ошибки»/«Предупр.».
    QMenu *buildProblemsMenu() override;
    void setNotebookFilter(NotebookHeaderDataSource::Filter filter) override;

    // --- Слой стиля PEP8 -----------------------------------------------
    // pylsp считает overlay-файл обычным модулем и сыплет E501/W293/E402...
    // Стиль — серый слой, скрытый по умолчанию: пилюли «Ошибки/Предупр.»
    // считают только логику (pyflakes). Флаг переключается в меню
    // «Отображение → Проверять стиль PEP8».
    void setPep8StyleVisible(bool on);
    bool isPep8StyleVisible() const { return m_pep8Style; }

    // «Отображение → Показывать пробелы и табы»: вид Json в карточках.
    // На данные и на сохранение не влияет — только на прорисовку.
    void setShowSpacesVisible(bool on);
    bool isShowSpacesVisible() const { return m_showSpaces; }

private:
    // Пересчитать счётчики и разослать сводку в заголовок.
    void refreshDiagnosticsSummary();
    // Подпись активной ячейки изменилась (сменился фокус или текст).
    void refreshActiveCellName();

    int m_errorCount = 0;
    int m_warningCount = 0;
    int         indexOfCellId(const QString &cellId) const;
    // Прокрутка при пересборке карточек. Якорь — видимая ячейка; правило
    // «что было в центре экрана, то и остаётся» вынесено в viewportanchor.h
    // и покрыто тестом без GUI.
    void        captureScrollAnchor(int anchorIndex);
    void        restoreScrollToAnchor();
    int         cellContentTop(int index) const;             // top в контейнере
    int         cellIndexAtViewportCenter(int viewportHeight) const;
    bool        cellWidgetVisibleInViewport(int index, int viewportHeight) const;

    ViewportAnchor::ScrollAnchor m_scrollAnchor;

protected:
    void        syncActiveCellFromFocus();

    void applyCellFilter();               // скрыть карточки по m_filter
    void applyFilterAfterStatusChange();  // пересчёт счётчика после прогона

    // --- Меню «Тесты», которым нужны данные прогона -----------------------
    void restartFailedTests();            // заново только упавшие ячейки
    void resetGutterStatuses();           // вернуть «▶» вместо ✔/✖
    void generateTestTemplate();          // вставить ячейку с заготовкой тестов
    void applyDisplayMenuState();
    void toggleLimitHeights(bool limit);
    void expandAllCells(bool expand);
    void collapseAllOutputs();
    void clearAllOutputs();

    void sendLspResync();
    void pushCellTextToLsp(const QString &cellId);

    // Неблокирующее сообщение о проблеме (бейдж ядра + лог).
    void showSaveError(const QString &message);
    // Проверка всех code-ячеек перед сохранением. Возвращает готовый отчёт
    // (пустой — всё в порядке) и попутно ставит метки в шапках карточек.
    QString checkCellsForSave();
    // Точная проверка через ast.parse (только перед запуском). false —
    // запускать нельзя, сообщение уже показано.
    bool checkCellsWithAst();
    // Синхронная проверка схемы перед запуском: в out/ должен лежать файл,
    // который JupyterLab примет. Ошибка отменяет запуск, недоступность — нет.
    bool checkNbFormatBeforeRun();
    // Тот же python, что запустит ячейки: настройка проекта -> путь в PATH.
    QString resolvePython() const;
    // Страж отступов: сравнить python-код «как в файле» с текущим.
    IndentationGuard::Result checkIndentationLoss() const;

protected:
    void keyPressEvent(QKeyEvent *event) override;

    // Модель и состояние
    NotebookDocument         m_document;
    VirtualDocumentManager   m_sourceMap;
    QPointer<NotebookLspBridge> m_lspBridge;
    NotebookExecutor        *m_executor = nullptr;   // создаётся в конструкторе
    NotebookNotifier        *m_notifier = nullptr;
    // Маршрутизация событий ядра в карточки (см. notebookrunrouter.h).
    NotebookRunRouter       *m_router = nullptr;

    QVector<QPointer<CellWidget>> m_cells;   // параллельно m_document.cells()

    // Режим содержимого, общий на блокнот. Хранится здесь, а не в карточках:
    // новая ячейка должна открыться в том же режиме, что и остальные,
    // и не сбивать вид на «Код».
    int m_allViewMode = 0;   // 0 = CellWidget::ViewMode::Code
    QUndoStack *m_undoStack = nullptr;
    bool m_loaded = false;
    bool m_saveOutputs = true;               // чистить outputs при сохранении
    bool m_backupDone = false;               // .ipynb.bak уже сделан в сессии
    // Фоновая проверка схемы: процесс python, результат придёт позже.
    // Указатель — чтобы не запускать две проверки одного файла и чтобы
    // закрытие виджета не оставило висящий процесс.
    QPointer<QProcess> m_nbformatProcess;
    // Интерпретатор из настроек проекта. Держим копию: к моменту фоновой
    // проверки при открытии main-окно ещё не зовёт setPythonInterpreter,
    // поэтому спрашивать только у исполнителя нельзя — получали python3
    // из PATH, где nbformat нет.
    QString m_pythonPath;
    bool m_limitHeights = true;              // порог высоты ячеек
    bool m_pep8Style = false;                // показывать PEP8-слой блокнота
    bool m_showSpaces = false;               // точки вместо пробелов (вид Json)
    bool m_bridgeRegistered = false;          // openAllCells уже вызван
    bool m_autosaveEnabled = true;            // тихое автосохранение в кэш
    QTimer *m_autosaveTimer = nullptr;         // 60 с, только при правках
    bool m_confirmIndentLoss = true;           // спрашивать при резком падении отступов
    QString m_lastError;

    // UI
    NotebookToolbar *m_toolbar = nullptr;   // закреплённая панель (вне скролла)
    QScrollArea *m_scroll = nullptr;
    QWidget *m_container = nullptr;
    QVBoxLayout *m_containerLayout = nullptr;
    NotebookFilter m_filter = NotebookFilter::All;
};

#endif // NOTEBOOKWIDGET_H
