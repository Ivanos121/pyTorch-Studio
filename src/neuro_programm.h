#ifndef NEURO_PROGRAMM_H
#define NEURO_PROGRAMM_H
#include "settings.h"//#include "aiprojectmodel.h"
#include "about_program.h"
#include "projectrootproxymodel.h"
#include "start_progect.h"
#include "panel_other.h"
#include "search.h"
#include "elidedlabel.h"
#include "ai_panel.h"
#include "pythonenvmanager.h"
#include "pipmanagerpage.h"
#include "jupytermanager.h"
#include "tensorboardmanager.h"
#include "huggingfacemanager.h"
#include "debugmanager.h"
#include "projectmanager.h"
#include "documentmanager.h"
#include "sidebarnavigator.h"
#include "prog_stm.h"
#include "variablestablehandler.h"
#include "savedata.h"
#include "localaimanager.h"
#include "aipromptwidget.h"
#include "sessiontablewidget.h"
#include "sessiondetailswidget.h"
#include "rtspvideoinferenceworker.h"

#include <QMainWindow>
#include <QCompleter>
#include <QFileSystemModel>
#include <QLabel>
#include <QLineSeries>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QSplitter>
#include <QStringListModel>
#include <QTcpSocket>
#include <QIODevice>
#include <QtCharts/QChartView>
#include <QtCharts/QChart>
#include <QPointer>
#include <QTextBrowser>
#include <QWebEngineView>
#include <QSet>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QElapsedTimer>
#include <QPointer>
#include "textdiff.h"
#include "overviewscrollbar.h"


class JupyterClient;
class JupyterManager;
class ProjectSearchDock;
class DocsDock;
class TabSearchField;
class QWidgetAction;
class NotebookLspBridge;
class NotebookHeaderBar;
class NotebookToolbar;
// Не forward-декларация: слот activeNotebook() кладёт NotebookWidget* в
// метаобъект (SlotData<NotebookWidget *() const>), и moc-код
// Neuro_programm проверяет полноту типа ещё до того, как notebookwidget.h
// увиден в единице трансляции. Это давало
//   «defining 'NotebookWidget', which previously failed to be complete in a
//    SFINAE context [-Wsfinae-incomplete=]» (GCC 16).
// Нужен полный тип уже здесь; цикла включений нет — notebookwidget.h не
// включает neuro_programm.h.
#include "notebookwidget.h"
#include "notebookstatusbar.h"  // третья строка заголовка (Python · CPU/GPU)
class AI_panel;
class AiChatSplitPanel;
class AiChatController;
class QMouseEvent;
class QPushButton;
class QFileSystemWatcher;
class QSpacerItem;

QT_BEGIN_NAMESPACE
namespace Ui {
class Neuro_programm;
}
QT_END_NAMESPACE

class Neuro_programm : public QMainWindow
{
    Q_OBJECT

    friend class panel_other;
    // Мост LSP для редактора Jupyter-блокнота: ему нужен доступ к
    // sendLspNotification(), чтобы отправлять didOpen/didChange/didClose
    // для overlay-файлов ячеек без дублирования транспорта.
    friend class NotebookLspBridge;

public:

    // «Мне повезёт» (кнопка 🎲 в поле меню): открыть документацию по
    // контексту. context пустой — берём выделение/слово под курсором.
    // Публично: вызывается из приёмочных прогонов main.cpp.
    void showDocs(const QString &context = QString());

    // Цепочка под курсором: «np.zeros», «torch.nn.Linear», «BaseModel».
    // Отличается от CodeEditor::textUnderCursor() тем, что захватывает
    // атрибуты через точку — без этого маркеры библиотек (np., pd., torch.)
    // не срабатывают никогда.
    QString chainUnderCursor(CodeEditor *editor) const;

    // Отсев паспорта символа: локальные имена и комментарии не должны
    // перебивать эвристику по слову.
    bool qualnameIsUseful(const QString &qualname, const QString &word) const;
    // Раскладка панелей редактора (состав сплит-режима).
    // Все раскладки делят ВСЮ рабочую область редактора (левая половина +
    // правая панель, растянутая на всю ширину):
    //   Split1x1           — две панели равной ширины, разделены ВЕРТИКАЛЬНО
    //                        (две колонки слева|справа) — классический вид;
    //   Split1x1Horizontal — две панели равной ширины, разделены ГОРИЗОНТАЛЬНО
    //                        (две строки верх/низ);
    //   Split1x2           — верхняя панель во всю ширину рабочей области,
    //                        снизу две панели 50/50;
    //   Split2x1           — сверху две панели 50/50, нижняя во всю ширину;
    //   Split2x2           — четыре равные панели (2×2).
    enum class SplitLayout {
        Split1x1,
        Split1x2,
        Split2x1,
        Split2x2,
        Split1x1Horizontal,
    };
    Q_ENUM(SplitLayout)

    explicit Neuro_programm(const QString &startupPath = "", QWidget *parent = nullptr);
    ~Neuro_programm() override;
    Ui::Neuro_programm *ui;
    class AI_panel *aiPanel = nullptr;

    void sync();
    // Показывает окно и надёжно разворачивает его на весь экран.
    // В отличие от прямого showMaximized() в main(), этот метод сначала даёт
    // композитору (Wayland/KWin) сообщить актуальную геометрию экрана, и только
    // затем разворачивает окно — это исключает стартовый «разъезд» окна шире
    // монитора и чёрную полосу справа.
    void showMaximizedOnScreen();
    void setIDEInStartMode(bool isStartMode);
    void open_project(const QString &path = "");
    void forceOpenConsoleWithError(const QString &errorMessage);
    void processEnvironmentAndSync(const QString &projectPath, const QString &architecture = "AUTO");
    QString calculateFileMd5(const QString &filePath);
    void syncVenvToRequirements();
    QString getCurrentProjectPath() const { return this->currentOpenProjectPath; }
    // Открыть файл в редакторе и отдать его LSP на диагностику.
    // Публичная точка входа для тестов/сценариев; сама IDE зовёт внутренние.
    void openFileForDiagnostics(const QString &path);

