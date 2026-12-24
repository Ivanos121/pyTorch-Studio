#include "gitmanager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

GitManager::GitManager(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
{
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus status) {
        const bool normalExit = (status == QProcess::NormalExit);
        const Query finishedQuery = m_currentQuery;
        const QString finishedHash = m_currentHash;
        const QByteArray out = m_process->readAllStandardOutput();
        const QByteArray err = m_process->readAllStandardError();
        m_busy = false;
        Q_UNUSED(normalExit);
        handleFinished(finishedQuery, exitCode, out, err, finishedHash);
        launchNext();
    });

    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_busy = false;
            emit commandFailed(QStringLiteral("git"), QStringLiteral("Не удалось запустить git. Проверьте, установлен ли git."));
            launchNext();
        }
    });
}

void GitManager::setRepositoryRoot(const QString &root)
{
    m_root = QDir(root).absolutePath();
    m_filesCache.clear();
}

bool GitManager::isRepository() const
{
    if (m_root.isEmpty()) return false;
    return !resolvedGitRoot().isEmpty();
}

QString GitManager::resolvedGitRoot() const
{
    if (m_root.isEmpty()) return QString();
    QDir dir(m_root);
    // Поднимаемся вверх по дереву каталогов, пока не найдём .git
    // (проект может быть подпапкой внутри git-репозитория).
    while (true) {
        if (QFileInfo(dir.absolutePath() + QStringLiteral("/.git")).exists()) {
            return dir.absolutePath();
        }
        if (!dir.cdUp()) break;
    }
    return QString();
}

QString GitManager::workRoot() const
{
    const QString gitRoot = resolvedGitRoot();
    return gitRoot.isEmpty() ? m_root : gitRoot;
}

QString GitManager::engineGitRoot() const
{
    // Корень git-репозитория самой программы (движка pyTorch-Studio).
    // Ищем .git, поднимаясь вверх от каталога бинарника и от каталога исходника.
    QStringList startDirs;
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) startDirs << appDir;
    startDirs << QFileInfo(QString::fromLatin1(__FILE__)).absolutePath();

    for (const QString &start : startDirs) {
        if (start.isEmpty()) continue;
        QDir dir(start);
        while (true) {
            if (QFileInfo(dir.absolutePath() + QStringLiteral("/.git")).exists()) {
                return dir.absolutePath();
            }
            if (!dir.cdUp()) break;
        }
    }
    return QString();
}

QString GitManager::gitRootForLog() const
{
    // Для Git Log приоритет — репозиторий самой программы.
    const QString engine = engineGitRoot();
    if (!engine.isEmpty()) return engine;
    // Фолбэк — репозиторий, в котором лежит проект (или сам проект).
    return workRoot();
}

QString GitManager::logRepositoryRoot() const
{
    return gitRootForLog();
}

void GitManager::refreshStatus()
{
    if (!isRepository()) {
        emit statusReady(QList<GitFileEntry>());
        return;
    }
    startQuery(Query::Status, {QStringLiteral("status"), QStringLiteral("--porcelain=v1")});
}

void GitManager::refreshLog(int limit)
{
    const QString logRoot = gitRootForLog();
    if (logRoot.isEmpty()) {
        emit logReady(QList<GitLogEntry>());
        return;
    }

    QStringList args{QStringLiteral("log"),
                     QStringLiteral("--all"),
                     QStringLiteral("--decorate=short"),
                     QStringLiteral("--pretty=format:%h%x1f%an%x1f%ad%x1f%s%x1f%d"),
                     QStringLiteral("--date=format:%d.%m.%Y"),
                     QStringLiteral("-n%1").arg(qMax(1, limit))};

    // Показываем историю ОСНОВНОЙ ветки (main → master), а не текущей HEAD.
    // Если основную ветку определить не удалось — git log пойдёт по HEAD.
    const QString branch = mainBranchName();
    if (!branch.isEmpty()) {
        args.append(branch);
    }

    startQuery(Query::Log, args, QString(), logRoot);
}

