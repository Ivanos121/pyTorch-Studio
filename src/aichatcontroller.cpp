#include "aichatcontroller.h"
#include "acptransport.h"
#include "ollamatransport.h"
#include "openaitransport.h"
#include "aichatwidget.h"
#include "aisessionspage.h"
#include "aipermissiondialog.h"

#include <QDateTime>
#include <QTimeZone>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QDebug>
#include <QTimer>
#include <memory>
#include <algorithm>

AiChatController::AiChatController(QObject *parent)
    : QObject(parent)
{
}

AiChatController::~AiChatController()
{
    this->shutdown();
}

void AiChatController::attachWidget(AiChatWidget *widget)
{
    this->m_widget = widget;
    if (!this->m_widget) return;

    this->m_widget->setAgents(this->m_settings.agents, this->m_settings.activeAgentId);
    this->pushSettingsToWidget();
}

// Все настройки «Контекст»/«Генерация»/«Команды» → виджет. Вызывается и при
// привязке виджета, и после правки настроек в диалоге.
void AiChatController::pushSettingsToWidget()
{
    if (!this->m_widget) return;

    if (this->m_agent) {
        this->m_widget->setAgentLabel(this->m_agent->label);
        this->m_widget->setModelList(this->m_agent->models, this->m_agent->effectiveModel());
        // Лимит контекста берём у агента: у RouterAI это 200k, у локальной
        // Ollama — 131k, так что единый дефолт 32k из виджета неверен.
        this->m_widget->setTokenUsage(0, this->m_agent->contextTokens);
        // Недавние сесии этого агента — комбобокс в шапке.
        this->pushRecentSessions();
        this->m_widget->setCurrentSessionId(this->m_sessionId);
    }

    // Режим Plan/Build — кнопка слева от комбобокса моделей.
    // У локальной Ollama (нет ACP) режим жёстко Plan, кнопка заблокирована.
    const bool toggleOk = this->modeToggleAvailable();
    if (!toggleOk)
        this->m_settings.agentMode = AiAgentMode::Plan;
    // S2: сначала доступность, потом режим — иначе setModeAvailable()
    // перезапишет восстановленный режим на Plan.
    this->m_widget->setModeAvailable(toggleOk);
    this->m_widget->setAgentMode(AiAgentMode::Mode(this->m_settings.agentMode));
    this->m_widget->setCopyRepliesEnabled(this->m_settings.copyAssistantReplies);

    this->m_widget->setQuickCommands(this->m_settings.commands);
    this->m_widget->setAutoScroll(this->m_settings.autoScroll);
    this->m_widget->setSendOnEnter(this->m_settings.sendOnEnter);
    this->m_widget->setMaxFileLines(this->m_settings.maxFileLines);
    this->m_widget->setAttachSelectionEnabled(this->m_settings.attachSelection);
    this->m_widget->setSystemPrompt(this->m_settings.systemPrompt);

    // Таймаут зависит от типа агента: локальная модель может думать минутами.
    // Таймаут ожидания: у локальной модели нет ничего общего с сетью, у
    // внешнего API — обычный remoteTimeout, у ACP-агента — тоже remote.
    const bool local = (this->m_agent && this->m_agent->kind == QLatin1String("ollama"));
    this->m_widget->setGenerationHints(
        this->m_settings.temperature,
        local ? this->m_settings.localTimeout : this->m_settings.remoteTimeout);
}

void AiChatController::detachWidget()
{
    this->m_widget = nullptr;
}

// ---------------------------------------------------------------------------
//  Настройки
// ---------------------------------------------------------------------------
void AiChatController::reloadSettings()
{
    this->m_settings.load();
    this->m_settings.ensureAgentsMigrated();
    this->m_agent = this->m_settings.agentById(this->m_settings.activeAgentId);
    this->pushAgentsToWidget();
}

void AiChatController::applySettings(const AiSettings &settings, bool rebuildAgentPicker)
{
    const QString prevAgentId = this->m_settings.activeAgentId;
    this->m_settings = settings;
    this->m_agent = this->m_settings.agentById(this->m_settings.activeAgentId);

    if (rebuildAgentPicker && this->m_widget)
        this->m_widget->setAgents(this->m_settings.agents, this->m_settings.activeAgentId);

    this->pushSettingsToWidget();

    // Транспорт Ollama уже подключён: параметры генерации применяем сразу
    // (со следующего промпта), не дожидаясь переподключения.
    if (this->m_ollama) {
        this->m_ollama->setNumCtx(this->m_settings.maxTokens);
        this->m_ollama->setIdleTimeout(qMax(0, this->m_settings.localTimeout) * 1000);
    }
    // Внешний API: обновляем ключ/таймаут без переподключения.
    if (this->m_openai) {
        this->m_openai->setApiKey(AiSecrets::effectiveRemoteKey());
        this->m_openai->setIdleTimeout(qMax(15, this->m_settings.localTimeout) * 1000);
    }

    // Смена активного агента из диалога = переподключение к нему.
    if (rebuildAgentPicker && !this->m_settings.activeAgentId.isEmpty()
        && this->m_settings.activeAgentId != prevAgentId) {
        this->selectAgent(this->m_settings.activeAgentId);
    }
}

void AiChatController::pushAgentsToWidget()
{
    this->pushSettingsToWidget();
}

bool AiChatController::selectAgent(const QString &agentId)
{
    // Тот же агент и транспорт жив: это не смена агента, а повторное
    // подтверждение выбора. Настройки не перечитываем и initialize не
    // повторяем — только возвращаемся к работе (иначе «+ Add Chat» с
    // последующим кликом по агенту надолго вешал панель в «Connecting…»).
    if (this->m_agent && this->m_agent->id == agentId && this->agentConnectedFor(agentId)) {
        this->log(QStringLiteral("· Агент уже выбран: %1").arg(this->m_agent->label));
        if (this->m_widget) {
            this->pushSettingsToWidget();
            this->m_widget->setStage(AiChatWidget::Stage::Sessions);
        }
        return true;
    }

    // Явный выбор агента = новый чат: предыдущая сессия больше не актуальна.
    this->m_sessionId.clear();
    this->m_settings.load();
    this->m_settings.ensureAgentsMigrated();

    AiProviderEntry *agent = this->m_settings.agentById(agentId);
    if (!agent) {
        this->log(QStringLiteral("✗ Агент «%1» не найден").arg(agentId));
        return false;
    }

    this->m_settings.activeAgentId = agentId;
    this->m_settings.save();
    this->m_agent = agent;

    this->log(QStringLiteral("→ Выбран агент: %1").arg(agent->label));
    // Кнопка Plan/Build доступна только там, где есть ACP (не Ollama):
    // у локальной модели правок файлов нет — режим жёстко Plan.
    const bool toggleOk = (agent->kind != QLatin1String("ollama"));
    if (!toggleOk && this->m_settings.agentMode != AiAgentMode::Plan) {
        this->m_settings.agentMode = AiAgentMode::Plan;   // Ollama = только Plan
    }
    if (this->m_widget) {
        // Порядок важен: доступность → режим (см. setModeAvailable()).
        this->m_widget->setModeAvailable(toggleOk);
        this->m_widget->setAgentMode(AiAgentMode::Mode(this->m_settings.agentMode));
        this->m_widget->setCopyRepliesEnabled(this->m_settings.copyAssistantReplies);
    }
    this->startConnecting();
    return true;
}

// ---------------------------------------------------------------------------
//  Модель, режим агента, недавние сессии
// ---------------------------------------------------------------------------
QString AiChatController::currentModel() const
{
    return this->m_agent ? this->m_agent->effectiveModel() : QString();
}

void AiChatController::selectModel(const QString &model)
{
    if (model.isEmpty() || !this->m_agent) return;
    if (this->m_agent->lastUsedModel == model) return;

    const QString agentId = this->m_agent->id;
    this->m_agent->lastUsedModel = model;
    this->m_settings.save();
    this->log(QStringLiteral("→ Модель агента «%1»: %2")
                  .arg(this->m_agent->label, model));

    // Открытая сессия продолжает работать со старой моделью, пока ей явно
    // не передать новую опцию через session/set_config_option.
    if (this->m_acp && this->m_acp->isRunning() && !this->m_sessionId.isEmpty()) {
        QString configId = this->m_modelConfigId;
        if (configId.isEmpty()) configId = QStringLiteral("model");
        this->m_acp->setConfigOption(this->m_sessionId, configId, model);
    }

    // Агент мог смениться за время вызова — подписи берём у актуального.
    if (this->m_agent && this->m_agent->id == agentId && this->m_widget)
        this->m_widget->setModelLabel(model);
}

void AiChatController::setAgentMode(AiAgentMode::Mode mode)
{
    this->m_settings.agentMode = mode;
    this->m_settings.save();
    if (this->m_widget) this->m_widget->setAgentMode(mode);
    this->log(QStringLiteral("→ Режим агента: %1").arg(AiAgentMode::label(mode)));
}

bool AiChatController::writeAllowed() const
{
    return AiAgentMode::Mode(this->m_settings.agentMode) != AiAgentMode::Plan;
}

// У Ollama нет ACP — править файлы нечем, поэтому режим жёстко Plan.
bool AiChatController::modeToggleAvailable() const
{
    return this->m_agent && this->m_agent->kind != QLatin1String("ollama");
}

// Проверяем, что каждый путь инструмента лежит внутри открытого проекта.
// Пустой projectRoot или пустой список путей = НЕ авто-одобряем (безопасно).
bool AiChatController::pathsInsideProject(const QJsonArray &locations) const
{
    if (this->m_projectRoot.isEmpty() || locations.isEmpty()) return false;

    const QString root = QDir(this->m_projectRoot).absolutePath();
    QString canonicalRoot = QFileInfo(root).canonicalFilePath();
    if (canonicalRoot.isEmpty()) canonicalRoot = root;

    for (const QJsonValue &v : locations) {
        const QString raw = v.toObject().value("path").toString();
        if (raw.isEmpty()) return false;

        // Файл может ещё не существовать (create) — тогда работаем с
        // абсолютным путём каталога, а не с canonical (он пуст).
        QString target = QFileInfo(raw).isAbsolute() ? raw
                                                     : QDir(root).absoluteFilePath(raw);
        QString canonicalTarget = QFileInfo(target).canonicalFilePath();
        if (canonicalTarget.isEmpty())
            canonicalTarget = QFileInfo(target).absolutePath();
        if (canonicalTarget.isEmpty()) return false;

        // Путь внутри проекта: равен корню или начинается с «корень/».
        if (canonicalTarget != canonicalRoot
            && !canonicalTarget.startsWith(canonicalRoot + QLatin1Char('/')))
            return false;
    }
    return true;
}

QString AiChatController::allowOptionId(const QJsonArray &options){
    // Предпочитаем «разрешить всегда», затем «один раз».
    QString allowAlways, allowOnce;
    for (const QJsonValue &v : options) {
        const QJsonObject o = v.toObject();
        const QString kind = o.value("kind").toString();
        const QString id   = o.value("optionId").toString();
        if (id.isEmpty()) continue;
        if (kind == QLatin1String("allow_always")) allowAlways = id;
        else if (kind == QLatin1String("allow_once")) allowOnce = id;
    }
    if (!allowAlways.isEmpty()) return allowAlways;
    return allowOnce;
}

