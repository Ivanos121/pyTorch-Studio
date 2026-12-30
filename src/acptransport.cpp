#include "acptransport.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTimer>
#include <QDebug>

// ---------------------------------------------------------------------------
//  Вспомогательное: маскирование секретов в диагностических строках.
//  Ключи приходят из OpenCode-конфига; в логи IDE попадать не должны.
// ---------------------------------------------------------------------------
QString AcpTransport::maskSecrets(const QString &text)
{
    static const QRegularExpression re(
        QStringLiteral("(sk-[A-Za-z0-9_\\-]{6})[A-Za-z0-9_\\-]+"));
    QString out = text;
    out.replace(re, QStringLiteral("\\1***"));
    return out;
}

AcpTransport::AcpTransport(QObject *parent)
    : QObject(parent)
{
}

AcpTransport::~AcpTransport()
{
    this->stop();
}

bool AcpTransport::isRunning() const
{
    return this->m_proc
           && this->m_proc->state() != QProcess::NotRunning;
}

// ---------------------------------------------------------------------------
//  Запуск процесса + initialize
// ---------------------------------------------------------------------------
void AcpTransport::start(const QString &cwd, int timeoutMs)
{
    // Повторный старт при живом процессе: НЕ молчим (иначе вызывающий
    // остаётся в состоянии «подключаюсь» навсегда — именно это давало
    // вечный спиннер «Connecting…» после «+ Add Chat»).
    if (this->isRunning()) {
        if (this->m_ready) {
            emit this->logLine(QStringLiteral("ACP уже готов, повторный старт не нужен."));
            emit this->ready();
            return;
        }
        // Процесс жив, но initialize не проходил (или подвис) — переотправляем
        // рукопожатие в тот же процесс, второй не плодим.
        emit this->logLine(QStringLiteral("ACP уже запущен, повторный старт пропущен —"
                                          " повторяем initialize."));
        this->handshake(timeoutMs);
        return;
    }

    this->m_cwd        = cwd;
    this->m_projectCwd = cwd;
    this->m_ready      = false;
    this->m_capabilities = QJsonObject();

    this->m_proc = new QProcess(this);
    this->m_proc->setProcessChannelMode(QProcess::SeparateChannels);
    if (!cwd.isEmpty() && QFileInfo(cwd).isDir())
        this->m_proc->setWorkingDirectory(cwd);

    connect(this->m_proc, &QProcess::readyReadStandardOutput,
            this, &AcpTransport::onReadyReadStdOut);
    connect(this->m_proc, &QProcess::readyReadStandardError,
            this, &AcpTransport::onReadyReadStdErr);
    connect(this->m_proc, &QProcess::finished,
            this, &AcpTransport::onProcessFinished);
    connect(this->m_proc, &QProcess::errorOccurred,
            this, &AcpTransport::onProcessError);

    emit this->logLine(QStringLiteral("$ opencode acp"));
    emit this->logLine(QStringLiteral("  cwd: %1").arg(cwd));

    this->m_proc->start(QStringLiteral("opencode"), {QStringLiteral("acp")});
    if (!this->m_proc->waitForStarted(5000)) {
        const QString err = this->m_proc->errorString();
        emit this->logLine(QStringLiteral("✗ Не удалось запустить opencode: %1").arg(err));
        emit this->errorOccurred(
            QStringLiteral("Не удалось запустить «opencode acp»: %1").arg(err));
        this->stop();
        return;
    }

    emit this->logLine(QStringLiteral("  процесс запущен (pid %1)")
                           .arg(this->m_proc->processId()));

    this->handshake(timeoutMs);
}

