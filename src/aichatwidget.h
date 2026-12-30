#ifndef AICHATWIDGET_H
#define AICHATWIDGET_H

#include <QWidget>
#include <QList>
#include <QString>
#include <QTextCursor>
#include <QHash>

class QTextTable;

#include "aisettings.h"   // AiQuickCommand (общий с окном настроек)

class QLabel;
class QComboBox;
class QToolButton;
class QPushButton;
class QTextBrowser;
class QPlainTextEdit;
class QProgressBar;
class QHBoxLayout;
class QVBoxLayout;
class QStackedWidget;
class QWidget;
class QPoint;
class QUrl;
class AiConnectingPage;
class AiSessionsPage;
struct AiSessionInfo;

// Одно вложение контекста чата (файл, URL, текст, редактор...).
struct AiAttachment {    enum Kind {
        LocalFile,    // файл с диска
        RemoteFile,   // файл по URL (скачивается сразу)
        Text,         // текст, введённый вручную
        Editor,       // текущий файл редактора целиком
        Selection,    // выделенный фрагмент редактора
        ProjectFile   // файл из каталога проекта
    };

    Kind    kind = LocalFile;
    QString label;      // отображаемое имя в чипе
    QString path;       // путь / URL (пусто для Text)
    QString content;    // загруженный текст
    qint64  bytes = 0;  // размер (для подсказки)

    // Уникальный ключ для защиты от дублей.
    QString dedupKey() const { return QString::number(int(kind)) + QLatin1Char('|')
                                      + (path.isEmpty() ? label : path); }
};

// Интерфейс основной страницы ИИ-чата (по макету).
// Чистый UI-каркас: шапка с провайдером/моделью, история сообщений,
// строка вложений, поле ввода с кнопками (Build / модель / токены / 📎 / ⚙ / Send).
// Логика (провайдеры Ollama/OpenAI, стриминг, ключи) подключается следующим шагом
// через сигналы sendRequested()/buildRequested()/settingsRequested().
class AiChatWidget : public QWidget {
    Q_OBJECT

public:
    // Этапы старта чата (внутренний QStackedWidget, НЕ вкладки).
    enum class Stage {
        AgentPicker = 0,   // «Choose AI Agent»
        Connecting  = 1,   // «Connecting to …» + Server Output
        Sessions    = 2,   // список сессий (архив + текущий проект)
        Chat        = 3,   // активная сессия
        Welcome     = 4    // новый чат: приветствие до первого сообщения
    };
    Q_ENUM(Stage)

    explicit AiChatWidget(QWidget *parent = nullptr);

    // Имя проекта/чата в шапке (обрезается многоточием при нехватке места).
    void setProjectTitle(const QString &title);
    // Текущий провайдер (например, "Локальная" / "OpenCode (RouterAI)").
    void setProviderLabel(const QString &provider);
    // Текущая модель в комбобоксах (шапка + панель ввода).
    void setModelLabel(const QString &model);
    // Список моделей активного агента в комбобоксе (шапка + панель ввода).
    void setModelList(const QStringList &models, const QString &current);
    // Текущий режим агента (Plan/Build) — кнопка слева от комбобокса моделей.
    void setAgentMode(AiAgentMode::Mode mode);
    AiAgentMode::Mode agentMode() const { return this->m_agentMode; }
    // Доступен ли переключатель Plan/Build (у Ollama — нет, режим только Plan).
    void setModeAvailable(bool available);
    // Кнопка «Копировать» у ответов агента (настройка чата).
    void setCopyRepliesEnabled(bool enabled);
    // Список недавних сессий агента (комбобокс над «+ Add Chat»).
    void setRecentSessions(const QList<AiSessionInfo> &sessions, const QString &currentId);
    // Текущий id сессии в шапке (после new/load/выбора из комбобокса).
    void setCurrentSessionId(const QString &sessionId);

    // Индикатор заполненности контекста: used/total токенов.
    void setTokenUsage(int used, int total);

    // Добавляет сообщение в историю (role = "user" / "assistant").
    void appendMessage(const QString &html, bool fromUser = false);
    // --- Стриминг ответа агента ---
    // Начать пузырь ответа агента (возвращает «ручку» для дельт).
    void beginStreamingMessage();
    // Дописать текст к текущему пузырю (приходит фрагментами).
    void appendStreamDelta(const QString &delta);
    // Завершить пузырь: зафиксировать историю/токены, снять «busy».
    void finishStreamingMessage(const QString &errorText = QString());
    // Есть ли активный стриминг.
    bool isStreaming() const { return this->m_streaming; }

    // --- Воспроизведение истории сессии (session/load) ---
    void beginReplay();
    void replayMessage(const QString &text, bool fromUser);
    void endReplay();
    bool isReplaying() const { return this->m_replay; }