    // Приёмка .py-режима (только debug): окно чек-листа + инструменты для
    // отдельных пунктов (вставка ошибки, переоткрытие файла).
    void showPyBaselineChecklist();
    // Путь к файлу лога приложения (Logs/application_log_*.txt текущей сессии).
    static QString currentLogFilePath() { return s_currentLogFilePath; }
    void updateStatusLogText(const QString &text, const QString &colorHtml = QStringLiteral("#eff0f1")) {
        // Проверяем живой указатель на метку, сохраненную на страницах 2 и 24 вашего лога
        if (this->statusLogLabel) {
            this->statusLogLabel->setStyleSheet(QString("color: %1; font-weight: bold;").arg(colorHtml));
            this->statusLogLabel->setFullText(text); // Используем ваш кастомный метод setFullText
        }
    }
    void updateProjectsListFromSettings();
    QElapsedTimer m_aiGenerationTimer;
    static Neuro_programm* self;
    QString getCurrentOpenFilePath() const;
    // Интерпретатор, в котором живут pylsp/jedi проекта. Нужен редактору для
    // запуска scripts/fetch_docs.py («fetch documentation», карточка-подсказка).
    QString pythonInterpreterPath() const;
    void showFloatingDocumentation(const QString &htmlContent);
    void sendLspRequest(const QString &method, const QJsonObject &params, int id = 0);
    // Редактор, которому открыт документ с указанным LSP-URI. Ответы hover и
    // completion не содержат ссылки на редактор — только uri исходного запроса.
    CodeEditor *editorForDocumentUri(const QString &uri) const;
    // Пакет LSP адресуется документу по URI. Редакторы-панели сплита имеют
    // служебный objectName (не путь), поэтому их пакеты нужно отбрасывать:
    // иначе pylsp падает на неизвестном URI (KeyError: 'file:m_splitPaneEditor_N').
    static bool isLspDocumentUriUsable(const QJsonObject &params);
    QStringList temporaryOpenFilesBackup;
    QProcess* getLspProcess() const { return lspProcess; }
    int globalLspDocVersion = 1;
    ElidedLabel *statusLogLabel = nullptr;
    AiPromptWidget *m_activePromptWidget = nullptr;
    int lspRequestId = 0;
    void applyGlobalFonts();
    struct LspErrorData {
        int line;
        int startChar;
        int endChar;
        int severity;
        bool isError;
        QString message;
        QString code;
    };
    enum PageIndex {
        PageLogs = 0,         // Обычный текстовый вывод
        PagePipInstall = 1,   // Консоль установки пакетов
        PageTensorBoard = 2,  // Графики
        PagePipTable = 3      // Таблица установленных пакетов (Ваш QTableWidget)
    };
    struct AiChatResponseItem {
        QString rawResponse;
        QString targetFilePath;
    };
    static QList<LspErrorData> globalLspErrors;
    // Путь к логу приложения; выставляется из main.cpp после открытия файла.
    static QString s_currentLogFilePath;
    QProcess *lspProcess = nullptr;
    QProcess *tensorboardProcess = nullptr;
    panel_other *panelOther;
    QPointer<QTextBrowser> m_docWindow;
    void updateCustomTitle(const QString &fileName);
    void runPipUpgradeProcess(const QString &packageName);
    void runPipUninstallProcess(const QString &packageName);
    void onDetectDevice();
    void onSelectFirmwareFile();
    void onEraseFlash();
    void onWrightFlash();
    void onReadFlash();
    void startFlashWritingProcess();
    void registerNewOpenDocument(const QString& objectName, int stackedWidgetIndex);
    static QList<LspErrorData> getCachedErrorsForFile(const QString &filePath);

public slots:
    void updateJediStatusText(const QString &message, bool isError);
    void updateJediStatusTextFromLsp(int errorCount);
    void refreshProblemsTableView();

signals:
    void signalSendChunkToConsole(const QString &text);
    void firmwareFlashSuccess();
    void requestToggleRecording(bool start, const QString &savePath);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    // Защита от рекурсии при подрезке геометрии окна в resizeEvent()
    bool m_clampingGeometry = false;
    bool m_paddingDeferred = false;
    // true, пока окно находится в переходном состоянии (maximize/normal/fullscreen):
    // в этот период запрещено менять геометрию top-level окна (даёт рекавери-флаттер KWin).
    bool m_geometryTransition = false;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void onCloseFileButtonClicked();

protected slots:
    void new_progect();
    void openNewFileInEditor(const QString &absoluteFilePath);
    // Открывает .ipynb своим редактором (NotebookWidget) вместо CodeEditor.
    // Вызывается из openNewFileInEditor по расширению файла.
    void openNotebookInEditor(const QString &absoluteFilePath);
    // Блокнот текущей страницы стека (или nullptr, если открыт обычный файл).
    // Нужен сохранению, поиску и пробросу горячих клавиш.
    NotebookWidget *activeNotebook() const;
    // Переносит строки общего заголовка (тулбар блокнота + вторая строка со
    // счётчиками) на активный блокнот и показывает/прячет их в зависимости
    // от того, открыта ли страница блокнота.
    void attachNotebookHeader();
    void open_settings();
    void onOpenProjectMenuTriggered();
    void onSaveProjectMenuTriggered();
    void open_about_program();
    void close_program();
    void saveProjectAs();
    // «Сохранить как» для блокнота Jupyter: диалог с фильтром .ipynb и
    // запись через NotebookDocument. Вызывается из saveProjectAs(), когда
    // активен блокнот; проектную ветку не трогает.
    void saveNotebookAs(NotebookWidget *nb);
    void onFindNext();
    void onFindPrev();
    void onSelectAll();
    void loadProjectFromSettingsList(QListWidgetItem *item);
    bool unarchiveProject(const QString &archivePath, const QString &targetExtractDir);

private:
    QPointer<CodeEditor> rightEditor;
    PipManagerPage *pipManagerPage;
    bool hasPythonCrashOccurred;
    bool bootstrapProjectStructure(const QString &rootPath);
    void detectCudaDevices();
    void sendSystemNotification(const QString &title, const QString &text);
    void initProjectTreeModel(QString path);
    void updateRecentProjectActions();
    void addProjectToRecent(const QString &projectPath);
    void initLspServer();
    void sendInitialWelcomeRequest();
    int codeBlockCounter = 0;
    int responseCounter = 0;
    QString m_lastActiveCodeFilePath;
    // Скрипт прошлой сессии отладки: нужен, чтобы сбрасывать его точки
    // останова при запуске нового файла (иначе они «протекают» в debugpy).
    QString m_lastDebuggedScript;
    QMap<QString, QString> codeBlocksMap;
    void onChatAnchorClicked(const QUrl &link);
    QString parseMarkdownCodeBlocks(const QString &rawText);
    void handlePythonErrors();
    void onQuickActionTriggered(QListWidgetItem *item);
    QPushButton *btnStatusAI = nullptr;
    void applyThemeColors(bool isDarkTheme);
    QString getSafeSaveFolderPath();
    void saveSettings();
    void updateCursorPositionIndicator();
    // Есть ли в активной панели (левой или правой сплита) открытый текстовый
    // документ. Служебные экраны (стартовый, ИИ-чат, «нет документа») — не документ.
    bool hasOpenTextDocument() const;
    // Единая точка видимости комбобокса «Навигация по функциям»:
    // виден только при открытом документе; смена видимости триггерит
    // пересчёт раскладки шапки.
    void syncFunctionNavigatorVisibility();
    void updateBottomPanelGeometry();
    // Единая точка открытия нижней панели (терминал/ошибки/обучение).
    // Для TrainingMode игнорирует height и (в будущем) разворачивает панель на всю область.
    void openBottomPanel(panel_other::DisplayMode mode, int height = panel_other::kTerminalDefaultHeight);
    void initializeEnvironmentOnStartup();
    void showVenvEmergencyDialog(const QString &reason);
    void load_progect(const QString &projectPath);
    bool createProjectPassport(const QString &projectName, const QString &projectFolderPath, bool useGpuArchitecture);
    void setupInstallProcessConnections();
    void initTensorBoardUi();
    void processStartupPath(const QString &path);
    QString getChipNameById(uint32_t chipId);
    void setDebugButtonsEnabled(bool enabled);
    bool showSaveConfirmationDialog();
    void injectFinalMetricsToVariableTree(const QString &name, const QString &value, const QString &type);
    void jumpToCodeLine(const QString &filePath, int lineNumber);
    // Исторический прямой прыжок (только центр, без сплита). Оставлен
    // для сравнения поведения; рабочий путь — revealInEditor().
    void jumpToCodeLineLegacy(const QString &filePath, int lineNumber);