// Первый элемент configOptions с category == "model" — это опция модели.
QString AiChatController::modelConfigId(const QJsonArray &configOptions,
                                        QString *currentValue)
{
    for (const QJsonValue &v : configOptions) {
        const QJsonObject o = v.toObject();
        if (o.value("category").toString() != QLatin1String("model")) continue;
        if (currentValue) *currentValue = o.value("currentValue").toString();
        const QString id = o.value("id").toString();
        return id.isEmpty() ? QStringLiteral("model") : id;
    }
    return QString();
}

void AiChatController::onConfigOptionsUpdated(const QString &sessionId,
                                              const QJsonArray &configOptions)
{
    QString current;
    const QString id = modelConfigId(configOptions, &current);
    if (id.isEmpty()) return;

    // Первое событие могло прийти с "session_model_update" — модель считаем
    // фактической и сохраняем её в настройках агента.
    if (!current.isEmpty() && this->m_agent && this->m_agent->lastUsedModel != current) {
        this->m_agent->lastUsedModel = current;
        this->m_settings.save();
        if (this->m_widget) this->m_widget->setModelLabel(current);
    }
    Q_UNUSED(sessionId);
}

// История Ollama не должна расти бесконечно: держим последние ~24 реплики
// (12 пар «вопрос/ответ»). Точный лимит по токенам недоступен без
// токенизатора модели — грубая граница безопаснее, чем обрезанный запрос.
void AiChatController::trimOllamaHistory()
{
    constexpr int kMaxMessages = 24;
    while (this->m_ollamaHistory.size() > kMaxMessages)
        this->m_ollamaHistory.removeFirst();
}

void AiChatController::rememberCurrentSession(const QString &sessionId)
{
    if (!this->m_agent || sessionId.isEmpty()) return;
    this->m_settings.rememberSession(this->m_agent->id, sessionId);
    this->m_settings.save();
    this->pushRecentSessions();
    if (this->m_widget) this->m_widget->setCurrentSessionId(sessionId);
}

// Разрешение записи: при Write/Execute это запрещено в режиме Plan.
static bool isWritePermission(const QJsonObject &tool)
{
    const QString kind  = tool.value("kind").toString().toLower();
    const QString title = tool.value("title").toString().toLower();
    const QString name  = tool.value("name").toString().toLower();
    // S1: execute/bash — тоже «запись» с точки зрения Plan: через shell агент
    // может править файлы, поэтому в Plan такие действия запрещены.
    if (kind == QLatin1String("edit") || kind == QLatin1String("write")
        || kind == QLatin1String("execute") || kind == QLatin1String("delete")
        || kind == QLatin1String("move"))
        return true;
    static const QStringList needles = {
        QStringLiteral("write"), QStringLiteral("edit"), QStringLiteral("patch"),
        QStringLiteral("apply"), QStringLiteral("replace"), QStringLiteral("create"),
        QStringLiteral("delete"), QStringLiteral("remove"), QStringLiteral("mkdir"),
        QStringLiteral("bash"), QStringLiteral("shell"), QStringLiteral("execute"),
        QStringLiteral("terminal"), QStringLiteral("command"), QStringLiteral("run")
    };
    for (const QString &n : needles)
        if (title.contains(n) || name.contains(n)) return true;
    return false;
}

// ---------------------------------------------------------------------------
//  Подключение
// ---------------------------------------------------------------------------
bool AiChatController::agentConnectedFor(const QString &agentId) const
{
    if (!this->m_agent || this->m_agent->id != agentId) return false;
    const QString kind = this->m_agent->kind;
    if (kind == QLatin1String("opencode"))
        return this->m_acp && this->m_acp->isReady();
    if (kind == QLatin1String("ollama"))
        return this->m_ollama && this->m_ollama->isRunning();
    if (kind == QLatin1String("openai-compatible"))
        return this->m_openai && this->m_openai->isRunning();
    return false;
}

void AiChatController::startConnecting()
{
    const QString label = this->m_agent ? this->m_agent->label : QStringLiteral("агент");

    // Транспорт уже поднят и прошёл initialize — подключение не нужно.
    // Раньше здесь всегда показывался экран «Connecting…», а start() у живого
    // процесса молчал ⇒ спиннер крутился вечно (см. «+ Add Chat»).
    if (this->m_agent && this->m_agent->kind == QLatin1String("opencode")
        && this->m_acp && this->m_acp->isReady()) {
        this->log(QStringLiteral("· Агент уже подключён"));
        this->onTransportReady();
        return;
    }

    this->m_connecting = true;

    if (this->m_widget) this->m_widget->beginConnecting(label);

    if (!this->m_agent) {
        this->m_connecting = false;
        emit this->connectionFinished(false, QStringLiteral("Агент не выбран"));
        return;
    }

    const QString kind = this->m_agent->kind;

    if (kind == QLatin1String("opencode")) {
        if (!this->m_acp) {
            this->m_acp = new AcpTransport(this);
            connect(this->m_acp, &AcpTransport::ready,
                    this, &AiChatController::onTransportReady);
            connect(this->m_acp, &AcpTransport::logLine,
                    this, &AiChatController::onTransportLog);
            connect(this->m_acp, &AcpTransport::errorOccurred,
                    this, &AiChatController::onTransportError);
            connect(this->m_acp, &AcpTransport::stopped,
                    this, &AiChatController::onTransportStopped);
            connect(this->m_acp, &AcpTransport::sessionsListed,
                    this, &AiChatController::onSessionsListed);
            connect(this->m_acp, &AcpTransport::sessionCreated,
                    this, &AiChatController::onSessionCreated);
            connect(this->m_acp, &AcpTransport::sessionLoaded,
                    this, &AiChatController::onSessionLoaded);
            connect(this->m_acp, &AcpTransport::sessionDeleted,
                    this, &AiChatController::onSessionDeleted);
            connect(this->m_acp, &AcpTransport::updateReceived,
                    this, &AiChatController::onPromptUpdate);
            connect(this->m_acp, &AcpTransport::promptFinished,
                    this, &AiChatController::onPromptFinished);
            connect(this->m_acp, &AcpTransport::permissionRequested,
                    this, &AiChatController::onPermissionRequested);
            connect(this->m_acp, &AcpTransport::configOptionsUpdated,
                    this, &AiChatController::onConfigOptionsUpdated);
        }
        // Проект может быть не открыт — тогда работаем из каталога приложения,
        // иначе opencode acp стартует без cwd и не может инициализироваться.
        QString cwd = this->m_projectRoot;
        if (cwd.isEmpty()) {
#ifdef PROJECT_SRC_DIR
            cwd = QString::fromUtf8(PROJECT_SRC_DIR);
#else
            cwd = QDir::currentPath();
#endif
        }
        this->m_acp->start(cwd);
        return;
    }

    // --- Локальный Ollama (HTTP /api/chat) ---
    if (kind == QLatin1String("ollama")) {
        if (!this->m_ollama) {
            this->m_ollama = new OllamaTransport(this);
            connect(this->m_ollama, &OllamaTransport::ready,
                    this, &AiChatController::onOllamaReady);
            connect(this->m_ollama, &OllamaTransport::logLine,
                    this, &AiChatController::onTransportLog);
            connect(this->m_ollama, &OllamaTransport::errorOccurred,
                    this, [this](const QString &msg) {
                this->log(QStringLiteral("✗ %1").arg(msg));
                if (this->m_connecting) {
                    this->m_connecting = false;
                    if (this->m_widget) {
                        this->m_widget->endConnecting(QStringLiteral("Ollama недоступен"));
                        this->m_widget->appendSystemNotice(
                            QStringLiteral("<b>Ollama не отвечает</b><br>%1")
                                .arg(msg.toHtmlEscaped()), "#ef4444");
                    }
                    emit this->connectionFinished(false, msg);
                } else if (this->m_widget) {
                    this->m_widget->finishStreamingMessage(msg);
                    this->m_promptInFlight = false;
                }
            });
            connect(this->m_ollama, &OllamaTransport::stopped,
                    this, &AiChatController::onTransportStopped);
            connect(this->m_ollama, &OllamaTransport::sessionsListed,
                    this, &AiChatController::onSessionsListed);
            connect(this->m_ollama, &OllamaTransport::modelsListed,
                    this, [this](const QStringList &models) {
                if (!this->m_agent) return;
                this->m_agent->models = models;
                if (this->m_widget)
                    this->m_widget->setModelList(models, this->m_agent->effectiveModel());
            });
            connect(this->m_ollama, &OllamaTransport::updateReceived,
                    this, &AiChatController::onPromptUpdate);
            connect(this->m_ollama, &OllamaTransport::promptFinished,
                    this, &AiChatController::onPromptFinished);
        }
        QString url = this->m_agent->baseUrl;
        if (url.isEmpty()) url = QStringLiteral("http://127.0.0.1:11434");
        // num_ctx = окно контекста из настроек; таймаут стрима — по отсутствию
        // данных (idle): долгая генерация не обрывается, зависший сервер — да.
        this->m_ollama->setNumCtx(this->m_settings.maxTokens);
        this->m_ollama->setIdleTimeout(qMax(0, this->m_settings.localTimeout) * 1000);
        this->m_ollama->start(url);
        return;
    }

    // --- Внешний OpenAI-совместимый API (RouterAI и т.п.) ---
    if (kind == QLatin1String("openai-compatible")) {
        if (!this->m_openai) {
            this->m_openai = new OpenAiTransport(this);
            connect(this->m_openai, &OpenAiTransport::ready,
                    this, &AiChatController::onOpenAiReady);
            connect(this->m_openai, &OpenAiTransport::logLine,
                    this, &AiChatController::onTransportLog);
            connect(this->m_openai, &OpenAiTransport::errorOccurred,
                    this, [this](const QString &msg) {
                this->log(QStringLiteral("✗ %1").arg(msg));
                if (this->m_connecting) {
                    this->m_connecting = false;
                    if (this->m_widget) {
                        this->m_widget->endConnecting(QStringLiteral("Внешний API недоступен"));
                        this->m_widget->appendSystemNotice(
                            QStringLiteral("<b>Внешний API не отвечает</b><br>%1")
                                .arg(msg.toHtmlEscaped()), "#ef4444");
                    }
                    emit this->connectionFinished(false, msg);
                } else if (this->m_widget) {
                    this->m_widget->finishStreamingMessage(msg);
                    this->m_promptInFlight = false;
                }
            });
            connect(this->m_openai, &OpenAiTransport::stopped,
                    this, &AiChatController::onTransportStopped);
            connect(this->m_openai, &OpenAiTransport::modelsListed,
                    this, [this](const QStringList &models) {
                if (!this->m_agent) return;
                this->m_agent->models = models;
                if (this->m_widget)
                    this->m_widget->setModelList(models, this->m_agent->effectiveModel());
            });
            connect(this->m_openai, &OpenAiTransport::updateReceived,
                    this, &AiChatController::onPromptUpdate);
            connect(this->m_openai, &OpenAiTransport::promptFinished,
                    this, &AiChatController::onPromptFinished);
        }
        QString url = this->m_agent->baseUrl;
        if (url.isEmpty()) url = QStringLiteral("https://routerai.ru/api/v1");
        // Ключ берём из системного хранилища (secret-tool), в JSON его нет.
        this->m_openai->setApiKey(AiSecrets::effectiveRemoteKey());
        this->m_openai->setTemperature(0.2);
        // Внешний провайдер тоже может думать долго — сторож по отсутствию
        // данных, а не общий таймаут запроса.
        const int idle = qMax(15, this->m_settings.localTimeout);
        this->m_openai->setIdleTimeout(idle * 1000);
        this->m_openai->start(url, this->m_agent->effectiveModel());
        return;
    }

    // Остальные транспорты — следующий шаг.
    this->log(QStringLiteral("· Транспорт «%1» будет подключён на следующем шаге")
                  .arg(kind));
    this->m_connecting = false;
    if (this->m_widget) this->m_widget->endConnecting(label);
    emit this->connectionFinished(false,
                                  QStringLiteral("Транспорт «%1» ещё не реализован").arg(kind));
}

