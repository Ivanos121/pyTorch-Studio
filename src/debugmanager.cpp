#include "debugmanager.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>
#include <QMap>
#include <QTimer>
#include <QTcpServer>
#include <QHostAddress>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QThread>
#include <csignal>

DebugManager::DebugManager(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_tcpSocket(new QTcpSocket(this))
    , m_retryTimer(new QTimer(this))
    , m_timeoutTimer(new QTimer(this))
{
    connect(m_process, &QProcess::readyReadStandardError, this, &DebugManager::handleReadyReadStandardError);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &DebugManager::handleReadyReadStandardOutput);
    connect(m_process, &QProcess::finished, this, &DebugManager::handleProcessFinished);

    connect(m_tcpSocket, &QTcpSocket::connected, this, &DebugManager::handleSocketConnected);
    connect(m_tcpSocket, &QTcpSocket::readyRead, this, &DebugManager::handleSocketReadyRead);
    connect(m_tcpSocket, &QAbstractSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        // Ошибки подключения при попытках коннекта игнорируем до успешной стыковки
    });

    // Таймеры создаются ОДИН раз и живут весь срок службы менеджера.
    // Раньше они создавались new на каждый запуск и утекали, а их deleteLater()
    // из чужой сессии приводил к "Timers cannot be stopped from another thread".
    m_retryTimer->setInterval(350);
    connect(m_retryTimer, &QTimer::timeout, this, [this]() {
        if (m_isConnected) {
            m_retryTimer->stop();
            return;
        }
        if (m_process && m_process->state() == QProcess::Running
                && m_tcpSocket->state() == QAbstractSocket::UnconnectedState) {
            m_tcpSocket->connectToHost(QHostAddress::LocalHost, static_cast<quint16>(m_debugPort));
        }
    });

    m_timeoutTimer->setSingleShot(true);
    m_timeoutTimer->setInterval(15000);
    connect(m_timeoutTimer, &QTimer::timeout, this, [this]() {
        stopHandshakeTimers();
        if (m_process && m_process->state() == QProcess::Running && !m_isConnected) {
            qWarning() << "!!! [ТАЙМАУТ ОТЛАДКИ] Отладчик debugpy не ответил за отведенное время.";
            QString errorDetails = m_accumulatedErrors.trimmed();
            m_accumulatedErrors.clear();
            if (errorDetails.isEmpty()) {
                errorDetails = "Превышено время ожидания ответа от ядра debugpy.\n"
                               "Возможно, скрипт долго импортирует библиотеки или содержит синтаксические ошибки.";
            }
            emit debugSessionError(QStringLiteral("Таймаут инициализации отладки"), errorDetails);
            stopDebugSession();
        }
    });
}

DebugManager::~DebugManager()
{
    // В деструкторе уже безопасно чистить синхронно: сигналы никому не нужны.
    stopHandshakeTimers();
    releaseResources();
}