    // Единая точка перехода «результат поиска → редактор».
    // Обычный файл: открыть и поставить курсор с выделением [startCol,endCol).
    // Блокнот: открыть, найти ячейку по cellId и перейти к локальной строке.
    // Сплит: переходим в АКТИВНУЮ половину, а не всегда в левую.
    void revealInEditor(const QString &filePath, int line0, int startCol, int endCol,
                        const QString &cellId = QString());

    // Док «Поиск по проекту»: ленивое создание и открытие по Ctrl+Shift+F.
    void setupProjectSearchDock();
    void showProjectSearch(const QString &selectedText = QString());
    QString selectionForProjectSearch() const;


    // Паспорт символа для 🎲: запускает scripts/fetch_docs.py (jedi) по
    // позиции курсора и возвращает полное имя + адрес страницы.
    struct HoverDocsResult {
        bool ok = false;
        QString qualname;
        QString url;
    };
    HoverDocsResult requestSymbolDocs(CodeEditor *editor) const;
    void validatePythonSyntax(const QString &filePath);
    void setupSessionTableConnections();
    QTimer *linterDebounceTimer = nullptr;
    void syncDocumentManagerUi();
    void createAndOpenGeneratedScript(const QString &codeContent);
    void clearDebugExecutionMarker();
    void attachOverviewScrollBar(CodeEditor *editor);
    void updateOverviewMarkers(CodeEditor *editor);
    void highlightSelectionOccurrences(CodeEditor *editor);
    QMap<CodeEditor*, QList<int>> m_searchMarkerLines;
    QMap<CodeEditor*, QList<int>> m_selectionMarkerLines;
    // Diff-маркеры (add/remove/change) панелей сплита: редактор -> риски.
    // Хранятся отдельно, чтобы updateOverviewMarkers() мог их досмешивать,
    // не теряя при пересборке маркеров ошибок/поиска.
    QMap<CodeEditor*, QVector<ScrollMarker>> m_diffMarkers;
    void setupCompactSearchPanel();
    QPointer<CodeEditor> m_activeEditor;
    // Мост LSP блокнота: единственный на приложение (в IDE открыт один
    // блокнот за раз как активный документ). Создаётся лениво в
    // NotebookWidget, при закрытии ноутбука владелец его удаляет, здесь
    // хранится лишь наблюдаемая ссылка (QPointer сам обнулится).
    QPointer<NotebookLspBridge> m_notebookLspBridge;