// initialize + сторожевой таймаут. Вынесено отдельно: повторный start() к
// живому процессу должен проделать ровно то же, что и первый запуск.
void AcpTransport::handshake(int timeoutMs)
{
    QJsonObject caps;
    QJsonObject fs;
    fs["readTextFile"]  = true;
    fs["writeTextFile"] = true;
    caps["fs"] = fs;

    QJsonObject params;
    params["protocolVersion"]     = 1;
    params["clientCapabilities"]  = caps;

    const int id = this->sendRequest(QStringLiteral("initialize"), params);
    if (id < 0) {
        emit this->errorOccurred(QStringLiteral("ACP: процесс не принимает запросы"));
        this->stop();
        return;
    }

    // Таймаут на initialize (не блокируем UI).
    QTimer::singleShot(timeoutMs, this, [this, id]() {
        if (this->m_ready || !this->m_pending.contains(id)) return;
        this->m_pending.remove(id);
        emit this->logLine(QStringLiteral("✗ initialize не ответил за отведённое время"));
        emit this->errorOccurred(QStringLiteral("ACP не ответил на initialize"));
        this->stop();
    });
}

void AcpTransport::stop()
{
    // В `opencode acp` — один сервер на один клиент: после закрытия забираем
    // его с собой, иначе следующий запуск получит «address in use»/логины.
    if (!this->m_proc) return;

    // deleteLater() из onProcessFinished мог уже поставить объект в очередь на
    // удаление; повторно удалять нельзя.
    QProcess *proc = this->m_proc;
    this->m_proc = nullptr;

    if (proc->state() != QProcess::NotRunning) {
        proc->terminate();
        if (!proc->waitForFinished(2000))
            proc->kill();
    }
    // Отключаемся от процесса, чтобы его сигналы не пришли в умирающий объект.
    proc->disconnect(this);
    proc->deleteLater();

    this->m_ready = false;
    this->m_stdoutBuffer.clear();
    this->m_pending.clear();
    this->m_promptSession.clear();
    this->m_permissionIds.clear();
}

// ---------------------------------------------------------------------------
//  Отправка JSON-RPC
// ---------------------------------------------------------------------------
int AcpTransport::sendRequest(const QString &method, const QJsonObject &params)
{
    if (!this->m_proc || this->m_proc->state() == QProcess::NotRunning)
        return -1;

    const int id = ++this->m_nextId;
    QJsonObject msg;
    msg["jsonrpc"] = QStringLiteral("2.0");
    msg["id"]      = id;
    msg["method"]  = method;
    msg["params"]  = params;

    const QByteArray line = QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n';
    // S4: без waitForBytesWritten() — синхронное ожидание в GUI-потоке даёт
    // до 500 мс лага на сообщение при забитом пайпе. QProcess ставит байты
    // в очередь и пишет их в своём цикле событий.
    this->m_proc->write(line);

    this->m_pending.insert(id, method);
    return id;
}

void AcpTransport::sendNotification(const QString &method, const QJsonObject &params)
{
    if (!this->m_proc || this->m_proc->state() == QProcess::NotRunning) return;

    QJsonObject msg;
    msg["jsonrpc"] = QStringLiteral("2.0");
    msg["method"]  = method;
    msg["params"]  = params;

    this->m_proc->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
}

// ---------------------------------------------------------------------------
//  Чтение stdout/stderr
// ---------------------------------------------------------------------------
void AcpTransport::onReadyReadStdOut()
{
    if (!this->m_proc) return;

    const QByteArray all = this->m_proc->readAllStandardOutput();
    this->m_stdoutBuffer += all;

    int nl;
    while ((nl = this->m_stdoutBuffer.indexOf('\n')) >= 0) {
        const QByteArray raw = this->m_stdoutBuffer.left(nl).trimmed();
        this->m_stdoutBuffer.remove(0, nl + 1);
        if (raw.isEmpty()) continue;


        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            emit this->logLine(maskSecrets(QString::fromUtf8(raw)));
            continue;
        }
        this->handleMessage(doc.object());
    }
}