    // Состояние «идёт генерация»: блокирует ввод, показывает Cancel вместо Send.
    void setBusy(bool busy);

    // --- Вложения (контекст) ---
    // Добавляет вложение: чип + запись в модель.
    bool addAttachment(const AiAttachment &a);
    // Текущий список вложений (для передачи модели вместе с промптом).
    const QList<AiAttachment> &attachments() const { return this->m_attachments; }
    // Число вложений.
    int attachmentCount() const { return this->m_attachments.size(); }
    // Удалить все вложения и чипы.
    void clearAttachments();
    // Установить состояние «есть ли выделение в редакторе» (для пункта меню).
    void setEditorSelectionAvailable(bool hasSelection);
    // Установить состояние «есть ли живой редактор» (для пункта меню).
    void setEditorAvailable(bool hasEditor);
    // Установить корень проекта (для «Files in Project…»).
    void setProjectRoot(const QString &root);

    // Лимит контекста (токенов) из настроек — используется для обрезки файлов.
    void setContextTokenLimit(int tokens);

    // Пересчёт занятых токенов: история + вложения + текст в поле ввода.
    // Обновляет прогрессбар, подпись и цветовое состояние.
    void refreshTokenMeter();
    // Занятые / предельные токены на текущий момент.
    int usedTokens() const { return this->m_usedTokens; }
    int contextTokenLimit() const { return this->m_contextTokenLimit; }
    // Достигнут ли предел (>= 95% лимита).
    bool isContextOverflow() const;

    // Быстрые команды для меню «/» (из окна настроек ИИ).
    void setQuickCommands(const QList<AiQuickCommand> &cmds);

    // --- Настройки ИИ (страница «Контекст» / «Генерация») ---
    // Прокручивать историю к новым сообщениям (autoScroll).
    void setAutoScroll(bool enabled);
    // Enter отправляет сообщение; Shift+Enter — перенос строки.
    void setSendOnEnter(bool enabled);
    // Сколько строк файла вставлять как контекст (maxFileLines).
    void setMaxFileLines(int lines);
    // Подставить системный промпт в начало поля ввода (если оно пустое).
    void setSystemPrompt(const QString &prompt);
    // Разрешить «Current file»/«Selection» в меню вложений (attachSelection).
    void setAttachSelectionEnabled(bool enabled);
    // Температура и таймаут — отображаются в подсказке метки модели.
    void setGenerationHints(double temperature, int timeoutSec);

    // --- Этапы старта чата ---
    // Переключить внутреннюю страницу (0..3, см. Stage).
    void setStage(Stage stage);
    Stage stage() const { return this->m_stage; }

    // Наполнить экран «Choose AI Agent» готовыми агентами.
    // Наполнить список агентов (экран «Choose AI Agent») и комбобоксы.
    void setAgents(const QList<AiProviderEntry> &agents, const QString &activeId);

    // --- Экран приветствия нового чата ---
    // Показать приветствие (после создания новой сессии/нового чата) и
    // подставить имя модели в подзаголовок.
    void showWelcome();
    // Новая сессия создана: приветствие → обычный чат.
    void dismissWelcomeIfShown();

    // Открытие панели чата «с нуля»: чистая история, приветствие и пустое
    // поле ввода. Каждое новое открытие режима ИИ начинается со стартового
    // экрана, а не с последней сессии (её можно вернуть из «недавних»).
    void resetForNewOpen();

    // Отображаемое имя агента в шапке (кнопка-«пилюля»).
    void setAgentLabel(const QString &label);

    // --- Экран подключения ---
    // Показать «Connecting to <label>» и очистить лог.
    void beginConnecting(const QString &agentLabel);
    // Строка в «Server Output».
    void appendConnectingLog(const QString &line);
    // Завершить подключение (успех/ошибка) — спиннер и Cancel отключаются.
    void endConnecting(const QString &statusText = QString());

    // --- Сессии ---
    // Наполнить страницу сессий. Проект (cwd) берётся из setProjectRoot().
    void setSessions(const QList<AiSessionInfo> &sessions);
    // Каталог «Startup Project» на странице сессий.
    void setSessionsProjectRoot(const QString &root);

    // Шапка: «+ Add Chat» — начать новый чат; «✕» — закрыть режим.
signals:
    void newChatRequested();
    void closeRequested();
    // Остальные сигналы чата.
    void sendRequested(const QString &text);
    void buildRequested();
    void settingsRequested();
    void modelChanged(const QString &model);
    void cancelRequested();

    // Кнопка Plan/Build в панели ввода (mode = "plan" | "build").
    void agentModeChanged(const QString &modeKey);
    // Выбор недавней сессии из комбобокса в шапке.
    void recentSessionSelected(const QString &sessionId);
    // Шапка: выбран другой провайдер/агент в комбобоксе (id агента).
    void providerSelected(const QString &agentId);

