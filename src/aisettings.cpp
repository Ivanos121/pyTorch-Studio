#include "aisettings.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonValue>
#include <QStandardPaths>
#include <QProcess>
#include <QCoreApplication>
#include <QDebug>

#ifndef PROJECT_SRC_DIR
#define PROJECT_SRC_DIR "."
#endif

// ---------------------------------------------------------------------------
//  AiAgentMode
// ---------------------------------------------------------------------------
namespace AiAgentMode {
QString key(Mode mode)
{
    return mode == Plan ? QStringLiteral("plan") : QStringLiteral("build");
}

QString label(Mode mode)
{
    return mode == Plan ? QStringLiteral("Plan") : QStringLiteral("Build");
}

Mode fromKey(const QString &k, Mode def)
{
    if (k == QLatin1String("plan"))  return Plan;
    if (k == QLatin1String("build")) return Build;
    return def;
}
} // namespace AiAgentMode

// ---------------------------------------------------------------------------
//  AiSettings
// ---------------------------------------------------------------------------
void AiSettings::applyDefaults()
{
    this->activeProvider = QStringLiteral("local");

    this->local = AiProviderConfig{};
    this->local.type          = QStringLiteral("local");
    this->local.name          = QStringLiteral("Ollama (Локально)");
    this->local.baseUrl       = QStringLiteral("http://localhost:11434/v1");
    this->local.models        = {QStringLiteral("qwen2.5-coder:7b"),
                                 QStringLiteral("llama3.1:8b"),
                                 QStringLiteral("nomic-embed-text")};
    this->local.enabled       = {QStringLiteral("qwen2.5-coder:7b"),
                                 QStringLiteral("llama3.1:8b")};
    this->local.contextTokens = 32768;

    this->remote = AiProviderConfig{};
    this->remote.type          = QStringLiteral("remote");
    this->remote.name          = QStringLiteral("Внешний API (OpenAI-совместимый)");
    this->remote.baseUrl       = QStringLiteral("https://routerai.ru/api/v1");
    this->remote.models        = {QStringLiteral("routerai/deepseek/deepseek-v4.1-flash-1017")};
    this->remote.enabled       = this->remote.models;
    this->remote.contextTokens = 131072;

    // --- Агенты по умолчанию (версия 2) ---
    // Три транспорта: ACP-процесс OpenCode, локальный Ollama, внешний API.
    this->agents.clear();
    {
        AiProviderEntry oc;
        oc.id            = QStringLiteral("opencode-routerai");
        oc.label         = QStringLiteral("OpenCode (RouterAI)");
        oc.kind          = QStringLiteral("opencode");
        oc.models        = {QStringLiteral("routerai/deepseek/deepseek-v4.1-flash-1017")};
        oc.defaultModel  = oc.models.first();
        oc.contextTokens = 200000;
        this->agents.append(oc);

        AiProviderEntry ol = oc;
        ol.id            = QStringLiteral("ollama-local");
        ol.label         = QStringLiteral("Ollama (Локально)");
        ol.kind          = QStringLiteral("ollama");
        ol.baseUrl       = QStringLiteral("http://127.0.0.1:11434");
        ol.models        = {QStringLiteral("qwen-chat-7b:latest"),
                            QStringLiteral("qwen-code-3b:latest")};
        ol.defaultModel  = ol.models.first();
        ol.contextTokens = 131072;
        this->agents.append(ol);

        AiProviderEntry api = oc;
        api.id            = QStringLiteral("openai-compatible");
        api.label         = QStringLiteral("Внешний API");
        api.kind          = QStringLiteral("openai-compatible");
        api.baseUrl       = QStringLiteral("https://routerai.ru/api/v1");
        api.models        = {QStringLiteral("routerai/deepseek/deepseek-v4.1-flash-1017")};
        api.defaultModel  = api.models.first();
        api.contextTokens = 131072;
        this->agents.append(api);
    }
    this->activeAgentId.clear();   // при первом запуске — экран выбора агента
    this->agentMode = AiAgentMode::Build;
    this->recentSessions.clear();

    // Сбор контекста
    this->attachSelection = true;
    this->sendDiagnostics = true;
    this->readLog         = false;
    this->maxTokens       = 32768;
    this->maxFileLines    = 500;
    this->sendOnEnter     = true;
    this->autoScroll      = true;
    this->autoApproveWrites    = false;
    this->copyAssistantReplies = true;

    // Генерация
    this->systemPrompt = QStringLiteral(
        "Ты — встроенный ИИ-ассистент в PyTorch Studio. "
        "Отвечай кратко, пиши чистый Python-код с type hints, "
        "учитывай работу с тензорами и GPU/STM32.");
    this->temperature   = 0.2;
    this->localTimeout  = 60;
    this->remoteTimeout = 15;
    this->stream        = true;

    // Быстрые команды по умолчанию
    this->commands = {
        AiQuickCommand{QStringLiteral("Найти баги"),
                       QStringLiteral("Проанализируй код из {file_name} на баги и утечки памяти PyTorch. "
                                      "Ошибки: {jedi_errors}\n\n{code}")},
        AiQuickCommand{QStringLiteral("Документировать"),
                       QStringLiteral("Напиши docstring-документацию для {file_name}.\n\n{code}")},
        AiQuickCommand{QStringLiteral("Оптимизировать"),
                       QStringLiteral("Оптимизируй производительность кода в {file_name}, "
                                      "сохранив поведение.\n\n{code}")},
        AiQuickCommand{QStringLiteral("Проверить тензоры"),
                       QStringLiteral("Проверь корректность форм тензоров и переноса на устройство "
                                      "(CPU/GPU) в {file_name}.\n\n{code}")},
    };
}