void AcpTransport::onReadyReadStdErr()
{
    if (!this->m_proc) return;
    const QString text = QString::fromUtf8(this->m_proc->readAllStandardError()).trimmed();
    if (text.isEmpty()) return;
    for (const QString &line : text.split(QLatin1Char('\n')))
        if (!line.trimmed().isEmpty())
            emit this->logLine(maskSecrets(line.trimmed()));
}

// ---------------------------------------------------------------------------
//  Разбор входящих сообщений: ответ на запрос | нотификация
// ---------------------------------------------------------------------------
void AcpTransport::handleMessage(const QJsonObject &msg)
{
    // session/request_permission — агент просит разрешение (этап 5b).
    // Проверяем ДО общей ветки «ответ», т.к. это входящий ЗАПРОС с id 0
    // (первый id в нумерации агента) и полем «method».
    if (msg.value("method").toString() == QLatin1String("session/request_permission")) {
        const QJsonObject params = msg.value("params").toObject();
        const QJsonValue idVal = msg.value("id");
        const int reqId = idVal.isString() ? idVal.toString().toInt() : idVal.toInt();
        emit this->logLine(QStringLiteral("⏳ session/request_permission"));

        // Запоминаем id запроса, чтобы ответить правильно (LIFO — агент
        // задаёт не больше одного вопроса одновременно).
        this->m_permissionIds.append(reqId);
        // Решение принимает UI: отдаём запрос наружу, ответ — answerPermission().
        emit this->permissionRequested(params);
        return;
    }

    // --- Ответ на наш запрос ---
    if (msg.contains("id") && (msg.contains("result") || msg.contains("error"))) {
        const QJsonValue idVal = msg.value("id");
        // id может прийти числом или строкой — принимаем оба варианта.
        const int id = idVal.isString() ? idVal.toString().toInt() : idVal.toInt(-1);
        const QString method = this->m_pending.take(id);

        if (msg.contains("error")) {
            const QJsonObject e = msg.value("error").toObject();
            const QString text = e.value("message").toString(
                QStringLiteral("ошибка без описания"));
            emit this->logLine(QStringLiteral("✗ %1: %2").arg(method, maskSecrets(text)));
            emit this->errorOccurred(maskSecrets(text));
            if (method == QLatin1String("initialize")) this->stop();
            return;
        }

        const QJsonObject result = msg.value("result").toObject();

        if (method == QLatin1String("initialize")) {
            this->m_capabilities = result.value("agentCapabilities").toObject();
            const QJsonObject info = result.value("agentInfo").toObject();
            emit this->logLine(QStringLiteral("✓ initialize: %1 %2 (protocol %3)")
                .arg(info.value("name").toString(QStringLiteral("agent")),
                     info.value("version").toString(),
                     QString::number(result.value("protocolVersion").toInt())));
            this->m_ready = true;
            emit this->ready();
            return;
        }

        if (method == QLatin1String("session/new")) {
            const QString sid = result.value("sessionId").toString();
            emit this->logLine(QStringLiteral("✓ session/new: %1").arg(sid));
            emit this->sessionCreated(sid, result.value("configOptions").toArray());
            return;
        }

        if (method == QLatin1String("session/list")) {
            const QJsonArray sessions = result.value("sessions").toArray();
            emit this->logLine(QStringLiteral("✓ session/list: %1 сессий")
                                   .arg(sessions.size()));
            emit this->sessionsListed(sessions);
            return;
        }

        if (method == QLatin1String("session/load")) {
            // История уже проиграна событиями session/update до этого ответа.
            const QString sid = this->m_promptSession.take(id);
            emit this->logLine(QStringLiteral("✓ session/load: %1")
                                   .arg(sid.isEmpty() ? QStringLiteral("ok") : sid));
            emit this->sessionLoaded(sid, result.value("configOptions").toArray());
            return;
        }

        if (method == QLatin1String("session/delete")) {
            const QString sid = this->m_promptSession.take(id);
            emit this->logLine(QStringLiteral("✓ session/delete: %1").arg(sid));
            emit this->sessionDeleted(sid);
            return;
        }

        if (method == QLatin1String("session/set_config_option")) {            const QString sid = this->m_promptSession.take(id);
            emit this->logLine(QStringLiteral("✓ session/set_config_option"));
            emit this->configOptionsUpdated(sid, result.value("configOptions").toArray());
            return;
        }

        if (method == QLatin1String("session/prompt")) {
            const QString sid = this->m_promptSession.take(id);
            const QString stop = result.value("stopReason").toString();
            emit this->logLine(QStringLiteral("✓ session/prompt: %1").arg(stop));
            emit this->promptFinished(sid, stop, result.value("usage").toObject());
            return;
        }
        return;
    }

    // --- Нотификация от агента ---
    const QString notif = msg.value("method").toString();

    if (notif == QLatin1String("session/update")) {
        const QJsonObject params = msg.value("params").toObject();
        const QString sid = params.value("sessionId").toString();
        const QJsonObject update = params.value("update").toObject();
        emit this->updateReceived(sid, update);
        return;
    }

    // session/request_permission уже обработан в начале функции — до ветки
    // «ответ на наш запрос» (у запроса агента тоже есть поле id).

    // Прочие нотификации просто логируем.
    if (!notif.isEmpty())
        emit this->logLine(QStringLiteral("· %1").arg(notif));
}