// Находит PID процесса, который слушает указанный TCP-порт (Linux, /proc).
// Возвращает -1, если никто не слушает или определить не удалось.
static qint64 findPidListeningOnPort(quint16 port)
{
#if defined(Q_OS_LINUX)
    // /proc/net/tcp: local_address = "0100007F:162E" (hex IP:port), st == 0A (LISTEN)
    // /proc/net/tcp отдаёт порт в hex lowercase — сравниваем без регистра.
    const QString needleStr = QStringLiteral(":%1")
            .arg(QString::number(port, 16).rightJustified(4, QLatin1Char('0')))
            .toUpper();
    QFile tcpFile(QStringLiteral("/proc/net/tcp"));
    if (!tcpFile.open(QIODevice::ReadOnly)) return -1;

    // ВАЖНО: procfs не дружит с построчным чтением через QFile (readLine
    // возвращает пусто — файл отдаётся одним блоком). Читаем целиком.
    const QByteArray rawTable = tcpFile.readAll();
    tcpFile.close();

    QString inode;
    const QList<QByteArray> lines = rawTable.split('\n');
    for (const QByteArray &rawLine : lines) {
        const QString line = QString::fromUtf8(rawLine).trimmed();
        if (line.isEmpty() || !line.contains(needleStr, Qt::CaseInsensitive)) continue;
        const QStringList cols = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (cols.size() < 10) continue;
        if (!cols.at(1).toUpper().endsWith(needleStr)) continue;
        if (cols.at(3) != QLatin1String("0A")) continue;   // 0A = LISTEN
        inode = cols.at(9);
        if (!inode.isEmpty() && inode != QLatin1String("0")) break;
    }
    if (inode.isEmpty() || inode == QLatin1String("0")) return -1;

    const QByteArray socketLink = "socket:[" + inode.toLatin1() + "]";
    const QDir proc(QStringLiteral("/proc"));
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pidDir : entries) {
        bool ok = false;
        pidDir.toLongLong(&ok);
        if (!ok) continue;
        const QDir fdDir(proc.absoluteFilePath(pidDir + QStringLiteral("/fd")));
        const QStringList fds = fdDir.entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot);
        for (const QString &fd : fds) {
            // symLinkTarget для абсолютного пути возвращает
            // "/proc/<pid>/fd/socket:[123]" — берём только хвост после слэша.
            const QString target = QFile::symLinkTarget(fdDir.absoluteFilePath(fd));
            const int slash = target.lastIndexOf(QLatin1Char('/'));
            const QByteArray tail = (slash >= 0 ? target.mid(slash + 1) : target).toLatin1();
            if (tail == socketLink) {
                return pidDir.toLongLong();
            }
        }
    }
#endif
    return -1;
}

// Проверяет, свободен ли порт, и возвращает первый свободный из range
// [preferred, preferred + maxTries). Возвращает -1, если все заняты.
static int findFreeDebugPort(int preferred, int maxTries = 20)
{
    for (int p = preferred; p < preferred + maxTries; ++p) {
        QTcpServer probe;
        if (probe.listen(QHostAddress::LocalHost, static_cast<quint16>(p))) {
            probe.close();
            return p;
        }
    }
    return -1;
}

// Если предпочтительный порт занят ОСИРОТЕВШИМ debugpy (его мастер-процесс уже
// мёртв), добиваем его и забираем порт обратно. Чужой процесс не трогаем —
// для него просто возьмём следующий свободный порт.
static bool tryReclaimOrphanedDebugpyPort(int port)
{
#if defined(Q_OS_LINUX)
    const qint64 pid = findPidListeningOnPort(static_cast<quint16>(port));
    if (pid <= 0) return false;

    QFile cmdFile(QStringLiteral("/proc/%1/cmdline").arg(pid));
    if (!cmdFile.open(QIODevice::ReadOnly)) return false;
    const QString cmd = QString::fromUtf8(cmdFile.readAll()).replace(QLatin1Char('\0'), QLatin1Char(' '));
    cmdFile.close();
    if (!cmd.contains(QLatin1String("debugpy"))) {
        return false;   // не наш процесс — не трогаем
    }

    // Критерий сиротства: adapter debugpy запускается с `--for-server <pid>`
    // (PID процесса-мастера). Если мастер мёртв, adapter висит на порту и
    // переподвешивается к systemd — проверка ppid здесь бесполезна.
    QRegularExpression re(QStringLiteral("--for-server\\s+(\\d+)"));
    const QRegularExpressionMatch m = re.match(cmd);
    if (m.hasMatch()) {
        const qint64 masterPid = m.captured(1).toLongLong();
        if (masterPid > 1 && QFile::exists(QStringLiteral("/proc/%1").arg(masterPid))) {
            return false;   // мастер жив — активная чужая сессия, не влезаем
        }
    }

    qWarning() << ">>> [DEBUG_MGR] Найден осиротевший debugpy (pid" << pid
               << ") на порту" << port << ", добиваю.";
    if (::kill(static_cast<pid_t>(pid), SIGKILL) != 0) {
        return false;
    }
    // Ждём освобождения порта неблокирующе-коротко.
    for (int i = 0; i < 20; ++i) {
        QTcpServer probe;
        if (probe.listen(QHostAddress::LocalHost, static_cast<quint16>(port))) {
            probe.close();
            return true;
        }
        QThread::msleep(50);
    }
    return false;
#else
    Q_UNUSED(port);
    return false;
#endif
}

