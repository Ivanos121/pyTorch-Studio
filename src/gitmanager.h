#ifndef GITMANAGER_H
#define GITMANAGER_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QDateTime>
#include <QHash>

// Запись `git status --porcelain` для режима «Изменения»
struct GitFileEntry
{
    QString path;        // путь относительно корня репозитория
    QString statusCode;  // двухбуквенный код porcelain: "M ", " M", "??", "A ", "D ", "R " ...
    QDateTime modified;  // время последней модификации файла на диске
    bool staged = false; // индекс (первая колонка кода) содержит изменение
};

// Запись `git log` для режима «Git Log»
struct GitLogEntry
{
    QString hash;
    QString author;
    QString date;
    QString subject;
    QString decorations;  // сырые маркеры из --decorate, напр. "HEAD -> main, origin/main"
};

// Изменённый файл внутри коммита (для раскрытия «Git Log»)
struct GitFileChange
{
    QChar status;        // 'M' / 'A' / 'D' / 'R' / 'C' / 'T' / '?'
    QString path;
    int additions = 0;   // строк добавлено (из --numstat), -1 = бинарный
    int deletions = 0;   // строк удалено
};

// Запись `git for-each-ref` для режима «Ветки Git»
struct GitBranchEntry
{
    QString name;        // короткое имя ветки ("main", "origin/main")
    QString commit;      // короткий хеш
    QString date;        // дата последнего коммита "yyyy-MM-dd HH:mm"
    QString comment;     // подпись/комментарий (для совместимости)
    QString upstream;    // upstream-ветка, напр. "origin/main" (пусто, если нет)
    int ahead = 0;       // коммитов впереди upstream
    int behind = 0;      // коммитов позади upstream
    bool isCurrent = false;
    bool isRemote = false;
    bool isRemoteHead = false; // симлинк remotes/origin/HEAD
};

// Менеджер git-команд. ТОЛЬКО ЧТЕНИЕ: status / log / branch / show.
// Никаких commit, push, checkout, branch -d.
class GitManager : public QObject
{
    Q_OBJECT
public:
    explicit GitManager(QObject *parent = nullptr);

    void setRepositoryRoot(const QString &root);
    QString repositoryRoot() const { return m_root; }
    bool isRepository() const;

    void refreshStatus();
    void refreshLog(int limit = 200);
    void refreshBranches();
    void requestCommitStat(const QString &hash);
    // Файлы изменений коммита (git show --numstat + --name-status) для раскрытия в дереве лога.
    void requestCommitFiles(const QString &hash);

    // Имя «основной» ветки репозитория: main → master → текущая HEAD.
    // Пустая строка, если определить не удалось. root — каталог репозитория (по умолчанию gitRootForLog()).
    QString mainBranchName(const QString &root = QString()) const;

    // Корень git-репозитория самой программы (движка pyTorch-Studio).
    // Пусто, если .git движка не найден.
    QString engineGitRoot() const;

    // Корень репозитория, который используется для режимов «Git Log»/«Ветки»:
    // сначала .git программы, затем репозиторий проекта. Пусто, если ни одного нет.
    QString logRepositoryRoot() const;

signals:
    void statusReady(const QList<GitFileEntry> &entries);
    void logReady(const QList<GitLogEntry> &entries);
    void branchesReady(const QList<GitBranchEntry> &entries);
    void commitStatReady(const QString &hash, const QString &text);
    void commitFilesReady(const QString &hash, const QList<GitFileChange> &files);
    void commandFailed(const QString &command, const QString &errorText);

private:
    enum class Query { Status, Log, Branches, CommitStat, CommitFiles };

    struct PendingQuery {
        Query query;
        QStringList arguments;
        QString hash;
        QString root;   // рабочий каталог git-команды
    };

    void startQuery(Query query, const QStringList &arguments, const QString &hash = QString(),
                    const QString &root = QString());
    void launchNext();
    void handleFinished(Query query, int exitCode, const QByteArray &out, const QByteArray &err, const QString &hash);

    QList<GitFileEntry> parseStatusPorcelain(const QByteArray &raw) const;
    QList<GitFileChange> parseCommitNumstat(const QByteArray &raw) const;

    // Синхронно проверяет существование локальной ветки (refs/heads/<name>).
    bool localBranchExists(const QString &name, const QString &root = QString()) const;

    // Корень git-репозитория (ищем .git вверх по дереву от m_root). Пусто, если не репозиторий.
    QString resolvedGitRoot() const;
    // Рабочий каталог для git-команд: resolvedGitRoot() или m_root как фолбэк.
    QString workRoot() const;
    // Корень для режимов «Git Log»/«Ветки»: сначала репозиторий программы, затем проекта.
    QString gitRootForLog() const;

    QString m_root;
    QProcess *m_process = nullptr;
    Query m_currentQuery = Query::Status;
    QString m_currentHash;
    bool m_busy = false;
    QList<PendingQuery> m_queue;
    QHash<QString, QList<GitFileChange>> m_filesCache;  // кэш файлов коммита по хешу
};

#endif // GITMANAGER_H