void AcpTransport::onProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    const QString reason = (status == QProcess::CrashExit)
                               ? QStringLiteral("процесс аварийно завершён")
                               : QStringLiteral("процесс завершён");
    emit this->logLine(QStringLiteral("ACP: %1 (код %2)").arg(reason).arg(exitCode));
    this->failAllPending(reason);
    this->m_ready = false;

    // Процесс уже умер — забираем владение, отключаем сигналы и освобождаем.
    if (QProcess *proc = this->m_proc) {
        this->m_proc = nullptr;
        proc->disconnect(this);
        proc->deleteLater();
    }
    emit this->stopped(exitCode, reason);
}

void AcpTransport::onProcessError(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart) {
        emit this->logLine(QStringLiteral("✗ opencode не найден в PATH"));
        emit this->errorOccurred(QStringLiteral("Команда «opencode» не найдена. "
                                               "Установите OpenCode CLI."));
    } else {
        emit this->errorOccurred(QStringLiteral("Ошибка процесса ACP (code %1)")
                                     .arg(int(error)));
    }
}

void AcpTransport::failAllPending(const QString &reason)
{
    if (this->m_pending.isEmpty()) return;
    this->m_pending.clear();
    this->m_promptSession.clear();
    emit this->errorOccurred(QStringLiteral("Соединение с агентом потеряно: %1").arg(reason));
}

// ---------------------------------------------------------------------------
//  Высокоуровневые операции
// ---------------------------------------------------------------------------
void AcpTransport::newSession(const QString &cwd)
{
    if (!this->isReady()) {
        // Без рукопожатия session/new уйдёт в никуда, и экран навсегда
        // останется в «Connecting…» (нет ни ответа, ни ошибки).
        emit this->errorOccurred(QStringLiteral("Агент не готов: нет рукопожатия initialize"));
        return;
    }
    QJsonObject params;
    const QString dir = cwd.isEmpty() ? this->m_projectCwd : cwd;
    if (!dir.isEmpty()) params["cwd"] = dir;
    params["mcpServers"] = QJsonArray();
    this->sendRequest(QStringLiteral("session/new"), params);
}

void AcpTransport::listSessions()
{
    this->sendRequest(QStringLiteral("session/list"), QJsonObject());
}

