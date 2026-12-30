#include "ollamatransport.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrl>
#include <QTimer>
#include <QDebug>

namespace {
// Таймаут синхронных запросов (version/ps/tags) — чтобы UI не подвис.
constexpr int kSyncTimeoutMs = 1500;
} // namespace

OllamaTransport::OllamaTransport(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
}

OllamaTransport::~OllamaTransport()
{
    this->stop();
}

void OllamaTransport::start(const QString &baseUrl, int timeoutMs)
{
    this->stop();

    // Нормализуем: без завершающего '/', без /api, без /v1.
    QString url = baseUrl.trimmed();
    if (url.isEmpty()) url = QStringLiteral("http://127.0.0.1:11434");
    while (url.endsWith(QLatin1Char('/'))) url.chop(1);
    if (url.endsWith(QStringLiteral("/api"))) url.chop(4);
    if (url.endsWith(QStringLiteral("/v1")))  url.chop(3);
    this->m_baseUrl = url;

    emit this->logLine(QStringLiteral("$ ollama %1").arg(this->m_baseUrl));

    // Проверка живости сервера: /api/version.
    QNetworkRequest req(QUrl(this->m_baseUrl + QStringLiteral("/api/version")));
    req.setTransferTimeout(timeoutMs);
    QNetworkReply *reply = this->m_net->get(req);

    auto *guard = new QTimer(reply);
    guard->setSingleShot(true);
    guard->setInterval(timeoutMs + 500);
    connect(guard, &QTimer::timeout, reply, &QNetworkReply::abort);
    guard->start();

    connect(reply, &QNetworkReply::finished, this, [this, reply, timeoutMs]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            const QString err = reply->errorString();
            emit this->logLine(QStringLiteral("✗ Ollama недоступен: %1").arg(err));
            emit this->errorOccurred(
                QStringLiteral("Ollama не отвечает (%1).\n"
                               "Запустите: ollama serve").arg(err));
            this->m_ready = false;
            emit this->stopped(1, err);
            return;
        }

        const QJsonObject obj =
            QJsonDocument::fromJson(reply->readAll()).object();
        const QString ver = obj.value(QStringLiteral("version")).toString();
        emit this->logLine(QStringLiteral("✓ Ollama %1 (%2)")
                               .arg(ver.isEmpty() ? QStringLiteral("ok") : ver,
                                    this->m_baseUrl));
        this->m_ready = true;
        Q_UNUSED(timeoutMs);
        emit this->ready();
    });
}

void OllamaTransport::stop()
{
    if (this->m_idleGuard) this->m_idleGuard->stop();
    if (this->m_chatReply) {
        QNetworkReply *r = this->m_chatReply;
        this->m_chatReply = nullptr;
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }
    this->m_streamBuffer.clear();
    this->m_ready = false;
    this->m_activeModel.clear();
    this->m_cancelled = false;
}

// ---------------------------------------------------------------------------
//  Списки моделей
// ---------------------------------------------------------------------------
void OllamaTransport::listModels()
{
    if (!this->m_ready) return;

    QNetworkRequest req(QUrl(this->m_baseUrl + QStringLiteral("/api/tags")));
    req.setTransferTimeout(kSyncTimeoutMs * 3);
    QNetworkReply *reply = this->m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit this->logLine(QStringLiteral("✗ /api/tags: %1").arg(reply->errorString()));
            return;
        }
        const QJsonArray models =
            QJsonDocument::fromJson(reply->readAll()).object()
                .value(QStringLiteral("models")).toArray();

        QStringList names;
        for (const QJsonValue &v : models) {
            const QString name = v.toObject().value(QStringLiteral("name")).toString();
            if (!name.isEmpty()) names << name;
        }
        emit this->logLine(QStringLiteral("✓ /api/tags: %1 моделей").arg(names.size()));
        emit this->modelsListed(names);
    });
}

void OllamaTransport::listLoadedModels()
{
    if (!this->m_ready) return;

    QNetworkRequest req(QUrl(this->m_baseUrl + QStringLiteral("/api/ps")));
    req.setTransferTimeout(kSyncTimeoutMs * 3);
    QNetworkReply *reply = this->m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit this->sessionsListed(QJsonArray());
            return;
        }
        const QJsonArray loaded =
            QJsonDocument::fromJson(reply->readAll()).object()
                .value(QStringLiteral("models")).toArray();

        // Модель, загруженная в память, = «сессия» локального чата.
        QJsonArray sessions;
        for (const QJsonValue &v : loaded) {
            const QJsonObject m = v.toObject();
            const QString name = m.value(QStringLiteral("name")).toString();
            if (name.isEmpty()) continue;
            QJsonObject s;
            s[QStringLiteral("sessionId")] = name;   // id = имя модели
            s[QStringLiteral("title")]     = name;
            s[QStringLiteral("cwd")]       = QString();
            s[QStringLiteral("updatedAt")] = m.value(QStringLiteral("modified_at")).toString();
            sessions.append(s);
        }
        emit this->sessionsListed(sessions);
    });
}