QString AiSettings::defaultPath()
{
    // Основной путь: <repo>/Config/ai_settings.json (как остальные Config/*.json).
    const QString repoConfig = QString::fromUtf8(PROJECT_SRC_DIR)
                               + QStringLiteral("/Config");
    if (QDir(repoConfig).exists()) {
        return QDir(repoConfig).filePath(QStringLiteral("ai_settings.json"));
    }
    // Резерв: каталог конфигурации приложения.
    const QString appCfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                           + QStringLiteral("/PyTorchStudio");
    QDir().mkpath(appCfg);
    return QDir(appCfg).filePath(QStringLiteral("ai_settings.json"));
}

AiProviderConfig &AiSettings::provider(const QString &type)
{
    return (type == QLatin1String("remote")) ? this->remote : this->local;
}

const AiProviderConfig &AiSettings::provider(const QString &type) const
{
    return (type == QLatin1String("remote")) ? this->remote : this->local;
}

AiProviderEntry *AiSettings::agentById(const QString &id)
{
    for (AiProviderEntry &a : this->agents)
        if (a.id == id) return &a;
    return nullptr;
}

const AiProviderEntry *AiSettings::agentById(const QString &id) const
{
    for (const AiProviderEntry &a : this->agents)
        if (a.id == id) return &a;
    return nullptr;
}

AiProviderEntry *AiSettings::activeAgent()
{
    return this->activeAgentId.isEmpty() ? nullptr : this->agentById(this->activeAgentId);
}

void AiSettings::rememberSession(const QString &agentId, const QString &sessionId)
{
    if (agentId.isEmpty() || sessionId.isEmpty()) return;
    QStringList &list = this->recentSessions[agentId];
    list.removeAll(sessionId);
    list.prepend(sessionId);
    while (list.size() > kMaxRecentSessions) list.removeLast();
}

const AiProviderEntry *AiSettings::activeAgent() const
{
    return this->activeAgentId.isEmpty() ? nullptr : this->agentById(this->activeAgentId);
}

