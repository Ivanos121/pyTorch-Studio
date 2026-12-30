#ifndef AICHATCONTROLLER_H
#define AICHATCONTROLLER_H

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QString>
#include <QStringList>
#include <QJsonArray>
#include <QJsonObject>

#include <functional>

#include "aisettings.h"

class AcpTransport;
class OllamaTransport;
class OpenAiTransport;
class AiChatWidget;
struct AiSessionInfo;

// ---------------------------------------------------------------------------
//  AiChatController — «мозг» ИИ-чата, не привязанный к UI.
//
//  Живёт в Neuro_programm и НЕ удаляется вместе с виджетом чата, поэтому
//  выбранный агент и история сессии переживают закрытие режима
//  «3. ИИ-Ассистент».
//
//  Ответственность:
//    • выбор агента → подготовка транспорта (ACP для opencode);
//    • подключение (initialize) со статусом в «Server Output»;
//    • создание/выбор сессии (после этапа 4);
//    • отправка промпта и стрим ответа (после этапа 5).
//
//  UI он не создаёт: виджет подключается через attachWidget().
// ---------------------------------------------------------------------------
class AiChatController : public QObject {
    Q_OBJECT

public:
    explicit AiChatController(QObject *parent = nullptr);
    ~AiChatController() override;

    // Привязать/отвязать виджет (при закрытии режима II-Ассистент).
    void attachWidget(AiChatWidget *widget);
    void detachWidget();

    // Перечитать настройки с диска и отдать список агентов в виджет.
    void reloadSettings();
    // Применить настройки из диалога (уже сохранёны в файл) без перехода
    // через агента: обновляет лимит контекста, команды, правили ввода и пр.
    void applySettings(const AiSettings &settings, bool rebuildAgentPicker);
    // Выбрать агента по id (сохраняется в ai_settings.json).
    bool selectAgent(const QString &agentId);
    // Текущий агент (nullptr — не выбран).
    const AiProviderEntry *currentAgent() const { return this->m_agent; }
    QString currentSessionId() const { return this->m_sessionId; }

    // --- Модель (комбобокс в панели ввода) ---
    // Выбрать модель для активного агента: запоминается в настройках
    // (lastUsedModel) и применяется к открытой сессии (session/set_config_option).
    void selectModel(const QString &model);
    // Текущая модель агента (lastUsedModel/defaultModel).
    QString currentModel() const;

    // --- Генерация кода по Ctrl+J ---
    // Разовый запрос к активному агенту: отправляет промпт и по завершении
    // отдаёт результат в codeBlockReady() (сырой текст модели, без стрима
    // в чат). Стрим чанков приходит в codeBlockProgress(delta, tokens).
    //
    // Выбор транспорта: внешний API пробуется первым (есть ключ + /models
    // ответил за 15 с) → иначе локальная Ollama → иначе отказ в попапе.
    // Возвращает true, если запрос ПРИНЯТ к работе (ответ придёт сигналом).
    bool generateCodeBlock(const QString &prompt, const QString &codeContext);
    void cancelCodeBlock();
    // Итог загрузки локальной модели (просила IDE через localModelNeeded).
    void onLocalModelLoaded(bool ok, const QString &err);
    // Модель, которую нужно поднять в памяти для Ctrl+J ("" — не требуется).
    QString pendingLocalModel() const { return this->m_pendingLocalModel; }
    // Пользователь закрыл попап — забываем отложенный запрос.
    void dropPendingCodeBlock();

    // --- Режим агента (кнопка Plan/Build) ---
    // Установить режим: сохраняется в настройках. В Plan разрешения на запись
    // (write/edit/patch) отклоняются автоматически — агент только читает.
    void setAgentMode(AiAgentMode::Mode mode);
    AiAgentMode::Mode agentMode() const { return AiAgentMode::Mode(this->m_settings.agentMode); }
    // Доступен ли переключатель Plan/Build для текущего агента (у Ollama — нет).
    bool modeToggleAvailable() const;
    // Включено ли авто-подтверждение разрешений на запись.
    bool autoApproveWritesEnabled() const { return this->m_settings.autoApproveWrites; }

    // --- Недавние сессии (комбобокс в шапке) ---
    // Запросить актуальный список сессий у агента (обновит комбобокс после ответа).
    void refreshRecentSessions();

    // Корень проекта (передаётся как cwd агенту).
    void setProjectRoot(const QString &root) { this->m_projectRoot = root; }
    QString projectRoot() const { return this->m_projectRoot; }

    // --- Источники контекста из IDE (см. поля внизу) ---
    // Диагностики активного файла: одна строка на диагностику.
    void setDiagnosticsProvider(std::function<QStringList()> fn) {
        this->m_diagnosticsProvider = std::move(fn);
    }
    // Хвост лога IDE (уже обрезан по строкам/размеру).
    void setLogProvider(std::function<QString()> fn) {
        this->m_logProvider = std::move(fn);
    }
    // Путь открытого файла — для заголовка блока диагностик.
    void setOpenFilePathProvider(std::function<QString()> fn) {
        this->m_openFilePathProvider = std::move(fn);
    }

