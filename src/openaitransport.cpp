#include "openaitransport.h"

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
// Таймаут служебных запросов (/models) — чтобы UI не подвис.
constexpr int kSyncTimeoutMs = 5000;
// Префикс строки Server-Sent Events.
constexpr char kSseDataPrefix[] = "data:";
} // namespace

OpenAiTransport::OpenAiTransport(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
    // Сторож «нет ни одного байта данных» — общий на все промпты.
    this->m_idleGuard = new QTimer(this);
    this->m_idleGuard->setSingleShot(true);
    connect(this->m_idleGuard, &QTimer::timeout, this, [this]() {
        QNetworkReply *r = this->m_chatReply;
        if (!r) return;
        emit this->logLine(
            QStringLiteral("✗ /chat/completions: нет данных %1 c — обрыв (idle-таймаут)")
                .arg(this->m_idleTimeoutMs / 1000));
        r->abort();
    });
}

OpenAiTransport::~OpenAiTransport()
{
    this->stop();
}

void OpenAiTransport::setApiKey(const QString &key)
{
    this->m_apiKey = key.trimmed();
}

void OpenAiTransport::setTemperature(double temperature)
{
    // Диапазон OpenAI API: 0..2. Для кода низкая температура уместнее.
    this->m_temperature = qBound(0.0, temperature, 2.0);
}

void OpenAiTransport::setIdleTimeout(int idleTimeoutMs)
{
    this->m_idleTimeoutMs = qMax(0, idleTimeoutMs);
}

QString OpenAiTransport::completionUrl() const
{
    return this->m_baseUrl + QStringLiteral("/chat/completions");
}

// ---------------------------------------------------------------------------
//  Подключение
// ---------------------------------------------------------------------------
void OpenAiTransport::start(const QString &baseUrl, const QString &model,
                            int timeoutMs)
{
    this->stop();

    // Нормализуем: без завершающего '/' (путь /v1 сохраняем — он часть API).
    QString url = baseUrl.trimmed();
    if (url.isEmpty()) url = QStringLiteral("https://routerai.ru/api/v1");
    while (url.endsWith(QLatin1Char('/'))) url.chop(1);
    this->m_baseUrl = url;
    this->m_activeModel = model;

    emit this->logLine(QStringLiteral("$ openai-compatible %1").arg(this->m_baseUrl));

    if (this->m_apiKey.isEmpty()) {
        const QString msg = QStringLiteral(
            "API-ключ не задан.\n"
            "Откройте настройки ИИ → «Провайдеры» и сохраните ключ для внешнего API.");
        emit this->logLine(QStringLiteral("✗ %1").arg(msg.split(QLatin1Char('\n')).first()));
        emit this->errorOccurred(msg);
        this->m_ready = false;
        emit this->stopped(1, msg);
        return;
    }

    // Проверка живости и ключа: GET /models (401 → ключ неверен).
    QNetworkRequest req(QUrl(this->m_baseUrl + QStringLiteral("/models")));
    req.setRawHeader("Authorization", QByteArray("Bearer ") + this->m_apiKey.toUtf8());
    req.setTransferTimeout(timeoutMs);
    QNetworkReply *reply = this->m_net->get(req);

    auto *guard = new QTimer(reply);
    guard->setSingleShot(true);
    guard->setInterval(timeoutMs + 500);
    connect(guard, &QTimer::timeout, reply, &QNetworkReply::abort);
    guard->start();

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply->error() != QNetworkReply::NoError) {
            const QString msg = this->describeHttpError(reply);
            reply->deleteLater();
            emit this->logLine(QStringLiteral("✗ %1").arg(msg));
            emit this->errorOccurred(msg);
            this->m_ready = false;
            emit this->stopped(1, msg);
            return;
        }

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        reply->deleteLater();

        const QJsonArray data = obj.value(QStringLiteral("data")).toArray();
        emit this->logLine(QStringLiteral("✓ внешний API доступен (%1) · моделей: %2")
                               .arg(this->m_baseUrl)
                               .arg(data.size()));

        this->m_ready = true;
        emit this->ready();
    });
}

void OpenAiTransport::stop()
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
    this->m_doneSeen = false;
}

// ---------------------------------------------------------------------------
//  Список моделей
// ---------------------------------------------------------------------------
void OpenAiTransport::listModels()
{
    if (!this->m_ready) return;

    QNetworkRequest req(QUrl(this->m_baseUrl + QStringLiteral("/models")));
    req.setRawHeader("Authorization", QByteArray("Bearer ") + this->m_apiKey.toUtf8());
    req.setTransferTimeout(kSyncTimeoutMs);
    QNetworkReply *reply = this->m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply->error() != QNetworkReply::NoError) {
            const QString err = reply->errorString();
            reply->deleteLater();
            emit this->logLine(QStringLiteral("✗ /models: %1").arg(err));
            return;
        }
        const QJsonArray data = QJsonDocument::fromJson(reply->readAll())
                                    .object()
                                    .value(QStringLiteral("data")).toArray();
        reply->deleteLater();

        QStringList names;
        for (const QJsonValue &v : data) {
            const QString id = v.toObject().value(QStringLiteral("id")).toString();
            if (!id.isEmpty()) names << id;
        }
        emit this->logLine(QStringLiteral("✓ /models: %1 моделей").arg(names.size()));
        emit this->modelsListed(names);
    });
}