    // Выбран агент на экране «Choose AI Agent».
    void agentSelected(const QString &agentId);
    // «+ Add Agent» — открыть диалог настроек на странице провайдеров.
    void addAgentRequested();
    // «⚙ Manage Agents…».
    void manageAgentsRequested();

    // «⧉» — показать все сессии (страница 2).
    void sessionsRequested();

    // --- Сессии ---
    void sessionActivated(const QString &sessionId);
    void sessionDeleteRequested(const QString &sessionId);
    void newSessionRequested(const QString &cwd);
    void newSessionInDirectoryRequested();

    // Запрос контекста редактора: wantSelection=true — только выделение.
    void editorContextRequested(bool wantSelection);
    // Запрос обновления состояния редактора перед открытием меню вложений
    // (IDE синхронно выставит setEditorAvailable/setEditorSelectionAvailable/setProjectRoot).
    void attachMenuAboutToOpen();

private slots:
    void onSendClicked();

private:
    void buildHeader();
    void buildHistory();
    void buildInputBar();
    void refreshAttachmentsVisibility();

    // --- Вёрстка сообщений на QTextTable ---
    QTextTable *insertMessageBubble(bool fromUser);
    QTextCursor bubbleBodyCursor(QTextTable *bubble);

    // --- Этапы старта ---
    void buildStageStack();          // внутренний QStackedWidget + все страницы
    void buildChatCard();            // история + вложения + ввод в одной рамке
    QWidget *buildAgentPickerPage(); // 0: «Choose AI Agent»
    QWidget *buildWelcomePage(QWidget *parent);  // 4: приветствие нового чата
    void rebuildAgentList();         // перерисовать список агентов
    // «+ Add Chat»: история/вложения сбрасываются, этап → выбор агента.
    void startNewChat();
    void refreshHeaderChrome();      // видимость шапки/ввода по текущему этапу
    // Кнопка режима: перерисовать подпись/цвет под m_agentMode.
    void refreshAgentModeControl();
    // Модель: комбобокс или надпись (локальный агент).
    void refreshModelControl();
    // Обработать клик по ссылке в истории (кнопки «Копировать»).
    void onHistoryAnchorClicked(const QUrl &url);
    // Добавить к текущему пузырю ответа кнопку «Копировать» (если включено).
    void appendCopyLink();

    // Меню вложений.
    void showAttachMenu();    void commitAttachment(const AiAttachment &a);
    void removeAttachmentAt(int index);

    // Обработчики пунктов меню.
    void attachLocalFiles();
    void attachRemoteFile();
    void attachText();
    void attachCurrentEditor();
    void attachSelection();
    void attachProjectFile();

    // Чтение локального файла с лимитами (строки контекста).
    bool readLocalFile(const QString &path, QString *out, bool *truncated) const;

    // Меню быстрых команд (кнопка «/»).
    void showCommandMenu();
    void insertCommand(const QString &name, const QString &prompt);

    // --- Учёт токенов ---
    // Грубая оценка токенов (≈4 символа/токен, как у большинства BPE).
    static int estimateTokens(const QString &text);
    // Прокрутка вниз, если включён autoScroll (или force — всегда).
    void scrollHistoryToBottom(bool force = false);
    // Подсказка модели: температура/таймаут/системный промпт.
    void applyModelTooltip();
    // Пункт комбобокса модели: короткая подпись + полный id в данных.
    void addModelItem(const QString &model);
    // Сумма токенов по истории сообщений (plain-текст).
    int historyTokens() const;
    // Сумма токенов по вложениям.
    int attachmentTokens() const;
    // Показать карточку-предупреждение в истории (например, о превышении).
public:
    void appendSystemNotice(const QString &html, const char *accentColor);
private:
    // Проверка перед отправкой: true — можно отправлять.
    bool checkContextBeforeSend();
    // Обновить визуальное состояние прогрессбара (цвет по заполненности).
    void updateTokenMeterStyle();

    // Ответ от IDE на editorContextRequested().
public:
    // Вызывается IDE: отдаёт путь, полный текст и выделение.
    void deliverEditorContext(const QString &path, const QString &fullText,
                              const QString &selection, bool wantSelection);

private:
    QWidget      *m_headerContainer = nullptr;   // ① шапка
    QWidget      *m_inputBottomBar = nullptr;     // ④ поле ввода + кнопки
    QStackedWidget *m_stages = nullptr;           // этапы старта (0..3)
    Stage         m_stage = Stage::AgentPicker;

    // --- Экран 1: «Connecting to …» ---
    AiConnectingPage *m_connectingPage = nullptr;