bool DebugManager::startDebugSession(const QString &projectFolderPath, const QString &scriptPath,
                                     const QString &venvPath, int port, const QString &prevScriptPath)
{
    // Прошлая сессия ещё не дочищена — не стартуем, иначе два QProcess/два
    // таймера будут конфликтовать за один порт и события.
    if (m_cleanupScheduled) {
        qInfo() << ">>> [DEBUG_MGR] Прошлая сессия ещё закрывается, повторный запуск отклонён.";
        emit statusMessageReady(QStringLiteral("Дождитесь закрытия прошлой сессии отладки..."), 2000);
        return false;
    }
    if (m_process->state() != QProcess::NotRunning) {
        qWarning() << ">>> [DEBUG_MGR] Прошлый процесс отладки ещё жив, останавливаю его.";
        stopDebugSession();
        return false;
    }

    // Сбрасываем точки останова прошлого файла: иначе debugpy получит
    // брейкпоинты из предыдущей сессии и остановится не там.
    if (!prevScriptPath.isEmpty() && prevScriptPath != scriptPath) {
        m_activeBreakpoints.remove(prevScriptPath);
    }
    m_accumulatedErrors.clear();
    m_networkBuffer.clear();
    m_commandSequence = 1;
    m_isConnected = false;

    // Порт отладки: если занят (осиротевший debugpy или чужой процесс) —
    // берём следующий свободный. Иначе при старте получаем
    // "RuntimeError: Can't listen for client connections: [Errno 98] Адрес уже используется".
    // Сначала пробуем вернуть свой порт, добив именно зависший debugpy.
    if (!tryReclaimOrphanedDebugpyPort(port)) {
        if (findFreeDebugPort(port, 1) != port) {
            qInfo() << ">>> [DEBUG_MGR] Порт" << port << "занят, пробую соседние.";
        }
    }
    int chosenPort = findFreeDebugPort(port);
    if (chosenPort < 0) {
        emit debugSessionError(
            QStringLiteral("Порт отладки занят"),
            QStringLiteral("Не удалось найти свободный порт для debugpy в диапазоне %1..%2. "
                           "Закройте зависшие процессы отладки и повторите.")
                .arg(port).arg(port + 19));
        return false;
    }
    if (chosenPort != port) {
        qInfo() << ">>> [DEBUG_MGR] Порт" << port << "занят, использую" << chosenPort;
    }

    m_debugPort = chosenPort;
    m_currentScript = scriptPath;

    // 1. Вычисляем путь к интерпретатору Python.
    // venvPath может быть как каталогом venv, так и готовым путём к файлу
    // интерпретатора (IDE отдаёт его из .conf). Без этой проверки получалось
    // ".../venv/bin/python/bin/python", и debugpy не стартовал.
    QString pythonExe;
    {
        const QFileInfo venvInfo(venvPath);
        if (venvInfo.isFile()) {
            pythonExe = venvInfo.absoluteFilePath();
        } else {
            QDir venvDir(venvPath);
#if defined(Q_OS_WIN)
            pythonExe = venvDir.absoluteFilePath("Scripts/python.exe");
#else
            pythonExe = venvDir.absoluteFilePath("bin/python");
#endif
        }
    }

    // Нет интерпретатора — сразу говорим об этом, вместо 15-секундного
    // таймаута «debugpy не ответил».
    if (!QFileInfo::exists(pythonExe)) {
        emit debugSessionError(
            "Интерпретатор не найден",
            QString("Файл Python для отладки не существует:\n%1\n\n"
                    "Проверьте окружение проекта в настройках.").arg(pythonExe));
        return false;
    }

    // 2. Настраиваем окружение и активируем папку datasets
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYDEVD_DISABLE_FILE_VALIDATION", "1");
    env.insert("PYTHONUNBUFFERED", "1");
    env.insert("MPLBACKEND", "Agg");
    env.insert("QT_QPA_PLATFORM", "wayland");

    QDir projectDir(projectFolderPath);
    QString datasetsPath = projectDir.absoluteFilePath("datasets");
    if (!projectDir.exists("datasets")) {
        projectDir.mkdir("datasets");
    }
    qInfo() << ">>> [IDE CORE] Создана центральная папка датасетов:" << datasetsPath;
    env.insert("PROJECT_DATASETS_DIR", datasetsPath);

    m_process->setProcessEnvironment(env);
    m_process->setWorkingDirectory(projectFolderPath);

    // 3. Сборка аргументов с обходом frozen modules
    QString cleanScriptPath = QFileInfo(scriptPath).canonicalFilePath();
    if (cleanScriptPath.isEmpty()) {
        cleanScriptPath = QDir::cleanPath(scriptPath);
    }

    QStringList arguments;
    arguments << "-Xfrozen_modules=off"
              << "-m" << "debugpy"
              << "--listen" << QString("127.0.0.1:%1").arg(m_debugPort)
              << "--wait-for-client"
              << cleanScriptPath; // Передаем канонический путь

    m_process->start(pythonExe, arguments);

    if (!m_process->waitForStarted(2000)) {
        emit debugSessionError(
            "Ошибка запуска интерпретатора",
            QString("Не удалось запустить процесс Python: %1").arg(pythonExe)
            );
        return false;
    }

    emit statusMessageReady(QString("Сервер ожидания запущен на порту %1. Инициирую мост...").arg(m_debugPort), 4000);

    // 4-5. Ретрай подключения + сторожевой таймер первого рукопожатия.
    // Таймеры — члены класса, просто перезапускаем их.
    stopHandshakeTimers();
    m_retryTimer->start();
    m_timeoutTimer->start();

    return true;
}