    // Общий двухстрочный заголовок IDE (макет 2.png): строка 1 — панель
    // активного блокнота, строка 2 — NotebookHeaderBar.
    QWidget *m_notebookHeaderContainer = nullptr;
    NotebookHeaderBar *m_notebookHeaderBar = nullptr;
    // Третья строка заголовка: «Python X.Y.Z · CPU/GPU: активен».
    NotebookStatusBar *m_notebookStatusBar = nullptr;
    QPointer<NotebookWidget> m_attachedNotebook;
    // Подключения панели заголовка к текущему блокноту (снимаются при
    // переключении на другой, иначе обработчики дублируются).
    QVector<QMetaObject::Connection> m_headerBarConnections;
    void updateNotebookHeaderVisibility();
    // Подогнать высоту заголовка под число видимых строк (1–3).
    void updateNotebookHeaderHeight();
    void relocateSearchPanelToActiveEditor(bool focusInput = false);
    void updateSearchPanelMode(bool compact);
    struct CachedFileDiagnostics {
        QList<QTextEdit::ExtraSelection> selections;
        std::vector<DiagnosticIssue> overlayIssues;
        QList<LspErrorData> rawErrors;
    };
    QMap<QString, CachedFileDiagnostics> m_diagnosticsCache;
    void applyDiagnosticsToEditor(CodeEditor *editor, const QString &filePath);
    // Применяет закэшированную диагностику ко ВСЕМ редакторам-панелям сплита
    // (rightEditor + доп. панели), у которых открыт filePath. Плашка ошибок
    // (/предупреждений) живёт в каждом CodeEditor, поэтому один файл,
    // открытый в нескольких панелях, должен получать одинаковую диагностику.
    void refreshSplitPaneDiagnostics(const QString &filePath);
    // Переприменяет диагностику по пути документа каждому живому редактору
    // сплита (например, после перестройки раскладки или открытия файла в панели).
    void refreshAllSplitPaneDiagnostics();

private slots:
    void onFileDoubleClicked(const QModelIndex &index);
    void onCloseCurrentFileClicked();
    void onOpenFileListItemDoubleClicked(QListWidgetItem *item);
    //void onStopTrainingClicked();
    void readTrainingOutput();
    void trainingFinished(int exitCode);
    void save_project_config();
    void openRecentProject();
    void saveCurrentActiveFile();
    void saveAllProjectChanges();
    void onCurrentFileTextChanged();
    void onCloseProjectClicked();
    void readLspResponse();
    void triggerEditAction();
    void onInstallSinglePackageTriggered();
    void install_from_requirements();
    void onTorchCacheProcessFinished();
    void showTreeViewContextMenu(const QPoint &pos);
    void onCreateFileRequested(const QString &parentPath);
    void onCreateFolderRequested(const QString &parentPath);
    void onExecuteScriptRequested(const QString &scriptPath);
    void onGitStatusRequested();
    void onGitCommitRequested();
    void onGitPushRequested();
    void updateCodeSearch();
    void onReplaceCurrent();
    void onReplaceAndFindNext();
    void onReplaceAll();
    void action_uninstall_package_triggered();
    void action_upgrade_package_triggered();
    void action_upgrade_all_packages_triggered();
    void action_install_from_requirements_triggered();
    void action_freeze_requirements_triggered();
    void saveCurrentProjectChanges();
    void saveProjectAsArchive();
    void open_STM();
    void open_STM_work();
    void openAiPromptBox();
    // Ctrl+J: результат генерации от AiChatController → в каретку редактора.
    void onAiCodeBlockReady(const QString &code);
    void onAiCodeBlockFailed(const QString &msg);
    void onPromptSubmitted(const QString &promptText);
    void updateStatusBarErrors(int errors, int warnings);
    void onFileComboBoxIndexChanged(int index);
    void updateProblemsTable(const QString &filePath, const QJsonArray &diagnostics);
    void onLaunchButtonClicked(bool checked);

private:
    bool isMediaActive = false;
    QComboBox *m_clonedFileComboBox;
    QComboBox *m_clonedFuncComboBox;
    bool m_isPipelineExecutionActive = false;
    QMetaObject::Connection m_jupyterReadyConnection;
    QMetaObject::Connection m_jupyterOutputConnection;
    QLabel *lblHardwareStatus;
    QLabel *lblDataCounter;
    QLabel *lblSessionIndicator;
    QToolButton *btnSplitScreen;
    QToolButton *btnSyncScroll = nullptr;      // Синхронное пролистывание панелей сплита
    QToolButton *btnSplitLayout = nullptr;     // Выпадающая раскладка сплита (1:1 / 1:1H / 1:2 / 2:1 / 2:2)
    QAction *actSplit1x1 = nullptr;
    QAction *actSplit1x1H = nullptr;           // 1:1 — две панели (горизонтально)
    QAction *actSplit1x2 = nullptr;
    QAction *actSplit2x1 = nullptr;
    QAction *actSplit2x2 = nullptr;
    QToolButton *btnMinimapToggle = nullptr;   // Фиксация миникарты в однопанельном режиме
    QToolButton *btnAiMemoryToggle = nullptr;  // Меню управления моделями Ollama в памяти
    QString m_activeAiModel;                   // "" = ни одна модель не загружена
    QAction *actAiChat = nullptr;              // Пункт меню: qwen-chat-7b
    QAction *actAiCode = nullptr;              // Пункт меню: qwen-code-3b
    QAction *actAiUnload = nullptr;            // Пункт меню: выгрузить из памяти
    QMetaObject::Connection jupyterLogConnection;
    QMetaObject::Connection jupyterFinishConnection;
    QMetaObject::Connection jupyterReadyConnection;
    SessionDetailsWidget *detailsDashboard;
    QPointer<SessionTableWidget> sessionTable;
    AI_panel *m_aiPanel = nullptr;
    bool m_isOpeningFile = false;
    bool isAiProcessing = false;
    LocalAiManager* m_aiManager;
    QMenu *toolsMenu;
    QMenuBar *customMenuBar;
    // Контейнер строки файлового меню: [QMenuBar][распорка][поле поиска][9px].
    // Нужен потому, что QMenuBar не умеет держать виджет у правого края
    // (QWidgetAction получает ~7px и схлопывается).
    QWidget *m_menuBarRow = nullptr;
    // Поле «Поиск по проекту» в правом краю панели файлового меню.
    TabSearchField *m_tabSearchField = nullptr;
    QAction *actControlPanel = nullptr;
    QAction *actDebug = nullptr;
    QAction *actProject = nullptr;
    QAction *actResume = nullptr;
    QAction *actStepOver = nullptr;
    QAction *actStepInto = nullptr;
    QAction *actStopDebug = nullptr;
    QAction *actTrainConfig = nullptr;
    VariablesTableHandler *m_variablesHandler = nullptr;
    int m_previousPageIndex = 0;
    QAction *actSTM;
    QAction *actSTM_work;
    QAction *EraseFlash;
    QAction *WrightFlash;
    QString m_firmwarePath;
    DocumentManager *docMgr;
    ProjectManager *projectMgr;
    DebugManager *pyDebugger;
    HuggingFaceManager *hfManager;
    QWebEngineView *m_tensorWebView;
    TensorBoardManager *tensorBoardServer;
    JupyterManager *jupyterServer;
    JupyterClient  *jupyterClient;
    QProcess *m_installProcess = nullptr;
    PythonEnvManager *envManager;
    PipManagerPage *m_pipPage = nullptr;
    Start_progect *rsc;
    QString m_pendingAutoloadFile;
    Settings    *rsc2;
    About_program *rsc3;
    QWidget *rsc4;
    Savedata *rsc5;
    Search *search;
    // Вертикальная панель глобального поиска по проекту (отдельный QDockWidget).
    // QPointer: док — ребёнок QMainWindow, удаляется штатно при закрытии окна.
    QPointer<ProjectSearchDock> m_projectSearchDock;
    // Встроенный просмотр документации (кнопка 🎲). Создаётся лениво:
    // QWebEngineView не поднимается, пока пользователь не открыл доки.
    QPointer<DocsDock> m_docsDock;
    QAction *m_actProjectSearch = nullptr;
    QFileSystemModel *projectModel = nullptr;
    ProjectRootProxyModel *projectProxyModel = nullptr;
    SidebarNavigator *m_sidebarNavigator = nullptr;
    void setupSidebarNavigator();
    void onProjectContextChanged(const QString &root);
    void activateDocument(const QString &key);
    QSplitter   *mainVerticalSplitter;
    QPushButton *btnTerminal;
    QPushButton *btnSearch;
    QPushButton *btnLogs;
    QPushButton *btnTogglePip;
    QPushButton *btnAIChat;
    // Контейнер-«полоса» трёх кнопок статусбара, выровненный по панели «Проекты и файлы».
    QWidget     *m_statusButtonsBar = nullptr;
    // Координаты курсора активного редактора — правый край статусбара.
    QLabel      *m_statusCursorLabel = nullptr;
    QProcess *trainingProcess;
    QChart      *lossChart;
    QLineSeries *lossSeries;
    int          currentEpochCounter;
    QString currentOpenProjectPath;
    QSet<QString> m_openedLspFiles;
    QMap<QString, QString> aiResponsesMap;
    QMap<QString, QString> aiResponseTargetFiles;
    void sendChatMessageToAI();
    static const int MaxRecentFiles = 5;
    QMenu *recentProjectsMenu;
    QAction *recentProjectActions[MaxRecentFiles];
    QCompleter *codeCompleter = nullptr;
    QStringListModel *completerModel = nullptr;
    QString venvPythonBinary;
    QNetworkAccessManager *networkManager;
    QWidget *titleBarWidget = nullptr;
    QLabel *titleLabel = nullptr;
    QPushButton *btnMinimize = nullptr;
    QPushButton *btnMaximize = nullptr;
    QPushButton *btnExit = nullptr;
    // Кнопка разворота/восстановления и иконка приложения в кастомной шапке:
    // нужны, чтобы синхронизировать глиф с состоянием окна и не перехватывать
    // двойной клик по иконке.
    QWidget *m_titleBarIcon = nullptr;
    // TitleBarButton* (neuro_programm.cpp) — кнопка «Развернуть/Восстановить».
    // Храним непрозрачным указателем в явной «типизированной» обёртке, чтобы
    // connect работал по QAbstractButton, а глиф менялся через setGlyph().
    QWidget *m_btnTitleMaximize = nullptr;
    QAbstractButton *m_btn_titleMaximize() const;

