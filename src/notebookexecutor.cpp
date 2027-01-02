// notebookexecutor.cpp
#include "notebookexecutor.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QDebug>

#include <csignal>
#include <iterator>

NotebookExecutor::NotebookExecutor(QObject *parent)
    : QObject(parent)
{
}

NotebookExecutor::~NotebookExecutor()
{
    shutdown();
}

// ---------------------------------------------------------------------------
// Настройки
// ---------------------------------------------------------------------------
void NotebookExecutor::setPythonPath(const QString &python)
{
    if (isRunning()) {
        qWarning() << "[NB-EXEC] Смена интерпретатора на лету не поддерживается";
        return;
    }
    m_python = python;
}

void NotebookExecutor::setWorkingDirectory(const QString &dir)
{
    m_workingDir = dir;
}

void NotebookExecutor::setRunnerScript(const QString &path)
{
    m_runnerScript = path;
}

QString NotebookExecutor::resolveRunnerScript() const
{
    if (!m_runnerScript.isEmpty() && QFileInfo::exists(m_runnerScript))
        return m_runnerScript;

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/scripts/nb_runner.py"),
        appDir + QStringLiteral("/../scripts/nb_runner.py"),
        QDir::currentPath() + QStringLiteral("/scripts/nb_runner.py"),
        QStringLiteral("/home/elf/pyTorch-Studio/scripts/nb_runner.py"),
    };
    for (const QString &path : candidates) {
        if (QFileInfo::exists(path))
            return QFileInfo(path).absoluteFilePath();
    }
    return QString();
}

// ---------------------------------------------------------------------------
// Процесс
// ---------------------------------------------------------------------------
void NotebookExecutor::ensureProcess()
{
    if (m_process && m_process->state() != QProcess::NotRunning)
        return;

    const QString script = resolveRunnerScript();
    if (script.isEmpty()) {
        emit kernelFailed(tr("Не найден scripts/nb_runner.py — запуск недоступен"));
        return;
    }

    QString python = m_python;
    if (python.isEmpty() || !QFileInfo(python).isExecutable()) {
        python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    }
    if (python.isEmpty()) {
        emit kernelFailed(tr("Не найден интерпретатор Python"));
        return;
    }

    m_ready = false;
    m_stdoutBuffer.clear();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::SeparateChannels);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    // Не даём matplotlib и Tk открывать окна поверх IDE.
    env.insert(QStringLiteral("MPLBACKEND"), QStringLiteral("Agg"));
    if (!m_workingDir.isEmpty())
        env.insert(QStringLiteral("PYTHONPATH"), m_workingDir);
    proc->setProcessEnvironment(env);

    proc->setWorkingDirectory(m_workingDir.isEmpty()
                                  ? QFileInfo(script).absolutePath()
                                  : m_workingDir);

    connect(proc, &QProcess::readyReadStandardOutput,
            this, &NotebookExecutor::onReadyReadStdout);
    connect(proc, &QProcess::readyReadStandardError,
            this, &NotebookExecutor::onReadyReadStderr);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &NotebookExecutor::onProcessFinished);
    connect(proc, &QProcess::errorOccurred,
            this, &NotebookExecutor::onProcessErrorOccurred);

    m_process = proc;
    proc->start(python, {QStringLiteral("-u"), script});
    qInfo() << "[NB-EXEC] Старт ядра:" << python << script
            << "cwd:" << proc->workingDirectory();
}

bool NotebookExecutor::isRunning() const
{
    // «Занят» = ячейка выполняется ИЛИ ждёт своей очереди цепочка. Иначе при
    // смене интерпретатора во время Run All мы бы разрешили менять python
    // посреди пачки.
    return !m_activeCellId.isEmpty() || !m_queue.isEmpty();
}

void NotebookExecutor::sendCommand(const QJsonObject &command)
{
    if (!m_process || m_process->state() != QProcess::Running) {
        qWarning() << "[NB-EXEC] Команда без живого процесса — игнорируем";
        return;
    }
    const QByteArray line = QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n';
    m_process->write(line);
    m_process->waitForBytesWritten(200);
}

