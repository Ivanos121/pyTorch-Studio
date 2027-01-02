// notebookrunrouter.cpp
#include "notebookrunrouter.h"

#include "cellwidget.h"
#include "outputwidget.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>

NotebookRunRouter::NotebookRunRouter(NotebookExecutor *executor, QObject *parent)
    : QObject(parent)
    , m_executor(executor)
{
    if (!m_executor)
        return;

    // --- Ядро → карточка --------------------------------------------------
    // Каждое событие протокола раскладывается в конкретную ячейку. Ячейки
    // может уже не быть (пользователь удалил её, пока считалось) — это
    // нормальная ситуация, а не ошибка.
    connect(m_executor, &NotebookExecutor::started, this,
            [this](const QString &cellId) { onCellStarted(cellId); });

    connect(m_executor, &NotebookExecutor::streamOutput, this,
            [this](const QString &cellId, bool isStderr, const QString &text) {
                onStreamOutput(cellId, isStderr, text);
            });

    connect(m_executor, &NotebookExecutor::resultOutput, this,
            [this](const QString &cellId, const QJsonObject &data, int count) {
                onResultOutput(cellId, data, count);
            });

    connect(m_executor, &NotebookExecutor::testLineResult, this,
            [this](const QString &cellId, int line1Based, bool passed,
                   const QString &name) {
                // name нужен только для лога исполнителя — в карточке вердикт
                // привязан к тексту объявления, а не к имени.
                Q_UNUSED(name);
                if (CellWidget *c = cell(cellId))
                    c->setTestLineStatus(line1Based, passed);
            });

    connect(m_executor, &NotebookExecutor::errorOccurred, this,
            [this](const QString &cellId, const QString &ename,
                   const QString &evalue, const QStringList &traceback, int line) {
                onError(cellId, ename, evalue, traceback, line);
            });

    connect(m_executor, &NotebookExecutor::finished, this,
            [this](const QString &cellId, bool ok, int durationMs) {
                onCellFinished(cellId, ok, durationMs);
            });

    connect(m_executor, &NotebookExecutor::batchFinished, this,
            [this](int total, int failed, bool interrupted) {
                onBatchFinished(total, failed, interrupted);
            });
}

CellWidget *NotebookRunRouter::cell(const QString &cellId) const
{
    return m_lookup ? m_lookup(cellId) : nullptr;
}

void NotebookRunRouter::onCellStarted(const QString &cellId)
{
    CellWidget *c = cell(cellId);
    if (!c)
        return;
    // Вывод прошлого запуска стираем: иначе stdout двух прогонов склеится
    // в один поток без разделителя.
    if (OutputWidget *out = c->output()) {
        out->clear();
        out->setStatus(OutputWidget::Status::Running);
        out->setCollapsed(false);
    }
    c->showDiagnosticBanner(CellWidget::DiagKind::Hidden, QString());
    // Начало прогона показывает ПИЛЮЛЯ (единственный индикатор статуса).
    c->setRunStatus(tr("Выполняется…"), QStringLiteral("#1a73e8"));
    emit busyChanged(true);
}

void NotebookRunRouter::onStreamOutput(const QString &cellId, bool isStderr,
                                       const QString &text)
{
    CellWidget *c = cell(cellId);
    if (!c || !c->output())
        return;
    if (isStderr)
        c->output()->appendStderr(text);
    else
        c->output()->appendStdout(text);
}

void NotebookRunRouter::onResultOutput(const QString &cellId,
                                       const QJsonObject &data, int count)
{
    CellWidget *c = cell(cellId);
    if (!c || !c->output())
        return;
    // Исполнитель отдаёт только `data` (mime-бандл) — обёртку execute_result
    // собираем здесь, чтобы OutputWidget не знал про протокол.
    QJsonObject obj;
    obj.insert(QStringLiteral("output_type"), QStringLiteral("execute_result"));
    obj.insert(QStringLiteral("data"), data);
    obj.insert(QStringLiteral("execution_count"), count);
    c->output()->appendOutput(obj);
    c->setExecutionCount(count);
}