// Ollama готова: обновляем список моделей и переходим к «сессиям»
// (у локальной модели сессий нет — показываем загруженные модели).
void AiChatController::onOllamaReady()
{
    this->m_connecting = false;
    this->log(QStringLiteral("✓ Локальная модель готова (Ollama)"));

    if (this->m_widget) {
        this->m_widget->endConnecting(this->m_agent ? this->m_agent->label : QString());
        this->m_widget->setSessionsProjectRoot(
            this->m_projectRoot.isEmpty() ? this->m_ollama->baseUrl() : this->m_projectRoot);
        this->m_widget->setStage(AiChatWidget::Stage::Chat);
        // Приветствие: у локальной модели нет архива сессий, сразу чат.
        this->m_widget->showWelcome();
    }

    if (this->m_ollama) {
        this->m_ollama->listModels();
        this->m_ollama->listLoadedModels();
    }

    emit this->connectionFinished(true, QStringLiteral("Ollama подключён"));
}

// Внешний API готов: как и у Ollama, сессий нет — сразу чат.
void AiChatController::onOpenAiReady()
{
    this->m_connecting = false;
    this->log(QStringLiteral("✓ Внешний API готов"));

    if (this->m_widget) {
        this->m_widget->endConnecting(this->m_agent ? this->m_agent->label : QString());
        if (!this->m_projectRoot.isEmpty())
            this->m_widget->setSessionsProjectRoot(this->m_projectRoot);
        this->m_widget->setStage(AiChatWidget::Stage::Chat);
        this->m_widget->showWelcome();
    }

    // Список моделей — как у Ollama, для комбобокса в шапке.
    if (this->m_openai) this->m_openai->listModels();

    emit this->connectionFinished(true, QStringLiteral("Внешний API подключён"));
}
// Ollama готова — ожидание сессии здесь не действует.
void AiChatController::onTransportReady()
{
    this->disarmSessionWatchdog();
    this->m_connecting = false;
    this->log(QStringLiteral("✓ Агент готов к работе"));

    if (this->m_widget) {
        this->m_widget->endConnecting(this->m_agent ? this->m_agent->label : QString());
        // «Startup Project» задаёт IDE (постоянный корень студии). cwd процесса
        // агента здесь не годится: это случайный последний каталог, из-за него
        // менеджер сессий показывал чужую группу.
        if (!this->m_projectRoot.isEmpty())
            this->m_widget->setSessionsProjectRoot(this->m_projectRoot);

        // Повторное открытие режима: если сессия уже была выбрана, сразу
        // возвращаемся в неё, а список сессий подгружаем в фоне.
        if (!this->m_sessionId.isEmpty()) {
            this->log(QStringLiteral("· Возврат в последнюю сессию"));
            this->openSession(this->m_sessionId);
        } else {
            this->m_widget->setStage(AiChatWidget::Stage::Sessions);
        }
        // Сессии этого агента → комбобокс «недавние» в шапке.
        this->pushRecentSessions();
    }

    // Запрашиваем список сессий — страница «Sessions» наполнится по ответу.
    // Делаем это всегда: до подключения запрос мог быть отложен
    // (requestSessions() при неготовом транспорте), и без повтора экран
    // оставался бы без стартовых групп.
    this->m_sessionsPendingAfterConnect = false;
    if (this->m_acp) this->m_acp->listSessions();

    emit this->connectionFinished(true, QStringLiteral("Подключено"));
}

// ---------------------------------------------------------------------------
//  Сессии: ACP → AiSessionInfo
// ---------------------------------------------------------------------------
void AiChatController::onSessionsListed(const QJsonArray &sessions)
{
    QList<AiSessionInfo> list;
    list.reserve(sessions.size());
    for (const QJsonValue &v : sessions) {
        const QJsonObject o = v.toObject();
        AiSessionInfo s;
        s.id    = o.value("sessionId").toString();
        s.title = o.value("title").toString();
        s.cwd   = o.value("cwd").toString();
        // updatedAt — ISO-8601 в UTC («2026-12-28T21:16:29.547Z»).
        s.updatedAt = QDateTime::fromString(o.value("updatedAt").toString(),
                                            Qt::ISODateWithMs);
        if (!s.updatedAt.isValid())
            s.updatedAt = QDateTime::fromString(o.value("updatedAt").toString(),
                                                Qt::ISODate);
        if (!s.updatedAt.isValid()) continue;
        s.updatedAt.setTimeZone(QTimeZone::UTC);
        if (s.id.isEmpty()) continue;        list.append(s);
    }

    this->m_sessions = list;

    this->log(QStringLiteral("· Получено сессий: %1").arg(list.size()));
    if (this->m_widget) this->m_widget->setSessions(list);
    this->pushRecentSessions();
}

// Комбобокс «недавние сессии» в шапке: сначала запомненные для агента
// (в порядке последнего открытия), затем свежие сессии из session/list.
void AiChatController::pushRecentSessions()
{
    if (!this->m_widget || !this->m_agent) return;

    QHash<QString, AiSessionInfo> byId;
    for (const AiSessionInfo &s : std::as_const(this->m_sessions))
        byId.insert(s.id, s);

    QList<AiSessionInfo> ordered;
    const QStringList remembered = this->m_settings.recentSessions.value(this->m_agent->id);
    for (const QString &id : remembered) {
        const auto it = byId.constFind(id);
        if (it != byId.cend()) { ordered.append(*it); byId.erase(it); }
    }

    // Остальные — по времени обновления (свежие сверху).
    QList<AiSessionInfo> rest = byId.values();
    std::sort(rest.begin(), rest.end(), [](const AiSessionInfo &a, const AiSessionInfo &b) {
        return a.updatedAt > b.updatedAt;
    });
    ordered.append(rest);

    this->m_widget->setRecentSessions(ordered, this->m_sessionId);
}

void AiChatController::refreshRecentSessions()
{
    // Только готовый транспорт: до initialize ответа на session/list не будет,
    // и список «недавних» остался бы от предыдущего проекта.
    if (this->m_acp && this->m_acp->isReady())
        this->m_acp->listSessions();
}

// ---------------------------------------------------------------------------
//  Сторожевой таймаут ожидания сессии
//
//  initialize защищён таймаутом в AcpTransport, а session/new и session/load —
//  нет: если агент не ответил (занят, зомби-процесс, потерянный JSON-RPC),
//  панель навсегда оставалась в «Connecting…» без ошибки и без выхода.
// ---------------------------------------------------------------------------
void AiChatController::armSessionWatchdog()
{
    this->disarmSessionWatchdog();
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(20000);
    connect(timer, &QTimer::timeout, this, &AiChatController::onSessionTimeout);
    this->m_sessionWatchdog = timer;
    timer->start();
}

void AiChatController::disarmSessionWatchdog()
{
    if (!this->m_sessionWatchdog) return;
    this->m_sessionWatchdog->stop();
    this->m_sessionWatchdog->deleteLater();
    this->m_sessionWatchdog.clear();
}

void AiChatController::onSessionTimeout()
{
    this->m_sessionWatchdog.clear();
    if (!this->m_connecting) return;   // уже ответили — таймаут неактуален

    this->m_connecting = false;
    const QString msg = QStringLiteral("Агент не ответил на создание/загрузку сессии");
    this->log(QStringLiteral("✗ %1 (таймаут 20 с)").arg(msg));

    // Промпт, ждавший сессии, отбрасываем: иначе он отправится в никуда.
    this->m_pendingPrompt.clear();
    this->m_pendingContext = QJsonArray();

    if (this->m_widget) {
        this->m_widget->endConnecting(msg);
        this->m_widget->appendSystemNotice(
            QStringLiteral("<b>%1</b><br>Нажмите «+ New Session», чтобы попробовать снова.")
                .arg(msg.toHtmlEscaped()), "#ef4444");
        this->m_widget->setStage(AiChatWidget::Stage::Sessions);
    }
    emit this->connectionFinished(false, msg);
}

void AiChatController::onSessionCreated(const QString &sessionId,
                                        const QJsonArray &configOptions)
{
    this->disarmSessionWatchdog();
    this->m_sessionId = sessionId;
    this->m_lastInputTokens  = 0;
    this->m_lastOutputTokens = 0;
    this->log(QStringLiteral("✓ Новая сессия: %1").arg(sessionId));

    // Из configOptions(model) берём фактическую модель сессии и id опции
    // (нужен для session/set_config_option при смене модели из комбобокса).
    {
        QString cur;
        const QString cfgId = modelConfigId(configOptions, &cur);
        if (!cfgId.isEmpty()) this->m_modelConfigId = cfgId;
        if (!cur.isEmpty()) {
            if (this->m_agent && this->m_agent->lastUsedModel != cur) {
                this->m_agent->lastUsedModel = cur;
                this->m_settings.save();
            }
            if (this->m_widget) this->m_widget->setModelLabel(cur);
        }
    }

    // Сессия — последняя для агента (комбобокс «недавние сессии»).
    this->rememberCurrentSession(sessionId);

    // Перечитываем список (новая сессия должна появиться сверху) и переходим
    // в чат этой сессии.
    if (this->m_acp) this->m_acp->listSessions();
    if (this->m_widget) {
        // Промпт уже ждёт сессии — значит пользователь сразу пишет: приветствие
        // не нужно, уходим в чат (его отрисует beginStreamingMessage).
        if (this->m_pendingPrompt.isEmpty())
            this->m_widget->showWelcome();
        else
            this->m_widget->dismissWelcomeIfShown();
    }

    // Если промпт ждал сессии (пользователь написал до её создания) — отправляем.
    if (!this->m_pendingPrompt.isEmpty()) {
        const QString text    = this->m_pendingPrompt;
        const QJsonArray ctx  = this->m_pendingContext;
        this->m_pendingPrompt.clear();
        this->m_pendingContext = QJsonArray();
        // Запоминаем и как «последний» — для кнопки Build.
        this->m_lastPrompt    = text;
        this->m_lastPromptCtx = ctx;
        if (this->m_acp) this->m_acp->prompt(sessionId, text, ctx);
    }
}

