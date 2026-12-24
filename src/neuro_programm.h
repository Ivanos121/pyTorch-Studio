#ifndef NEURO_PROGRAMM_H
#define NEURO_PROGRAMM_H
#include "settings.h"
//#include "aiprojectmodel.h"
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
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QElapsedTimer>
#include <QPointer>


class JupyterClient;
class JupyterManager;
class AI_panel;

QT_BEGIN_NAMESPACE
namespace Ui {
class Neuro_programm;
}
QT_END_NAMESPACE

class Neuro_programm : public QMainWindow
{
    Q_OBJECT

    friend class panel_other;

public:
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
    void showFloatingDocumentation(const QString &htmlContent);
    void sendLspRequest(const QString &method, const QJsonObject &params, int id = 0);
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
    Q_INVOKABLE void aiCodeGenerationRequested(int insertPos,
                const QString &prompt, const QString &fullCode, QWidget *promptWidget);

signals:
    void signalSendChunkToConsole(const QString &text);
    void completionDataReceived(const QStringList &completions);
    void firmwareFlashSuccess();
    void aiCodeGenerationRequested(int cursorPosition, const QString &promptText, const QString &fullCodeContext);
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
    void open_settings();
    void onOpenProjectMenuTriggered();
    void onSaveProjectMenuTriggered();
    void open_about_program();
    void close_program();
    void saveProjectAs();
    void btnStartDebug_clicked();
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
    QWidget *activeCompletionPopup = nullptr;
    void sendInitialWelcomeRequest();
    int codeBlockCounter = 0;
    int responseCounter = 0;
    QString m_lastActiveCodeFilePath;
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
    void updateBottomPanelGeometry();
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
    void setupCompactSearchPanel();
    QPointer<CodeEditor> m_activeEditor;
    void relocateSearchPanelToActiveEditor(bool focusInput = false);
    void updateSearchPanelMode(bool compact);
    struct CachedFileDiagnostics {
        QList<QTextEdit::ExtraSelection> selections;
        std::vector<DiagnosticIssue> overlayIssues;
        QList<LspErrorData> rawErrors;
    };
    QMap<QString, CachedFileDiagnostics> m_diagnosticsCache;
    void applyDiagnosticsToEditor(CodeEditor *editor, const QString &filePath);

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
    void showCompletionMenuInGuiThread(const QStringList &completions);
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
    QPushButton *btnStartDebug;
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
    void alignWidget3RowHeights();
    void updateWorkspaceSeparator();
    void adjustComboPopupWidth(QComboBox *combo);
    QString currentFilePath;
    QTimer *monitorTimer;
    QProcess *debuggedScriptProcess;
    QAction *actTensor = nullptr;
    QAction *actPip = nullptr;
    QAction *actSearch = nullptr;
    QAction *actStartTrain = nullptr;
    QAction *actStop;
    QAction *actStepOut;
    QPlainTextEdit *logEdit;
    QWidget     *m_rightToolbarGroup   = nullptr;
    QComboBox   *m_rightFileComboBox   = nullptr;
    QToolButton *m_btnRightCloseFile   = nullptr;
    QComboBox   *m_rightFuncComboBox   = nullptr;
    QLabel      *m_lblRightCursorPos   = nullptr;
    QToolButton *m_btnCloseRightPane   = nullptr;
    QToolButton *m_btnCloseLeftPane    = nullptr;

    // Вспомогательный метод переключения миникарт
    void updateMinimapsVisibility(bool splitActive);
    void updateSplitButtonActivity();
    void updateTabName();

    // --- Активная панель сплит-режима (левая / правая) ---
    // Путь, которым сейчас владеет правый редактор сплита
    QString m_rightEditorPath;
    bool isRightPaneActive() const;
    // Редактор активной панели (правая половина сплита либо текущая страница стека)
    CodeEditor *getActivePaneEditor() const;
    // Путь файла активной панели
    QString getActivePaneFilePath() const;
    // Единая точка синхронизации: заголовок окна + выделение в «Открытые документы»
    void syncActivePaneTitle();
    // Привязывает правый редактор к указанному пути (подписка на модификацию, *, заголовок)
    void bindRightEditorToPath(const QString &absoluteFilePath);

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
    CodeEditor* getCurrentEditor();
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
    QStandardItemModel *m_sourcesModel = nullptr;
    void createMenus();
    void showPreferences();
    void insertGeneratedCodeIntoEditor(const QString &generatedCode);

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
    void startDebugSessionLogic(bool checked);
    void startTrainingSessionLogic(bool checked);
};
#endif // NEURO_PROGRAMM_H