// v1 хранил только два жёстких провайдера (local/remote). В v2 агенты — список.
// Если массив agents пуст, но local/remote заполнены, синтезируем из них,
// чтобы пользователь не потерял свои модели/URL после обновления.
void AiSettings::ensureAgentsMigrated()
{
    if (!this->agents.isEmpty()) return;

    this->agents.clear();
    {
        AiProviderEntry ol;
        ol.id            = QStringLiteral("ollama-local");
        ol.label         = this->local.name.isEmpty() ? QStringLiteral("Ollama (Локально)")
                                                      : this->local.name;
        ol.kind          = QStringLiteral("ollama");
        ol.baseUrl       = this->local.baseUrl;
        ol.models        = this->local.models;
        ol.defaultModel  = this->local.enabled.isEmpty() ? (ol.models.isEmpty() ? QString()
                                                                                : ol.models.first())
                                                         : this->local.enabled.first();
        ol.contextTokens = this->local.contextTokens;
        this->agents.append(ol);

        AiProviderEntry api;
        api.id            = QStringLiteral("openai-compatible");
        api.label         = this->remote.name.isEmpty() ? QStringLiteral("Внешний API")
                                                        : this->remote.name;
        api.kind          = QStringLiteral("openai-compatible");
        api.baseUrl       = this->remote.baseUrl;
        api.models        = this->remote.models;
        api.defaultModel  = this->remote.enabled.isEmpty() ? (api.models.isEmpty() ? QString()
                                                                                   : api.models.first())
                                                           : this->remote.enabled.first();
        api.contextTokens = this->remote.contextTokens;
        this->agents.append(api);

        // OpenCode-агент в v1 отсутствовал — добавляем как готовый к выбору.
        AiProviderEntry oc;
        oc.id            = QStringLiteral("opencode-routerai");
        oc.label         = QStringLiteral("OpenCode (RouterAI)");
        oc.kind          = QStringLiteral("opencode");
        oc.models        = {QStringLiteral("routerai/deepseek/deepseek-v4.1-flash-1017")};
        oc.defaultModel  = oc.models.first();
        oc.contextTokens = 200000;
        this->agents.append(oc);
    }
    if (this->activeAgentId.isEmpty()) this->activeAgentId.clear();
}

QJsonObject AiSettings::toJson() const
{
    auto providerToJson = [](const AiProviderConfig &p) {
        QJsonObject o;
        o["type"]          = p.type;
        o["name"]          = p.name;
        o["baseUrl"]       = p.baseUrl;
        o["models"]        = QJsonArray::fromStringList(p.models);
        o["enabled"]       = QJsonArray::fromStringList(p.enabled);
        o["contextTokens"] = p.contextTokens;
        return o;
    };

    QJsonArray cmds;
    for (const AiQuickCommand &c : this->commands) {
        QJsonObject o;
        o["name"]   = c.name;
        o["prompt"] = c.prompt;
        cmds.append(o);
    }

    QJsonObject ctx;
    ctx["attachSelection"] = this->attachSelection;
    ctx["sendDiagnostics"] = this->sendDiagnostics;
    ctx["readLog"]         = this->readLog;
    ctx["maxTokens"]       = this->maxTokens;
    ctx["maxFileLines"]    = this->maxFileLines;
    ctx["sendOnEnter"]     = this->sendOnEnter;
    ctx["autoScroll"]      = this->autoScroll;
    ctx["autoApproveWrites"]      = this->autoApproveWrites;
    ctx["copyAssistantReplies"]   = this->copyAssistantReplies;

    QJsonObject gen;
    gen["systemPrompt"]  = this->systemPrompt;
    gen["temperature"]   = this->temperature;
    gen["localTimeout"]  = this->localTimeout;
    gen["remoteTimeout"] = this->remoteTimeout;
    gen["stream"]        = this->stream;

    QJsonObject root;
    root["version"]        = 2;
    root["activeProvider"] = this->activeProvider;
    root["local"]          = providerToJson(this->local);
    root["remote"]         = providerToJson(this->remote);

    // --- Агенты (v2) ---
    QJsonArray agentsArr;
    for (const AiProviderEntry &a : this->agents) {
        QJsonObject o;
        o["id"]            = a.id;
        o["label"]         = a.label;
        o["kind"]          = a.kind;
        o["baseUrl"]       = a.baseUrl;
        o["models"]        = QJsonArray::fromStringList(a.models);
        o["defaultModel"]  = a.defaultModel;
        o["contextTokens"] = a.contextTokens;
        o["enabled"]       = a.enabled;
        o["lastUsedModel"] = a.lastUsedModel;
        agentsArr.append(o);
    }
    root["agents"]         = agentsArr;
    root["activeAgentId"]  = this->activeAgentId;

    // Режим агента (Plan/Build) и недавние сессии по агентам.
    root["agentMode"] = AiAgentMode::key(AiAgentMode::Mode(this->agentMode));
    QJsonObject recent;
    for (auto it = this->recentSessions.cbegin(); it != this->recentSessions.cend(); ++it)
        recent[it.key()] = QJsonArray::fromStringList(it.value());
    root["recentSessions"] = recent;

    root["context"]        = ctx;
    root["generation"]     = gen;
    root["commands"]       = cmds;
    return root;
}