// ---------------------------------------------------------------------------
// Разбор событий
// ---------------------------------------------------------------------------
void NotebookExecutor::handleLine(const QByteArray &line)
{
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        // Не JSON — это мог быть print из setup-скрипта раннера.
        qWarning() << "[NB-EXEC] Не разобранная строка:" << line.left(200);
        return;
    }

    const QJsonObject ev = doc.object();
    const QString type = ev.value(QStringLiteral("ev")).toString();
    const QString cellId = ev.value(QStringLiteral("cell_id")).toString();

    if (type == QLatin1String("ready")) {
        m_ready = true;
        setStatus(tr("Готово"));
        emit kernelReady();
        // Ядро поднялось уже во время runUpTo: команда первого запуска — в
        // очереди, но никто её не отправил (startNextFromQueue звал только
        // до старта процесса).
        if (!m_queue.isEmpty() && m_activeCellId.isEmpty()) {
            startNextFromQueue();
        }
        return;
    }
    if (type == QLatin1String("log")) {
        qInfo() << "[NB-EXEC log]" << ev.value(QStringLiteral("text")).toString();
        return;
    }
    if (type == QLatin1String("start")) {
        m_activeCellId = cellId;
        setStatus(tr("Выполняется"));
        emit started(cellId);
        return;
    }
    if (type == QLatin1String("stream")) {
        const QString name = ev.value(QStringLiteral("name")).toString();
        const QString text = ev.value(QStringLiteral("text")).toString();
        emit streamOutput(cellId, name == QLatin1String("stderr"), text);
        return;
    }
    if (type == QLatin1String("result")) {
        const QJsonObject data = ev.value(QStringLiteral("data")).toObject();
        const int count = ev.value(QStringLiteral("execution_count")).toInt();
        emit resultOutput(cellId, data, count);
        return;
    }
    if (type == QLatin1String("error")) {
        QStringList tb;
        for (const QJsonValue &v : ev.value(QStringLiteral("traceback")).toArray())
            tb.append(v.toString());
        emit errorOccurred(cellId,
                           ev.value(QStringLiteral("ename")).toString(),
                           ev.value(QStringLiteral("evalue")).toString(),
                           tb,
                           ev.value(QStringLiteral("lineno")).toInt());
        return;
    }
    if (type == QLatin1String("test_line")) {
        emit testLineResult(cellId,
                            ev.value(QStringLiteral("line")).toInt(),
                            ev.value(QStringLiteral("ok")).toBool(true),
                            ev.value(QStringLiteral("name")).toString());
        return;
    }
    if (type == QLatin1String("done")) {
        const bool ok = ev.value(QStringLiteral("ok")).toBool(true);
        const int ms = ev.value(QStringLiteral("duration_ms")).toInt();
        m_activeCellId.clear();
        emit finished(cellId, ok, ms);

        if (!m_queue.isEmpty() && !ok) {
            // Ячейка, остановленная пользователем, — не «провал»: иначе сводка
            // после «Стоп» обвинит оставшиеся ячейки в ошибках.
            const QString ename = ev.value(QStringLiteral("ename")).toString();
            if (m_stopRequested || ename == QLatin1String("KeyboardInterrupt"))
                m_batchInterrupted = true;
            else
                m_batchFailed++;

            // «Стоп» прерывает пачку всегда. Ошибка выполнения — только
            // в режиме Run: там последующие ячейки зависят от упавшей.
            // В Tests/DryRun/ShapeCheck ячейки независимы, и останавливаться
            // на первой ошибке значит не проверить половину блокнота.
            const bool stop = m_stopRequested || m_batchInterrupted
                              || m_queueMode == Mode::Run;
            if (stop) {
                finishQueueBatch();
                return;
            }
        }
        if (!m_queue.isEmpty())
            startNextFromQueue();
        return;
    }
}