    // Максимизация с учётом полноэкранного режима и переключение глифа
    // кнопки «Развернуть»/«Восстановить».
    void setWindowMaximizedState(bool maximized);
    void syncTitleBarMaximizeGlyph();
    // Общая обработка мыши в клиентской шапке (перетаскивание, двойной клик,
    // СКМ, ПКМ). obj — виджет из шапки, пришедший из eventFilter.
    static bool handleTitleBarMouse(QMainWindow *window, QObject *obj, QMouseEvent *event);
    QToolButton* m_statusErrorBtn = nullptr;
    QPoint m_dragPosition;
    QWidget *topHeaderPanel = nullptr;
    QLabel *topTitleLabel = nullptr;
    QPushButton *topBtnInfo = nullptr;
    QPushButton *topBtnStatus = nullptr;
    QPushButton *topBtnSettings = nullptr;
    QWidget *statusSpacer = nullptr;
    QByteArray m_lspAccumulatedBuffer;
    QWidget *leftSideBarContainer = nullptr;
    CodeEditor *currentEditor;
    bool isDocWindowActive = false;
    bool m_dragging = false;
    bool m_isDragging = false;
    class QSpacerItem *leftPaddingSpacer = nullptr;
    void updateWidget3Padding();
    // Выравнивает контейнер кнопок статусбара вплотную справа от панели
    // «Проекты и файлы» (левый край полосы = правая граница дока).
    void updateStatusBarButtonsGeometry();
    void alignWidget3RowHeights();
    // Симметричные отступы у кнопок-карточек «Проекты и файлы»: правый край
    // карточки не должен упираться в рамку дока.
    void layoutProjectActionButtons();
    // Восстанавливает эталонную высоту верхнего бара (шапка/меню/панель комбо +
    // контейнер QToolBar). Нужен после любой смены QSS/темы.
    void relayoutTopBar();
    void updateWorkspaceSeparator();
    void adjustComboPopupWidth(QComboBox *combo);

    // --- Строка верхней панели: «Undo / Redo / файл / ✕ / функции» ---
    // Контейнер тройки (btnUndo + btnRedo + fileComboBox + btnCloseFile +
    // comboDevice) с зазором 1px между элементами.
    QWidget *m_fileControlsGroup = nullptr;
    // Undo/Redo — первые две кнопки тройки, стоят слева от поля имени файла.
    QToolButton *m_btnUndo = nullptr;
    QToolButton *m_btnRedo = nullptr;
    // То же для правой панели сплит-режима: те же две кнопки, тот же вид.
    QToolButton *m_rightBtnUndo = nullptr;
    QToolButton *m_rightBtnRedo = nullptr;
    // Создаёт кнопку-пиктограмму строки (Undo/Redo): 28×28, без рамки,
    // Breeze-подсветка при наведении. Одна реализация на все панели.
    QToolButton *makeRowIconButton(const QString &objectName, const QByteArray &svg,
                                   const QString &toolTip, QWidget *parent = nullptr);
    // Кнопка отмены/повтора: одно действие на все панели, документ выбирается
    // по текущему редактору (состояние синхронизируется в updateUndoRedoButtons).
    QToolButton *makeUndoButton(const QString &objectName, bool redo,
                                QWidget *parent = nullptr);
    // Включает/выключает Undo/Redo по доступности истории отмены редакторов.
    void updateUndoRedoButtons();
    // ✕ «закрыть файл» активна только когда открыт хотя бы один файл;
    // при закрытии последнего файла снова блокируется (ТЗ).
    void updateCloseFileButtonState();
    // Позиционирует группу правой панели сплита: её левый край = правый край
    // левой панели редактора (стык панелей). Ширины комбо — адаптивные (90…220).
    void layoutRightToolbarGroup(QHBoxLayout *rowLayout);
    // x правого края левой панели (левая часть сплиттера) в координатах widget_3.
    int leftPaneRightEdgeX() const;
    // Спацер между комбо №1 («Проекты») и тройкой: держит левый край тройки
    // ровно на стыке дока «Проекты и файлы» и полосы номеров строк.
    QSpacerItem *m_fileControlsGapSpacer = nullptr;
    // Левое ребро тройки в координатах widget_3 (кэш последнего измерения).
    int m_fileControlsAnchorX = -1;
    // Создаёт контейнер тройки и переносит в него fileComboBox/btnCloseFile/comboDevice.
    void ensureFileControlsGroup();
    // Целевой x (в координатах widget_3) для левого края тройки:
    // правый край дока «Проекты и файлы» минус 2px.
    int fileControlsAnchorX() const;
    // Левый отступ комбо №1 «Проекты» (координаты widget_3): одинаковый при
    // старте, открытом проекте и открытом файле.
    int projectComboMarginX() const;
    // Раскладывает тройку: зазор до якоря, ширины комбо, защита от выхода за панель.
    void layoutFileControls(QHBoxLayout *rowLayout, int margin);
    QString currentFilePath;
    QTimer *monitorTimer;
    QAction *actTensor = nullptr;
    QAction *actPip = nullptr;
    QAction *actSearch = nullptr;
    QAction *actStartTrain = nullptr;
    QAction *actStop;
    QAction *actStepOut;
    QPlainTextEdit *logEdit;
    QWidget     *m_rightToolbarGroup   = nullptr;
    QList<QWidget*> m_rightGroupKids;   // порядок детей правой группы (слева направо)
    QComboBox   *m_rightFileComboBox   = nullptr;
    QToolButton *m_btnRightCloseFile   = nullptr;
    QComboBox   *m_rightFuncComboBox   = nullptr;
    QToolButton *m_btnCloseRightPane   = nullptr;
    QToolButton *m_btnCloseLeftPane    = nullptr;
    QList<QWidget*> m_leftGroupKids;    // порядок детей левой группы (как у правой)
    // Виджеты строки widget_3, скрытые в сплит-режиме (для восстановления при
    // выходе). Заполняется в syncSplitControlVisibility(true).
    QList<QWidget*> m_hiddenInSplit;