AiSettings AiSettings::fromJson(const QJsonObject &obj)
{
    AiSettings s;
    s.applyDefaults();          // значения по умолчанию — база для отсутствующих полей

    auto readProvider = [](const QJsonObject &o, AiProviderConfig &p) {
        if (o.contains("type"))    p.type    = o["type"].toString(p.type);
        if (o.contains("name"))    p.name    = o["name"].toString(p.name);
        if (o.contains("baseUrl")) p.baseUrl = o["baseUrl"].toString(p.baseUrl);
        if (o.contains("models")) {
            p.models.clear();
            for (const QJsonValue &v : o["models"].toArray()) p.models << v.toString();
        }
        if (o.contains("enabled")) {
            p.enabled.clear();
            for (const QJsonValue &v : o["enabled"].toArray()) p.enabled << v.toString();
        }
        if (o.contains("contextTokens")) p.contextTokens = o["contextTokens"].toInt(p.contextTokens);
    };

    if (obj.contains("activeProvider")) s.activeProvider = obj["activeProvider"].toString(s.activeProvider);
    readProvider(obj["local"].toObject(),  s.local);
    readProvider(obj["remote"].toObject(), s.remote);

    // --- Агенты (v2) ---
    if (obj.contains("agents")) {
        s.agents.clear();
        for (const QJsonValue &v : obj["agents"].toArray()) {
            const QJsonObject o = v.toObject();
            AiProviderEntry a;
            a.id            = o["id"].toString();
            a.label         = o["label"].toString();
            a.kind          = o["kind"].toString(a.kind);
            a.baseUrl       = o["baseUrl"].toString();
            for (const QJsonValue &m : o["models"].toArray()) a.models << m.toString();
            a.defaultModel  = o["defaultModel"].toString();
            a.contextTokens = o["contextTokens"].toInt(a.contextTokens);
            a.enabled       = o["enabled"].toBool(true);
            a.lastUsedModel = o["lastUsedModel"].toString();
            if (!a.id.isEmpty()) s.agents.append(a);
        }
    }
    if (obj.contains("activeAgentId")) s.activeAgentId = obj["activeAgentId"].toString();

    // Режим агента (Plan/Build) и недавние сессии по агентам.
    s.agentMode = AiAgentMode::fromKey(obj["agentMode"].toString(),
                                       AiAgentMode::Mode(s.agentMode));
    if (obj.contains("recentSessions")) {
        const QJsonObject recent = obj["recentSessions"].toObject();
        for (auto it = recent.begin(); it != recent.end(); ++it) {
            QStringList ids;
            const QJsonArray arr = it.value().toArray();
            for (const QJsonValue &v : arr) {
                const QString id = v.toString();
                if (!id.isEmpty() && ids.size() < kMaxRecentSessions) ids << id;
            }
            if (!ids.isEmpty()) s.recentSessions.insert(it.key(), ids);
        }
    }

    // v1-файл (или пустой agents) — синтезируем агентов из local/remote.
    s.ensureAgentsMigrated();

    if (obj.contains("context")) {
        const QJsonObject c = obj["context"].toObject();
        s.attachSelection = c["attachSelection"].toBool(s.attachSelection);
        s.sendDiagnostics = c["sendDiagnostics"].toBool(s.sendDiagnostics);
        s.readLog         = c["readLog"].toBool(s.readLog);
        s.maxTokens       = c["maxTokens"].toInt(s.maxTokens);
        s.maxFileLines    = c["maxFileLines"].toInt(s.maxFileLines);
        s.sendOnEnter     = c["sendOnEnter"].toBool(s.sendOnEnter);
        s.autoScroll      = c["autoScroll"].toBool(s.autoScroll);
        s.autoApproveWrites    = c["autoApproveWrites"].toBool(s.autoApproveWrites);
        s.copyAssistantReplies = c["copyAssistantReplies"].toBool(s.copyAssistantReplies);
    }

    if (obj.contains("generation")) {
        const QJsonObject g = obj["generation"].toObject();
        s.systemPrompt  = g["systemPrompt"].toString(s.systemPrompt);
        s.temperature   = g["temperature"].toDouble(s.temperature);
        s.localTimeout  = g["localTimeout"].toInt(s.localTimeout);
        s.remoteTimeout = g["remoteTimeout"].toInt(s.remoteTimeout);
        s.stream        = g["stream"].toBool(s.stream);
    }

    if (obj.contains("commands")) {
        s.commands.clear();
        for (const QJsonValue &v : obj["commands"].toArray()) {
            const QJsonObject c = v.toObject();
            s.commands.append(AiQuickCommand{c["name"].toString(), c["prompt"].toString()});
        }
    }
    return s;
}