void DebugManager::handleSocketConnected()
{
    m_isConnected = true;
    stopHandshakeTimers();
    emit statusMessageReady("Мост отладки DAP успешно состыкован с ядром PyTorch!", 5000);

    // Этап 1: Приветствуем ядро debugpy
    QJsonObject args;
    args["clientID"] = "pystudio_ide";
    args["adapterID"] = "python";
    args["linesStartAt1"] = true;
    args["columnsStartAt1"] = true;
    args["pathFormat"] = "path";
    sendDapCommand("initialize", args);
}

void DebugManager::sendDapCommand(const QString &commandType, const QJsonObject &arguments)
{
    if (!m_isConnected || !m_tcpSocket || m_tcpSocket->state() != QAbstractSocket::ConnectedState) {
        return;
    }

    QJsonObject request;
    request["seq"] = m_commandSequence++;
    request["type"] = "request";
    request["command"] = commandType;
    if (!arguments.isEmpty()) {
        request["arguments"] = arguments;
    }

    QByteArray body = QJsonDocument(request).toJson(QJsonDocument::Compact);
    qDebug() << "===> [DAP ОТПРАВКА]:" << QString::fromUtf8(body);

    QString header = QString("Content-Length: %1\r\n\r\n").arg(body.length());
    m_tcpSocket->write(header.toUtf8());
    m_tcpSocket->write(body);
    m_tcpSocket->flush();
}