// Асинхронная проверка «модель загружена»: синхронное ожидание в GUI-потоке
// (waitForReadyRead на reply от временного QNetworkAccessManager) подвешивало
// интерфейс на таймаут при каждом Send с выгруженной моделью.
// Результат приходит в callback в том же потоке.
void OllamaTransport::isModelLoadedAsync(const QString &model,
                                         std::function<void(bool)> callback,
                                         int timeoutMs)
{
    if (this->m_baseUrl.isEmpty() || model.isEmpty()) {
        if (callback) callback(false);
        return;
    }

    QNetworkRequest req(QUrl(this->m_baseUrl + QStringLiteral("/api/ps")));
    req.setTransferTimeout(timeoutMs);
    QNetworkReply *reply = this->m_net->get(req);

    auto *guard = new QTimer(reply);
    guard->setSingleShot(true);
    guard->setInterval(timeoutMs);
    connect(guard, &QTimer::timeout, reply, &QNetworkReply::abort);
    guard->start();

    connect(reply, &QNetworkReply::finished, this,
            [reply, model, callback = std::move(callback)]() {
        reply->deleteLater();
        bool loaded = false;
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonArray models =
                QJsonDocument::fromJson(reply->readAll()).object()
                    .value(QStringLiteral("models")).toArray();
            for (const QJsonValue &v : models) {
                if (v.toObject().value(QStringLiteral("name")).toString() == model) {
                    loaded = true;
                    break;
                }
            }
        }
        if (callback) callback(loaded);
    });
}

// ---------------------------------------------------------------------------
//  Промпт (стрим NDJSON)
// ---------------------------------------------------------------------------
void OllamaTransport::setNumCtx(int numCtx)
{
    // Меньше 512 токенов окно смысла не имеет; больше — забота пользователя.
    this->m_numCtx = qBound(512, numCtx, 131072);
}

void OllamaTransport::setIdleTimeout(int idleTimeoutMs)
{
    this->m_idleTimeoutMs = qMax(0, idleTimeoutMs);
}

QJsonObject OllamaTransport::buildOptions() const
{
    // num_ctx из настроек («Макс. токенов контекста»): раньше было
    // захардкожено на 16384, и поле в диалоге ни на что не влияло.
    QJsonObject opts;
    opts[QStringLiteral("num_ctx")] = this->m_numCtx;
    return opts;
}

void OllamaTransport::prompt(const QString &model, const QJsonArray &history,
                             const QJsonArray &context)
{
    if (!this->m_ready) {
        emit this->errorOccurred(QStringLiteral("Ollama не подключён"));
        return;
    }
    if (model.isEmpty()) {
        emit this->errorOccurred(QStringLiteral("Модель не выбрана"));
        return;
    }

    // Предыдущий стрим мог не завершиться — гасим.
    if (this->m_chatReply) {
        QNetworkReply *r = this->m_chatReply;
        this->m_chatReply = nullptr;
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }

    this->m_activeModel  = model;
    this->m_inputTokens  = 0;
    this->m_outputTokens = 0;
    this->m_cancelled    = false;
    this->m_streamBuffer.clear();

    // messages: сначала контекст (system/текст), затем история диалога.
    QJsonArray messages;
    for (const QJsonValue &v : context) {
        const QString text = v.toString();
        if (text.isEmpty()) continue;
        QJsonObject m;
        m[QStringLiteral("role")]    = QStringLiteral("system");
        m[QStringLiteral("content")] = text;
        messages.append(m);
    }
    for (const QJsonValue &v : history) {
        const QJsonObject m = v.toObject();
        if (m.value(QStringLiteral("content")).toString().isEmpty()) continue;
        messages.append(m);
    }

    QJsonObject body;
    body[QStringLiteral("model")]    = model;
    body[QStringLiteral("messages")] = messages;
    body[QStringLiteral("stream")]   = true;
    body[QStringLiteral("options")]  = this->buildOptions();

    QNetworkRequest req(QUrl(this->m_baseUrl + QStringLiteral("/api/chat")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // Общий transferTimeout не ставим: локальная модель легитимно думает
    // минуты до первого токена. Вместо него — сторож «нет ни одного байта
    // данных» (idle-таймаут из настроек), который сбрасывается на каждом
    // readyRead. Так зависший сервер обрывается, а долгая генерация — нет.
    req.setTransferTimeout(0);

    emit this->logLine(QStringLiteral("→ /api/chat (%1, %2 сообщений, num_ctx=%3)")
                           .arg(model)
                           .arg(messages.size())
                           .arg(this->m_numCtx));

    QNetworkReply *reply = this->m_net->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    this->m_chatReply = reply;

    this->armIdleGuard(reply);

    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (reply != this->m_chatReply) return;
        this->armIdleGuard(reply);          // данные идут — отсчёт заново

        this->m_streamBuffer += reply->readAll();

        // NDJSON: один объект JSON на строку.
        int nl;
        while ((nl = this->m_streamBuffer.indexOf('\n')) >= 0) {
            const QByteArray line = this->m_streamBuffer.left(nl).trimmed();
            this->m_streamBuffer.remove(0, nl + 1);
            if (!line.isEmpty()) this->handleStreamChunk(line);
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply != this->m_chatReply) { reply->deleteLater(); return; }
        this->m_chatReply = nullptr;

        // Дошло без завершающей строки — обработаем остаток.
        const QByteArray rest = this->m_streamBuffer.trimmed();
        this->m_streamBuffer.clear();
        if (!rest.isEmpty()) this->handleStreamChunk(rest);

        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError && !this->m_cancelled) {
            const QString err = reply->errorString();
            emit this->logLine(QStringLiteral("✗ /api/chat: %1").arg(err));
            emit this->errorOccurred(QStringLiteral("Ошибка Ollama: %1").arg(err));
            this->finishPrompt(QStringLiteral("error"), false);
            return;
        }
        this->finishPrompt(this->m_cancelled ? QStringLiteral("cancelled")
                                             : QStringLiteral("end_turn"),
                           !this->m_cancelled);
    });
}