    // --- Экран 2: список сессий ---
    AiSessionsPage *m_sessionsPage = nullptr;

    // --- Экран 0: «Choose AI Agent» ---
    QList<AiProviderEntry> m_agents;
    QString         m_activeAgentId;
    QVBoxLayout    *m_agentListLayout = nullptr;
    QLabel         *m_agentEmptyLabel = nullptr;

    // --- Приветствие нового чата (внутри страницы чата, вместо истории) ---
    QWidget        *m_welcomePage = nullptr;

    // Карточка чата: хост с отступами + блок «история/вложения/ввод» в рамке.
    QWidget        *m_chatHost = nullptr;
    QWidget        *m_chatCard = nullptr;

    QComboBox    *m_providerCombo = nullptr;   // шапка: активный агент
    QComboBox    *m_modelCombo = nullptr;      // панель ввода: модель по умолчанию
    QLabel       *m_modelLabel = nullptr;      // панель ввода: модель локального агента
    bool          m_modelIsLocal = false;      // локальная модель: модель — надпись
    QComboBox    *m_sessionCombo = nullptr;    // шапка: недавние сессии агента
    QString       m_sessionId;                 // выбранная сессия (для комбобокса)
    QComboBox    *m_modeCombo     = nullptr;   // панель ввода: режим Plan/Build
    QLabel       *m_modeLabel     = nullptr;   // панель ввода: «Plan» для локальной
    bool          m_modeAvailable = true;      // доступен ли переключатель режима
    AiAgentMode::Mode m_agentMode = AiAgentMode::Build;
    QToolButton  *m_btnAddChat    = nullptr;   // + Add Chat (всегда)
    QToolButton  *m_btnClose      = nullptr;   // ✕ закрыть режим (всегда)
    QToolButton  *m_btnOpen = nullptr;

    QTextBrowser *m_history = nullptr;         // история сообщений (markdown-HTML)
    QWidget      *m_attachmentsWidget = nullptr;
    QHBoxLayout  *m_attachmentsLayout = nullptr;
    QList<AiAttachment> m_attachments;          // модель вложений

    QPlainTextEdit *m_input = nullptr;
    QProgressBar   *m_tokensBar = nullptr;
    QLabel         *m_tokensLabel = nullptr;
    QPushButton    *m_btnSend = nullptr;
    QToolButton    *m_btnBuild = nullptr;
    QToolButton    *m_btnAttach = nullptr;
    QToolButton    *m_btnCommands = nullptr;
    QToolButton    *m_btnSettings = nullptr;

    QList<AiQuickCommand> m_commands;   // из настроек ИИ

    bool m_copyReplies = true;          // кнопка «Копировать» у ответов
    int  m_copySeq = 0;                 // id для ссылок copy:<n> → текст ответа
    QHash<int, QString> m_copyTexts;    // сохранённые тексты ответов агента

    bool    m_busy = false;
    // Активный стриминг ответа: позиция вставки и накопленный текст.
    // Режим воспроизведения истории (session/load): не стрим, не считаем токены.
    bool          m_replay = false;
    QString       m_replayRole;
    QTextTable   *m_replayTable = nullptr;   // текущий пузырь при воспроизведении
    QTextTable   *m_lastBubble = nullptr;    // последний вставленный пузырь
    bool          m_streaming = false;
    bool          m_streamStarted = false;
    QString       m_streamText;
    QTextCursor   m_streamCursor;
    QTextTable   *m_streamTable = nullptr;   // пузырь текущего ответа

    // --- Вёрстка сообщений ---
    // QTextDocument игнорирует CSS margin/border-radius и структуру div, а
    // background абзаца «протекает» на все следующие. Поэтому пузырь — это
    // QTextTable 1x1 с настройками ячейки; выравнивание — через таблицу-обёртку
    // шириной 100% с align right/left.
    bool    m_editorAvailable = false;
    bool    m_selectionAvailable = false;
    QString m_projectRoot;
    int     m_contextTokenLimit = 32768;
    int     m_usedTokens = 0;           // текущая занятость контекста
    int     m_historyTokensUsed = 0;    // токены истории диалога
    // Точный usage из транспорта (ACP usage/ollama eval_count). Пока он
    // свежее истории — показываем его; после «Стоп»/реплея сбрасывается.
    int     m_transportUsedTokens = -1;

    // --- Настройки ИИ (AiSettings) ---
    bool    m_autoScroll       = true;
    bool    m_sendOnEnter      = true;
    int     m_maxFileLines     = 500;
    bool    m_attachSelection  = true;
    double  m_temperature      = 0.2;
    int     m_timeoutSec       = 0;
    QString m_systemPrompt;

public:
    // Enter/Shift+Enter в поле ввода — по настройке sendOnEnter.
    bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif // AICHATWIDGET_H