// ---------------------------------------------------------------------------
//  Контекст → текстовые блоки prompt[]
//
//  ACP-промпт — это массив текстовых блоков. Вложения (файл, выделение,
//  вставленный текст, файл проекта) отдаём как отдельные блоки с коротким
//  заголовком, чтобы модель видела источник. Общая длина ограничена
//  maxTokens (страница «Контекст» настроек): лишнее отбрасываем по порядку.
// ---------------------------------------------------------------------------
QJsonArray AiChatController::buildContextBlocks(const QString &userText) const
{
    QJsonArray blocks;
    if (!this->m_widget) return blocks;

    // Системный промпт — первым блоком, он задаёт роль модели.
    if (!this->m_settings.systemPrompt.trimmed().isEmpty()) {
        blocks.append(QStringLiteral("[Системный промпт]\n")
                      + this->m_settings.systemPrompt.trimmed());
    }

    const QList<AiAttachment> &atts = this->m_widget->attachments();
    if (atts.isEmpty() && !this->m_settings.sendDiagnostics
        && !this->m_settings.readLog)
        return blocks;

    // Бюджет контекста: лимит настроек минус само сообщение пользователя.
    int budgetChars = qMax(0, (this->m_settings.maxTokens - 512) * 4);
    budgetChars -= userText.size();

    // --- Диагностики LSP активного файла (настройка sendDiagnostics) ---
    // Идут перед вложениями: они короткие, но важные — по ним модель правит код.
    if (this->m_settings.sendDiagnostics && this->m_diagnosticsProvider) {
        const QStringList diags = this->m_diagnosticsProvider();
        if (!diags.isEmpty()) {
            const QString file = this->m_openFilePathProvider
                                     ? this->m_openFilePathProvider()
                                     : QString();
            QString block = file.isEmpty()
                ? QStringLiteral("[Диагностики открытого файла]")
                : QStringLiteral("[Диагностики %1]").arg(file);
            block += QLatin1Char('\n');
            int limit = qMin(diags.size(), 200);   // не заваливаем модель
            for (int i = 0; i < limit && budgetChars > 0; ++i) {
                const QString line = diags.at(i);
                block += line + QLatin1Char('\n');
                budgetChars -= line.size();
            }
            if (diags.size() > limit)
                block += QStringLiteral("… и ещё %1\n").arg(diags.size() - limit);
            blocks.append(block.trimmed());
        }
    }

    // --- Хвост лога IDE (настройка readLog) ---
    if (this->m_settings.readLog && this->m_logProvider) {
        QString log = this->m_logProvider();
        if (!log.trimmed().isEmpty()) {
            if (log.size() > budgetChars) {
                log = log.right(budgetChars);
                log.prepend(QStringLiteral("… (начало обрезано по лимиту контекста)\n"));
            }
            budgetChars -= log.size();
            blocks.append(QStringLiteral("[Лог IDE (хвост)]\n") + log);
        }
    }

    if (atts.isEmpty()) return blocks;

    for (const AiAttachment &a : atts) {
        const QString content = a.content;
        if (content.isEmpty()) continue;
        if (budgetChars <= 0) {
            blocks.append(QStringLiteral("[Контекст] %1 — пропущено: превышен лимит")
                              .arg(a.label));
            continue;
        }

        QString body = content;
        if (body.size() > budgetChars) {
            body.truncate(budgetChars);
            body += QStringLiteral("\n… (обрезано по лимиту контекста)");
        }
        budgetChars -= body.size();

        QString header;
        switch (a.kind) {
        case AiAttachment::Selection:
            header = QStringLiteral("[Выделение из %1]").arg(a.path);
            break;
        case AiAttachment::Editor:
        case AiAttachment::LocalFile:
        case AiAttachment::ProjectFile:
            header = QStringLiteral("[Файл %1]").arg(a.path.isEmpty() ? a.label : a.path);
            break;
        case AiAttachment::RemoteFile:
            header = QStringLiteral("[Файл по ссылке %1]").arg(a.path);
            break;
        case AiAttachment::Text:
            header = QStringLiteral("[Текст, добавленный пользователем]");
            break;
        }
        blocks.append(header + QLatin1Char('\n') + body);
    }
    return blocks;
}

void AiChatController::sendPrompt(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) return;

    const bool isOllama = this->m_agent
                          && this->m_agent->kind == QLatin1String("ollama");
    const bool isRemote = this->m_agent
                          && this->m_agent->kind == QLatin1String("openai-compatible");
    // HTTP-транспорты (Ollama и внешний API) сессий не имеют: история диалога
    // держится на стороне IDE, «подключён» = транспорт жив.
    const bool isHttp = isOllama || isRemote;

    const bool transportOk = isOllama ? (this->m_ollama && this->m_ollama->isRunning())
                          : isRemote ? (this->m_openai && this->m_openai->isRunning())
                                     : (this->m_acp && this->m_acp->isRunning());
    if (!transportOk) {
        this->log(QStringLiteral("✗ Агент не подключён — промпт не отправлен"));
        if (this->m_widget)
            this->m_widget->finishStreamingMessage(
                QStringLiteral("Агент не подключён"));
        return;
    }

    this->m_promptInFlight = true;

    // Блоки контекста собираем ДО очистки вложений — они уходят вместе с
    // промптом и после отправки виджету больше не нужны.
    const QJsonArray context = this->buildContextBlocks(trimmed);
    if (!context.isEmpty())
        this->log(QStringLiteral("· Контекст: %1 блок(ов)").arg(context.size()));

    if (this->m_widget) {
        this->m_widget->appendMessage(trimmed.toHtmlEscaped(), true);
        this->m_widget->beginStreamingMessage();
        this->m_widget->clearAttachments();
    }

    // --- Локальная модель / внешний API: история поддерживается в IDE ---
    if (isHttp) {
        const QString model = this->m_agent->effectiveModel();
        if (model.isEmpty()) {
            if (this->m_widget)
                this->m_widget->finishStreamingMessage(
                    isOllama ? QStringLiteral("Не выбрана модель Ollama")
                             : QStringLiteral("Не выбрана внешняя модель"));
            this->m_promptInFlight = false;
            return;
        }

        // Реплика пользователя идёт в историю сразу — она уже показана в чате.
        QJsonObject userMsg;
        userMsg[QStringLiteral("role")]    = QStringLiteral("user");
        userMsg[QStringLiteral("content")] = trimmed;

        this->m_lastPrompt    = trimmed;
        this->m_lastPromptCtx = context;

        // Внешнюю модель «загружать» некуда — отправляем сразу.
        if (isRemote) {
            this->m_ollamaHistory.append(userMsg);
            this->trimOllamaHistory();
            this->m_ollamaLastReply.clear();
            this->m_openai->prompt(model, this->m_ollamaHistory, this->m_lastPromptCtx);
            return;
        }

        // Модель должна быть загружена: молча не грузим (решение проекта).
        // Проверка асинхронная — интерфейс на это время занят (busy), но
        // событийный цикл свободен, поэтому «Стоп» продолжает работать.
        this->m_ollama->isModelLoadedAsync(
            model,
            [this, model, userMsg](bool loaded) {
                // Пользователь мог успеть отменить запрос или сменить агента.
                const bool stillOllama = this->m_agent
                    && this->m_agent->kind == QLatin1String("ollama");
                if (!stillOllama || !this->m_ollama || !this->m_ollama->isRunning())
                    return;

                if (!loaded) {
                    const QString msg = QStringLiteral(
                        "Модель «%1» не загружена в память Ollama.\n"
                        "Загрузите её кнопкой моделей в верхней панели "
                        "(справа от миникарты) или выполните: ollama run %1")
                        .arg(model);
                    this->log(QStringLiteral("✗ %1").arg(msg));
                    if (this->m_widget) {
                        this->m_widget->finishStreamingMessage(
                            QStringLiteral("Модель не загружена"));
                        this->m_widget->appendSystemNotice(
                            QStringLiteral("<b>Локальная модель не загружена</b><br>%1")
                                .arg(msg.toHtmlEscaped()), "#f59e0b");
                    }
                    this->m_promptInFlight = false;
                    return;
                }

                this->m_ollamaHistory.append(userMsg);
                this->trimOllamaHistory();
                this->m_ollamaLastReply.clear();
                this->m_ollama->prompt(model, this->m_ollamaHistory, this->m_lastPromptCtx);
            });
        return;
    }

    // Сессия ещё не создана — отложим промпт до session/new.
    if (this->m_sessionId.isEmpty()) {
        this->m_pendingPrompt  = trimmed;
        this->m_pendingContext = context;
        this->log(QStringLiteral("→ Создаём сессию для промпта"));
        this->m_acp->newSession(this->m_projectRoot.isEmpty()
                                    ? this->m_acp->cwd()
                                    : this->m_projectRoot);
        return;
    }

    this->m_lastPrompt      = trimmed;
    this->m_lastPromptCtx   = context;
    this->m_acp->prompt(this->m_sessionId, trimmed, context);
}

// Повтор последнего запроса: «Build» в панели ввода. Сообщение пользователя
// в историю не дублируется — это перегенерация текущей задачи.
void AiChatController::retryLastPrompt()
{
    if (this->m_lastPrompt.isEmpty()) {
        this->log(QStringLiteral("· Build: предыдущий промпт отсутствует"));
        return;
    }
    const bool isOllama = this->m_agent
                          && this->m_agent->kind == QLatin1String("ollama");
    if (isOllama) {
        if (!this->m_ollama || !this->m_ollama->isRunning()) {
            this->log(QStringLiteral("✗ Build: Ollama недоступна"));
            return;
        }
        this->m_promptInFlight = true;
        if (this->m_widget) this->m_widget->beginStreamingMessage();
        this->log(QStringLiteral("· Build: повтор запроса (Ollama)"));
        this->m_ollamaLastReply.clear();
        this->m_ollama->prompt(this->m_agent->effectiveModel(),
                               this->m_ollamaHistory, this->m_lastPromptCtx);
        return;
    }

    if (this->m_agent && this->m_agent->kind == QLatin1String("openai-compatible")) {
        if (!this->m_openai || !this->m_openai->isRunning()) {
            this->log(QStringLiteral("✗ Build: внешний API недоступен"));
            return;
        }
        this->m_promptInFlight = true;
        if (this->m_widget) this->m_widget->beginStreamingMessage();
        this->log(QStringLiteral("· Build: повтор запроса (внешний API)"));
        this->m_ollamaLastReply.clear();
        this->m_openai->prompt(this->m_agent->effectiveModel(),
                               this->m_ollamaHistory, this->m_lastPromptCtx);
        return;
    }

    if (!this->m_acp || !this->m_acp->isReady() || this->m_sessionId.isEmpty()) {
        this->log(QStringLiteral("✗ Build: агент или сессия недоступны"));
        return;
    }

    this->m_promptInFlight = true;
    if (this->m_widget) this->m_widget->beginStreamingMessage();
    this->log(QStringLiteral("· Build: повтор запроса"));
    this->m_acp->prompt(this->m_sessionId, this->m_lastPrompt, this->m_lastPromptCtx);
}

