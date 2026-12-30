#ifndef ACPTRANSPORT_H
#define ACPTRANSPORT_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QHash>
#include <QList>

// ---------------------------------------------------------------------------
//  AcpTransport — клиент ACP (Agent Client Protocol) поверх stdio.
//
//  Запускает `opencode acp` как ДОЧЕРНИЙ процесс и общается с ним
//  построчным JSON-RPC 2.0 (протокол stdio, как в плагине ACP Client
//  Qt Creator — приложение-агент при этом отдельно не запускается).
//
//  НЕ содержит UI и не знает про виджеты: только транспорт.
//  ├── start(cwd)        → QProcess + initialize
//  ├── newSession()      → session/new   (cwd задаётся при старте)
//  ├── listSessions()    → session/list
//  ├── prompt()          → session/prompt + поток session/update
//  └── cancel()          → session/cancel
//
//  Все ответы/события отдаются наружу сигналами; ошибки — errorOccurred().
// ---------------------------------------------------------------------------
class AcpTransport : public QObject {
    Q_OBJECT

public:
    explicit AcpTransport(QObject *parent = nullptr);
    ~AcpTransport() override;

    // Запустить `opencode acp` и выполнить initialize. cwd — рабочий каталог
    // агента (обычно корень проекта). timeoutMs — на initialize.
    void start(const QString &cwd, int timeoutMs = 20000);
    // Принудительно остановить процесс.
    void stop();

    bool isRunning() const;
    // Процесс жив И рукопожатие initialize прошло. isRunning() отвечает только
    // про процесс: зомби без initialize формально «работает», но запросы
    // обрабатывать не может.
    bool isReady() const { return this->m_ready && this->isRunning(); }
    // Возможности агента из initialize (sessionCapabilities и пр.).
    QJsonObject agentCapabilities() const { return this->m_capabilities; }
    // Каталог, в котором работает агент.
    QString cwd() const { return this->m_cwd; }

    // Создать новую сессию. Возвращает id через sessionCreated().
    void newSession(const QString &cwd = QString());
    // Запросить список сессий (session/list).
    void listSessions();
    // Загрузить существующую сессию (session/load): агент проигрывает всю
    // историю через session/update, затем отвечает configOptions.
    void loadSession(const QString &sessionId, const QString &cwd = QString());
    // Удалить сессию (session/delete). Ответ агента — sessionDeleted() при
    // успехе, иначе errorOccurred(). Capability: sessionCapabilities.delete.
    void deleteSession(const QString &sessionId);
    // Отправить промпт с вложениями-текстом. Возвращает id запроса.
    // context — дополнительные текстовые блоки (файлы, выделение, заметки),
    // они идут в том же массиве prompt[] перед основным сообщением.
    void prompt(const QString &sessionId, const QString &text,
                const QJsonArray &context = QJsonArray());
    // Прервать текущую генерацию (session/cancel — нотификация).
    void cancel(const QString &sessionId);
    // Сменить значение config-опции сессии (session/set_config_option).
    // Основное применение — переключение модели из комбобокса в чате.
    // Поддерживаемые опции и их значения приходят в configOptions из
    // session/new / session/load (category == "model").
    void setConfigOption(const QString &sessionId, const QString &configId,
                         const QString &value);

    // Ответить на session/request_permission. optionId из options[] запроса;
    // пустая строка = «отмена» (агент получит cancelled).
    void answerPermission(int requestId, const QString &optionId);

signals:
    // Транспорт готов к работе (initialize прошёл).
    void ready();
    // Диагностическая строка для «Server Output» (ключи уже замаскированы).
    void logLine(const QString &line);
    // Ошибка с человекочитаемым текстом.
    void errorOccurred(const QString &message);

    void sessionCreated(const QString &sessionId, const QJsonArray &configOptions);
    void sessionsListed(const QJsonArray &sessions);
    // Сессия загружена (session/load), история уже проиграна событиями.
    void sessionLoaded(const QString &sessionId, const QJsonArray &configOptions);
    // Сессия удалена агентом (session/delete).
    void sessionDeleted(const QString &sessionId);
    void promptFinished(const QString &sessionId, const QString &stopReason,
                        const QJsonObject &usage);
    // Ответ на session/set_config_option: актуальный список опций сессии.
    void configOptionsUpdated(const QString &sessionId, const QJsonArray &configOptions);

    // Инкрементальный поток генерации.
    void updateReceived(const QString &sessionId, const QJsonObject &update);

    // Агент просит разрешение на действие (session/request_permission).
    // params — как пришло от агента; ответ — через answerPermission().
    void permissionRequested(const QJsonObject &params);

    // Процесс завершился (в т.ч. аварийно).
    void stopped(int exitCode, const QString &reason);

private slots:
    void onReadyReadStdOut();
    void onReadyReadStdErr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onProcessError(QProcess::ProcessError error);

private:
    // Отправить запрос, вернуть id (для сопоставления с ответом).
    int  sendRequest(const QString &method, const QJsonObject &params);
    void sendNotification(const QString &method, const QJsonObject &params);
    void handleMessage(const QJsonObject &msg);
    void failAllPending(const QString &reason);
    static QString maskSecrets(const QString &text);
    // Отправить initialize и завести таймаут на ответ. Используется и при
    // первом старте, и при переподключении к уже запущенному процессу.
    void handshake(int timeoutMs);

    QProcess *m_proc = nullptr;
    bool      m_ready = false;
    int       m_nextId = 0;
    QByteArray m_stdoutBuffer;      // накопитель неполных строк stdout

    QString   m_cwd;
    QString   m_projectCwd;          // cwd по умолчанию для новых сессий
    QJsonObject m_capabilities;

    // id запроса → метод (чтобы понимать, на что пришёл ответ).
    QHash<int, QString> m_pending;
    // id запроса session/prompt → sessionId.
    QHash<int, QString> m_promptSession;
    // id ожидающих ответа запросов session/request_permission (LIFO).
    QList<int> m_permissionIds;
};

#endif // ACPTRANSPORT_H