void DebugManager::handleSocketReadyRead()
{
    m_networkBuffer.append(m_tcpSocket->readAll());

    while (true) {
        QByteArray lowerBuffer = m_networkBuffer.toLower();
        int headerIndex = lowerBuffer.indexOf("content-length:");
        if (headerIndex == -1) {
            break;
        }

        int jsonStartIndex = m_networkBuffer.indexOf("\r\n\r\n", headerIndex);
        int headerDelimiterLength = 4;
        if (jsonStartIndex == -1) {
            jsonStartIndex = m_networkBuffer.indexOf("\n\n", headerIndex);
            headerDelimiterLength = 2;
            if (jsonStartIndex == -1) {
                break;
            }
        }

        int lengthOffset = headerIndex + 15;
        QByteArray lengthStr = m_networkBuffer.mid(lengthOffset, jsonStartIndex - lengthOffset).trimmed();
        int expectedJsonLength = lengthStr.toInt();
        int pureJsonStart = jsonStartIndex + headerDelimiterLength;
        int totalPacketLength = pureJsonStart + expectedJsonLength;

        if (m_networkBuffer.size() < totalPacketLength) {
            break;
        }

        QByteArray cleanJsonData = m_networkBuffer.mid(pureJsonStart, expectedJsonLength);
        m_networkBuffer.remove(0, totalPacketLength);

        QJsonParseError error;
        QJsonDocument doc = QJsonDocument::fromJson(cleanJsonData, &error);
        if (error.error != QJsonParseError::NoError) {
            continue;
        }

        QJsonObject jsonObj = doc.object();
        QString type = jsonObj["type"].toString();

        // =========================================================================
        // 1. ОБРАБОТКА ОТВЕТОВ (RESPONSES)
        // =========================================================================
        if (type == "response") {
            QString command = jsonObj["command"].toString();

            if (command == "initialize") {
                qInfo() << ">>> [DAP] Ответ initialize получен успешно. Отправляю запрос attach...";
                QJsonObject attachArgs;
                attachArgs["connect"] = QJsonObject{ {"host", "127.0.0.1"}, {"port", m_debugPort} };
                attachArgs["mode"] = "attach";
                sendDapCommand("attach", attachArgs);
            }
            else if (command == "attach") {
                if (jsonObj["success"].toBool(true)) {
                    qInfo() << ">>> [DAP] Сессия attach успешно подтверждена. Ожидаю initialized...";
                }
            }
            else if (command == "setBreakpoints") {
                qInfo().noquote() << ">>> [DAP ОТВЕТ НА ТОЧКИ]:"
                                  << QJsonDocument(jsonObj).toJson(QJsonDocument::Compact);

                QJsonObject body = jsonObj["body"].toObject();
                QJsonArray breakpoints = body["breakpoints"].toArray();
                for (const QJsonValue &val : breakpoints) {
                    QJsonObject bp = val.toObject();
                    bool verified = bp["verified"].toBool();
                    int line = bp["line"].toInt();
                    qInfo() << ">>> [DAP BP STATUS] Строка:" << line
                            << "Подтверждена (verified):" << verified;
                    if (!verified && bp.contains("message")) {
                        qWarning() << ">>> [DAP BP ПРИЧИНА]:" << bp["message"].toString();
                    }
                }

                // Завершаем фазу конфигурирования после регистрации точек
                if (jsonObj["success"].toBool(true)) {
                    qInfo() << ">>> [DAP] Точки зафиксированы в debugpy. Отправляю configurationDone...";
                    this->sendConfigurationDone();
                }
            }
            else if (command == "configurationDone") {
                qInfo() << ">>> [DAP] Конфигурация подтверждена debugpy. Ожидаю остановки на точке...";
            }
            else if (command == "stackTrace") {
                QJsonObject body = jsonObj["body"].toObject();
                QJsonArray frames = body["stackFrames"].toArray();
                QList<QStringList> stackFramesForUi;
                QStringList uniqueSourcePaths;
                int topFrameId = 0;

                for (int i = 0; i < frames.size(); ++i) {
                    QJsonObject frame = frames[i].toObject();
                    if (i == 0) {
                        topFrameId = frame["id"].toInt();
                        int currentLine = frame["line"].toInt();
                        qInfo() << ">>> [DAP CORE] Каретка отладки зафиксирована на строке:" << currentLine;
                        emit breakpointHit(currentLine, m_currentScript);
                    }

                    QJsonObject sourceObj = frame["source"].toObject();
                    QString fullPath = sourceObj["path"].toString();
                    QString shortName = sourceObj["name"].toString();
                    if (shortName.isEmpty() && !fullPath.isEmpty()) {
                        int lastSlash = fullPath.lastIndexOf('/');
                        if (lastSlash != -1) {
                            shortName = fullPath.mid(lastSlash + 1);
                        } else {
                            shortName = fullPath;
                        }
                    }
                    if (shortName.isEmpty()) shortName = "train.py";
                    if (fullPath.isEmpty()) fullPath = m_currentScript;

                    if (!fullPath.isEmpty() && !uniqueSourcePaths.contains(fullPath)) {
                        uniqueSourcePaths << fullPath;
                    }

                    QStringList frameData;
                    frameData << QString::number(i)
                              << frame["name"].toString()
                              << shortName
                              << QString::number(frame["line"].toInt())
                              << QString("0x%1").arg(frame["id"].toInt(), 0, 16)
                              << fullPath;
                    stackFramesForUi.append(frameData);
                }

                emit stackTraceReceived(stackFramesForUi);
                emit loadedSourcesReceived(uniqueSourcePaths);

                if (topFrameId > 0) {
                    QJsonObject args;
                    args["frameId"] = topFrameId;
                    qInfo() << ">>> [DAP CLIENT] Запрашиваю области видимости для фрейма ID:" << topFrameId;
                    sendDapCommand("scopes", args);
                }
            }
            else if (command == "scopes") {
                QJsonObject body = jsonObj["body"].toObject();
                QJsonArray scopes = body["scopes"].toArray();
                if (!scopes.isEmpty()) {
                    int varRef = scopes[0].toObject()["variablesReference"].toInt();
                    QJsonObject args;
                    args["variablesReference"] = varRef;
                    sendDapCommand("variables", args);
                }
            }
            else if (command == "variables") {
                QJsonObject body = jsonObj["body"].toObject();
                QJsonArray scopesVars = body["variables"].toArray();
                QList<QStringList> variablesForUi;

                for (const auto &v : scopesVars) {
                    QJsonObject varObj = v.toObject();
                    QStringList varData;
                    varData << varObj["name"].toString()
                            << varObj["value"].toString()
                            << varObj["type"].toString();
                    variablesForUi.append(varData);
                }
                emit variablesReceived(variablesForUi);
            }
            else if (command == "loadedSources") {
                if (jsonObj["success"].toBool(true)) {
                    QJsonObject body = jsonObj["body"].toObject();
                    QJsonArray sources = body["sources"].toArray();
                    QStringList pathsForUi;
                    for (int i = 0; i < sources.size(); ++i) {
                        QJsonObject srcObj = sources[i].toObject();
                        QString fullPath = srcObj["path"].toString();
                        if (!fullPath.isEmpty()) {
                            pathsForUi << fullPath;
                        }
                    }
                    emit loadedSourcesReceived(pathsForUi);
                }
            }
        }
        // =========================================================================
        // 2. ОБРАБОТКА СОБЫТИЙ (EVENTS)
        // =========================================================================
        else if (type == "event") {
            QString eventName = jsonObj["event"].toString();

            if (eventName == "initialized") {
                qInfo() << ">>> [DAP EVENT] Поймали системный флаг initialized!";
                // Отправляем точки останова. Ответ на них (setBreakpoints) запустит sendConfigurationDone()
                if (!m_activeBreakpoints.isEmpty()) {
                    for (auto it = m_activeBreakpoints.begin(); it != m_activeBreakpoints.end(); ++it) {
                        this->setBreakpointsInFile(it.key(), it.value());
                    }
                } else {
                    this->setBreakpointsInFile(m_currentScript, QList<int>());
                }
            }
            else if (eventName == "stopped") {
                QJsonObject body = jsonObj["body"].toObject();
                m_currentThreadId = body["threadId"].toInt(1);
                emit statusMessageReady("Выполнение приостановлено.", 3000);

                QJsonObject args;
                args["threadId"] = m_currentThreadId;
                sendDapCommand("stackTrace", args);
            }
        }
    }
}