bool AiSettings::load(const QString &path)
{
    const QString p = path.isEmpty() ? defaultPath() : path;
    QFile f(p);
    if (!f.exists()) {
        this->applyDefaults();
        return false;
    }
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    f.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning().noquote() << QStringLiteral("[AiSettings] Ошибка парсинга %1: %2")
                                   .arg(p, err.errorString());
        this->applyDefaults();
        return false;
    }
    *this = AiSettings::fromJson(doc.object());
    return true;
}

bool AiSettings::save(const QString &path) const
{
    const QString p = path.isEmpty() ? defaultPath() : path;
    QDir().mkpath(QFileInfo(p).absolutePath());

    // Бэкап файла предыдущей версии формата (миграция v1 → v2).
    // Делаем один раз: если бэкап уже есть, не перетираем его.
    if (QFileInfo::exists(p)) {
        QFile src(p);
        if (src.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(src.readAll(), &err);
            src.close();
            const bool isV1 = err.error == QJsonParseError::NoError && doc.isObject()
                              && doc.object().value("version").toInt(2) < 2;
            const QString backup = p + QStringLiteral(".v1.bak");
            if (isV1 && !QFileInfo::exists(backup))
                QFile::copy(p, backup);
        }
    }

    QFile f(p);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        qWarning().noquote() << QStringLiteral("[AiSettings] Не удалось записать %1").arg(p);
        return false;
    }
    f.write(QJsonDocument(this->toJson()).toJson(QJsonDocument::Indented));
    f.close();
    return true;
}