void AcpTransport::loadSession(const QString &sessionId, const QString &cwd)
{
    if (!this->isReady()) {
        emit this->errorOccurred(QStringLiteral("Агент не готов: нет рукопожатия initialize"));
        return;
    }
    QJsonObject params;
    params["sessionId"] = sessionId;
    const QString dir = cwd.isEmpty() ? this->m_projectCwd : cwd;
    if (!dir.isEmpty()) params["cwd"] = dir;
    params["mcpServers"] = QJsonArray();
    const int id = this->sendRequest(QStringLiteral("session/load"), params);
    if (id > 0) this->m_promptSession.insert(id, sessionId);
}

void AcpTransport::deleteSession(const QString &sessionId)
{
    if (!this->isReady()) {
        emit this->errorOccurred(QStringLiteral("Агент не готов: нет рукопожатия initialize"));
        return;
    }
    if (sessionId.isEmpty()) return;

    QJsonObject params;
    params["sessionId"] = sessionId;
    const int id = this->sendRequest(QStringLiteral("session/delete"), params);
    // id → sessionId: id сессии нужен при разборе ответа, сам ответ с ней
    // не связан (успех = пустой result).
    if (id > 0) this->m_promptSession.insert(id, sessionId);
}

void AcpTransport::prompt(const QString &sessionId, const QString &text,
                          const QJsonArray &context)
{
    // Контекст (файл/выделение/заметка) — обычные текстовые блоки, а следом
    // основное сообщение пользователя. ACP не различает их по роли, поэтому
    // каждый блок предваряется коротким заголовком — модель понимает источник.
    QJsonArray content;
    for (const QJsonValue &v : context) {
        const QString block = v.toString();
        if (block.isEmpty()) continue;
        QJsonObject b;
        b["type"] = QStringLiteral("text");
        b["text"] = block;
        content.append(b);
    }

    QJsonObject block;
    block["type"] = QStringLiteral("text");
    block["text"] = text;
    content.append(block);

    QJsonObject params;
    params["sessionId"] = sessionId;
    params["prompt"]    = content;

    const int id = this->sendRequest(QStringLiteral("session/prompt"), params);
    if (id > 0) this->m_promptSession.insert(id, sessionId);
}

void AcpTransport::setConfigOption(const QString &sessionId, const QString &configId,
                                   const QString &value)
{
    if (sessionId.isEmpty() || configId.isEmpty() || value.isEmpty()) return;

    QJsonObject params;
    params["sessionId"] = sessionId;
    params["configId"]  = configId;
    params["value"]     = value;

    // Как и у session/load: id запроса → sessionId, чтобы ответ можно было
    // связать с сессией (configOptionsUpdated).
    const int id = this->sendRequest(QStringLiteral("session/set_config_option"), params);
    if (id > 0) this->m_promptSession.insert(id, sessionId);
}

void AcpTransport::cancel(const QString &sessionId)
{
    QJsonObject params;
    params["sessionId"] = sessionId;
    this->sendNotification(QStringLiteral("session/cancel"), params);
    emit this->logLine(QStringLiteral("→ session/cancel"));
}

void AcpTransport::answerPermission(int requestId, const QString &optionId)
{
    if (requestId < 0) {
        // id не передан — берём самый свежий неотвеченный запрос.
        if (this->m_permissionIds.isEmpty()) return;
        requestId = this->m_permissionIds.takeLast();
    } else {
        this->m_permissionIds.removeAll(requestId);
    }

    QJsonObject reply;
    reply["jsonrpc"] = QStringLiteral("2.0");
    reply["id"]      = requestId;

    QJsonObject res;
    if (optionId.isEmpty()) {
        // Отказ без optionId: просим агента прекратить работу.
        res["outcome"] = QStringLiteral("cancelled");
    } else {
        QJsonObject outcome;
        outcome["outcome"]  = QStringLiteral("selected");
        outcome["optionId"] = optionId;
        res["outcome"] = outcome;
    }
    reply["result"] = res;

    if (this->m_proc) {
        this->m_proc->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
    }

    emit this->logLine(optionId.isEmpty()
                           ? QStringLiteral("← permission: cancelled")
                           : QStringLiteral("← permission: %1").arg(optionId));
}