void DebugManager::stepOver()
{
    if (!m_isConnected) return;
    QJsonObject arguments;
    arguments["threadId"] = m_currentThreadId;
    qInfo() << ">>> [DAP] Отправляю команду пошагового обхода: Step Over (next)...";
    sendDapCommand("next", arguments);
}

void DebugManager::stepInto()
{
    if (!m_isConnected) return;
    QJsonObject arguments;
    arguments["threadId"] = m_currentThreadId;
    qInfo() << ">>> [DAP] Отправляю команду шага внутрь: Step Into (stepIn)...";
    sendDapCommand("stepIn", arguments);
}

void DebugManager::stepOut()
{
    if (!m_isConnected) return;
    QJsonObject arguments;
    arguments["threadId"] = m_currentThreadId;
    qInfo() << ">>> [DAP NETWORK] Шлю в сокет debugpy команду: Step Out (stepOut)...";
    sendDapCommand("stepOut", arguments);
}

void DebugManager::resumeExecution()
{
    if (!m_isConnected) return;
    QJsonObject arguments;
    arguments["threadId"] = m_currentThreadId;
    qInfo() << ">>> [DAP] Отпускаю программу: Resume / Continue (continue)...";
    sendDapCommand("continue", arguments);
}

void DebugManager::requestPause()
{
    if (!m_isConnected) return;
    QJsonObject arguments;
    arguments["threadId"] = m_currentThreadId;
    sendDapCommand("pause", arguments);
}