// ---------------------------------------------------------------------------
//  AiSecrets — системное хранилище ключей через secret-tool.
//  API-ключ НЕ пишется в JSON-настройки.
// ---------------------------------------------------------------------------
namespace AiSecrets {

QString serviceName()  { return QStringLiteral("pytorch-studio.ai"); }
QString defaultUser()  { return QStringLiteral("remote"); }

static QString prog()
{
    return QStringLiteral("secret-tool");
}

bool store(const QString &secret, const QString &user)
{
    if (secret.isEmpty()) return false;
    if (!QFileInfo::exists(QStringLiteral("/usr/bin/secret-tool"))
        && QStandardPaths::findExecutable(prog()).isEmpty()) {
        qWarning() << "[AiSecrets] secret-tool не найден";
        return false;
    }

    QProcess proc;
    proc.start(prog(), {QStringLiteral("store"),
                        QStringLiteral("--label=PyTorch Studio: AI API key"),
                        QStringLiteral("service"), serviceName(),
                        QStringLiteral("user"), user.isEmpty() ? defaultUser() : user});
    if (!proc.waitForStarted(2000)) return false;
    proc.write(secret.toUtf8());
    proc.closeWriteChannel();
    if (!proc.waitForFinished(4000)) { proc.kill(); return false; }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

QString lookup(const QString &user)
{
    QProcess proc;
    proc.start(prog(), {QStringLiteral("lookup"),
                        QStringLiteral("service"), serviceName(),
                        QStringLiteral("user"), user.isEmpty() ? defaultUser() : user});
    if (!proc.waitForStarted(2000)) return QString();
    if (!proc.waitForFinished(4000)) { proc.kill(); return QString(); }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) return QString();
    return QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
}

bool remove(const QString &user)
{
    QProcess proc;
    proc.start(prog(), {QStringLiteral("clear"),
                        QStringLiteral("service"), serviceName(),
                        QStringLiteral("user"), user.isEmpty() ? defaultUser() : user});
    if (!proc.waitForStarted(2000)) return false;
    if (!proc.waitForFinished(4000)) { proc.kill(); return false; }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

bool hasSecret(const QString &user)
{
    return !lookup(user).isEmpty();
}

// Ключ внешнего провайдера из OpenCode-конфига (~/.config/opencode/opencode.json).
// OpenCode хранит его строкой-ссылкой "{file:/путь/к/секрету}" — читаем ровно
// так же, чтобы IDE не требовала дублировать ключ в своей секретнице.
// Пустая строка — ключа в конфиге нет.
QString opencodeApiKey()
{
    const QString cfgPath = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                            + QStringLiteral("/opencode/opencode.json");
    QFile cfg(cfgPath);
    if (!cfg.open(QIODevice::ReadOnly)) return QString();

    const QJsonObject root = QJsonDocument::fromJson(cfg.readAll()).object();
    const QJsonObject providers = root.value(QStringLiteral("providers")).toObject();

    // Любой провайдер с ключом годится: обычно их один (routerai).
    for (auto it = providers.begin(); it != providers.end(); ++it) {
        const QJsonObject settings = it.value().toObject()
                                         .value(QStringLiteral("settings")).toObject();
        QString key = settings.value(QStringLiteral("apiKey")).toString().trimmed();
        if (key.isEmpty()) continue;

        // Форма ссылки на файл: {file:/home/user/.config/.../credentials}
        if (key.startsWith(QStringLiteral("{file:")) && key.endsWith(QLatin1Char('}'))) {
            QString path = key.mid(QStringLiteral("{file:").size());
            path.chop(1);
            path = path.trimmed();
            if (path.startsWith(QLatin1String("~/")))
                path = QDir::homePath() + path.mid(1);
            QFile secretFile(path);
            if (secretFile.open(QIODevice::ReadOnly))
                return QString::fromUtf8(secretFile.readAll()).trimmed();
            continue;
        }
        // Ключ записан прямо в конфиге.
        if (key.startsWith(QLatin1String("{"))) continue; // другая подстановка — не наша
        return key;
    }
    return QString();
}

// Ключ для внешнего HTTP от имени пользователя: своя секретница первична,
// затем — то, чем уже пользуется установленный OpenCode.
QString effectiveRemoteKey()
{
    const QString own = lookup();
    if (!own.isEmpty()) return own;
    return opencodeApiKey();
}

} // namespace AiSecrets