bool GitManager::localBranchExists(const QString &name, const QString &root) const
{
    const QString dir = root.isEmpty() ? gitRootForLog() : root;
    if (dir.isEmpty() || name.isEmpty()) return false;
    QProcess probe;
    probe.setWorkingDirectory(dir);
    probe.setProgram(QStringLiteral("git"));
    probe.setArguments({QStringLiteral("rev-parse"), QStringLiteral("--verify"),
                        QStringLiteral("--quiet"),
                        QStringLiteral("refs/heads/") + name});
    probe.start();
    if (!probe.waitForFinished(3000)) {
        probe.kill();
        probe.waitForFinished(500);
        return false;
    }
    return probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0;
}

QString GitManager::mainBranchName(const QString &root) const
{
    const QString dir = root.isEmpty() ? gitRootForLog() : root;
    if (dir.isEmpty()) return QString();

    // Классические имена основной ветки по порядку предпочтения.
    static const QStringList candidates{QStringLiteral("main"), QStringLiteral("master")};
    for (const QString &name : candidates) {
        if (localBranchExists(name, dir)) return name;
    }

    // Фолбэк — текущая ветка HEAD (detached → пусто, тогда git log по HEAD).
    QProcess probe;
    probe.setWorkingDirectory(dir);
    probe.setProgram(QStringLiteral("git"));
    probe.setArguments({QStringLiteral("symbolic-ref"), QStringLiteral("--short"),
                        QStringLiteral("-q"), QStringLiteral("HEAD")});
    probe.start();
    if (probe.waitForFinished(3000)
        && probe.exitStatus() == QProcess::NormalExit
        && probe.exitCode() == 0) {
        const QString head = QString::fromUtf8(probe.readAllStandardOutput()).trimmed();
        if (!head.isEmpty()) return head;
    }
    return QString();
}

void GitManager::refreshBranches()
{
    const QString branchRoot = gitRootForLog();
    if (branchRoot.isEmpty()) {
        emit branchesReady(QList<GitBranchEntry>());
        return;
    }
    // Один вызов for-each-ref: имя, короткий хеш, дата, upstream (и его track), HEAD-маркер.
    // Разделитель «;» — он не встречается в именах веток и в дате/маркерах.
    static const QString fmt =
        QStringLiteral("--format=%(refname);%(refname:short);%(objectname:short)"
                       ";%(committerdate:format:%Y-%m-%d %H:%M);%(upstream:short)"
                       ";%(upstream:track);%(HEAD)");
    startQuery(Query::Branches,
               {QStringLiteral("for-each-ref"), fmt,
                QStringLiteral("refs/heads"), QStringLiteral("refs/remotes")},
               QString(), branchRoot);
}

void GitManager::requestCommitStat(const QString &hash)
{
    if (!isRepository() || hash.isEmpty()) return;
    startQuery(Query::CommitStat,
               {QStringLiteral("show"), QStringLiteral("--stat"), QStringLiteral("--oneline"), hash},
               hash);
}

void GitManager::requestCommitFiles(const QString &hash)
{
    if (hash.isEmpty()) return;

    // Из кэша — мгновенно.
    if (m_filesCache.contains(hash)) {
        emit commitFilesReady(hash, m_filesCache.value(hash));
        return;
    }

    const QString root = gitRootForLog();
    if (root.isEmpty()) {
        emit commitFilesReady(hash, QList<GitFileChange>());
        return;
    }

    // --raw даёт статус (M/A/D/R), --numstat — counts; обе секции в одном выводе.
    // --format= убирает заголовок коммита.
    startQuery(Query::CommitFiles,
               {QStringLiteral("show"), QStringLiteral("--raw"), QStringLiteral("--numstat"),
                QStringLiteral("--find-renames"), QStringLiteral("--format="), hash},
               hash, root);
}

void GitManager::startQuery(Query query, const QStringList &arguments, const QString &hash,
                            const QString &root)
{
    const QString effectiveRoot = root.isEmpty() ? workRoot() : root;
    if (effectiveRoot.isEmpty()) {
        emit commandFailed(QStringLiteral("git"), QStringLiteral("Не задан корень репозитория"));
        return;
    }

    // Если такая же команда уже стоит в очереди — не дублируем её.
    for (const PendingQuery &q : m_queue) {
        if (q.query == query && q.arguments == arguments) return;
    }

    m_queue.append(PendingQuery{query, arguments, hash, effectiveRoot});
    if (!m_busy) {
        launchNext();
    }
}

