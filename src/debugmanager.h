#ifndef DEBUGMANAGER_H
#define DEBUGMANAGER_H

#include <QObject>
#include <QProcess>
#include <QTcpSocket>
#include <QJsonObject>
#include <QList>
#include <QStringList>

class QTimer;

// Отладчик Python через DAP-протокол debugpy.
//
// Жизненный цикл сессии:
//   Idle → Starting (процесс запущен, ждём DAP-мост) → Attached (мост поднят)
//        → Idle (скрипт завершился, остановлен пользователем или ошибка)
//
// ВАЖНО (защита от SIGSEGV / "Timers cannot be stopped from another thread"):
//  - Внутри слота QProcess::finished НЕЛЬЗЯ вызывать kill()/waitForFinished()
//    у этого же процесса и нельзя трогать его сигналы: Qt в этот момент
//    разбирает очередь событий процесса, рекурсивный вызов рушит внутренние
//    таймеры потока. Поэтому финальную зачистку делаем через singleShot(0).
//  - Таймеры ретрая/таймаута — члены класса, создаются один раз, живут
//    весь срок службы менеджера.
class DebugManager : public QObject
{
    Q_OBJECT

public:
    explicit DebugManager(QObject *parent = nullptr);
    ~DebugManager();

    // Запуск асинхронной сессии дебаггера Microsoft debugpy.
    // prevScriptPath — предыдущий скрипт: его точки останова сбрасываются,
    // чтобы старые брейкпоинты не «протекали» в новую сессию.
    bool startDebugSession(const QString &projectFolderPath, const QString &scriptPath,
                           const QString &venvPath, int port = 5678,
                           const QString &prevScriptPath = QString());

    // Принудительный останов сессии отладки
    void stopDebugSession();

    // Команды управления шагами дебаггера
    void stepOver();
    void stepInto();
    void resumeExecution();
    void stepOut();

    // Передача слепка активных точек останова в ядро Python
    void setBreakpointsInFile(const QString &sourceFile, const QList<int> &lineNumbers);
    bool isConnected() const { return m_isConnected; }
    void sendConfigurationDone();
    void requestPause();
    void evaluateWatchExpression(int rowId, const QString &expression);
    void updateBreakpoints(const QString &filePath, const QList<int> &lines);

    // Полная зачистка очереди сессии — для остановки/перезапуска.
    void clearBreakpoints();

signals:
    void statusMessageReady(const QString &message, int timeout = 0);
    void breakpointHit(int line, const QString &sourceFile);
    void stackTraceReceived(const QList<QStringList> &stackFrames);
    void variablesReceived(const QList<QStringList> &variables);
    void sessionFinished();
    void loadedSourcesReceived(const QStringList &sourcePaths);
    void watchResultReady(int rowId, const QString &resultValue);
    void debugSessionError(QString title, QString details);
    void syntaxValidationFinished(QString filePath, QStringList errors);


private slots:
    // Обработчики потоков ввода-вывода QProcess
    void handleReadyReadStandardError();
    void handleReadyReadStandardOutput();
    void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);

    // Обработчики сетевого сокета DAP
    void handleSocketConnected();
    void handleSocketReadyRead();

private:
    // Отправка низкоуровневой команды по спецификации DAP
    void sendDapCommand(const QString &commandType, const QJsonObject &arguments = QJsonObject());

    // Освобождение сокета и процесса. Безопасно вызывать из любого контекста,
    // но НЕ изнутри handleProcessFinished — для этого есть scheduleCleanup().
    void releaseResources();

    // Отложенная на следующую итерацию цикла событий зачистка.
    // Именно она используется из handleProcessFinished и stopDebugSession,
    // чтобы не рекурсировать в QProcess из его же сигнала.
    void scheduleCleanup();

    // Остановка ретрай/таймаут-таймеров.
    void stopHandshakeTimers();

    QProcess *m_process = nullptr;
    QTcpSocket *m_tcpSocket = nullptr;
    QTimer *m_retryTimer = nullptr;
    QTimer *m_timeoutTimer = nullptr;

    int m_debugPort = 5678;
    int m_commandSequence = 1;
    bool m_isConnected = false;
    bool m_cleanupScheduled = false;
    // true, пока идёт наш собственный kill: в handleProcessFinished это не
    // ошибка скрипта, и не нужно эмитить «Сбой выполнения» (код 9 / SIGKILL).
    bool m_stoppingByUser = false;
    QString m_currentScript;
    QByteArray m_networkBuffer;
    int m_currentThreadId = 1;
    QMap<int, int> m_watchSeqMap;
    QString m_accumulatedErrors;
    QMap<QString, QList<int>> m_activeBreakpoints;
};

#endif // DEBUGMANAGER_H
