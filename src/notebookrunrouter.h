// notebookrunrouter.h
#ifndef NOTEBOOKRUNROUTER_H
#define NOTEBOOKRUNROUTER_H

// =========================================================================
// NotebookRunRouter — раскладка событий ядра по карточкам ячеек.
//
// Ядро (NotebookExecutor) говорит на языке протокола: «start», «stream»,
// «result», «error», «done». Карточкам нужно другое: очистить вывод, дописать
// текст, раскрасить плашку, поставить «Вход [n]». Вся эта трансляция была
// внутри NotebookWidget::connectExecutor — 155 строк мелких лямбд, из-за
// которых контейнер блокнота невозможно было читать.
//
// Что делает роутер:
//   * подписывается на исполнитель и держит состояние прогона
//     (время старта пачки, первая упавшая ячейка);
//   * сообщает наружу сводку batchFinished «по-человечески»
//     (total/failed/interrupted + elapsed), не зная ни про D-Bus, ни про
//     статусбар IDE;
//   * умеет собрать пакет ячеек для runAll/runUpTo — фильтрация «только
//     кодовые» тоже здесь, потому что это часть протокола, а не UI.
//
// Роутер не владеет ни моделью, ни виджетами: он получает фабрику
// «cellId → CellWidget» и очередь «индекс → (cellId, source)». Поэтому
// его логику можно проверить на фейковых ячейках.
// =========================================================================

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <climits>

#include "notebookexecutor.h"

class CellWidget;
class QJsonObject;

class NotebookRunRouter : public QObject
{
    Q_OBJECT

public:
    // Как получить карточку ячейки. Возвращает nullptr, если ячейку уже
    // удалили (пока ядро считало) — это нормальная ситуация, не ошибка.
    using CellLookup = std::function<CellWidget *(const QString &cellId)>;
    // Что исполнять: индексы 0..lastIndex, отфильтрованные роутером.
    using CellSource = std::function<QVector<QPair<QString, QString>>(int lastIndex)>;

    explicit NotebookRunRouter(NotebookExecutor *executor, QObject *parent = nullptr);

    void setCellLookup(CellLookup lookup) { m_lookup = std::move(lookup); }
    void setCellSource(CellSource source) { m_source = std::move(source); }

    // --- Запуск -----------------------------------------------------------
    // cells() отдаёт пары (cellId, code); lastIndex ограничивает пакет.
    void runUpTo(NotebookExecutor::Mode mode, int lastIndex);
    void runAll(NotebookExecutor::Mode mode);
    void runCells(const QVector<QPair<QString, QString>> &cells,
                  NotebookExecutor::Mode mode);
    void stop();

    // Сколько идёт текущий пакет. 0 — пакет не запущен.
    qint64 batchElapsedMs() const { return m_batchStartedMs > 0
                                                ? QDateTime::currentMSecsSinceEpoch() - m_batchStartedMs
                                                : 0; }
    QString firstFailedCellId() const { return m_firstFailedCellId; }

signals:
    // Пакет завершён. elapsed/timeouts считаются здесь, а не в блокноте:
    // иначе при переносе логики легко забыть сбросить таймер.
    void batchFinished(int total, int failed, bool interrupted, qint64 elapsedMs,
                       const QString &firstFailedCellId);
    // Ячейка начала/закончила — нужно для включения/выключения «Стоп».
    void busyChanged(bool busy);
    // Ячейка завершила прогон: блокнот пересчитывает фильтр карточек.
    void cellStatusChanged(const QString &cellId);

private:
    CellWidget *cell(const QString &cellId) const;

    // Трансляция событий ядра в карточку. Вынесены из лямбд, чтобы их
    // можно было читать и отлаживать по одной.
    void onCellStarted(const QString &cellId);
    void onStreamOutput(const QString &cellId, bool isStderr, const QString &text);
    void onResultOutput(const QString &cellId, const QJsonObject &data, int count);
    void onError(const QString &cellId, const QString &ename, const QString &evalue,
                 const QStringList &traceback, int line);
    void onCellFinished(const QString &cellId, bool ok, int durationMs);
    void onBatchFinished(int total, int failed, bool interrupted);

    NotebookExecutor *m_executor = nullptr;
    CellLookup m_lookup;
    CellSource m_source;

    qint64  m_batchStartedMs = 0;
    QString m_firstFailedCellId;
};

#endif // NOTEBOOKRUNROUTER_H
