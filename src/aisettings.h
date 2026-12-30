#ifndef AISETTINGS_H
#define AISETTINGS_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QHash>
#include <QJsonObject>

// Модель настроек ИИ-чата + сериализация в Config/ai_settings.json.
//
// Секреты (API-ключ) здесь НЕ хранятся: они живут в системном хранилище
// (см. aisecrets.h). В JSON пишется только флаг «ключ сохранён».
struct AiProviderConfig {
    QString type;          // "local" | "remote"
    QString name;          // отображаемое имя провайдера
    QString baseUrl;       // например, http://localhost:11434/v1
    QStringList models;    // активные модели (список чата)
    QStringList enabled;   // подмножество models, отмеченное галочкой
    int contextTokens = 32768;
};

// Слой агентов (версия 2 настроек). Один элемент = один «агент» из экрана
// «Choose AI Agent». В отличие от AiProviderConfig (исторический местный/
// внешний провайдер) умеет ссылаться на любые транспорты и хранится списком.
//
// kind:
//   "opencode"          — OpenCode ACP-процесс (stdio JSON-RPC), ключи берутся
//                         из ~/.config/opencode, IDE их не дублирует;
//   "ollama"            — локальный Ollama через LocalAiManager (/api/chat);
//   "openai-compatible" — прямой HTTP к OpenAI-совместимому /chat/completions.
struct AiProviderEntry {
    QString     id;                // стабильный идентификатор (латиница/дефисы)
    QString     label;             // "OpenCode (RouterAI)" — как в шапке
    QString     kind = QStringLiteral("opencode");
    QString     baseUrl;           // только для HTTP-транспортов
    QStringList models;            // полный список моделей агента
    QString     defaultModel;      // модель по умолчанию
    int         contextTokens = 200000;
    bool        enabled = true;    // виден в списке «Choose AI Agent»
    QString     lastUsedModel;     // последняя модель этой сессии агента

    // Удобный доступ к модели, которую надо подставлять по умолчанию.
    QString effectiveModel() const
    {
        if (!lastUsedModel.isEmpty()) return lastUsedModel;
        if (!defaultModel.isEmpty())  return defaultModel;
        return models.isEmpty() ? QString() : models.first();
    }
};

// Шаблон быстрой команды для выпадающего списка «⚡ Команды».
struct AiQuickCommand {
    QString name;
    QString prompt;
};

// Режим работы агента (кнопка слева от комбобокса модели в панели ввода).
//   Plan  — агент только читает и анализирует: запросы разрешений на запись
//           файлов (write/edit/patch) отклоняются автоматически;
//   Build — обычная работа: агент правит код, разрешения спрашиваются у
//           пользователя как раньше.
// Значение живёт в ai_settings.json (поле "agentMode") и переживает перезапуск.
namespace AiAgentMode {
enum Mode { Plan = 0, Build = 1 };

QString key(Mode mode);            // "plan" | "build"
QString label(Mode mode);          // "Plan" | "Build"
Mode    fromKey(const QString &k, Mode def = Build);
} // namespace AiAgentMode

struct AiSettings {
    // --- Провайдеры ---
    QString activeProvider = QStringLiteral("local");   // "local" | "remote"
    AiProviderConfig local;
    AiProviderConfig remote;

    // --- Агенты (версия 2, экран «Choose AI Agent») ---
    QList<AiProviderEntry> agents;
    QString activeAgentId;          // id выбранного агента ("" — не выбран)

    // --- Агент: режим и модель последнего чата ---
    int agentMode = AiAgentMode::Build;   // кнопка Plan/Build в панели ввода
    // Последние сессии по агенту (id агента → id сессий, новые сверху).
    // Ими наполняется комбобокс «недавние сессии» в шапке чата.
    QHash<QString, QStringList> recentSessions;
    // Сколько последних сессий помнить на агента.
    static constexpr int kMaxRecentSessions = 10;
    // Запомнить сессию как последнюю для агента (дедуп, ограничение длины).
    void rememberSession(const QString &agentId, const QString &sessionId);

    // --- Сбор контекста ---
    bool attachSelection    = true;
    bool sendDiagnostics    = true;
    bool readLog            = false;
    int  maxTokens          = 32768;
    int  maxFileLines       = 500;
    bool sendOnEnter        = true;
    bool autoScroll         = true;
    // Авто-подтверждение записи файлов агентом (ACP): работает только в
    // режиме Build и только для путей внутри открытого проекта.
    bool autoApproveWrites  = false;
    // Кнопка «Копировать» у ответов агента в истории чата.
    bool copyAssistantReplies = true;

    // --- Генерация ---
    QString systemPrompt;
    double  temperature   = 0.2;
    int     localTimeout  = 60;   // секунды
    int     remoteTimeout = 15;   // секунды
    bool    stream        = true;

    // --- Быстрые команды ---
    QList<AiQuickCommand> commands;

    // Заполняет поля значениями по умолчанию (в т.ч. дефолтный набор команд
    // и системный промпт). Вызывается в конструкторе/при отсутствии файла.
    void applyDefaults();

    // Загрузка/сохранение JSON. Пустой path — Config/ai_settings.json.
    bool load(const QString &path = QString());
    bool save(const QString &path = QString()) const;

    // Абсолютный путь к файлу настроек по умолчанию.
    static QString defaultPath();

    // Провайдер по его роли ("local"/"remote").
    AiProviderConfig &provider(const QString &type);
    const AiProviderConfig &provider(const QString &type) const;

    // Агент по id (nullptr — не найден).
    AiProviderEntry *agentById(const QString &id);
    const AiProviderEntry *agentById(const QString &id) const;
    // Активный агент или nullptr, если не выбран/удалён.
    AiProviderEntry *activeAgent();
    const AiProviderEntry *activeAgent() const;
    // Миграция v1 → v2: если agents пуст, синтезировать из local/remote.
    void ensureAgentsMigrated();

    QJsonObject toJson() const;
    static AiSettings fromJson(const QJsonObject &obj);
};

// --- Системное хранилище ключей (libsecret через secret-tool) ---
namespace AiSecrets {
// Идентификаторы секрета. Вынесены сюда, чтобы позже можно было сменить
// метку без миграции данных в остальном коде.
QString serviceName();          // "pytorch-studio.ai"
QString defaultUser();          // "remote"

// Сохранить/прочитать/удалить секрет. Пустой user — defaultUser().
bool    store(const QString &secret, const QString &user = QString());
QString lookup(const QString &user = QString());
bool    remove(const QString &user = QString());
bool    hasSecret(const QString &user = QString());
// Ключ из ~/.config/opencode/opencode.json (поддержка "{file:...}").
QString opencodeApiKey();
// Ключ для внешнего HTTP: своя секретница, иначе — ключ OpenCode.
QString effectiveRemoteKey();
} // namespace AiSecrets

#endif // AISETTINGS_H