void OpenAiTransport::isModelLoadedAsync(const QString &model,
                                         std::function<void(bool)> callback,
                                         int timeoutMs)
{
    // У внешнего провайдера нет «памяти под модель»: она доступна по запросу.
    Q_UNUSED(model);
    Q_UNUSED(timeoutMs);
    if (callback) callback(this->m_ready);
}

// ---------------------------------------------------------------------------
//  Промпт (стрим SSE)
// ---------------------------------------------------------------------------
void OpenAiTransport::prompt(const QString &model, const QJsonArray &history,
                             const QJsonArray &context)
{
    if (!this->m_ready) {
        emit this->errorOccurred(QStringLiteral("Внешний API не подключён"));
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
    this->m_doneSeen     = false;
    this->m_streamBuffer.clear();

    // messages: сначала контекст (system), затем история диалога.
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
    body[QStringLiteral("model")]       = model;
    body[QStringLiteral("messages")]    = messages;
    body[QStringLiteral("stream")]      = true;
    body[QStringLiteral("temperature")] = this->m_temperature;

    QNetworkRequest req(QUrl(this->completionUrl()));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Authorization", QByteArray("Bearer ") + this->m_apiKey.toUtf8());
    req.setRawHeader("Accept", "text/event-stream");
    // Общий transferTimeout не ставим: внешний API может думать десятки
    // секунд до первого токена. Вместо него — idle-сторож, сбрасываемый на
    // каждом readyRead.
    req.setTransferTimeout(0);

    emit this->logLine(QStringLiteral("→ /chat/completions (%1, %2 сообщений)")
                           .arg(model)
                           .arg(messages.size()));

    QNetworkReply *reply = this->m_net->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    this->m_chatReply = reply;

    this->armIdleGuard(reply);

    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (reply != this->m_chatReply) return;
        this->armIdleGuard(reply);          // данные идут — отсчёт заново

        this->m_streamBuffer += reply->readAll();

        // SSE: события разделены переводами строк; полезная строка — "data:".
        int nl;
        while ((nl = this->m_streamBuffer.indexOf('\n')) >= 0) {
            QByteArray line = this->m_streamBuffer.left(nl);
            this->m_streamBuffer.remove(0, nl + 1);
            if (line.endsWith('\r')) line.chop(1);
            this->handleSseLine(line);
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply != this->m_chatReply) { reply->deleteLater(); return; }
        this->m_chatReply = nullptr;
        if (this->m_idleGuard) this->m_idleGuard->stop();

        // Остаток без финального перевода строки.
        const QByteArray rest = this->m_streamBuffer;
        this->m_streamBuffer.clear();
        if (!rest.trimmed().isEmpty()) this->handleSseLine(rest);

        // Ошибку читаем ДО deleteLater, иначе reply уже может быть уничтожен.
        const QNetworkReply::NetworkError errCode = reply->error();
        const QString errText = reply->errorString();
        reply->deleteLater();

        if (errCode != QNetworkReply::NoError && !this->m_cancelled) {
            const QString msg = QStringLiteral("Ошибка внешнего API: %1").arg(errText);
            emit this->logLine(QStringLiteral("✗ /chat/completions: %1").arg(errText));
            emit this->errorOccurred(msg);
            emit this->logLine(QStringLiteral("✓ /chat/completions: error (in %1 / out %2)")
                                   .arg(this->m_inputTokens).arg(this->m_outputTokens));
            emit this->promptFinished(this->m_activeModel, QStringLiteral("error"),
                                      QJsonObject{{QStringLiteral("inputTokens"), this->m_inputTokens},
                                                  {QStringLiteral("outputTokens"), this->m_outputTokens}});
            return;
        }
        this->finishPrompt(this->m_cancelled ? QStringLiteral("cancelled")
                                             : QStringLiteral("end_turn"));
    });
}

void OpenAiTransport::cancel()
{
    if (!this->m_chatReply) return;
    this->m_cancelled = true;
    emit this->logLine(QStringLiteral("· отмена запроса"));
    this->m_chatReply->abort();
}