    // Вспомогательный метод переключения миникарт
    void updateMinimapsVisibility(bool splitActive);
    void updateSplitButtonActivity();
    void updateTabName();

    // --- Активная панель сплит-режима (левая / правая) ---
    // Путь, которым сейчас владеет правый редактор сплита
    QString m_rightEditorPath;

    // --- Раскладка и синхронная прокрутка панелей сплита ---
    // Текущая раскладка (1:1 / 1:1H / 1:2 / 2:1 / 2:2). Хранится между выходами
    // из сплита: при повторном включении восстанавливается тот же вид.
    SplitLayout m_splitLayout = SplitLayout::Split1x1;

    // Одна панель сплит-режима. Панель = вертикальный контейнер из ДВУХ частей:
    //   1) header  — ПОЛНАЯ шапка панели шириной во всю панель
    //                ([↶][↷][Файл ▼][Символы ▼](⇄)(⤢)[🔗] …… [×]),
    //   2) editor  — сам редактор кода (занимает оставшуюся высоту).
    // Шапка всегда полная и всегда своего состава — независимо от раскладки.
    struct SplitPane {
        QPointer<CodeEditor> editor;      // редактор панели (может быть rightEditor)
        QWidget   *container = nullptr;   // хост панели внутри сплиттера (VBox)
        QWidget   *header    = nullptr;   // полная шапка панели на всю её ширину
        QList<QWidget*> kids;             // порядок детей шапки (слева направо)
        QComboBox *fileCombo = nullptr;   // «Файл ▼»
        QComboBox *funcCombo = nullptr;   // «Символы ▼»
        QToolButton *btnUndo = nullptr;   // ↶
        QToolButton *btnRedo = nullptr;   // ↷
        QToolButton *btnMax  = nullptr;   // ⇄ Развернуть / Вернуть
        QToolButton *btnSwap = nullptr;   // ⤢ Поменять панели местами
        QToolButton *btnSync = nullptr;   // 🔗 Синхронная прокрутка
        QToolButton *btnClose = nullptr;  // × Закрыть панель (прижат к правому краю)
        QString path;                     // путь файла панели
        // 🔗 этой панели: панель входит в общую группу синхронной прокрутки.
        // Группа = все панели с syncEnabled == true; они листаются вместе,
        // неотмеченные панели независимы. Сохраняется между раскладками
        // (см. m_paneSyncMarks).
        bool syncEnabled = false;
    };

    // Все панели сплита (2..4). Элемент [0] — бывший rightEditor: он сохраняет
    // прежнее поведение привязки к файлу/LSP/diff.
    QList<SplitPane*> m_splitPanes;
    // Хост сетки панелей: живёт в widgetRightCharts, растянутом на всю рабочую
    // область (левая половина стека на время сплита сжимается в ноль).
    QWidget   *m_splitRoot = nullptr;
    // Панель, развёрнутая кнопкой ⇄ на всю рабочую область (nullptr — сетка).
    SplitPane *m_maximizedPane = nullptr;

    // Редакторы всех дополнительных панелей (кроме rightEditor) — для совместимых
    // мест (деструктор, отключение сигналов, обновление миникарт).
    QList<QPointer<CodeEditor>> m_extraEditors;

    // Отметки 🔗 по индексу панели: переживают пересборку сетки (смена
    // раскладки удаляет все SplitPane и создаёт новые).
    QList<bool> m_paneSyncMarks;

    // Синхронное пролистывание ОДНОПАНЕЛЬНОГО режима (кнопка btnSyncScroll в
    // строке widget_3): diff-сравнение левой и правой панели 1:1. На панели
    // сплит-режима НЕ влияет — там у каждой панели своя кнопка 🔗 (syncEnabled).
    bool m_syncScrollEnabled = true;
    // Защита от рекурсии: пока идёт программная синхронизация scrollbar'ов,
    // повторные сигналы от второго редактора игнорируются.
    bool m_syncScrollBusy = false;
    // Переносит позицию прокрутки sourceEditor в targetEditor (доля высоты).
    static void mirrorScrollPosition(CodeEditor *sourceEditor, CodeEditor *targetEditor);
    // Подключает/переподключает сигналы горизонтальной и вертикальной прокрутки
    // всех панелей сплита к единой синхронизации.
    void installScrollSyncConnections();
    // Перечитывает состояние однопанельной кнопки синхронного пролистывания.
    void updateScrollSyncState();
    // Реакция на прокрутку одной панели: переливает позицию во все панели,
    // у которых нажата своя 🔗 (общая группа отмеченных).
    void syncScrollFrom(CodeEditor *source);

    // --- Выборочная синхронная прокрутка панелей сплита (🔗 на каждой панели) ---
    // Панель по её редактору (обратный к paneForWidget; nullptr, если редактор
    // не принадлежит ни одной панели сплита — например, левый стек).
    SplitPane *paneForEditor(const CodeEditor *editor) const;
    // Есть ли хоть одна панель в группе синхронной прокрутки.
    bool anyPaneSyncEnabled() const;
    // Снимает отметки 🔗 всех панелей в m_paneSyncMarks (перед пересборкой сетки).
    void savePaneSyncMarks();
    // Возвращает отметки 🔗 из m_paneSyncMarks на (новые) панели.
    void restorePaneSyncMarks();

    // --- Diff-подсветка панелей сплита (синхронное сравнение содержимого) ---
    // Пересчитывает построчный/посимвольный diff между левой и правой панелями,
    // накладывает подсветку (зелёный=добавлено, красный=удалено, жёлтый=изменено)
    // и маркеры на OverviewScrollBar обеих панелей. Активно только в 1:1 и при
    // включённой кнопке btnSyncScroll.
    void recomputeSplitDiff();
    // Сбрасывает подсветку diff и diff-маркеры с обеих панелей.
    void clearSplitDiffHighlight();
    // Строит ExtraSelection-список подсветки diff для одной панели.
    QList<QTextEdit::ExtraSelection> buildDiffSelections(CodeEditor *editor,
                                                         const QList<TextDiff::LinePair> &lines,
                                                         bool leftSide) const;
    // Планирует пересчёт diff с дебаунсом (не чаще раза в kDiffDebounceMs).
    void scheduleSplitDiffRecompute();
    // Последний результат diff (для выравнивания прокрутки по строкам).
    QList<TextDiff::LinePair> m_lastLineDiff;
    bool m_splitDiffValid = false;
    QTimer *m_diffDebounceTimer = nullptr;
    // Раскладывает виджеты панелей по выбранной раскладке (см. m_splitLayout).
    void applySplitLayout(SplitLayout layout);
    // Удаляет дочерние сплиттеры/доп. редакторы и возвращает виджеты на место.
    void clearSplitLayoutWidgets();
    void onSplitLayoutActionTriggered(SplitLayout layout);

