// projectsearchworker.h
#ifndef PROJECTSEARCHWORKER_H
#define PROJECTSEARCHWORKER_H

// =========================================================================
// ProjectSearchWorker — обход проекта в отдельном потоке.
//
// Зачем отдельный поток: панель поиска по проекту открывается на огромных
// папках (src/ этой IDE, projects/ с прошивками STM32), и обход диска в
// главном потоке давал бы секундные залипания UI.
//
// Что важно (и чем это отличается от «просто QThread»):
//   * рабочий поток НЕ трогает ни один QWidget, ни QTextDocument и ни один
//     CodeEditor: наружу уходят только чистые данные (FileResult);
//   * результаты публикуются ПАЧКАМИ, поэтому дерево наполняется по мере
//     обхода, как в VS Code, а не в самом конце;
//   * каждый запуск получает номер поколения. Результаты прошлого поколения
//     отбрасываются: пользователь печатает быстро, и хвост старого поиска
//     не должен «досыпать» файлы в новое дерево;
//   * отмена — атомарный флаг, проверяемый и между файлами, и внутри файла
//     (на больших .py/.ipynb).
// =========================================================================

#include <QAtomicInt>
#include <QObject>
#include <QStringList>
#include <QVector>

#include "projectsearch.h"

class QThread;

class ProjectSearchWorker : public QObject
{
    Q_OBJECT
public:
    explicit ProjectSearchWorker(QObject *parent = nullptr);
    ~ProjectSearchWorker() override;

    // Запустить обход. Предыдущий прогон (если ещё идёт) отменяется.
    // Возвращает номер поколения — вызывающий может его игнорировать,
    // сигналы уже помечены правильным номером.
    quint64 start(const QString &root,
                  const ProjectSearch::Query &query,
                  const ProjectSearch::Limits &limits = ProjectSearch::Limits());

    // Мягкая отмена: текущий прогон завершится на ближайшей проверке флага.
    void cancel();

    bool isRunning() const { return m_running.loadRelaxed() != 0; }
    quint64 generation() const { return m_generation.loadRelaxed(); }

signals:
    // Пачка готовых файлов (может быть больше одного за раз).
    void filesFound(quint64 generation, const QVector<ProjectSearch::FileResult> &results);
    // Прогресс: сколько файлов уже просмотрено и сколько всего найдено.
    void progress(quint64 generation, int filesScanned, int matchesFound);
    // Итог: сводка + флаг «упёрлись в лимит совпадений».
    void finished(quint64 generation, const ProjectSearch::Stats &stats);
    void cancelled(quint64 generation);
    // Ошибка конфигурации (нет корня, битая регулярка).
    void failed(quint64 generation, const QString &message);

private:
    void run(quint64 generation, const QString &root,
             const ProjectSearch::Query query, const ProjectSearch::Limits limits);

    // Проверка «нас отменили или нас перебили новым запуском».
    bool isStale(quint64 generation) const;

    QThread *m_thread = nullptr;
    QAtomicInteger<quint64> m_generation { 0 };
    QAtomicInt m_running { 0 };
    // true, если текущий прогон отменён: проверяется в обходе и в матчере.
    QAtomicInt m_cancelRequested { 0 };
};

#endif // PROJECTSEARCHWORKER_H