void OpenAiTransport::handleSseLine(const QByteArray &rawLine)
{
    const QByteArray line = rawLine.trimmed();
    if (line.isEmpty()) return;                     // разделитель событий
    if (!line.startsWith(kSseDataPrefix)) return;   // "event:", ":ping" и т.п.

    QByteArray payload = line.mid(int(sizeof(kSseDataPrefix) - 1)).trimmed();
    if (payload.isEmpty()) return;

    // Терминатор потока OpenAI-совместимых API.
    if (payload == "[DONE]") {
        this->m_doneSeen = true;
        return;
    }
    this->handlePayload(payload);
}

void OpenAiTransport::handlePayload(const QByteArray &payload)
{
    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        // Не JSON — диагностика из потока, не повод рвать соединение.
        return;
    }

    const QJsonObject obj = doc.object();

    // Ошибка внутри потока: {"error":{"message":...,"code":...}}.
    if (obj.contains(QStringLiteral("error"))) {
        const QJsonValue ev = obj.value(QStringLiteral("error"));
        const QString msg = ev.isObject()
            ? ev.toObject().value(QStringLiteral("message")).toString()
            : ev.toString();
        const QString text = msg.isEmpty() ? QStringLiteral("неизвестная ошибка API") : msg;
        emit this->logLine(QStringLiteral("✗ %1").arg(text));
        emit this->errorOccurred(text);
        if (this->m_chatReply) this->m_chatReply->abort();
        return;
    }

    // usage приходит последним чанком (при stream_options.include_usage).
    if (obj.contains(QStringLiteral("usage"))) {
        const QJsonObject u = obj.value(QStringLiteral("usage")).toObject();
        if (u.contains(QStringLiteral("prompt_tokens")))
            this->m_inputTokens = u.value(QStringLiteral("prompt_tokens")).toInt();
        if (u.contains(QStringLiteral("completion_tokens")))
            this->m_outputTokens = u.value(QStringLiteral("completion_tokens")).toInt();
    }

    const QJsonArray choices = obj.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty()) return;

    const QJsonObject choice = choices.first().toObject();
    const QJsonObject delta  = choice.value(QStringLiteral("delta")).toObject();
    const QString text = delta.value(QStringLiteral("content")).toString();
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

void OpenAiTransport::armIdleGuard(QNetworkReply *reply)
{
    if (this->m_idleTimeoutMs <= 0 || !reply) {
        if (this->m_idleGuard) this->m_idleGuard->stop();
        return;
    }
    this->m_idleGuard->start(this->m_idleTimeoutMs);
}

void OpenAiTransport::finishPrompt(const QString &stopReason)
{
    if (this->m_idleGuard) this->m_idleGuard->stop();

    QJsonObject usage;
    usage[QStringLiteral("inputTokens")]  = this->m_inputTokens;
    usage[QStringLiteral("outputTokens")] = this->m_outputTokens;

    emit this->logLine(QStringLiteral("✓ /chat/completions: %1 (in %2 / out %3)")
                           .arg(stopReason).arg(this->m_inputTokens)
                           .arg(this->m_outputTokens));
    emit this->promptFinished(this->m_activeModel, stopReason, usage);
}

QString OpenAiTransport::describeHttpError(QNetworkReply *reply) const
{
    if (!reply) return QStringLiteral("внешний API недоступен");

    // Тело ответа может содержать {"error":{"message":...}}.
    const QByteArray body = reply->readAll();
    QString apiMessage;
    if (!body.isEmpty()) {
        const QJsonObject obj = QJsonDocument::fromJson(body).object();
        const QJsonValue ev = obj.value(QStringLiteral("error"));
        if (ev.isObject())
            apiMessage = ev.toObject().value(QStringLiteral("message")).toString();
        else if (ev.isString())
            apiMessage = ev.toString();
        if (apiMessage.isEmpty())
            apiMessage = obj.value(QStringLiteral("message")).toString();
    }

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString reason = reply->errorString();

    QString msg;
    switch (status) {
    case 401:
    case 403:
        msg = QStringLiteral("Внешний API отклонил ключ (HTTP %1). Проверьте ключ в настройках ИИ.")
                  .arg(status);
        break;
    case 402:
        msg = QStringLiteral("Недостаточно средств на счёте внешнего API (HTTP 402).");
        break;
    case 404:
        msg = QStringLiteral("Эндпоинт или модель не найдены (HTTP 404). Проверьте baseUrl и имя модели.");
        break;
    case 429:
        msg = QStringLiteral("Превышен лимит запросов внешнего API (HTTP 429). Повторите позже.");
        break;
    default:
        if (status >= 500)
            msg = QStringLiteral("Внешний API вернул ошибку сервера (HTTP %1).").arg(status);
        else if (status > 0)
            msg = QStringLiteral("Внешний API вернул ошибку HTTP %1: %2").arg(status).arg(reason);
        else
            msg = QStringLiteral("Внешний API не отвечает: %1").arg(reason);
        break;
    }

    if (!apiMessage.isEmpty())
        msg += QStringLiteral("\n%1").arg(apiMessage);
    return msg;
}