    // --- Форма 1:1 «редактор кода | чат» (кнопка «3. ИИ-Ассистент») ---
    // Раскрывает правую половину сплиттера и кладёт в неё каркас чата. Левая
    // половина — сам центральный стек IDE как есть (редактор с миникартой или
    // приветствие): ничего не выдёргивается и не переезжает.
    // Полностью независима от сплита: при включении сплита форма закрывается,
    // и наоборот. К нижним панелям/консолям не привязана.
    void setAiChatSplitActive(bool active);
    // Пересчитывает равные доли 50/50 после реальной геометрии сплиттера.
    void applyAiChatSplitGeometry();
    // Прячет каркас чата и сворачивает правую половину в 0. Дочерние виджеты
    // центрального стека и состояние нижних панелей НЕ трогает.
    void clearAiChatSplit();

    // --- Перезагрузка файлов, изменённых агентом ---
    // Слежение за каталогами открытых файлов + сверка по завершении промпта.
    void onAgentFilesWritten(const QStringList &paths);
    // Единая точка синхронизации «Startup Project»: текущий проект/каталог
    // открытого файла → контроллер И экран сессий. Раньше путь передавался
    // точечно в разных местах, и экран сессий группировал список по
    // устаревшему каталогу (сценарии «чат до/после открытия файла»).
    void syncAiProjectRoot();
    // Нормализованный корень проекта из currentOpenProjectPath:
    // папка → как есть, файл → его каталог, несуществующий путь → ближайший каталог.
    QString aiProjectRoot() const;
    // Перезагрузить открытый буфер, если он не изменён пользователем.
    // force=true — перезагрузить даже изменённый (после подтверждения).
    bool reloadDocumentIfClean(const QString &absolutePath, bool force = false);
    // Диалог «Файл изменён агентом» для буфера с несохранёнными правками.
    void askReloadConflict(CodeEditor *editor, const QString &absolutePath,
                           const QString &diskText);
    // Загрузить текст с диска, сохранив курсор и прокрутку.
    bool applyReloadFromDisk(CodeEditor *editor, const QString &absolutePath,
                             const QString &diskText);
    // Найти открытый редактор по абсолютному пути файла.
    CodeEditor *editorForPath(const QString &absolutePath) const;
    // Разово сверить с диском все открытые файлы (после ответа агента).
    void resyncOpenDocumentsWithDisk();
    QFileSystemWatcher *aiFileWatcher();   // ленивое создание

    AiChatSplitPanel *m_aiChatSplit = nullptr;
    // Контроллер ИИ-чата: живёт всё время работы IDE, поэтому выбор агента и
    // сессия переживают закрытие режима «3. ИИ-Ассистент».
    AiChatController *m_aiChatController = nullptr;
    // Ленивое создание контроллера ИИ (нужен и панели чата, и Ctrl+J).
    AiChatController *ensureAiChatController();
    bool m_aiChatSplitActive = false;
    // Слежение за изменениями файлов, которые пишет агент (inotify).
    QFileSystemWatcher *m_aiFileWatcher = nullptr;
    // Каталог → время последнего обработанного события (debounce).
    QHash<QString, qint64> m_aiWatchDebounce;
    // Файлы, для которых сейчас открыт диалог конфликта «Обновить/Оставить».
    QSet<QString> m_reloadPromptOpen;

    // --- Сборка панелей сплита (полная шапка + редактор на всю ширину панели) ---
    // Создаёт одну панель: контейнер, ПОЛНУЮ шапку (все 8 элементов) и редактор.
    // Редактор панели 0 — rightEditor (создан в обработчике включения сплита).
    SplitPane *createSplitPane(int index, QWidget *host);
    // Строит полную шапку панели: [↶][↷][Файл ▼][Символы ▼](⇄)(⤢)[🔗] … [×].
    // Шапка создаётся дочерней контейнеру панели и добавляется в его VBox
    // первым элементом — так она всегда над своим редактором в любой раскладке.
    void buildPaneHeader(SplitPane *pane);
    // Пересчитывает геометрию детей шапки панели: ширина шапки = ширина панели,
    // комбо сжимаются ПРОПОРЦИОНАЛЬНО при сужении. × прижата к правому краю.
    void layoutPaneHeader(SplitPane *pane);
    // Границы полосы шапки внутри контейнера панели (для раскладки её детей).
    void paneEdgeInRowX(const SplitPane *pane, int &outLeft, int &outRight) const;
    // Пересчитывает шапки всех панелей сплита.
    void layoutAllPaneHeaders();
    // Панель по виджету (шапке или контейнеру).
    SplitPane *paneForWidget(const QWidget *w) const;
    // Панель, в которой сейчас фокус/активный редактор (nullptr — фокуса в сплите нет).
    SplitPane *activePane() const;
    // Загружает файл в конкретную панель сплита (файл-комбо панели).
    void loadFileIntoPane(SplitPane *pane, const QString &path);
    // Заполняет «Файл ▼» панели актуальным списком документов.
    void populatePaneFileCombo(SplitPane *pane);
    // ⇄: разворачивает панель на всю рабочую область / возвращает сетку.
    void togglePaneMaximize(SplitPane *pane);
    // ⤢: меняет местами содержимое двух соседних панелей раскладки.
    void swapPaneWithNeighbor(SplitPane *pane);
    // 🔗: применяет общее состояние синхронной прокрутки ко всем шапкам.
    void syncScrollButtonsState();
    // Позиция кнопок управления сплитом в однопанельной строке (после ✕ КПТ).
    void syncSplitControlVisibility(bool splitActive);
    // Защита от реентерабельности обработчика toggled сплита.
    bool m_splitToggleBusy = false;
    // true после начала закрытия окна/деструктора: отложенные слоты (QTimer::
    // singleShot(..., this, ...)) приходят уже после delete ui, поэтому все
    // UI-обработчики обязаны начинать с проверки isUiAlive().
    bool m_shuttingDown = false;
    // ui валиден и окно ещё живо. Использовать вместо прямого обращения к ui
    // в слотах, которые могут быть доставлены после закрытия окна.
    bool isUiAlive() const { return !m_shuttingDown && ui != nullptr; }
    bool isRightPaneActive() const;
    // Редактор активной панели (правая половина сплита либо текущая страница стека)
    CodeEditor *getActivePaneEditor() const;
    // Путь файла активной панели
    QString getActivePaneFilePath() const;
    // Единая точка синхронизации: заголовок окна + выделение в «Открытые документы»
    void syncActivePaneTitle();
    // Визуальный индикатор активной панели сплита: акцентная полоска у активного
    // редактора + лёгкое приглушение заголовка неактивной панели.
    void updateActivePaneIndicator();
    QWidget *m_accentLeft  = nullptr;   // полоска у левой панели
    QWidget *m_accentRight = nullptr;   // полоска у правой панели
    // Привязывает правый редактор к указанному пути (подписка на модификацию, *, заголовок)
    void bindRightEditorToPath(const QString &absoluteFilePath);
    // Закрывает файл только в правой панели сплита (очищает правый редактор),
    // не трогая левую панель и документ в стеке.
    void closeRightPaneFile();