// «+ Add Chat»: новый чат в рамках того же агента и подключения.
// Сессию не удаляем (она остаётся в списке), только перестаём в неё писать.
void AiChatController::startNewChat()
{
    // Активную генерацию корректно прерываем, чтобы агент не писал в
    // сессию, которую больше не показываем. M6: сначала отмена (она пишет
    // «Прервано» в ещё существующую историю), и только потом всё чистим —
    // иначе статус попадал бы в уже пустой чат.
    const bool inFlight = this->m_promptInFlight
                          || (this->m_ollama && this->m_ollama->isRunning()
                              && !this->m_ollamaLastReply.isEmpty());
    if (inFlight) this->cancelPrompt();

    this->m_sessionId.clear();
    this->m_pendingPrompt.clear();
    this->m_pendingContext = QJsonArray();
    this->m_lastPrompt.clear();
    this->m_lastPromptCtx = QJsonArray();
    // Локальная модель: «новый чат» = чистый контекст диалога.
    this->m_ollamaHistory = QJsonArray();
    this->m_ollamaLastReply.clear();
    this->m_promptInFlight = false;
    this->disarmSessionWatchdog();
    this->m_connecting = false;
    this->log(QStringLiteral("· Новый чат: следующий промпт создаст сессию"));

    // Новый чат — это экран сессий (как в OpenCode). Если агент уже подключён,
    // ставим «Connecting…» на паузу и сразу показываем список; трогать
    // транспорт не нужно — сессию создаст «+ New Session» или первый промпт.
    if (this->m_widget) {
        if (this->agentConnectedFor(this->m_agent ? this->m_agent->id : QString()))
            this->m_widget->endConnecting(this->m_agent ? this->m_agent->label : QString());
    }
}

// ---------------------------------------------------------------------------
//  Ctrl+J: разовая генерация фрагмента кода вне чата
// ---------------------------------------------------------------------------
bool AiChatController::generateCodeBlock(const QString &prompt,
                                         const QString &codeContext)
{
    if (this->m_codeBlockInFlight) {
        emit this->codeBlockFailed(QStringLiteral("Предыдущая генерация ещё идёт"));
        return false;
    }

    // Агент мог быть выбран в панели после прошлого Ctrl+J — перечитываем.
    this->m_settings.load();
    this->m_settings.ensureAgentsMigrated();
    this->m_agent = this->m_settings.agentById(this->m_settings.activeAgentId);

    if (!this->m_agent) {
        emit this->codeBlockFailed(
            QStringLiteral("ИИ-агент не выбран.\nОткройте «3. ИИ-Ассистент» и выберите модель."));
        return false;
    }
    // opencode работает через ACP (правит файлы сам), но провайдер у него
    // внешний — для Ctrl+J идём в /chat/completions напрямую тем же ключом.
    // Отдельной проверки модели здесь нет: у opencode-агента она может быть
    // пустой, а для прямого HTTP есть провайдер по умолчанию (см. remoteAgentFor).

    // Промпт сохраняем: он может понадобиться повторно — после загрузки
    // локальной модели или после поднятия внешнего транспорта.
    this->m_codePendingPrompt  = prompt;
    this->m_codePendingContext = codeContext;
    this->m_pendingLocalModel.clear();
    this->m_lastPrompt     = prompt;

    emit this->promptMessage(QStringLiteral("Проверяю внешнюю модель…"), 1 /*Busy*/);
    this->log(QStringLiteral("→ Ctrl+J: ищу доступный транспорт"));

    // Вариант A: внешний API пробуется первым, локальная — как запасной путь.
    this->probeRemoteApi([this](bool remoteOk, const QString &remoteErr) {
        // Пользователь мог закрыть попап, пока шла проверка.
        if (this->m_codePendingPrompt.isEmpty()) return;

        if (remoteOk) {
            this->dispatchCodeBlock(true);
            return;
        }

        this->log(QStringLiteral("· Внешний API недоступен: %1").arg(remoteErr));

        // Внешнего нет — пробуем локальную Ollama (если сервер жив).
        if (this->m_ollama && this->m_ollama->isRunning()) {
            this->dispatchCodeBlock(false);
            return;
        }

        // Ни внешнего, ни локального сервера. Локальную модель можно
        // поднять в памяти — просим IDE и показываем кнопку в попапе.
        // Причину называем честно: сеть может быть жива, а ключ/провайдер — нет.
        const QString localModel = QStringLiteral("qwen-code-3b");
        this->m_pendingLocalModel = localModel;
        const QString reason = (remoteErr.isEmpty()
                                || remoteErr.contains(QStringLiteral("не найден"))
                                || remoteErr.contains(QStringLiteral("не настроен")))
                                   ? QStringLiteral("Внешняя модель не настроена")
                                   : QStringLiteral("Внешняя модель недоступна: ") + remoteErr;
        emit this->promptMessage(
            QStringLiteral("⚠ %1. Включить локальную модель %2?").arg(reason, localModel),
            3 /*Warning*/);
        emit this->localModelNeeded(localModel);
        this->log(QStringLiteral("· Локальная модель %1: ожидаю загрузки в память").arg(localModel));
    });

    return true;   // запрос принят: ответ придёт сигналами
}

// Срезать префикс провайдера OpenCode из имени модели: "routerai/a/b" → "a/b".
// Провайдер ищем в ~/.config/opencode/opencode.json — это источник истины:
// имя там ("routerai"), а id агента в IDE может быть любым ("opencode-routerai").
QString AiChatController::stripOpencodeProviderPrefix(const QString &model,
                                                      const AiProviderEntry *agent) const
{
    const int slash = model.indexOf(QLatin1Char('/'));
    if (slash <= 0) return model;
    const QString prefix = model.left(slash);

    QStringList known;
    const QString cfgPath = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                            + QStringLiteral("/opencode/opencode.json");
    QFile cfg(cfgPath);
    if (cfg.open(QIODevice::ReadOnly)) {
        const QJsonObject root = QJsonDocument::fromJson(cfg.readAll()).object();
        const QJsonObject providers = root.value(QStringLiteral("providers")).toObject();
        for (auto it = providers.begin(); it != providers.end(); ++it)
            known << it.key();
    }
    // Имя агента без служебных префиксов: "opencode-routerai" → "routerai".
    if (agent) {
        QString id = agent->id;
        if (id.startsWith(QLatin1String("opencode-"))) id.remove(0, 9);
        known << id;
    }

    if (known.contains(prefix, Qt::CaseInsensitive))
        return model.mid(slash + 1);
    return model;
}

// Какой внешний HTTP-агент обслуживает Ctrl+J.
//   1) активный агент, если он openai-compatible (явный выбор пользователя);
//   2) иначе — первый настроенный openai-compatible;
//   3) иначе — «прямой» агент из настроек opencode: у него тоже внешний
//      провайдер (выбранная модель вида vendor/model), а ACP для одноразового
//      запроса кода не нужен — идём тем же ключом в /chat/completions.
const AiProviderEntry *AiChatController::remoteAgentFor() const
{
    // Активный агент — главный: именно его модель и провайдера выбрал
    // пользователь. opencode годится как прямой HTTP-клиент, если у него
    // задан внешний провайдер (модель вида vendor/model) и есть ключ.
    if (this->m_agent) {
        const QString kind = this->m_agent->kind;
        if (kind == QLatin1String("openai-compatible"))
            return this->m_agent;
        if (kind == QLatin1String("opencode")
            && this->m_agent->effectiveModel().contains(QLatin1Char('/')))
            return this->m_agent;
    }

    // Активный агент — локальный: берём настроенного внешнего провайдера.
    for (const AiProviderEntry &a : std::as_const(this->m_settings.agents))
        if (a.kind == QLatin1String("openai-compatible"))
            return this->m_settings.agentById(a.id);

    return nullptr;
}

// Проверка внешнего API: есть ключ и /models ответил за 15 с.
// Результат кешируется на 60 с, чтобы каждый Enter не бил по сети.
void AiChatController::probeRemoteApi(std::function<void(bool, const QString &)> callback)
{
    constexpr qint64 kCacheMs = 60 * 1000;

    // Свежий положительный результат — не перепроверяем.
    if (this->m_remoteProbeOk
        && QDateTime::currentMSecsSinceEpoch() - this->m_remoteProbeAtMs < kCacheMs) {
        if (callback) callback(true, QString());
        return;
    }

    // Ключа нет — внешний API заведомо недоступен, сеть не трогаем.
    // Ключ: своя секретница, затем — ключ из конфига OpenCode.
    if (AiSecrets::effectiveRemoteKey().isEmpty()) {
        this->m_remoteProbeOk = false;
        this->m_remoteProbeAtMs = QDateTime::currentMSecsSinceEpoch();
        if (callback) callback(false, QStringLiteral("API-ключ не найден"));
        return;
    }

    // Кто именно отвечает за внешний HTTP: отдельный openai-compatible агент,
    // иначе — «прямой» агент из настроек opencode (тот же ключ и провайдер).
    const AiProviderEntry *agent = this->remoteAgentFor();
    if (!agent) {
        this->m_remoteProbeOk = false;
        this->m_remoteProbeAtMs = QDateTime::currentMSecsSinceEpoch();
        if (callback) callback(false, QStringLiteral("внешний провайдер не настроен"));
        return;
    }

    if (!this->m_openai) {
        this->m_openai = new OpenAiTransport(this);
        connect(this->m_openai, &OpenAiTransport::logLine,
                this, &AiChatController::onTransportLog);
        connect(this->m_openai, &OpenAiTransport::errorOccurred,
                this, [this](const QString &msg) {
            this->log(QStringLiteral("✗ %1").arg(msg));
            if (this->m_widget && this->m_promptInFlight && !this->m_codeBlockInFlight)
                this->m_widget->finishStreamingMessage(msg);
        });
        connect(this->m_openai, &OpenAiTransport::stopped,
                this, &AiChatController::onTransportStopped);
        connect(this->m_openai, &OpenAiTransport::modelsListed,
                this, [this](const QStringList &models) {
            if (!this->m_agent) return;
            this->m_agent->models = models;
            if (this->m_widget)
                this->m_widget->setModelList(models, this->m_agent->effectiveModel());
        });
        connect(this->m_openai, &OpenAiTransport::updateReceived,
                this, &AiChatController::onPromptUpdate);
        connect(this->m_openai, &OpenAiTransport::promptFinished,
                this, &AiChatController::onPromptFinished);
    }

    // Транспорт уже жив — внешняя модель доступна.
    if (this->m_openai->isRunning()) {
        this->m_remoteProbeOk = true;
        this->m_remoteProbeAtMs = QDateTime::currentMSecsSinceEpoch();
        if (callback) callback(true, QString());
        return;
    }

    // Поднимаем транспорт; итог — по ready/stopped с таймаутом 15 с.
    QString url = agent->baseUrl;
    if (url.isEmpty()) url = QStringLiteral("https://routerai.ru/api/v1");
    const int timeoutMs = qMax(15, this->m_settings.remoteTimeout) * 1000;

    auto done = std::make_shared<bool>(false);
    auto finish = [this, callback, done](bool ok, const QString &err) {
        if (*done) return;
        *done = true;
        this->m_remoteProbeAtMs = QDateTime::currentMSecsSinceEpoch();
        this->m_remoteProbeOk = ok;
        if (callback) callback(ok, err);
    };

    auto *guard = new QTimer(this);
    guard->setSingleShot(true);
    connect(guard, &QTimer::timeout, this, [this, finish]() {
        this->log(QStringLiteral("✗ Проверка внешнего API: таймаут"));
        finish(false, QStringLiteral("внешний API не ответил за %1 с")
                          .arg(qMax(15, this->m_settings.remoteTimeout)));
    });
    guard->start(timeoutMs);

    auto c_ready  = connect(this->m_openai, &OpenAiTransport::ready, this,
                            [this, finish, guard, agent]() {
        guard->stop();
        this->log(QStringLiteral("✓ Внешний API доступен: %1").arg(agent ? agent->label : QString()));
        finish(true, QString());
    });
    auto c_stopped = connect(this->m_openai, &OpenAiTransport::stopped, this,
                             [finish, guard](int, const QString &reason) {
        guard->stop();
        finish(false, reason);
    });
    // Одноразовые подписки: снимаем после ответа, чтобы не копились.
    connect(this->m_openai, &OpenAiTransport::ready, this,
            [this, c_ready, c_stopped]() { this->disconnect(c_ready); this->disconnect(c_stopped); });

    this->m_openai->setApiKey(AiSecrets::effectiveRemoteKey());
    this->m_openai->setTemperature(0.2);
    this->m_openai->setIdleTimeout(qMax(15, this->m_settings.localTimeout) * 1000);
    Q_UNUSED(timeoutMs);
    this->m_openai->start(url, agent->effectiveModel(), timeoutMs);
}