    // Немедленно остановить транспорт (при закрытии режима / выходе).
    void shutdown();

    // Запросить список сессий у транспорта (для экрана «Sessions»).
    void requestSessions();
    // Создать новую сессию в указанном каталоге.
    void createSessionIn(const QString &cwd);
    // Открыть существующую сессию по id.
    void openSession(const QString &sessionId);
    // Удалить сессию (session/delete). Если удалялась открытая — панель
    // возвращается к экрану сессий; список обновляется по ответу агента.
    void deleteSession(const QString &sessionId);
    // Открыта ли сессия и жив ли транспорт под неё.
    bool isSessionOpen() const;
    // После переоткрытия режима: вернуть виджет в текущую сессию и, если
    // транспорт уже не работает, поднять его заново (история перезагрузится).
    void restoreAfterAttach();
    // Каждое новое открытие панели чата начинается с самого начала:
    // «Choose AI Agent» → подключение → список сессий → чат. Активная сессия
    // отпускается (в архиве она остаётся), транспорт останавливается, виджет
    // ставится на экран выбора агента; выбор агента запускает подключение.
    bool resetForNewOpen();

    // --- Диалог с агентом ---
    // Отправить промпт в текущую сессию (создаст её, если не было).
    void sendPrompt(const QString &text);
    // Прервать текущую генерацию (session/cancel).
    void cancelPrompt();
    // «+ Add Chat»: забыть текущую сессию (следующий промпт создаст новую).
    // Транспорт и агент остаются — подключение не передёргиваем.
    void startNewChat();
    // Повторить последний промпт (кнопка «Build»).
    void retryLastPrompt();

signals:
    // Однострочный статус для «Server Output».
    void logLineEmitted(const QString &line);
    // Подключение завершено: успех/ошибка.
    void connectionFinished(bool ok, const QString &message);
    // Агент изменил файлы на диске (авто-подтверждение записи в Build).
    // IDE перезагружает открытые буферы и показывает уведомление.
    void filesWrittenByAgent(const QStringList &paths);

    // --- Ctrl+J: разовая генерация фрагмента кода ---
    // Чанк ответа: delta — приращение текста, totalChars — сколько всего
    // символов получено (для оценки прогресса в попапе).
    void codeBlockProgress(const QString &delta, int totalChars);
    // Готовый ответ модели (сырой текст, ещё без очистки markdown).
    void codeBlockReady(const QString &code);
    // Генерация не началась или прервалась: msg — причина для пользователя.
    void codeBlockFailed(const QString &msg);
    // Сообщение для строки статуса попапа (0..4 — тон MessageKind).
    void promptMessage(const QString &msg, int kind);
    // Внешний API недоступен, а модель можно поднять локально.
    void localModelNeeded(const QString &modelName);

private slots:
    void onTransportReady();
    void onTransportLog(const QString &line);
    void onTransportError(const QString &message);
    void onTransportStopped(int exitCode, const QString &reason);
    void onOllamaReady();
    void onOpenAiReady();
    void onSessionsListed(const QJsonArray &sessions);
    void onSessionCreated(const QString &sessionId, const QJsonArray &configOptions);
    void onSessionLoaded(const QString &sessionId, const QJsonArray &configOptions);
    void onSessionDeleted(const QString &sessionId);
    void onConfigOptionsUpdated(const QString &sessionId, const QJsonArray &configOptions);
    void onPromptUpdate(const QString &sessionId, const QJsonObject &update);
    void onPromptFinished(const QString &sessionId, const QString &stopReason,
                          const QJsonObject &usage);
    // Агент просит разрешение — показываем модальный диалог.
    void onPermissionRequested(const QJsonObject &params);
    // Сторожевой таймаут сессии: session/new | session/load не ответили.
    void onSessionTimeout();

private:
    void startConnecting();
    // Транспорт этого агента жив и готов принимать запросы.
    bool agentConnectedFor(const QString &agentId) const;
    // Завести сторожевой таймаут на ожидание сессии (снимает «вечный Connecting»).
    void armSessionWatchdog();
    void disarmSessionWatchdog();
    void pushAgentsToWidget();
    // Все настройки ИИ (агент, контекст, генерация, команды) → виджет.
    void pushSettingsToWidget();
    // Текстовые блоки контекста из вложений виджета (файлы, выделение, текст).
    QJsonArray buildContextBlocks(const QString &userText) const;
    // Разбор configOptions: id опции модели (category == "model") и её значение.
    // Возвращает id config-опции ("model"), пустой — если опции нет.
    static QString modelConfigId(const QJsonArray &configOptions,
                                 QString *currentValue = nullptr);
    // Сохранить сессию как последнюю для активного агента и обновить шапку.
    void rememberCurrentSession(const QString &sessionId);
    // Комбобокс «недавние сессии» в шапке (запомненные → session/list).
    void pushRecentSessions();
    // Разрешение на запись разрешено текущим режимом (Build).
    bool writeAllowed() const;
    // Все пути из toolCall.locations[] лежат внутри открытого проекта.
    bool pathsInsideProject(const QJsonArray &locations) const;
    // id опции «разрешить» из options[] запроса разрешения (пусто — нет).
    static QString allowOptionId(const QJsonArray &options);
    void log(const QString &line);