void DebugManager::stopDebugSession()
{
    const bool wasRunning = m_isConnected
            || (m_process && m_process->state() != QProcess::NotRunning);

    // Наш собственный kill не должен выглядеть в UI как «скрипт упал».
    m_stoppingByUser = true;

    // Зачистку делаем на следующем тике цикла событий, а не синхронно здесь:
    // stopDebugSession может прийти изнутри handleProcessFinished (сигнал
    // QProcess::finished), где kill()/waitForFinished() у этого же процесса
    // рекурсивно ломают его внутренние таймеры → SIGSEGV.
    scheduleCleanup();

    qInfo() << ">>> [DEBUG_MGR] Запрошен останов сессии отладки, порт" << m_debugPort;

    if (wasRunning && !this->signalsBlocked()) {
        emit sessionFinished();
    }
}

// Отложенная зачистка: одна на сессию, выполняется после возврата управления
// в цикл событий.
void DebugManager::scheduleCleanup()
{
    if (m_cleanupScheduled) return;
    m_cleanupScheduled = true;

    QTimer::singleShot(0, this, [this]() {
        m_cleanupScheduled = false;
        stopHandshakeTimers();
        releaseResources();
        qInfo() << ">>> [DEBUG_MGR] Сессия отладки полностью уничтожена, порт"
                << m_debugPort << "свободен.";
    });
}

void DebugManager::stopHandshakeTimers()
{
    if (m_retryTimer) m_retryTimer->stop();
    if (m_timeoutTimer) m_timeoutTimer->stop();
}

// Освобождает сокет и процесс отладки, не эмитя сигналов.
// Вызывать только из цикла событий (scheduleCleanup) или из деструктора —
// НЕ изнутри сигналов QProcess.
void DebugManager::releaseResources()
{
    m_isConnected = false;
    m_networkBuffer.clear();

    if (m_tcpSocket) {
        m_tcpSocket->abort();
    }

    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    m_stoppingByUser = false;
    if (m_process) {
        // Дренаж остатков вывода (файловые дескрипторы уже закрыты — readAll безопасен).
        m_process->readAllStandardError();
        m_process->readAllStandardOutput();
    }
}

void DebugManager::handleReadyReadStandardError()
{
    if (!m_process) return;
    QByteArray rawErr = m_process->readAllStandardError();
    QString errorText = QString::fromUtf8(rawErr);
    if (errorText.isEmpty()) return;

    m_accumulatedErrors.append(errorText);
    qWarning() << "!!! [КРИТИЧЕСКИЙ ЛОГ PYTHON] !!!\n" << errorText;
}

void DebugManager::handleReadyReadStandardOutput()
{
    if (!m_process) return;
    QByteArray out = m_process->readAllStandardOutput();
    if (!out.isEmpty()) {
        qInfo().noquote() << "[PYTHON STDOUT]:" << QString::fromUtf8(out).trimmed();
    }
}