// Отправка сохранённого промпта через выбранный транспорт.
bool AiChatController::dispatchCodeBlock(bool remote)
{
    if (this->m_codePendingPrompt.isEmpty()) return false;

    const QString prompt  = this->m_codePendingPrompt;
    const QString context = this->m_codePendingContext;

    // Системная инструкция: только код, без пояснений и markdown — итог
    // вставляется прямо в каретку (см. insertGeneratedCodeIntoEditor).
    QJsonArray ctx;
    ctx.append(QStringLiteral(
        "Ты ассистент программиста в среде PyTorch Studio. "
        "Напиши чистый Python-код по запросу пользователя. "
        "Отвечай ТОЛЬКО кодом: без пояснений, без markdown-ограждений (```), "
        "без примеров использования и вывода. "
        "Сохраняй отступы и стиль окружающего кода."));
    if (!context.trimmed().isEmpty())
        ctx.append(context);

    QJsonObject userMsg;
    userMsg[QStringLiteral("role")]    = QStringLiteral("user");
    userMsg[QStringLiteral("content")] = prompt;
    QJsonArray history;
    history.append(userMsg);

    // Отложенный промпт больше не нужен — он уходит в транспорт.
    this->m_codePendingPrompt.clear();
    this->m_codePendingContext.clear();
    this->m_pendingLocalModel.clear();
    this->m_lastPromptCtx = ctx;

    // Модель: для внешнего берём из внешнего агента, для локального — из
    // активного (допустимо, если активный — Ollama; иначе qwen-code-3b).
    QString model;
    if (remote) {
        const AiProviderEntry *ext = this->remoteAgentFor();
        model = ext ? ext->effectiveModel() : QString();
        // У opencode-агента модели по умолчанию может не быть — берём из
        // настроек внешнего провайдера.
        if (model.isEmpty() && !this->m_settings.remote.models.isEmpty())
            model = this->m_settings.remote.models.first();
        // OpenCode пишет модель как "провайдер/вендор/модель" (routerai/...),
        // а сам провайдер ждёт "вендор/модель". Срезаем первый сегмент, если
        // он совпадает с провайдером OpenCode (имя агента без префикса).
        model = this->stripOpencodeProviderPrefix(model, ext);
        emit this->promptMessage(QStringLiteral("🌐 Внешняя модель: %1").arg(model), 3 /*Warning*/);
    } else {
        const QString localModel = QStringLiteral("qwen-code-3b");
        model = localModel;
        emit this->promptMessage(QStringLiteral("🖥 Локальная модель: %1").arg(model), 3 /*Warning*/);
    }
    if (model.isEmpty()) {
        emit this->codeBlockFailed(QStringLiteral("Не выбрана модель для генерации кода"));
        return false;
    }

    this->m_codeBlockReply.clear();
    this->m_codeBlockInFlight = true;
    this->m_promptInFlight = true;
    this->m_lastPrompt = prompt;

    this->log(QStringLiteral("→ Ctrl+J: генерация (%1, модель %2)")
                  .arg(remote ? QStringLiteral("внешняя") : QStringLiteral("локальная"), model));

    if (remote) {
        if (!this->m_openai) {
            emit this->codeBlockFailed(QStringLiteral("Внешний транспорт не инициализирован"));
            this->m_codeBlockInFlight = false;
            this->m_promptInFlight = false;
            return false;
        }
        this->m_openai->prompt(model, history, ctx);
    } else {
        if (!this->m_ollama || !this->m_ollama->isRunning()) {
            emit this->codeBlockFailed(QStringLiteral("Локальная модель Ollama не подключена"));
            this->m_codeBlockInFlight = false;
            this->m_promptInFlight = false;
            return false;
        }
        this->m_ollama->prompt(model, history, ctx);
    }
    return true;
}

// IDE сообщила итог загрузки локальной модели — повторяем отложенный промпт.
void AiChatController::onLocalModelLoaded(bool ok, const QString &err)
{
    if (this->m_codePendingPrompt.isEmpty() && this->m_pendingLocalModel.isEmpty())
        return;   // загрузка была запущена не из Ctrl+J

    if (!ok) {
        this->m_codePendingPrompt.clear();
        this->m_codePendingContext.clear();
        this->m_pendingLocalModel.clear();
        emit this->codeBlockFailed(
            QStringLiteral("⛔ Не удалось загрузить локальную модель.\n%1").arg(err));
        return;
    }

    // Модель в памяти — поднимаем локальный транспорт и повторяем запрос.
    emit this->promptMessage(QStringLiteral("✓ Модель загружена, генерирую…"), 1 /*Busy*/);

    if (!this->m_ollama) {
        this->m_ollama = new OllamaTransport(this);
        connect(this->m_ollama, &OllamaTransport::logLine,
                this, &AiChatController::onTransportLog);
        connect(this->m_ollama, &OllamaTransport::errorOccurred,
                this, [this](const QString &msg) {
            this->log(QStringLiteral("✗ %1").arg(msg));
            if (this->m_widget && this->m_promptInFlight && !this->m_codeBlockInFlight)
                this->m_widget->finishStreamingMessage(msg);
        });
        connect(this->m_ollama, &OllamaTransport::stopped,
                this, &AiChatController::onTransportStopped);
        connect(this->m_ollama, &OllamaTransport::sessionsListed,
                this, &AiChatController::onSessionsListed);
        connect(this->m_ollama, &OllamaTransport::modelsListed,
                this, [this](const QStringList &models) {
            if (!this->m_agent) return;
            this->m_agent->models = models;
            if (this->m_widget)
                this->m_widget->setModelList(models, this->m_agent->effectiveModel());
        });
        connect(this->m_ollama, &OllamaTransport::updateReceived,
                this, &AiChatController::onPromptUpdate);
        connect(this->m_ollama, &OllamaTransport::promptFinished,
                this, &AiChatController::onPromptFinished);
    }

    if (this->m_ollama->isRunning()) {
        this->dispatchCodeBlock(false);
        return;
    }

    // Транспорт ещё не поднят: поднимаем и отправляем по ready.
    // Адрес берём у АГЕНТА OLLAMA, а не у активного: активным может быть
    // внешний агент (и тогда его baseUrl — чужой HTTP-сервер).
    QString url = QStringLiteral("http://127.0.0.1:11434");
    for (const AiProviderEntry &a : std::as_const(this->m_settings.agents)) {
        if (a.kind == QLatin1String("ollama") && !a.baseUrl.trimmed().isEmpty()) {
            url = a.baseUrl.trimmed();
            break;
        }
    }

    QMetaObject::Connection c_ready;
    c_ready = connect(this->m_ollama, &OllamaTransport::ready, this,
                      [this, c_ready]() {
        this->disconnect(c_ready);
        this->dispatchCodeBlock(false);
    });
    auto c_stopped = connect(this->m_ollama, &OllamaTransport::stopped, this,
                             [this](int, const QString &reason) {
        if (this->m_codePendingPrompt.isEmpty()) return;
        this->m_codePendingPrompt.clear();
        this->m_codePendingContext.clear();
        this->m_pendingLocalModel.clear();
        emit this->codeBlockFailed(
            QStringLiteral("⛔ Локальная модель недоступна: %1").arg(reason));
    });
    Q_UNUSED(c_stopped);

    this->m_ollama->setNumCtx(this->m_settings.maxTokens);
    this->m_ollama->setIdleTimeout(qMax(0, this->m_settings.localTimeout) * 1000);
    this->m_ollama->start(url);
}

void AiChatController::dropPendingCodeBlock()
{
    this->m_codePendingPrompt.clear();
    this->m_codePendingContext.clear();
    this->m_pendingLocalModel.clear();
}

void AiChatController::cancelCodeBlock()
{
    if (!this->m_codeBlockInFlight) return;
    if (this->m_ollama && this->m_ollama->isRunning()) this->m_ollama->cancel();
    if (this->m_openai && this->m_openai->isRunning()) this->m_openai->cancel();
}

void AiChatController::cancelPrompt()
{
    if (this->m_acp && this->m_acp->isRunning() && !this->m_sessionId.isEmpty())
        this->m_acp->cancel(this->m_sessionId);
    // HTTP-транспорты: обрываем стрим.
    if (this->m_ollama && this->m_ollama->isRunning())
        this->m_ollama->cancel();
    if (this->m_openai && this->m_openai->isRunning())
        this->m_openai->cancel();

    // Если промпт ещё ждал сессии — просто выбрасываем его.
    this->m_pendingPrompt.clear();
    this->m_pendingContext = QJsonArray();
    this->m_ollamaLastReply.clear();
    this->m_promptInFlight = false;

    if (this->m_widget) {
        this->m_widget->finishStreamingMessage(QStringLiteral("Прервано пользователем"));
        this->m_widget->setBusy(false);
    }
}