void NotebookRunRouter::onError(const QString &cellId, const QString &ename,
                                const QString &evalue,
                                const QStringList &traceback, int line)
{
    CellWidget *c = cell(cellId);
    if (!c || !c->output())
        return;
    QJsonObject obj;
    obj.insert(QStringLiteral("output_type"), QStringLiteral("error"));
    obj.insert(QStringLiteral("ename"), ename);
    obj.insert(QStringLiteral("evalue"), evalue);
    obj.insert(QStringLiteral("traceback"), QJsonArray::fromStringList(traceback));
    c->output()->appendOutput(obj);
    // Разворачиваем вывод и подсвечиваем плашку — ошибку нельзя прятать
    // в свёрнутую строку «Выполнено».
    c->output()->setStatus(OutputWidget::Status::Error,
                           ename + QStringLiteral(": ") + evalue);
    c->output()->setExpanded(true);
    c->showDiagnosticBanner(CellWidget::DiagKind::Error,
                            QStringLiteral("Строка %1: %2").arg(line).arg(ename));
}

void NotebookRunRouter::onCellFinished(const QString &cellId, bool ok,
                                       int durationMs)
{
    CellWidget *c = cell(cellId);
    if (!c)
        return;
    if (c->output() && c->output()->status() == OutputWidget::Status::Running) {
        c->output()->setStatus(ok ? OutputWidget::Status::Ok
                                  : OutputWidget::Status::Error);
    }
    if (ok) {
        c->showDiagnosticBanner(CellWidget::DiagKind::Ok,
                                tr("Выполнено за %1 мс").arg(durationMs));
        c->setRunStatus(tr("Готово"), QStringLiteral("#188038"));
    } else {
        c->setRunStatus(tr("Ошибка"), QStringLiteral("#d92525"));
        // Первая упавшая ячейка запоминается для клика по уведомлению:
        // вести пользователя к ПЕРВОЙ ошибке, а не к последней.
        if (m_firstFailedCellId.isEmpty())
            m_firstFailedCellId = cellId;
    }
    emit cellStatusChanged(cellId);
}

void NotebookRunRouter::onBatchFinished(int total, int failed, bool interrupted)
{
    const qint64 elapsed = batchElapsedMs();
    m_batchStartedMs = 0;
    const QString first = m_firstFailedCellId;
    m_firstFailedCellId.clear();

    emit busyChanged(false);
    // Роутер не знает ни про D-Bus, ни про фильтр карточек — только
    // сообщает факты. Уведомление и пересчёт фильтра делает блокнот.
    emit batchFinished(total, failed, interrupted, elapsed, first);
}

void NotebookRunRouter::runCells(const QVector<QPair<QString, QString>> &cells,
                                 NotebookExecutor::Mode mode)
{
    if (!m_executor || cells.isEmpty())
        return;
    m_batchStartedMs = QDateTime::currentMSecsSinceEpoch();
    m_firstFailedCellId.clear();

    // Run — цепочка «до этой ячейки»; остальные режимы (тесты, dry-run,
    // shape) гоняют весь переданный пакет с разрывом на первой ошибке.
    if (mode == NotebookExecutor::Mode::Run)
        m_executor->runUpTo(cells, cells.size() - 1, mode);
    else
        m_executor->runAll(cells, mode);
}

void NotebookRunRouter::runUpTo(NotebookExecutor::Mode mode, int lastIndex)
{
    if (!m_source)
        return;
    runCells(m_source(lastIndex), mode);
}

void NotebookRunRouter::runAll(NotebookExecutor::Mode mode)
{
    if (!m_source)
        return;
    runCells(m_source(INT_MAX), mode);
}

void NotebookRunRouter::stop()
{
    if (m_executor)
        m_executor->stop();
}