void OllamaTransport::handleStreamChunk(const QByteArray &line)
{
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return;

    const QJsonObject obj = doc.object();

    if (obj.contains(QStringLiteral("error"))) {
        const QString msg = obj.value(QStringLiteral("error")).toString();
        emit this->logLine(QStringLiteral("✗ %1").arg(msg));
        emit this->errorOccurred(msg);
        return;
    }

    // usage-подобные поля.
    if (obj.contains(QStringLiteral("prompt_eval_count")))
        this->m_inputTokens = obj.value(QStringLiteral("prompt_eval_count")).toInt();
    if (obj.contains(QStringLiteral("eval_count")))
        this->m_outputTokens = obj.value(QStringLiteral("eval_count")).toInt();

    const QJsonObject message = obj.value(QStringLiteral("message")).toObject();
    const QString text = message.value(QStringLiteral("content")).toString();
    if (!text.isEmpty()) {
        // Приводим к формату ACP-обновления, который уже умеет контроллер.
        QJsonObject content;
        content[QStringLiteral("type")] = QStringLiteral("text");
        content[QStringLiteral("text")] = text;

        QJsonObject update;
        update[QStringLiteral("sessionUpdate")] = QStringLiteral("agent_message_chunk");
        update[QStringLiteral("content")]       = content;
        emit this->updateReceived(this->m_activeModel, update);
    }
}

void OllamaTransport::armIdleGuard(QNetworkReply *reply)
{
    if (this->m_idleTimeoutMs <= 0 || !reply) {
        if (this->m_idleGuard) this->m_idleGuard->stop();
        return;
    }

    if (!this->m_idleGuard) {
        this->m_idleGuard = new QTimer(this);
        this->m_idleGuard->setSingleShot(true);
        connect(this->m_idleGuard, &QTimer::timeout, this, [this]() {
            QNetworkReply *r = this->m_chatReply;
            if (!r) return;
            emit this->logLine(
                QStringLiteral("✗ /api/chat: нет данных %1 c — обрыв (idle-таймаут)")
                    .arg(this->m_idleTimeoutMs / 1000));
            r->abort();
        });
    }

    this->m_idleGuard->start(this->m_idleTimeoutMs);
}

void OllamaTransport::finishPrompt(const QString &stopReason, bool ok)
{
    if (this->m_idleGuard) this->m_idleGuard->stop();

    QJsonObject usage;
    usage[QStringLiteral("inputTokens")]  = this->m_inputTokens;
    usage[QStringLiteral("outputTokens")] = this->m_outputTokens;

    emit this->logLine(QStringLiteral("✓ /api/chat: %1 (in %2 / out %3)")
                           .arg(stopReason).arg(this->m_inputTokens)
                           .arg(this->m_outputTokens));
    Q_UNUSED(ok);
    emit this->promptFinished(this->m_activeModel, stopReason, usage);
}

void OllamaTransport::cancel()
{
    if (!this->m_chatReply) return;
    this->m_cancelled = true;
    this->m_chatReply->abort();   // finished придёт с OperationCanceledError
    emit this->logLine(QStringLiteral("→ /api/chat: отмена"));
}