// ---------------------------------------------------------------------------
//  Поток ответа: session/update → текст в виджет
// ---------------------------------------------------------------------------
void AiChatController::onPromptUpdate(const QString &sessionId,
                                      const QJsonObject &update)
{
    // ACP: фильтруем по открытой сессии. Ollama: sessionId = имя модели,
    // а m_sessionId пуст — фильтр по нему отбросил бы ответ целиком.
    // HTTP-транспорты (Ollama, внешний API) сессий не имеют: sessionId = имя
    // модели, а m_sessionId пуст — фильтр по нему отбросил бы ответ целиком.
    // Важно: путь определяем по РАБОТАЮЩЕМУ транспорту, а не только по kind.
    // Ctrl+J может идти напрямую во внешний API, даже если выбран ACP-агент
    // (opencode) — тогда kind не описывает фактический путь ответа.
    const bool isHttp = this->m_openai || this->m_ollama
                        || (this->m_agent
                            && (this->m_agent->kind == QLatin1String("ollama")
                                || this->m_agent->kind == QLatin1String("openai-compatible")));
    if (!isHttp && !sessionId.isEmpty() && sessionId != this->m_sessionId) return;

    const QString kind = update.value("sessionUpdate").toString();

    // — Воспроизведение истории: поток тех же событий, но без стрима. —
    if (this->m_widget && this->m_widget->isReplaying()) {
        if (kind == QLatin1String("user_message_chunk") ||
            kind == QLatin1String("agent_message_chunk")) {
            const QJsonObject content = update.value("content").toObject();
            if (content.value("type").toString() == QLatin1String("text")) {
                const QString text = content.value("text").toString();
                if (!text.isEmpty())
                    this->m_widget->replayMessage(
                        text, kind == QLatin1String("user_message_chunk"));
            }
            return;
        }
        // tool_call / tool_call_update / usage_update при проигрывании не
        // показываем — это служебные события, не часть диалога.
        if (kind == QLatin1String("usage_update")) {
            const int used = update.value("used").toInt();
            if (used > 0)
                this->m_widget->setTokenUsage(
                    used, this->m_widget->contextTokenLimit());
            return;
        }
        if (kind == QLatin1String("session_info_update") ||
            kind == QLatin1String("available_commands_update"))
            return;
        return;
    }

    if (kind == QLatin1String("agent_message_chunk")) {
        const QJsonObject content = update.value("content").toObject();
        if (content.value("type").toString() == QLatin1String("text")) {
            const QString text = content.value("text").toString();
            // Ctrl+J: чанк уходит в попап, чат не трогаем.
            if (this->m_codeBlockInFlight) {
                if (!text.isEmpty()) {
                    this->m_codeBlockReply += text;
                    emit this->codeBlockProgress(text, this->m_codeBlockReply.size());
                }
                return;
            }
            if (this->m_widget && !text.isEmpty())
                this->m_widget->appendStreamDelta(text);
            // Ollama: копим ответ, чтобы записать его в историю диалога
            // (у ACP историю держит сам агент). Только для HTTP — иначе у ACP
            // в накопителе оседал бы весь ответ.
            if (isHttp) this->m_ollamaLastReply.append(text);
        }
        return;
    }

    if (kind == QLatin1String("usage_update")) {
        const int used = update.value("used").toInt(update.value("total").toInt());
        if (this->m_widget && used > 0)
            this->m_widget->setTokenUsage(used, this->m_widget->contextTokenLimit());
        return;
    }
}

void AiChatController::onPromptFinished(const QString &sessionId,
                                        const QString &stopReason,
                                        const QJsonObject &usage)
{
    // Для ACP фильтруем по сессии; для Ollama sessionId = имя модели.
    // HTTP-транспорты (Ollama, внешний API) сессий не имеют: sessionId = имя
    // модели, а m_sessionId пуст — фильтр по нему отбросил бы ответ целиком.
    // Важно: путь определяем по РАБОТАЮЩЕМУ транспорту, а не только по kind.
    // Ctrl+J может идти напрямую во внешний API, даже если выбран ACP-агент
    // (opencode) — тогда kind не описывает фактический путь ответа.
    const bool isHttp = this->m_openai || this->m_ollama
                        || (this->m_agent
                            && (this->m_agent->kind == QLatin1String("ollama")
                                || this->m_agent->kind == QLatin1String("openai-compatible")));
    if (!isHttp && !sessionId.isEmpty() && sessionId != this->m_sessionId) return;

    // HTTP: дописываем ответ в локальную историю диалога.
    if (isHttp) {
        if (!this->m_ollamaLastReply.trimmed().isEmpty()) {
            QJsonObject assistantMsg;
            assistantMsg[QStringLiteral("role")]    = QStringLiteral("assistant");
            assistantMsg[QStringLiteral("content")] = this->m_ollamaLastReply;
            this->m_ollamaHistory.append(assistantMsg);
            this->trimOllamaHistory();
        }
        this->m_ollamaLastReply.clear();
    }

    this->m_promptInFlight = false;
    this->m_lastInputTokens  = usage.value("inputTokens").toInt();
    this->m_lastOutputTokens = usage.value("outputTokens").toInt();

    // Ctrl+J: отдаём накопленный текст в попап и закрываем разовый запрос.
    if (this->m_codeBlockInFlight) {
        this->m_codeBlockInFlight = false;
        const QString code = this->m_codeBlockReply;
        this->m_codeBlockReply.clear();
        this->m_ollamaLastReply.clear();
        this->log(QStringLiteral("✓ Генерация кода: %1 символов (%2)")
                      .arg(code.size()).arg(stopReason));
        if (stopReason == QLatin1String("cancelled"))
            emit this->codeBlockFailed(QStringLiteral("Генерация отменена"));
        else if (code.trimmed().isEmpty())
            emit this->codeBlockFailed(QStringLiteral("Модель вернула пустой ответ"));
        else
            emit this->codeBlockReady(code);
        return;
    }

    this->log(QStringLiteral("✓ Ответ: %1 (in %2 / out %3 токенов)")
                  .arg(stopReason).arg(this->m_lastInputTokens)
                  .arg(this->m_lastOutputTokens));

    if (this->m_widget) {
        const int used = this->m_lastInputTokens + this->m_lastOutputTokens;
        if (used > 0)
            this->m_widget->setTokenUsage(used, this->m_widget->contextTokenLimit());
        const QString err = (stopReason == QLatin1String("cancelled"))
                                ? QStringLiteral("Прервано пользователем")
                                : QString();
        this->m_widget->finishStreamingMessage(err);
    }
}

void AiChatController::onPermissionRequested(const QJsonObject &params)
{
    const QJsonObject tool = params.value("toolCall").toObject();
    const QString toolName = tool.value("name").toString();
    const QString toolKind = tool.value("kind").toString();

    // Режим Plan: правки файлов запрещены. Агент должен только анализировать
    // и планировать, поэтому запросы на запись отклоняем сразу и сообщаем
    // об этом понятным текстом (первый подходящий reject-вариант из options).
    if (!this->writeAllowed() && isWritePermission(tool)) {
        const QJsonArray options = params.value("options").toArray();
        QString rejectId;
        for (const QJsonValue &v : options) {
            const QJsonObject o = v.toObject();
            if (o.value("kind").toString().startsWith(QLatin1String("reject"))) {
                rejectId = o.value("optionId").toString();
                break;
            }
        }
        // S5: агент мог не предложить reject-вариант. Тогда answerPermission("")
        // = cancelled — это осмысленный отказ, и агент не должен повторять
        // запрос бесконечно: останавливаем генерацию целиком.
        if (rejectId.isEmpty() && this->m_acp && !this->m_sessionId.isEmpty())
            this->m_acp->cancel(this->m_sessionId);

        this->log(QStringLiteral("⛔ Plan: запись запрещена (%1) — отклонено")
                      .arg(toolName.isEmpty() ? toolKind : toolName));
        if (this->m_widget) {
            this->m_widget->appendSystemNotice(
                QStringLiteral("Режим <b>Plan</b>: изменение файлов и выполнение команд "
                               "запрещены. <b>%1</b> отклонён. Переключитесь в <b>Build</b>, "
                               "чтобы агент мог править код.")
                    .arg((toolName.isEmpty() ? toolKind : toolName).toHtmlEscaped()),
                "#f59e0b");
        }
        if (this->m_acp) this->m_acp->answerPermission(-1, rejectId);
        return;
    }

    // Авто-подтверждение записи (Build + только внутри проекта): агент правит
    // файлы сам, IDE перезагрузит открытые буферы по сигналу.
    if (this->writeAllowed() && this->m_settings.autoApproveWrites
        && isWritePermission(tool)) {
        const QJsonArray locations = tool.value("locations").toArray();
        if (this->pathsInsideProject(locations)) {
            const QString allowId = allowOptionId(params.value("options").toArray());
            if (!allowId.isEmpty()) {
                QStringList paths;
                for (const QJsonValue &v : locations) {
                    const QString p = v.toObject().value("path").toString();
                    if (p.isEmpty()) continue;
                    paths << (QFileInfo(p).isAbsolute()
                                  ? p : QDir(this->m_projectRoot).absoluteFilePath(p));
                }
                this->log(QStringLiteral("⚡ Авто-разрешена запись: %1")
                              .arg(toolName.isEmpty() ? toolKind : toolName));
                if (this->m_acp) this->m_acp->answerPermission(-1, allowId);
                if (!paths.isEmpty()) emit this->filesWrittenByAgent(paths);
                return;
            }
        }
    }

    this->log(QStringLiteral("⏳ Разрешение: %1 (%2)")
                  .arg(toolName.isEmpty() ? QStringLiteral("действие") : toolName,
                       toolKind));

    AiPermissionDialog dlg(params, this->m_widget);
    // Отказ по закрытию диалога (Esc/крестик) — тоже явный «reject»,
    // чтобы агент получил осмысленный ответ, а не ждал вечно.
    if (dlg.exec() == QDialog::Accepted && !dlg.acceptedOptionId().isEmpty()) {
        this->log(QStringLiteral("✓ Разрешено: %1").arg(dlg.acceptedOptionId()));
        if (this->m_acp) this->m_acp->answerPermission(-1, dlg.acceptedOptionId());
        return;
    }

    // Пользователь отказал. Если в options был reject-вариант — отправляем его
    // (агент продолжит диалог), иначе просим отменить операцию.
    const QJsonArray options = params.value("options").toArray();
    QString rejectId;
    for (const QJsonValue &v : options) {
        const QJsonObject o = v.toObject();
        if (o.value("kind").toString().startsWith(QLatin1String("reject"))) {
            rejectId = o.value("optionId").toString();
            break;
        }
    }
    this->log(rejectId.isEmpty() ? QStringLiteral("✗ Отклонено (cancel)")
                                 : QStringLiteral("✗ Отклонено: %1").arg(rejectId));
    if (this->m_acp) this->m_acp->answerPermission(-1, rejectId);
}

void AiChatController::requestSessions()
{
    // Локальная модель: «сессии» = загруженные в память модели (/api/ps).
    if (this->m_agent && this->m_agent->kind == QLatin1String("ollama")) {
        if (this->m_ollama && this->m_ollama->isRunning()) this->m_ollama->listLoadedModels();
        return;
    }
    // Внешний API: сессий нет, список моделей уже пришёл при подключении.
    if (this->m_agent && this->m_agent->kind == QLatin1String("openai-compatible"))
        return;
    if (this->m_acp && this->m_acp->isReady()) {
        this->m_acp->listSessions();
        return;
    }
    if (this->m_acp && this->m_acp->isRunning()) {
        // Процесс жив, но initialize ещё не прошёл: запрос сейчас ушёл бы в
        // никуда. Запоминаем его и выполним сразу после рукопожатия — иначе
        // экран сессий оставался пустым (без стартовых групп).
        this->m_sessionsPendingAfterConnect = true;
        this->log(QStringLiteral("· Список сессий будет запрошен после подключения"));
        return;
    }
    this->log(QStringLiteral("· Список сессий недоступен: агент не подключён"));
}