void GitManager::launchNext()
{
    if (m_busy || m_queue.isEmpty()) return;

    const PendingQuery job = m_queue.takeFirst();
    m_busy = true;
    m_currentQuery = job.query;
    m_currentHash = job.hash;

    m_process->setWorkingDirectory(job.root.isEmpty() ? workRoot() : job.root);
    m_process->setProgram(QStringLiteral("git"));
    m_process->setArguments(job.arguments);
    m_process->start();
}

void GitManager::handleFinished(Query query, int exitCode, const QByteArray &out, const QByteArray &err, const QString &hash)
{
    if (exitCode != 0) {
        const QString errorText = QString::fromUtf8(err).trimmed();
        switch (query) {
        case Query::Status:   emit statusReady(QList<GitFileEntry>()); break;
        case Query::Log:      emit logReady(QList<GitLogEntry>()); break;
        case Query::Branches: emit branchesReady(QList<GitBranchEntry>()); break;
        case Query::CommitStat: break;
        case Query::CommitFiles: emit commitFilesReady(hash, QList<GitFileChange>()); break;
        }
        // «not a git repository», «does not have any commits yet» — это не ошибка UI, а пустой результат.
        if (!errorText.contains(QStringLiteral("not a git repository"), Qt::CaseInsensitive)
            && !errorText.contains(QStringLiteral("does not have any commits yet"), Qt::CaseInsensitive)
            && !errorText.contains(QStringLiteral("ambiguous argument"), Qt::CaseInsensitive))
        {
            emit commandFailed(QStringLiteral("git"), errorText);
        }
        return;
    }

    switch (query) {
    case Query::Status: {
        emit statusReady(parseStatusPorcelain(out));
        break;
    }
    case Query::Log: {
        QList<GitLogEntry> entries;
        const QStringList lines = QString::fromUtf8(out).split('\n', Qt::SkipEmptyParts);
        entries.reserve(lines.size());
        for (const QString &line : lines) {
            const QStringList parts = line.split(QChar(0x1f));
            if (parts.size() < 4) continue;
            GitLogEntry e;
            e.hash = parts.at(0).trimmed();
            e.author = parts.at(1).trimmed();
            e.date = parts.at(2).trimmed();
            e.subject = parts.at(3).trimmed();
            if (parts.size() >= 5) e.decorations = parts.at(4).trimmed();
            entries.append(e);
        }
        emit logReady(entries);
        break;
    }
    case Query::Branches: {
        QList<GitBranchEntry> entries;
        const QStringList lines = QString::fromUtf8(out).split('\n', Qt::SkipEmptyParts);
        entries.reserve(lines.size());

        // Регекс ahead/behind: "ahead 10, behind 19", "впереди 10, отставание 19".
        static const QRegularExpression reAhead(
            QStringLiteral("(?:(?:ahead|впереди)\\s+(\\d+))"));
        static const QRegularExpression reBehind(
            QStringLiteral("(?:(?:behind|отставание|позади)\\s+(\\d+))"));

        for (const QString &line : lines) {
            const QStringList p = line.split(QLatin1Char(';'));
            if (p.size() < 7) continue;
            const QString refname = p.at(0).trimmed();
            GitBranchEntry e;
            e.name    = p.at(1).trimmed();
            e.commit  = p.at(2).trimmed();
            e.date    = p.at(3).trimmed();
            e.upstream = p.at(4).trimmed();
            const QString track = p.at(5);
            e.isCurrent = p.at(6).trimmed() == QStringLiteral("*");

            QRegularExpressionMatch ma = reAhead.match(track);
            if (ma.hasMatch()) e.ahead = ma.captured(1).toInt();
            QRegularExpressionMatch mb = reBehind.match(track);
            if (mb.hasMatch()) e.behind = mb.captured(1).toInt();

            if (refname.startsWith(QStringLiteral("refs/remotes/"))) {
                e.isRemote = true;
                if (e.name.endsWith(QStringLiteral("/HEAD")))
                    e.isRemoteHead = true;
            } else if (!refname.startsWith(QStringLiteral("refs/heads/"))) {
                continue; // служебные ссылки не показываем
            }
            if (e.name.isEmpty()) continue;
            entries.append(e);
        }
        emit branchesReady(entries);
        break;
    }
    case Query::CommitStat: {
        emit commitStatReady(hash, QString::fromUtf8(out));
        break;
    }
    case Query::CommitFiles: {
        const QList<GitFileChange> files = parseCommitNumstat(out);
        m_filesCache.insert(hash, files);
        emit commitFilesReady(hash, files);
        break;
    }
    }
}