    AiSettings     m_settings;
    AiProviderEntry *m_agent = nullptr;    // живёт внутри m_settings.agents

    // Транспорт под текущего агента: OpenCode (ACP), локальный Ollama
    // (/api/chat) и внешний OpenAI-совместимый API (/chat/completions).
    AcpTransport  *m_acp = nullptr;
    // Локальный Ollama (/api/chat, HTTP). Живёт параллельно с m_acp —
    // активен только транспорт, соответствующий kind текущего агента.
    OllamaTransport *m_ollama = nullptr;
    // Внешний OpenAI-совместимый провайдер (RouterAI и т.п.).
    OpenAiTransport *m_openai = nullptr;
    // История диалога для Ollama: у HTTP нет сессий, поэтому контекст
    // держим сами (роль + текст), и передаём последние N сообщений.
    QJsonArray m_ollamaHistory;
    // Последний накопленный ответ Ollama (для записи в историю диалога).
    QString m_ollamaLastReply;
    void trimOllamaHistory();

    QString m_projectRoot;
    QString m_sessionId;
    // Сторожевой таймаут session/new | session/load (см. armSessionWatchdog()).
    QPointer<QTimer> m_sessionWatchdog;
    // Список сессий запрошен до initialize — повторить после подключения.
    bool m_sessionsPendingAfterConnect = false;
    AiChatWidget *m_widget = nullptr;
    bool m_connecting = false;
    // Промпт, ожидающий создания сессии (sendPrompt до session/new).
    QString m_pendingPrompt;
    // Промпт принят, ответ ещё не закончился (нужно для «Стоп»).
    bool m_promptInFlight = false;
    // Параметры последнего ответа для токен-метра.
    int  m_lastInputTokens  = 0;    int  m_lastOutputTokens = 0;

    // --- Ctrl+J: разовая генерация вне чата ---
    // true — текущий промпт отправлен для попапа промпта, а не из чата.
    // Тогда чанки/итог уходят в codeBlockProgress/codeBlockReady, а не в виджет.
    bool    m_codeBlockInFlight = false;
    QString m_codeBlockReply;
    // Отложенный запрос Ctrl+J, ждущий загрузки локальной модели.
    QString m_codePendingPrompt;
    QString m_codePendingContext;
    QString m_pendingLocalModel;     // имя модели, которую надо загрузить
    // Кеш проверки внешнего API: когда проверяли и жив ли он.
    qint64  m_remoteProbeAtMs = 0;
    bool    m_remoteProbeOk = false;
    // Проверить внешний API (ключ + /models, таймаут 15 с) → callback(ok, err).
    void probeRemoteApi(std::function<void(bool, const QString &)> callback);
    // Внешний HTTP-агент для Ctrl+J (см. реализацию).
    const AiProviderEntry *remoteAgentFor() const;
    // "routerai/deepseek/x" → "deepseek/x" (OpenCode-нотация → id провайдера).
    QString stripOpencodeProviderPrefix(const QString &model,
                                        const AiProviderEntry *agent) const;
    // Отправить сохранённый промпт через конкретный транспорт.
    bool dispatchCodeBlock(bool remote);

    // Контекст из вложений ждёт создания сессии (sendPrompt до session/new).
    QJsonArray m_pendingContext;
    // Последний отправленный промпт + контекст (для «Build» / повтора).
    QString m_lastPrompt;
    QJsonArray m_lastPromptCtx;

    // Последний ответ session/list (для комбобокса «недавние сессии»).
    QList<AiSessionInfo> m_sessions;
    // id config-опции модели в текущей сессии (из configOptions).
    QString m_modelConfigId = QStringLiteral("model");

    // --- Сбор диагностик и логов (настройки sendDiagnostics / readLog) ---
    // Источники задаются IDE: контроллер не знает про LSP и файлы логов.
    //   diagnosticsProvider — вернуть строки диагностик активного файла;
    //   logProvider         — вернуть хвост лога IDE;
    //   openFilePathProvider— путь открытого файла (для заголовка диагностик).
    // Когда источник не задан — блок просто не добавляется.
    std::function<QStringList()> m_diagnosticsProvider;
    std::function<QString()>     m_logProvider;
    std::function<QString()>     m_openFilePathProvider;
};

#endif // AICHATCONTROLLER_H