void DebugManager::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    // ВАЖНО: этот слот вызывается ИЗ СИГНАЛА QProcess. Здесь нельзя делать
    // m_process->kill()/waitForFinished()/disconnect() — рекурсия рушит
    // внутренние таймеры QProcess ("Timers cannot be stopped from another thread")
    // и валит процесс SIGSEGV. Только читаем и планируем зачистку.
    stopHandshakeTimers();

    QByteArray earlyErr;
    QByteArray remainingOut;
    if (m_process) {
        earlyErr = m_process->readAllStandardError();
        remainingOut = m_process->readAllStandardOutput();
    }
    if (!earlyErr.isEmpty()) {
        m_accumulatedErrors.append(QString::fromUtf8(earlyErr));
    }

    const QString finalTraceback = m_accumulatedErrors.trimmed();
    // Ручной стоп (или наш kill перед рестартом) — это не ошибка скрипта.
    const bool userStopped = m_stoppingByUser;
    const bool crashed = !userStopped
            && (exitStatus != QProcess::NormalExit
                || exitCode != 0
                || finalTraceback.contains(QStringLiteral("Traceback"))
                || finalTraceback.contains(QStringLiteral("Error:")));

    m_isConnected = false;
    m_accumulatedErrors.clear();
    m_stoppingByUser = false;

    if (crashed) {
        const QString details = finalTraceback.isEmpty()
                ? QStringLiteral("Процесс отладки завершился аварийно (код %1).").arg(exitCode)
                : finalTraceback;
        emit debugSessionError(QStringLiteral("Сбой выполнения Python-скрипта"), details);
        emit statusMessageReady(QStringLiteral("Отладка прервана из-за ошибки! Код: %1").arg(exitCode), 5000);
    } else if (userStopped) {
        qInfo() << ">>> [DEBUG_MGR] Сессия остановлена пользователем.";
        emit statusMessageReady(QStringLiteral("Отладка остановлена."), 3000);
    } else {
        if (!remainingOut.isEmpty()) {
            qInfo() << "[Debugpy Final Output]:" << QString::fromUtf8(remainingOut).trimmed();
        }
        // Раньше этот случай молча закрывал панель: пользователь видел, что
        // «дебаг сам закрылся без сообщений». Теперь причина видна в статусе.
        emit statusMessageReady(
            QStringLiteral("Скрипт завершён (код 0). Если вы ждали остановку — "
                           "проверьте, что в файле выставлена точка останова (F9 / клик по полосе номеров)."),
            8000);
        if (!m_isConnected) {
            qInfo() << ">>> [DEBUG_MGR] Скрипт отработал без точек останова, сессия закрывается.";
        }
    }

    scheduleCleanup();
    // При ручной остановке sessionFinished уже отправлен из stopDebugSession() —
    // второй раз не шлём, иначе UI дважды чистит панель.
    if (!userStopped) {
        emit sessionFinished();
    }
}

void DebugManager::setBreakpointsInFile(const QString &sourceFile, const QList<int> &lineNumbers)
{
    if (!m_isConnected) return;

    QString cleanPath = QFileInfo(sourceFile).canonicalFilePath();
    if (cleanPath.isEmpty()) {
        cleanPath = QDir::cleanPath(sourceFile);
    }

    QJsonObject arguments;
    QJsonObject sourceObj;
    sourceObj["path"] = cleanPath;
    arguments["source"] = sourceObj;

    QJsonArray breakpointsArray;
    for (int line : lineNumbers) {
        QJsonObject bp;
        bp["line"] = line;
        breakpointsArray.append(bp);
    }

    arguments["breakpoints"] = breakpointsArray;
    arguments["sourceModified"] = false;

    sendDapCommand("setBreakpoints", arguments);
    qInfo() << "[DEBUG_MGR] Зафиксирован брейкпоинт для пути:" << cleanPath << "Строки:" << lineNumbers;
}

void DebugManager::sendConfigurationDone()
{
    if (!m_isConnected) return;
    QJsonObject arguments;
    sendDapCommand("configurationDone", arguments);
    qInfo() << ">>> [DAP CLIENT] Сетевой пакет configurationDone успешно улетел в debugpy!";
}

void DebugManager::evaluateWatchExpression(int rowId, const QString &expression)
{
    if (!m_isConnected) return;

    QJsonObject arguments;
    arguments["expression"] = expression;
    arguments["context"] = "watch";
    arguments["frameId"] = 1;

    QJsonObject requestObj;
    int currentSeq = m_commandSequence++;
    m_watchSeqMap[currentSeq] = rowId;

    requestObj["seq"] = currentSeq;
    requestObj["type"] = "request";
    requestObj["command"] = "evaluate";
    requestObj["arguments"] = arguments;

    QByteArray body = QJsonDocument(requestObj).toJson(QJsonDocument::Compact);
    QString header = QString("Content-Length: %1\r\n\r\n").arg(body.length());
    m_tcpSocket->write(header.toUtf8());
    m_tcpSocket->write(body);
}

void DebugManager::updateBreakpoints(const QString &filePath, const QList<int> &lines) {
    m_activeBreakpoints[filePath] = lines;
    // Если уже подключены к сокету — сразу обновляем на лету в Python
    if (m_isConnected) {
        setBreakpointsInFile(filePath, lines);
    }
}

void DebugManager::clearBreakpoints()
{
    m_activeBreakpoints.clear();
}