QList<GitFileEntry> GitManager::parseStatusPorcelain(const QByteArray &raw) const
{
    QList<GitFileEntry> entries;
    const QString text = QString::fromUtf8(raw);
    const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    entries.reserve(lines.size());

    for (const QString &line : lines) {
        if (line.size() < 4) continue;
        GitFileEntry e;
        e.statusCode = line.left(2);
        QString path = line.mid(3).trimmed();
        // Переименования выводятся как "R  old -> new"
        const int arrow = path.indexOf(QStringLiteral(" -> "));
        if (arrow != -1) path = path.mid(arrow + 4).trimmed();
        // Убираем обрамляющие кавычки для путей с пробелами/спецсимволами
        if (path.startsWith('"') && path.endsWith('"') && path.size() > 1) {
            path = path.mid(1, path.size() - 2);
        }
        e.path = path;
        e.staged = (e.statusCode.at(0) != ' ' && e.statusCode.at(0) != '?');
        e.modified = QFileInfo(m_root + QLatin1Char('/') + path).lastModified();
        entries.append(e);
    }
    return entries;
}

QList<GitFileChange> GitManager::parseCommitNumstat(const QByteArray &raw) const
{
    // Разбираем объединённый вывод `git show --raw --numstat --format=`:
    //  - строки raw:        ":100644 100644 oldhash newhash M<TAB>path"
    //  - строки numstat:    "added\tdeleted\tpath"   (added/deleted = "-" для бинарных)
    // Мержим numstat в записи по пути; статус берём из raw-строки.
    const QString text = QString::fromUtf8(raw);
    const QStringList lines = text.split('\n', Qt::SkipEmptyParts);

    QList<GitFileChange> ordered;
    QHash<QString, int> indexByPath;

    auto normPath = [](QString p) {
        p = p.trimmed();
        // --find-renames в numstat: "old => new" или "pre/{old => new}/post"
        const int arrow = p.indexOf(QStringLiteral(" => "));
        if (arrow != -1) {
            // берём новое имя, упрощённо: всё после "=>" (для простых случаев)
            QString right = p.mid(arrow + 4).trimmed();
            const int close = right.indexOf(QLatin1Char('}'));
            if (close != -1) right = right.left(close); // для фигурных скобок
            p = right;
        }
        if (p.startsWith(QLatin1Char('"')) && p.endsWith(QLatin1Char('"')) && p.size() > 1) {
            p = p.mid(1, p.size() - 2);
        }
        return p;
    };

    for (const QString &line : lines) {
        if (line.startsWith(QLatin1Char(':'))) {
            // raw-строка: ... status <TAB> path
            const int tab = line.indexOf(QLatin1Char('\t'));
            if (tab < 0) continue;
            const QString meta = line.left(tab);
            const QString path = normPath(line.mid(tab + 1));
            const QStringList metaParts = meta.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            QChar status = QLatin1Char('M');
            if (!metaParts.isEmpty()) {
                const QString st = metaParts.last();
                if (!st.isEmpty()) status = st.at(0);
            }
            GitFileChange change;
            change.status = status;
            change.path = path;
            indexByPath.insert(path, ordered.size());
            ordered.append(change);
        } else if (!line.startsWith(QLatin1Char(' ')) && line.contains(QLatin1Char('\t'))) {
            // numstat-строка: added\tdeleted\tpath
            const QStringList parts = line.split(QLatin1Char('\t'));
            if (parts.size() < 3) continue;
            const QString path = normPath(parts.at(2));
            bool okA = false, okD = false;
            int add = parts.at(0).toInt(&okA);
            int del = parts.at(1).toInt(&okD);
            const int idx = indexByPath.value(path, -1);
            if (idx >= 0) {
                ordered[idx].additions = okA ? add : -1;   // "-" => бинарный (-1)
                ordered[idx].deletions = okD ? del : -1;
            } else {
                GitFileChange change;
                change.status = QLatin1Char('M');
                change.path = path;
                change.additions = okA ? add : -1;
                change.deletions = okD ? del : -1;
                indexByPath.insert(path, ordered.size());
                ordered.append(change);
            }
        }
    }
    return ordered;
}