    // --- Закрытие файла по шапке-источнику кнопки ✕ ---
    // Цель закрытия определяется НЕ фокусом/подсветкой списка, а шапкой,
    // в которой нажата ✕: левая шапка -> левая панель, правая -> правая панель.
    //
    // Шапка «неактивной» (приглушённой) панели считается неактивной: её ✕
    // погашена и залита серым (см. updateActivePaneIndicator). Дублирующая
    // проверка здесь нужна на случай программных кликов мимо disabled.
    bool isPaneHeaderDimmed(QWidget *header) const;
    // Единый диспетчер: закрывает файл панели, которой принадлежит шапка.
    void closePaneFileFor(QWidget *headerWidget);
    // Путь документа левой панели (текущая страница стека) либо пустая строка,
    // если слева открыта служебная страница/плейсхолдер.
    QString leftPaneDocumentPath() const;

    // --- Навигатор по классам/функциям (comboDevice и m_rightFuncComboBox) ---
public:
    // Один найденный символ Python (класс/функция) для навигатора
    struct PythonSymbol {
        int line = 0;      // номер строки (0-based)
        int indent = 0;    // отступ в пробелах
        QString name;      // имя класса/функции
        QString label;     // подпись для комбобокса
        bool isClass = false;
        bool isAsync = false;
    };

private:
    QTimer *m_symbolsDebounce = nullptr;
    // Разбор текста на классы/функции (чистая функция без UI)
    QList<PythonSymbol> collectPythonSymbols(const QString &text) const;
    // Наполнение конкретного комбобокса символами конкретного редактора
    void populateFunctionCombo(QComboBox *combo, CodeEditor *editor);
    // Переход к строке символа в конкретном редакторе
    void navigateToSymbol(QComboBox *combo, CodeEditor *editor);
    // Пересобрать оба навигатора (левая панель + правая половина сплита)
    void refreshFunctionNavigators();
    // Редактор левой панели (текущая страница centralStackedWidget)
    CodeEditor *getLeftPaneEditor() const;
    void setFileModifiedState(CodeEditor *editor, bool modified);
    bool archiveProject(const QString &sourceDir, const QString &outputSavePath);
    void saveProjectParameters(const QString &tmpDir);
    void loadProjectParameters(const QString &tmpDir);
    void sendLspDidOpenForFile(const QString &filePath, const QString &fileContent);
    void checkAndCreateVenvAsync(const QString &projectPath, bool isFreshExtract = false);
    void installPackagesFromRequirements(const QString &workingDir, const QString &pythonPath, const QString &reqPath);
    void startTensorBoard(const QString &logDir);
    void updateAiStackCache();
    QString cachedOllamaVersion;
    QProcess *torchCacheProc = nullptr;
public:
    // Доступ к активному редактору для приёмочных прогонов (main.cpp):
    // нужно поставить курсор на конкретную строку перед вызовом 🎲.
    CodeEditor* getCurrentEditor();
private:
    void highlightCurrentMatch(QTextCursor symbolCursor);
    void updateFunctionNavigator(CodeEditor *editor);
    void on_btnSidebarTerminal_clicked();
    void action_install_package_triggered();
    bool createServicesConfig(const QString &projectName, const QString &projectFolderPath);
    bool createDefaultTrainNotebook(const QString &projectFolderPath);
    void closeStlink();
    void edit_intfce();
    void add_vars_debug();
    QStandardItemModel *m_varModel = nullptr;
    void setupDebugInterface();
    // Применяет иконки/тексты/начертание ко всем кнопкам пульта отладки
    // (btnResume/StepOver/StepInto/StepOut/StopDebug) в панели panelOther.
    // Идемпотентна: вызывается после setupDebugInterface и при каждой активации
    // режима отладки, чтобы кнопки не оставались «пустыми», если панель
    // пересобиралась.
    void applyDebugToolbarVisuals();
    // Делит высоту правой панели отладки поровну между «Выражения (Watch)»
    // и двумя виджетами под ним («Исходные тексты проекта» сверху списка,
    // переменные — сверху). Даёт третьим элементам одинаковую высоту.
    void synchronizeDebugSidePanels();
    QStandardItemModel *m_sourcesModel = nullptr;
    void createMenus();
    void showPreferences();
    void insertGeneratedCodeIntoEditor(const QString &generatedCode);

    // Куда вставлять результат Ctrl+J: редактор и позиция каретки на момент
    // отправки промпта. Запоминаем заранее: пока модель думает (или грузится
    // несколько минут), фокус может уйти в другое окно.
    QPointer<CodeEditor> m_aiInsertEditor;
    int                  m_aiInsertPosition = -1;

    // Управление локальными моделями Ollama в памяти
    void requestAiModelOperation(const QString &modelName);
    void refreshAiModelMenu();
    QString generateSessionId(const QString &modelTag, const QString &optimizer, const QString &device, const QString &shortComment);
    void runJediAnalysisForWidget(const QString &filePath, QPlainTextEdit *targetEditor);
    void applyHighlighterErrors(const QString &filePath, const QList<int> &errorLines);
    void clearHighlighterErrors(const QString &filePath);
    void resetFileControlsToDefault();
    void setupStatusBarWidgets();
    // Единая защита от «разъезда» окна шире экрана: адаптирует все жёстко
    // зафиксированные ширины/высоты дочерних панелей под availableGeometry().
    void applyScreenWidthGuard();
    void sendLspNotification(const QString &method, const QJsonObject &params);
    void executeCurrentMode(bool checked = false);
    void updateLaunchButtonVisual(const QString &mode);
    void runActiveScriptInTerminal();
    // Python-интерпретатор для отладки (проверенный путь к файлу) или пусто.
    QString resolveDebugPython() const;
    void startDebugSessionLogic(bool checked);
    void startTrainingSessionLogic(bool checked);
};
#endif // NEURO_PROGRAMM_H