void NotebookExecutor::onReadyReadStdout()
{
    if (!m_process)
        return;
    m_stdoutBuffer += m_process->readAllStandardOutput();

    // NDJSON: каждая строка — самостоятельное событие.
    int newline = -1;
    while ((newline = m_stdoutBuffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_stdoutBuffer.left(newline);
        m_stdoutBuffer.remove(0, newline + 1);
        if (!line.trimmed().isEmpty())
            handleLine(line);
    }
}

void NotebookExecutor::onReadyReadStderr()
{
    if (!m_process)
        return;
    // stderr самого раннера — это внутренние проблемы исполнителя, не вывод
    // ячейки (вывод ячейки перехватывается внутри и идёт событиями stream).
    const QByteArray err = m_process->readAllStandardError();
    if (!err.trimmed().isEmpty())
        qWarning() << "[NB-EXEC stderr]" << err.left(500);
}

void NotebookExecutor::onProcessFinished(int exitCode, int status)
{
    m_ready = false;
    m_activeCellId.clear();
    setStatus(status == QProcess::CrashExit
                  ? tr("Остановлено")
                  : tr("Завершено (код %1)").arg(exitCode));

    if (!m_queue.isEmpty()) {
        m_batchFailed++;
        finishQueueBatch();
    }
    emit kernelFailed(tr("Ядро завершилось (код %1)").arg(exitCode));
}

void NotebookExecutor::onProcessErrorOccurred(int error)
{
    // QProcess::ProcessError — единственное, что известно, когда
    // errorString() пуст (например, FailedToStart на кривом интерпретаторе).
    static const char *const kErrorNames[] = {
        "FailedToStart", "Crashed", "Timedout", "WriteError", "ReadError",
        "UnknownError",
    };
    const char *kind = (error >= 0 && error < int(std::size(kErrorNames)))
                           ? kErrorNames[error] : "Invalid";
    const QString msg = m_process && !m_process->errorString().isEmpty()
                            ? m_process->errorString()
                            : tr("ошибка QProcess: %1").arg(QLatin1String(kind));
    qWarning() << "[NB-EXEC] Ошибка процесса:" << msg;
    m_ready = false;
    m_activeCellId.clear();
    setStatus(tr("Ошибка запуска"));
    emit kernelFailed(msg);
}

// ---------------------------------------------------------------------------
// Запуск
// ---------------------------------------------------------------------------
void NotebookExecutor::runCell(const QString &cellId, const QString &code, Mode mode)
{
    m_queue.clear();
    m_queueIndex = 0;
    m_batchTotal = 0;
    m_batchFailed = 0;
    m_queueMode = mode;
    ensureProcess();

    QJsonObject cmd;
    cmd.insert(QStringLiteral("cmd"), QStringLiteral("run"));
    cmd.insert(QStringLiteral("cell_id"), cellId);
    cmd.insert(QStringLiteral("code"), code);
    switch (mode) {
    case Mode::Tests:      cmd.insert(QStringLiteral("exec"), QStringLiteral("tests")); break;
    case Mode::DryRun:     cmd.insert(QStringLiteral("exec"), QStringLiteral("dry")); break;
    case Mode::ShapeCheck: cmd.insert(QStringLiteral("exec"), QStringLiteral("shape")); break;
    case Mode::Run:
    default:               cmd.insert(QStringLiteral("exec"), QStringLiteral("run")); break;
    }
    if (!m_ready && m_process && m_process->state() == QProcess::Running) {
        // Ядро стартует: отправим эту ячейку из обработчика `ready`.
        m_queue.clear();
        m_queue.append({cellId, code});
        m_batchTotal = 0;
        return;
    }
    sendCommand(cmd);
    m_activeCellId = cellId;
}

void NotebookExecutor::runAll(const QVector<QPair<QString, QString>> &cells, Mode mode)
{
    runUpTo(cells, cells.size() - 1, mode);
}

void NotebookExecutor::runUpTo(const QVector<QPair<QString, QString>> &cells,
                               int lastIndex, Mode mode)
{
    if (cells.isEmpty())
        return;

    m_queue.clear();
    // Курсор очереди сбрасывается ЗДЕСЬ, а не только в finishQueueBatch():
    // новый запуск всегда начинает пачку с нуля. Иначе индекс, оставшийся от
    // прерванной пачки, съедал первые N ячеек новой («тестируются только
    // первые три ячейки» на живом примере).
    m_queueIndex = 0;
    m_queueMode = mode;
    m_batchTotal = qBound(0, lastIndex, cells.size() - 1) + 1;
    m_batchFailed = 0;
    m_batchInterrupted = false;
    m_stopRequested = false;   // новый запуск отменяет прежний «Стоп»
    for (int i = 0; i < m_batchTotal; ++i)
        m_queue.append(cells.at(i));

    ensureProcess();
    // Если ядро уже живо — запускаем первую ячейку. Если только что
    // стартовало — ждём события `ready`: startNextFromQueue отправит её оттуда.
    if (m_ready)
        startNextFromQueue();
}

void NotebookExecutor::startNextFromQueue()
{
    if (m_queue.isEmpty()) {
        return;
    }
    if (m_stopRequested) {
        finishQueueBatch();
        return;
    }
    if (m_queueIndex >= m_queue.size()) {
        finishQueueBatch();
        return;
    }

    const auto item = m_queue.at(m_queueIndex++);

    QJsonObject cmd;
    cmd.insert(QStringLiteral("cmd"), QStringLiteral("run"));
    cmd.insert(QStringLiteral("cell_id"), item.first);
    cmd.insert(QStringLiteral("code"), item.second);
    switch (m_queueMode) {
    case Mode::Tests:      cmd.insert(QStringLiteral("exec"), QStringLiteral("tests")); break;
    case Mode::DryRun:     cmd.insert(QStringLiteral("exec"), QStringLiteral("dry")); break;
    case Mode::ShapeCheck: cmd.insert(QStringLiteral("exec"), QStringLiteral("shape")); break;
    case Mode::Run:
    default:               cmd.insert(QStringLiteral("exec"), QStringLiteral("run")); break;
    }
    sendCommand(cmd);
    m_activeCellId = item.first;
}

void NotebookExecutor::finishQueueBatch()
{
    const int failed = m_batchFailed;
    const bool interrupted = m_batchInterrupted;
    m_queue.clear();
    m_queueIndex = 0;
    m_stopRequested = false;
    m_batchInterrupted = false;
    setStatus(tr("Готово"));
    emit batchFinished(m_batchTotal, failed, interrupted);
}

void NotebookExecutor::stop()
{
    m_stopRequested = true;
    m_batchInterrupted = true;
    if (!m_process || m_process->state() != QProcess::Running)
        return;

    // SIGINT — то же, что Ctrl+C в терминале: KeyboardInterrupt в ячейке.
    ::kill(static_cast<pid_t>(m_process->processId()), SIGINT);
    setStatus(tr("Останавливаю…"));
}

void NotebookExecutor::resetKernel()
{
    if (m_process && m_process->state() == QProcess::Running) {
        QJsonObject cmd;
        cmd.insert(QStringLiteral("cmd"), QStringLiteral("reset"));
        sendCommand(cmd);
    }
    setStatus(tr("Готово"));
}

void NotebookExecutor::shutdown()
{
    m_queue.clear();
    m_queueIndex = 0;
    m_stopRequested = false;
    m_activeCellId.clear();

    QProcess *proc = m_process.data();
    m_process = nullptr;          // раньше этого места — ни одного readAll*
    if (!proc)
        return;

    // Останавливаем синхронно, но НЕ удаляем отсюда: shutdown() может быть
    // вызван из слота, соединённого с сигналами этого же процесса (finished /
    // errorOccurred) — deleteLater() во время обработки сигнала был бы UB.
    disconnect(proc, nullptr, this, nullptr);
    if (proc->state() != QProcess::NotRunning) {
        QJsonObject cmd;
        cmd.insert(QStringLiteral("cmd"), QStringLiteral("shutdown"));
        proc->write(QJsonDocument(cmd).toJson(QJsonDocument::Compact) + '\n');
        proc->closeWriteChannel();
        if (!proc->waitForFinished(2000)) {
            proc->terminate();
            if (!proc->waitForFinished(1500))
                proc->kill();
        }
    }
    m_ready = false;
    // Владелец — this (QObject parent), поэтому объект так или иначе умрёт
    // вместе с исполнителем. Явный deleteLater нужен, когда shutdown() вызван
    // не из деструктора.
    proc->deleteLater();
}

void NotebookExecutor::setStatus(const QString &text)
{
    emit statusTextChanged(text);
}
