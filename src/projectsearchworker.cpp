// projectsearchworker.cpp
#include "projectsearchworker.h"

#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QThread>

#include "notebookdocument.h"
#include "projectsearch.h"

namespace {

// Сколько файлов накапливаем, прежде чем отдать пачку в UI.
constexpr int kBatchSize = 25;

// Потолок времени на один файл. Регулярка вида "(a+)+b" на длинной строке
// может считаться секундами — такой файл мягко пропускаем с пометкой в лог.
constexpr int kFileBudgetMs = 2000;

// Первые байты для определения «бинарник это или текст».
constexpr int kSniffBytes = 4096;

} // namespace

ProjectSearchWorker::ProjectSearchWorker(QObject *parent)
    : QObject(parent)
{
}

ProjectSearchWorker::~ProjectSearchWorker()
{
    cancel();
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(3000);
    }
}

void ProjectSearchWorker::cancel()
{
    m_cancelRequested.storeRelaxed(1);
}

bool ProjectSearchWorker::isStale(quint64 generation) const
{
    return m_cancelRequested.loadRelaxed() != 0
           || m_generation.loadRelaxed() != generation;
}

quint64 ProjectSearchWorker::start(const QString &root,
                                   const ProjectSearch::Query &query,
                                   const ProjectSearch::Limits &limits)
{
    const quint64 generation = m_generation.fetchAndAddRelaxed(1) + 1;

    // Новый запуск отменяет предыдущий: флаг поднимается ДО создания потока,
    // и старый прогон завершится на своей ближайшей проверке.
    m_cancelRequested.storeRelaxed(1);

    if (m_thread) {
        // Прошлый поток дожидаем: иначе два обхода одновременно жгли бы диск.
        m_thread->quit();
        m_thread->wait(5000);
        m_thread->deleteLater();
        m_thread = nullptr;
    }

    m_cancelRequested.storeRelaxed(0);
    m_running.storeRelaxed(1);
    m_generation.storeRelaxed(generation);

    m_thread = QThread::create([this, generation, root, query, limits]() {
        run(generation, root, query, limits);
    });
    m_thread->setObjectName(QStringLiteral("ProjectSearchWorker"));
    m_thread->start();

    return generation;
}

void ProjectSearchWorker::run(quint64 generation,
                              const QString &root,
                              const ProjectSearch::Query query,
                              const ProjectSearch::Limits limits)
{
    ProjectSearch::Stats stats;

    const QRegularExpression pattern = ProjectSearch::compilePattern(query);
    if (query.text.isEmpty()) {
        m_running.storeRelaxed(0);
        emit failed(generation, tr("Пустой запрос"));
        return;
    }
    if (!pattern.isValid()) {
        m_running.storeRelaxed(0);
        emit failed(generation, tr("Некорректное регулярное выражение"));
        return;
    }

    const QDir rootDir(root);
    if (root.isEmpty() || !rootDir.exists()) {
        m_running.storeRelaxed(0);
        emit failed(generation, tr("Каталог проекта не найден"));
        return;
    }

    QVector<ProjectSearch::FileResult> batch;
    batch.reserve(kBatchSize);

    auto flush = [&]() {
        if (batch.isEmpty())
            return;
        emit filesFound(generation, batch);
        batch.clear();
    };

    QDirIterator it(rootDir.absolutePath(),
                    QDir::Files | QDir::NoSymLinks | QDir::Readable,
                    QDirIterator::Subdirectories);

    while (it.hasNext()) {
        if (isStale(generation)) {
            m_running.storeRelaxed(0);
            emit cancelled(generation);
            return;
        }

        const QString path = it.next();
        Q_UNUSED(path);
        const QFileInfo info = it.fileInfo();
        // Служебные каталоги: проверяем весь путь от корня, а не только
        // имя файла — иначе venv/lib/python3.12/... просочился бы внутрь.
        QString dirPath = info.absolutePath();
        bool inSkippedDir = false;
        while (dirPath.size() > rootDir.absolutePath().size()) {
            const QFileInfo dirInfo(dirPath);
            if (ProjectSearch::isSkippedDirectory(dirInfo.fileName())) {
                inSkippedDir = true;
                break;
            }
            dirPath = dirInfo.absolutePath();
        }
        if (inSkippedDir)
            continue;

        if (!ProjectSearch::isSearchableFile(info.absoluteFilePath()))
            continue;

        if (info.size() > limits.maxFileBytes)
            continue;

        ++stats.filesScanned;

        QVector<ProjectSearch::Match> matches;
        bool fileTruncated = false;

        if (info.suffix().compare(QLatin1String("ipynb"), Qt::CaseInsensitive) == 0) {
            // Блокнот ищем НАТИВНО: в JSON исходник ячеек лежит строками
            // с \n внутри, поэтому построчный grep по .ipynb находил бы
            // только обрывки и давал бы строку не того файла.
            NotebookDocument notebook;
            if (notebook.loadFromFile(info.absoluteFilePath()) == NotebookDocument::LoadStatus::Ok) {
                for (int i = 0; i < notebook.cellCount() && !fileTruncated; ++i) {
                    if (isStale(generation))
                        break;
                    const NotebookCell &cell = notebook.cell(i);
                    bool cellTruncated = false;
                    const QVector<ProjectSearch::Match> cellMatches =
                        ProjectSearch::findInText(cell.source, pattern, limits, 0, &cellTruncated);
                    for (ProjectSearch::Match m : cellMatches) {
                        m.cellId = cell.cellId;
                        matches.append(m);
                    }
                    fileTruncated = fileTruncated || cellTruncated;
                    if (matches.size() >= limits.maxMatchesPerFile) {
                        matches.resize(limits.maxMatchesPerFile);
                        fileTruncated = true;
                    }
                }
            }
        } else {
            QFile file(info.absoluteFilePath());
            if (file.open(QIODevice::ReadOnly)) {
                const QByteArray head = file.read(kSniffBytes);
                if (!ProjectSearch::looksBinary(head)) {
                    file.seek(0);
                    const QString text = QString::fromUtf8(file.readAll());
                    matches = ProjectSearch::findInText(text, pattern, limits, 0, &fileTruncated);
                }
                file.close();
            }
        }

        if (isStale(generation)) {
            m_running.storeRelaxed(0);
            emit cancelled(generation);
            return;
        }

        if (matches.isEmpty())
            continue;

        // Общий потолок по проекту: останавливаемся, но отдаём то, что нашли.
        const int room = limits.maxMatches - stats.matchesFound;
        if (room <= 0) {
            stats.truncated = true;
            break;
        }
        if (matches.size() > room) {
            matches.resize(room);
            fileTruncated = true;
            stats.truncated = true;
        }

        ProjectSearch::FileResult fr;
        fr.path       = info.absoluteFilePath();
        fr.isNotebook = info.suffix().compare(QLatin1String("ipynb"), Qt::CaseInsensitive) == 0;
        fr.truncated  = fileTruncated;
        fr.matches    = matches;

        stats.matchesFound += matches.size();
        ++stats.filesMatched;

        batch.append(fr);

        if (batch.size() >= kBatchSize)
            flush();
    }

    flush();

    m_running.storeRelaxed(0);
    if (isStale(generation)) {
        emit cancelled(generation);
        return;
    }
    emit finished(generation, stats);
}
