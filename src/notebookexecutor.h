// notebookexecutor.h
#ifndef NOTEBOOKEXECUTOR_H
#define NOTEBOOKEXECUTOR_H

// =========================================================================
// NotebookExecutor — исполнитель ячеек блокнота.
//
// Запускает `scripts/nb_runner.py` один раз на блокнот и общается с ним по
// протоколу NDJSON (строка = JSON-сообщение): в stdin — команды, из stdout —
// события. Так сохраняется ОБЩЕЕ пространство имён между ячейками (как в
// Jupyter), а вывод приходит инкрементально, а не пачкой после конца.
//
// Что умеет:
//   * runCell(cellId, code, mode)      — одиночная ячейка;
//   * runAll(orderedCells)             — цепочка «всё по порядку» (разрыв на
//                                        первой ошибке, как в Jupyter);
//   * runUpTo / runTests / dryRun / shapeCheck — режимы раннера;
//   * stop()                           — SIGINT процессу (кнопка «Стоп»);
//   * resetKernel()                    — чистое пространство имён.
//
// Класс НЕ знает про виджеты: он эмитит события, а NotebookWidget раскладывает
// их по карточкам. Это позволяет тестировать исполнитель на простом QObject.
//
// Протокол (см. scripts/nb_runner.py):
//   start / stream / result / error / done / ready / log
// =========================================================================

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QVector>

class QProcess;

class NotebookExecutor : public QObject
{
    Q_OBJECT

public:
    // Режим запуска: обычный / прогон собранных тестов / dry-run / shape check.
    enum class Mode { Run, Tests, DryRun, ShapeCheck };
    Q_ENUM(Mode)

    explicit NotebookExecutor(QObject *parent = nullptr);
    ~NotebookExecutor() override;

    // Интерпретатор Python (из настроек проекта). Если пуст — берётся текущий
    // системный python. Меняется только до первого запуска.
    void setPythonPath(const QString &python);
    QString pythonPath() const { return m_python; }

    // Рабочий каталог процесса: обычно каталог .ipynb (там лежат данные и
    // импортируемые модули проекта).
    void setWorkingDirectory(const QString &dir);

    // Путь к scripts/nb_runner.py. По умолчанию ищется рядом с исполняемым
    // файлом, затем в корне проекта.
    void setRunnerScript(const QString &path);

    bool isRunning() const;
    // Запущен ли процесс раннера (ядро «живо»).
    bool isKernelReady() const { return m_ready; }

    // --- Запуск -----------------------------------------------------------
    void runCell(const QString &cellId, const QString &code, Mode mode = Mode::Run);
    void runAll(const QVector<QPair<QString, QString>> &cells, Mode mode = Mode::Run);
    void runUpTo(const QVector<QPair<QString, QString>> &cells, int lastIndex,
                 Mode mode = Mode::Run);

    // Прервать текущую ячейку (SIGINT). Очередь остаётся, но выполнение
    // цепочки останавливается — как «Interrupt» в Jupyter.
    void stop();

    // Остановить процесс и всё забыть (при закрытии блокнота).
    void shutdown();

    // Очистить пространство имён (как «Restart kernel» без перезапуска).
    void resetKernel();

    // Последний известный размер вывода для ячейки (для ограничения буфера).
    static constexpr int kMaxOutputBytes = 1024 * 1024;

signals:
    void kernelReady();
    void kernelFailed(const QString &message);
    void started(const QString &cellId);
    void streamOutput(const QString &cellId, bool isStderr, const QString &text);
    void resultOutput(const QString &cellId, const QJsonObject &data,
                      int executionCount);
    void errorOccurred(const QString &cellId, const QString &ename,
                       const QString &evalue, const QStringList &traceback,
                       int line);
    void finished(const QString &cellId, bool ok, int durationMs);

    // Вердикт одного теста из режима «Тесты»: строка объявления в ячейке
    // (1-based) и прошёл ли он. Раннер шлёт это отдельным событием, потому
    // что из stdout-строки «name: PASS» номер строки не восстановить.
    void testLineResult(const QString &cellId, int line1Based, bool passed,
                        const QString &name);

    // Цепочка (runAll/runUpTo) полностью завершена.
    //   total / failed — сколько ячеек в цепочке и сколько упало (не считая
    //                    прерванной пользователем);
    //   interrupted    — true, если пользователь нажал «Стоп». Отдельный
    //                    флаг нужен, чтобы уведомление не сообщало «1 из 4
    //                    упало» после намеренного прерывания.
    void batchFinished(int total, int failed, bool interrupted = false);
    // Текущий статус для бейджа «Python 3 · …».
    void statusTextChanged(const QString &status);

private slots:
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, int status);
    void onProcessErrorOccurred(int error);

private:
    void ensureProcess();
    void sendCommand(const QJsonObject &command);
    void handleLine(const QByteArray &line);
    void startNextFromQueue();
    void finishQueueBatch();
    void setStatus(const QString &text);
    QString resolveRunnerScript() const;

    QPointer<QProcess> m_process;
    QString m_python;
    QString m_workingDir;
    QString m_runnerScript;
    QByteArray m_stdoutBuffer;

    bool m_ready = false;
    bool m_stopRequested = false;
    // `ready` уже обслужен: не запускаем вторую ячейку дважды.

    // Очередь цепочки: пары (cellId, code).
    QVector<QPair<QString, QString>> m_queue;
    int m_queueIndex = 0;
    int m_batchTotal = 0;
    int m_batchFailed = 0;
    bool m_batchInterrupted = false;
    Mode m_queueMode = Mode::Run;

    QString m_activeCellId;
};

#endif // NOTEBOOKEXECUTOR_H