void AiChatController::createSessionIn(const QString &cwd)
{
    if (!this->m_acp || !this->m_acp->isReady()) {
        this->log(QStringLiteral("✗ Новая сессия: агент не подключён"));
        if (this->m_widget)
            this->m_widget->appendSystemNotice(
                QStringLiteral("<b>Агент не подключён</b><br>"
                               "Переподключитесь к агенту, затем создайте сессию."),
                "#ef4444");
        return;
    }
    const QString dir = cwd.isEmpty() ? this->m_projectRoot : cwd;
    this->log(QStringLiteral("→ session/new в %1").arg(dir));
    this->m_connecting = true;
    this->armSessionWatchdog();
    this->m_acp->newSession(dir);
}

bool AiChatController::isSessionOpen() const
{
    if (this->m_agent && this->m_agent->kind == QLatin1String("ollama")) {
        // У Ollama нет сессий — «открыто» значит транспорт жив.
        return this->m_ollama && this->m_ollama->isRunning();
    }
    if (this->m_agent && this->m_agent->kind == QLatin1String("openai-compatible")) {
        // Как у Ollama: внешний API сессий не имеет.
        return this->m_openai && this->m_openai->isRunning();
    }
    return this->m_acp != nullptr && this->m_acp->isReady()
           && !this->m_connecting && !this->m_sessionId.isEmpty();
}

void AiChatController::restoreAfterAttach()
{
    if (!this->m_widget || this->m_sessionId.isEmpty()) return;

    if (this->isSessionOpen()) {
        // Транспорт ещё жив: просто возвращаем виджет в ту же сессию и
        // перепроигрываем историю заново (чат был уничтожен вместе с панелью).
        this->log(QStringLiteral("· Возврат в сессию %1").arg(this->m_sessionId));
        this->openSession(this->m_sessionId);
        return;
    }

    if (!this->m_agent) return;

    // Транспорт умер при закрытии — поднимаем заново. После initialize
    // onTransportReady() сам откроет сохранённую сессию.
    this->log(QStringLiteral("· Переподключение к %1").arg(this->m_agent->label));
    this->startConnecting();
}

// Каждое новое открытие панели чата начинается с самого начала:
// «Choose AI Agent» → подключение → список сессий → чат.
// Раньше панель возвращалась в последнюю сессию (restoreAfterAttach): после
// закрытия «✕» и повторного входа пользователь видел прошлый диалог.
// Активная сессия отпускается (в архиве она остаётся и доступна из списка),
// транспорт останавливается, а виджет ставится на экран выбора агента.
// Дальше выбор агента сам запускает startConnecting() → onTransportReady()
// → экран сессий, то есть штатный поток ничем не обходится.
bool AiChatController::resetForNewOpen()
{
    this->m_sessionId.clear();
    this->m_pendingPrompt.clear();
    this->m_pendingContext = QJsonArray();
    this->m_lastPrompt.clear();
    this->m_lastPromptCtx = QJsonArray();
    this->m_ollamaHistory = QJsonArray();
    this->m_ollamaLastReply.clear();
    this->m_promptInFlight = false;
    this->m_connecting = false;
    this->m_sessionsPendingAfterConnect = false;
    this->disarmSessionWatchdog();

    if (this->m_widget) {
        this->m_widget->setCurrentSessionId(QString());
        this->m_widget->resetForNewOpen();
    }

    // Транспорт не держим: `opencode acp` — «один клиент = один процесс»,
    // и висящий процесс мешает следующему подключению.
    if (this->m_acp) {
        this->m_acp->stop();
        this->m_acp->deleteLater();
        this->m_acp = nullptr;
    }
    if (this->m_ollama) {
        this->m_ollama->stop();
        this->m_ollama->deleteLater();
        this->m_ollama = nullptr;
    }
    if (this->m_openai) {
        this->m_openai->stop();
        this->m_openai->deleteLater();
        this->m_openai = nullptr;
    }

    // Включённых агентов нет — показать сам экран выбора (там есть «Add Agent»).
    this->m_settings.load();
    this->m_settings.ensureAgentsMigrated();
    for (const AiProviderEntry &a : std::as_const(this->m_settings.agents)) {
        if (a.enabled) return true;
    }
    if (this->m_widget)
        this->m_widget->setStage(AiChatWidget::Stage::AgentPicker);
    return true;
}

void AiChatController::deleteSession(const QString &sessionId)
{
    if (sessionId.isEmpty()) return;

    if (!this->m_acp || !this->m_acp->isReady()) {
        this->log(QStringLiteral("✗ Удаление сессии: агент не подключён"));
        return;
    }

    // Удаляем открытую сессию — сначала отпускаем её: иначе следующий промпт
    // ушёл бы в уже удалённую сессию и агент ответил бы ошибкой.
    if (this->m_sessionId == sessionId) {
        this->m_promptInFlight = false;
        this->m_pendingPrompt.clear();
        this->m_pendingContext = QJsonArray();
        this->m_sessionId.clear();
        if (this->m_widget) {
            this->m_widget->setCurrentSessionId(QString());
            this->m_widget->setStage(AiChatWidget::Stage::Sessions);
        }
    }

    this->log(QStringLiteral("→ session/delete: %1").arg(sessionId));
    this->m_acp->deleteSession(sessionId);
}

void AiChatController::onSessionDeleted(const QString &sessionId)
{
    this->log(QStringLiteral("✓ Сессия удалена: %1").arg(sessionId));

    // Убираем её из локального списка «недавних» и перезапрашиваем полный
    // список у агента — он единственный источник правды.
    if (this->m_agent) {
        QStringList &recent = this->m_settings.recentSessions[this->m_agent->id];
        if (recent.removeAll(sessionId) > 0) this->m_settings.save();
    }
    for (int i = this->m_sessions.size() - 1; i >= 0; --i) {
        if (this->m_sessions.at(i).id == sessionId) this->m_sessions.removeAt(i);
    }
    this->refreshRecentSessions();
}

void AiChatController::openSession(const QString &sessionId)
{
    // У локальной/внешней модели нет архива сессий: выбор = просто чат.
    if (this->m_agent
        && (this->m_agent->kind == QLatin1String("ollama")
            || this->m_agent->kind == QLatin1String("openai-compatible"))) {
        this->m_ollamaHistory = QJsonArray();
        if (this->m_widget) {
            this->m_widget->dismissWelcomeIfShown();
            this->m_widget->beginReplay();
            this->m_widget->endReplay();
            this->m_widget->setStage(AiChatWidget::Stage::Chat);
        }
        return;
    }

    this->m_sessionId = sessionId;
    this->log(QStringLiteral("→ Открыта сессия %1").arg(sessionId));

    if (this->m_widget) {
        // Чистим чат и включаем режим воспроизведения: история придёт потоком
        // session/update, затем sessionLoaded закроет воспроизведение.
        // Приветствие нового чата здесь не нужно — открывается готовая сессия.
        this->m_widget->dismissWelcomeIfShown();
        this->m_widget->beginReplay();
        this->m_widget->setStage(AiChatWidget::Stage::Chat);
    }

    if (this->m_acp && this->m_acp->isReady()) {
        const QString cwd = this->m_projectRoot.isEmpty() ? this->m_acp->cwd()
                                                          : this->m_projectRoot;
        this->m_connecting = true;
        this->armSessionWatchdog();
        this->m_acp->loadSession(sessionId, cwd);
    } else {
        // Транспорта нет — поднимаем его; история догрузится после готовности.
        if (this->m_widget) this->m_widget->endReplay();
        if (this->m_agent && !this->m_connecting) this->startConnecting();
    }
}

void AiChatController::onSessionLoaded(const QString &sessionId,
                                       const QJsonArray &configOptions)
{
    this->disarmSessionWatchdog();
    if (!sessionId.isEmpty()) this->m_sessionId = sessionId;

    // Модель сессии берём из configOptions — как и при создании.
    {
        QString cur;
        const QString cfgId = modelConfigId(configOptions, &cur);
        if (!cfgId.isEmpty()) this->m_modelConfigId = cfgId;
        if (!cur.isEmpty()) {
            if (this->m_agent && this->m_agent->lastUsedModel != cur) {
                this->m_agent->lastUsedModel = cur;
                this->m_settings.save();
            }
            if (this->m_widget) this->m_widget->setModelLabel(cur);
        }
    }

    // Открытая сессия — последняя для агента (комбобокс «недавние сессии»).
    this->rememberCurrentSession(sessionId);

    this->log(QStringLiteral("✓ Сессия загружена: %1")
                  .arg(sessionId.isEmpty() ? QStringLiteral("ok") : sessionId));
    if (this->m_widget) this->m_widget->endReplay();
}

void AiChatController::onTransportLog(const QString &line)
{
    this->log(line);
}

void AiChatController::onTransportError(const QString &message)
{
    this->log(QStringLiteral("✗ %1").arg(message));
    if (this->m_connecting) {
        this->m_connecting = false;
        if (this->m_widget) this->m_widget->endConnecting(QStringLiteral("Ошибка подключения"));
        emit this->connectionFinished(false, message);
    }
}

void AiChatController::onTransportStopped(int exitCode, const QString &reason)
{
    this->log(QStringLiteral("· Транспорт остановлен: %1 (%2)").arg(reason).arg(exitCode));

    // B3: обрыв транспорта не должен оставлять «вечный» промпт в полёте —
    // иначе следующий ответ молча отбрасывается фильтром по sessionId.
    const bool wasInFlight = this->m_promptInFlight;
    this->m_promptInFlight = false;
    this->m_pendingPrompt.clear();
    this->m_pendingContext = QJsonArray();
    this->m_ollamaLastReply.clear();

    if (wasInFlight && this->m_widget) {
        this->m_widget->finishStreamingMessage(
            QStringLiteral("Соединение с агентом прервано"));
    }
    if (this->m_widget) this->m_widget->endConnecting(reason);
}

void AiChatController::shutdown()
{
    // B3: сначала сбрасываем состояние полёта, затем глушим транспорт.
    this->m_promptInFlight = false;
    this->m_pendingPrompt.clear();
    this->m_pendingContext = QJsonArray();
    this->m_lastPrompt.clear();
    this->m_lastPromptCtx = QJsonArray();
    this->m_ollamaLastReply.clear();

    if (this->m_acp) {
        // При закрытии режима транспорт не нужен: `opencode acp` — сервер
        // «один клиент = один процесс», и висящий процесс только мешает
        // следующему подключению. Сессия запоминается и переоткрывается.
        this->m_acp->stop();
        this->m_acp->deleteLater();
        this->m_acp = nullptr;
    }
    if (this->m_ollama) {
        this->m_ollama->stop();
        this->m_ollama->deleteLater();
        this->m_ollama = nullptr;
    }
    if (this->m_openai) {
        this->m_openai->stop();
        this->m_openai->deleteLater();
        this->m_openai = nullptr;
    }
    this->m_connecting = false;
}

void AiChatController::log(const QString &line)
{
    if (this->m_widget) this->m_widget->appendConnectingLog(line);
    emit this->logLineEmitted(line);
}
