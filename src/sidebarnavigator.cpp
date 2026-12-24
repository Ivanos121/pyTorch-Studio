#include "sidebarnavigator.h"
#include "gitmanager.h"
#include "gitlogdelegate.h"
#include "gitbranchdelegate.h"

#include <QTreeView>
#include <QDebug>
#include <QHeaderView>
#include <QStyledItemDelegate>
#include <QFileSystemModel>
#include <QStandardItemModel>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QModelIndex>
#include <QProcess>
#include <QFile>
#include <QTextStream>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QSortFilterProxyModel>

namespace {
const char *kFormatKey = "sidebar/navigatorMode";
const char *kFsRootKey = "sidebar/fileSystemRoot";

// Служебный путь внутри «Открытых документов» (см. fileComboBox / DocumentManager)
bool isServiceKey(const QString &key)
{
    return key == QStringLiteral("MAIN_SCREEN") || key == QStringLiteral("AI_CHAT_SCREEN");
}

QColor colorForGitStatus(const QString &code)
{
    if (code.contains(QLatin1Char('?'))) return QColor(0x2e, 0x7d, 0x32);   // новый — зелёный
    if (code.contains(QLatin1Char('D'))) return QColor(0xc6, 0x28, 0x28);   // удалён — красный
    if (code.contains(QLatin1Char('A'))) return QColor(0x15, 0x65, 0xc0);   // добавлен — синий
    if (code.contains(QLatin1Char('R'))) return QColor(0x6a, 0x1b, 0x9a);   // переименован — фиолетовый
    if (code.contains(QLatin1Char('M'))) return QColor(0xef, 0x6c, 0x00);   // изменён — оранжевый
    return QColor(0x33, 0x33, 0x33);
}

// Перечислить тестовые файлы проекта (path, число найденных тестов)
QList<QPair<QString, int>> findTestFiles(const QString &root)
{
    QList<QPair<QString, int>> result;
    if (root.isEmpty()) return result;

    const QSet<QString> skipDirs = {
        QStringLiteral("venv"), QStringLiteral(".venv"), QStringLiteral(".git"),
        QStringLiteral("__pycache__"), QStringLiteral("build"), QStringLiteral("node_modules"),
        QStringLiteral("models"), QStringLiteral("Logs")
    };

    static const QRegularExpression reDef(QStringLiteral("(?m)^\\s*(?:async\\s+)?def\\s+(test\\w*)\\s*\\("));
    static const QRegularExpression reClass(QStringLiteral("(?m)^\\s*class\\s+(\\w+)\\s*\\([^)]*TestCase[^)]*\\)"));

    QDirIterator it(root, {QStringLiteral("*.py")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo fi(path);

        // Пропускаем содержимое служебных каталогов
        bool inSkipped = false;
        QDir parentDir = fi.absoluteDir();
        while (parentDir.absolutePath().size() > root.size()) {
            if (skipDirs.contains(parentDir.dirName())) { inSkipped = true; break; }
            parentDir.cdUp();
        }
        if (inSkipped) continue;

        // Читаем содержимое и определяем тесты по фактическому коду (def test_* / TestCase).
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        const QString content = QString::fromUtf8(f.readAll());
        f.close();

        int count = 0;
        auto defIt = reDef.globalMatch(content);
        while (defIt.hasNext()) { defIt.next(); ++count; }
        int classCount = 0;
        auto classIt = reClass.globalMatch(content);
        while (classIt.hasNext()) { classIt.next(); ++classCount; }

        // Учитываем файл только если в нём реально есть тесты (def test_* / TestCase).
        // Пустые заготовки вроде tests/__init__.py не считаются тестами.
        if (count > 0 || classCount > 0) {
            result.append(qMakePair(path, count + classCount));
        }
    }
    return result;
}

// Найти тест-функции/классы файла с номерами строк
struct TestItem {
    QString name;
    int line = 0;
    bool isClass = false;
};

QList<TestItem> parseTestItems(const QString &path)
{
    QList<TestItem> items;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return items;
    const QString content = QString::fromUtf8(f.readAll());
    f.close();

    static const QRegularExpression reDef(QStringLiteral("^\\s*(?:async\\s+)?def\\s+(test\\w*)\\s*\\("));
    static const QRegularExpression reClass(QStringLiteral("^\\s*class\\s+(\\w+)\\s*\\([^)]*TestCase[^)]*\\)"));

    const QStringList lines = content.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        QRegularExpressionMatch mDef = reDef.match(line);
        if (mDef.hasMatch()) {
            TestItem item;
            item.name = mDef.captured(1);
            item.line = i + 1;
            items.append(item);
            continue;
        }
        QRegularExpressionMatch mClass = reClass.match(line);
        if (mClass.hasMatch()) {
            TestItem item;
            item.name = mClass.captured(1);
            item.line = i + 1;
            item.isClass = true;
            items.append(item);
        }
    }
    return items;
}
} // namespace

SidebarNavigator::SidebarNavigator(QTreeView *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
    if (m_view) {
        connect(m_view, &QTreeView::doubleClicked, this, &SidebarNavigator::onDoubleClicked);
        connect(m_view, &QTreeView::expanded, this, &SidebarNavigator::onGitLogExpanded);
    }
}

SidebarNavigator::~SidebarNavigator()
{
    if (m_testProcess && m_testProcess->state() != QProcess::NotRunning) {
        m_testProcess->kill();
    }
}

void SidebarNavigator::ensureModels()
{
    if (!m_git) {
        m_git = new GitManager(this);

        connect(m_git, &GitManager::statusReady, this, [this](const QList<GitFileEntry> &entries) {
            if (!m_changesModel) return;
            m_changesModel->removeRows(0, m_changesModel->rowCount());
            m_changesModel->setHorizontalHeaderLabels({QStringLiteral("Статус"), QStringLiteral("Файл"), QStringLiteral("Изменён")});

            // Свежие изменения — сверху
            QList<GitFileEntry> sorted = entries;
            std::sort(sorted.begin(), sorted.end(), [](const GitFileEntry &a, const GitFileEntry &b) {
                return a.modified > b.modified;
            });

            for (const GitFileEntry &e : sorted) {
                auto *statusItem = new QStandardItem(e.statusCode.trimmed());
                auto *pathItem = new QStandardItem(e.path);
                const QString timeText = e.modified.isValid() ? e.modified.toString(QStringLiteral("dd.MM.yyyy HH:mm")) : QStringLiteral("—");
                auto *timeItem = new QStandardItem(timeText);

                const QColor c = colorForGitStatus(e.statusCode);
                statusItem->setForeground(QBrush(c));
                pathItem->setForeground(QBrush(c));
                statusItem->setEditable(false);
                pathItem->setEditable(false);
                timeItem->setEditable(false);

                pathItem->setData(m_projectRoot + QLatin1Char('/') + e.path, Qt::UserRole);
                pathItem->setToolTip(e.path);
                if (e.staged) {
                    QFont f = pathItem->font();
                    f.setBold(true);
                    pathItem->setFont(f);
                }

                QList<QStandardItem *> row{statusItem, pathItem, timeItem};
                m_changesModel->appendRow(row);
            }

            if (m_mode == SidebarMode::Changes) {
                m_view->setModel(m_changesModel);
                m_view->expandAll();
            }
        });

        connect(m_git, &GitManager::logReady, this, [this](const QList<GitLogEntry> &entries) {
            if (!m_logModel) return;

            // Дерево в стиле IDE: корень — репозиторий, дети — коммиты.
            m_logModel->clear();
            m_logModel->setHorizontalHeaderLabels({QStringLiteral("Git Log")});

            const QString repoPath = m_git ? m_git->engineGitRoot() : QString();
            auto *repoItem = new QStandardItem(repoPath.isEmpty()
                ? QStringLiteral("git") : repoPath);
            repoItem->setEditable(false);
            repoItem->setData(int(GitLogDelegate::NodeRepo), GitLogDelegate::NodeTypeRole);
            repoItem->setToolTip(repoPath);
            m_logModel->appendRow(repoItem);

            for (const GitLogEntry &e : entries) {
                auto *subjectItem = new QStandardItem(e.subject);
                subjectItem->setEditable(false);
                subjectItem->setData(int(GitLogDelegate::NodeCommit), GitLogDelegate::NodeTypeRole);
                subjectItem->setData(e.hash, GitLogDelegate::HashRole);
                subjectItem->setData(e.hash.left(8), GitLogDelegate::ShortHashRole);
                subjectItem->setData(e.date, GitLogDelegate::DateRole);
                subjectItem->setData(e.subject, GitLogDelegate::SubjectRole);

                // Маркеры веток из --decorate: "HEAD -> main, origin/main, tag: v1"
                QStringList decos;
                bool isHead = false;
                const QString raw = e.decorations.trimmed();
                if (!raw.isEmpty()) {
                    QString inner = raw;
                    if (inner.startsWith(QLatin1Char('(')) && inner.endsWith(QLatin1Char(')')))
                        inner = inner.mid(1, inner.size() - 2);
                    const QStringList parts = inner.split(QStringLiteral(", "), Qt::SkipEmptyParts);
                    for (QString d : parts) {
                        d = d.trimmed();
                        if (d.startsWith(QStringLiteral("HEAD -> "))) {
                            isHead = true;
                            decos << QStringLiteral("HEAD");
                            d = d.mid(int(qstrlen("HEAD -> ")));
                        } else if (d == QStringLiteral("HEAD")) {
                            isHead = true;
                            continue;
                        } else if (d == QStringLiteral("origin/HEAD")) {
                            continue; // служебный символ-ссылка, не показываем
                        } else if (d.startsWith(QStringLiteral("tag: "))) {
                            d = d.mid(5);
                        }
                        if (!d.isEmpty()) decos << d;
                    }
                }
                subjectItem->setData(decos, GitLogDelegate::DecorationsRole);
                subjectItem->setData(isHead, GitLogDelegate::IsHeadRole);
                subjectItem->setToolTip(QStringLiteral("%1 — %2 (%3)").arg(e.hash, e.subject, e.author));

                // Заглушка-ребёнок, чтобы у коммита была стрелка раскрытия.
                auto *placeholder = new QStandardItem(QStringLiteral("…"));
                placeholder->setEditable(false);
                placeholder->setData(int(GitLogDelegate::NodeFile), GitLogDelegate::NodeTypeRole);
                placeholder->setData(QStringLiteral("loading"), GitLogDelegate::AbsPathRole);
                subjectItem->appendRow(placeholder);

                repoItem->appendRow(subjectItem);
            }

            // Гарантируем, что модель реально в представлении, если активен режим Git Log
            if (m_mode == SidebarMode::GitLog && m_view) {
                QAbstractItemModel *vm = m_filterProxy
                    ? static_cast<QAbstractItemModel *>(m_filterProxy) : m_logModel;
                if (m_view->model() != vm) m_view->setModel(vm);
                if (m_filterProxy) m_filterProxy->invalidate();
                m_view->setRootIndex(QModelIndex());
                // Раскрываем только корень-репозиторий (не трогая все коммиты).
                const QModelIndex repoIdx = m_logModel->index(0, 0, QModelIndex());
                const QModelIndex proxyRepo = m_filterProxy
                    ? m_filterProxy->mapFromSource(repoIdx) : repoIdx;
                if (proxyRepo.isValid()) m_view->expand(proxyRepo);
            }
        });

        connect(m_git, &GitManager::commitFilesReady, this,
                [this](const QString &hash, const QList<GitFileChange> &files) {
            m_gitLogLoadingHash.clear();
            QStandardItem *commitItem = gitLogCommitItemByHash(hash);
            if (!commitItem) return;

            commitItem->removeRows(0, commitItem->rowCount());
            if (files.isEmpty()) {
                auto *empty = new QStandardItem(QStringLiteral("Нет изменённых файлов"));
                empty->setEditable(false);
                empty->setData(int(GitLogDelegate::NodeFile), GitLogDelegate::NodeTypeRole);
                commitItem->appendRow(empty);
            } else {
                const QString root = m_git ? m_git->logRepositoryRoot() : QString();
                for (const GitFileChange &f : files) {
                    auto *fileItem = new QStandardItem(f.path);
                    fileItem->setEditable(false);
                    fileItem->setData(int(GitLogDelegate::NodeFile), GitLogDelegate::NodeTypeRole);
                    fileItem->setData(f.status, GitLogDelegate::StatusRole);
                    fileItem->setData(f.additions, GitLogDelegate::AdditionsRole);
                    fileItem->setData(f.deletions, GitLogDelegate::DeletionsRole);
                    fileItem->setData(root.isEmpty() ? f.path
                                                     : root + QLatin1Char('/') + f.path,
                                      GitLogDelegate::AbsPathRole);
                    fileItem->setToolTip(f.path);
                    commitItem->appendRow(fileItem);
                }
            }

            // Раскрываем коммит (после подмены заглушки реальными файлами), с учётом прокси.
            if (m_mode == SidebarMode::GitLog && m_view) {
                const QModelIndex srcIdx = commitItem->index();
                const QModelIndex px = m_filterProxy
                    ? m_filterProxy->mapFromSource(srcIdx) : srcIdx;
                if (px.isValid()) m_view->expand(px);
            }
        });

        connect(m_git, &GitManager::branchesReady, this, [this](const QList<GitBranchEntry> &entries) {
            if (!m_branchesModel) return;

            m_branchesModel->clear();
            m_branchesModel->setHorizontalHeaderLabels({QStringLiteral("Ветки Git")});

            const QString repoPath = m_git ? m_git->logRepositoryRoot() : QString();
            auto *repoItem = new QStandardItem(repoPath.isEmpty()
                ? QStringLiteral("git") : repoPath);
            repoItem->setEditable(false);
            repoItem->setData(int(GitBranchDelegate::NodeRepo), GitBranchDelegate::NodeTypeRole);
            repoItem->setToolTip(repoPath);
            m_branchesModel->appendRow(repoItem);

            auto *localGroup  = new QStandardItem(QStringLiteral("Локальные ветки"));
            localGroup->setEditable(false);
            localGroup->setData(int(GitBranchDelegate::NodeGroup), GitBranchDelegate::NodeTypeRole);
            repoItem->appendRow(localGroup);

            auto *remoteGroup = new QStandardItem(QStringLiteral("Внешние ветки"));
            remoteGroup->setEditable(false);
            remoteGroup->setData(int(GitBranchDelegate::NodeGroup), GitBranchDelegate::NodeTypeRole);
            repoItem->appendRow(remoteGroup);

            // Под-группы по remote: "origin/feature" → remote "origin".
            QHash<QString, QStandardItem *> remoteNodes;
            auto remoteNodeFor = [&](const QString &remote) -> QStandardItem * {
                if (remoteNodes.contains(remote)) return remoteNodes.value(remote);
                auto *n = new QStandardItem(remote);
                n->setEditable(false);
                n->setData(int(GitBranchDelegate::NodeRemoteGroup), GitBranchDelegate::NodeTypeRole);
                remoteGroup->appendRow(n);
                remoteNodes.insert(remote, n);
                return n;
            };

            auto makeBranchItem = [](const GitBranchEntry &e, const QString &displayName) -> QStandardItem * {
                auto *it = new QStandardItem(displayName);
                it->setEditable(false);
                it->setData(int(GitBranchDelegate::NodeBranch), GitBranchDelegate::NodeTypeRole);
                it->setData(displayName, GitBranchDelegate::NameRole);
                it->setData(e.isCurrent, GitBranchDelegate::IsCurrentRole);
                it->setData(e.isRemote, GitBranchDelegate::IsRemoteRole);
                it->setData(e.ahead, GitBranchDelegate::AheadRole);
                it->setData(e.behind, GitBranchDelegate::BehindRole);
                it->setData(e.upstream, GitBranchDelegate::UpstreamRole);
                it->setData(e.date, GitBranchDelegate::DateRole);
                it->setData(e.commit, GitBranchDelegate::ShortHashRole);
                it->setToolTip(QStringLiteral("%1  %2").arg(e.name, e.date));
                return it;
            };

            for (const GitBranchEntry &e : entries) {
                if (e.isRemote) {
                    // "origin/main" → remote "origin", локальное имя "main".
                    QString remote = e.name.section(QLatin1Char('/'), 0, 0);
                    QString shortName = e.name.section(QLatin1Char('/'), 1);
                    if (e.isRemoteHead) shortName = QStringLiteral("HEAD");
                    remoteNodeFor(remote)->appendRow(makeBranchItem(e, shortName));
                } else {
                    localGroup->appendRow(makeBranchItem(e, e.name));
                }
            }

            // Если внешних веток нет — убираем пустую группу.
            if (remoteGroup->rowCount() == 0) repoItem->removeRow(remoteGroup->row());
            if (localGroup->rowCount() == 0) repoItem->removeRow(localGroup->row());

            // Если режим «Ветки Git» активен — обновляем вид и раскрываем группы.
            if (m_mode == SidebarMode::Branches && m_view) {
                QAbstractItemModel *viewModel = m_view->model();
                if (m_filterProxy) {
                    m_filterProxy->invalidate();
                    viewModel = static_cast<QAbstractItemModel *>(m_filterProxy);
                } else {
                    viewModel = m_branchesModel;
                }
                if (m_view->model() != viewModel) m_view->setModel(viewModel);
                m_view->setRootIndex(QModelIndex());
                m_view->expandAll();
            }
        });

        connect(m_git, &GitManager::commandFailed, this, [this](const QString &cmd, const QString &err) {
            emit statusMessage(QStringLiteral("%1: %2").arg(cmd, err), QStringLiteral("#ef5350"));
        });

        connect(m_git, &GitManager::commitStatReady, this, [this](const QString &hash, const QString &text) {
            if (text.trimmed().isEmpty()) return;
            emit statusMessage(QStringLiteral("Коммит %1").arg(hash), QStringLiteral("#3daee9"));
        });
    }
}

void SidebarNavigator::setProjectModel(QAbstractItemModel *model, const QModelIndex &rootIndex)
{
    m_projectModel = model;
    m_projectRootIndex = QPersistentModelIndex(rootIndex);
    if (m_mode == SidebarMode::Projects) {
        buildProjectsView();
    }
}

void SidebarNavigator::setProjectRoot(const QString &root)
{
    ensureModels();
    m_projectRoot = QDir(root).absolutePath();
    if (m_git) m_git->setRepositoryRoot(m_projectRoot);

    if (root.trimmed().isEmpty() && m_fsModel) {
        // при закрытии проекта входной корень «Файловой системы» оставляем прежним
    }

    // Сбрасываем данные git-режимов и тестов — перечитаем при следующем входе
    if (m_changesModel) m_changesModel->removeRows(0, m_changesModel->rowCount());
    if (m_logModel) m_logModel->removeRows(0, m_logModel->rowCount());
    if (m_branchesModel) m_branchesModel->removeRows(0, m_branchesModel->rowCount());
    if (m_testsModel) m_testsModel->removeRows(0, m_testsModel->rowCount());

    // Перечитать активный режим с новым корнем
    refresh();
}

void SidebarNavigator::setOpenDocumentsModel(QAbstractItemModel *model)
{
    m_openDocsModel = model;
    if (m_mode == SidebarMode::OpenDocuments) {
        buildOpenDocumentsView(false);
    }
}

void SidebarNavigator::captureCurrentState()
{
    if (!m_view || !m_view->model()) return;
    ViewState &st = m_states[static_cast<int>(m_mode)];
    st.model = m_view->model();
    st.rootIndex = QPersistentModelIndex(m_view->rootIndex());
    st.headerHidden = m_view->header() ? m_view->header()->isHidden() : true;
    st.uniformRowHeights = m_view->uniformRowHeights();

    st.hiddenColumns.clear();
    st.columnWidths.clear();
    const QAbstractItemModel *model = m_view->model();
    const int cols = model->columnCount();
    for (int c = 0; c < cols; ++c) {
        st.columnWidths.append(m_view->columnWidth(c));
        if (m_view->isColumnHidden(c)) st.hiddenColumns.append(c);
    }
    st.ready = true;
}

void SidebarNavigator::resetView()
{
    if (!m_view) return;
    // Возвращаем штатный делегат (не nullptr!), чтобы прочие режимы рисовались
    // обычным QStyledItemDelegate. setItemDelegate(nullptr) оставляет view БЕЗ
    // делегата — тогда строки получают нулевую высоту и не отображаются.
    m_view->setItemDelegate(new QStyledItemDelegate(m_view));
    // Отключаем фильтр-прокси (если был) — другие режимы смотрят на модель напрямую.
    if (m_filterProxy) m_filterProxy->setSourceModel(nullptr);
    m_view->setModel(nullptr);
    m_view->reset();
    m_view->setIndentation(20);
    if (m_view->header()) {
        m_view->header()->setVisible(true);
        m_view->header()->setStretchLastSection(true);
    }
    m_view->setUniformRowHeights(false);
    m_view->setRootIsDecorated(true);
    m_view->setItemsExpandable(true);
}

void SidebarNavigator::applyState(SidebarMode mode)
{
    ViewState &st = m_states[static_cast<int>(mode)];
    if (!st.model || !m_view) return;

    m_view->setModel(st.model);
    if (m_view->header()) {
        m_view->header()->setVisible(!st.headerHidden);
        m_view->header()->setStretchLastSection(!st.headerHidden);
        m_view->header()->setSectionResizeMode(QHeaderView::Interactive);
    }
    m_view->setUniformRowHeights(st.uniformRowHeights);

    if (st.rootIndex.isValid() && st.model) {
        m_view->setRootIndex(st.rootIndex);
    }

    const int cols = st.model->columnCount();
    for (int c = 0; c < cols; ++c) {
        m_view->setColumnHidden(c, st.hiddenColumns.contains(c));
        if (!st.hiddenColumns.contains(c) && c < st.columnWidths.size() && st.columnWidths.at(c) > 0) {
            m_view->setColumnWidth(c, st.columnWidths.at(c));
        }
    }

    // Колонки, которых в текущем состоянии не было — делаем видимыми по умолчанию
    for (int c = 0; c < cols; ++c) {
        if (!st.hiddenColumns.contains(c)) m_view->setColumnHidden(c, false);
    }

    m_view->expandAll();
}

void SidebarNavigator::buildProjectsView()
{
    if (!m_view) return;
    resetView();

    if (!m_projectModel) {
        ViewState &st = m_states[static_cast<int>(SidebarMode::Projects)];
        st.model = nullptr;
        st.ready = true;
        return;
    }

    m_view->setModel(m_projectModel);
    if (m_view->header()) {
        m_view->header()->setVisible(false);
        m_view->header()->setMaximumHeight(0);
    }
    m_view->setUniformRowHeights(false);

    if (m_projectRootIndex.isValid()) {
        m_view->setRootIndex(m_projectRootIndex);
    }
    // Скрываем все колонки, кроме имени
    const int cols = m_projectModel->columnCount();
    for (int c = 1; c < cols; ++c) {
        m_view->setColumnHidden(c, true);
    }
    if (cols > 0) m_view->setColumnHidden(0, false);

    // Сохраняем состояние «Проектов», чтобы возвращаться из других режимов
    captureCurrentState();
}

void SidebarNavigator::buildOpenDocumentsView(bool /*restoreState*/)
{
    if (!m_view) return;
    resetView();
    if (!m_openDocsModel) return;

    m_view->setModel(m_openDocsModel);
    if (m_view->header()) m_view->header()->setVisible(false);
    m_view->setRootIndex(QModelIndex());
    m_view->setColumnWidth(0, m_view->viewport()->width());
    m_view->setUniformRowHeights(true);
    m_view->expandAll();
    captureCurrentState();
}

void SidebarNavigator::refreshFsRoot()
{
    ensureModels();
    if (!m_fsModel) {
        m_fsModel = new QFileSystemModel(this);
        m_fsModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
        m_fsModel->setReadOnly(true);
        // Когда директория корня дочитана — гарантированно ставим её rootIndex и
        // раскрываем путь до каталога проекта и каталога программы, чтобы оба были
        // сразу видны в «полноценной» файловой системе.
        connect(m_fsModel, &QFileSystemModel::directoryLoaded, this, [this](const QString &path) {
            if (!m_view || !m_fsModel) return;
            if (m_mode != SidebarMode::FileSystem) return;
            const QString loaded = QDir::cleanPath(path);
            const QString rootClean = QDir::cleanPath(m_fsRoot);
            const QString projClean = QDir::cleanPath(m_projectRoot);
            // Корень ФС дочитан — ставим rootIndex.
            if (loaded == rootClean) {
                const QModelIndex idx = m_fsModel->index(m_fsRoot);
                if (idx.isValid()) {
                    m_view->setRootIndex(idx);
                }
            }
            // Любая директория на пути к каталогу проекта дочитана — раскрываем путь,
            // чтобы каталог проекта гарантированно оказался виден (модель асинхронна).
            if (!projClean.isEmpty() &&
                (projClean == loaded || projClean.startsWith(loaded + QLatin1Char('/')))) {
                revealPathInFs(m_projectRoot);
            }
        });
    }

    // «Файловая система» показывает всю файловую систему целиком (от корня «/»),
    // а не только каталог проекта или программы. Это позволяет видеть в дереве
    // и каталог программы, и каталог проекта одновременно.
    m_fsRoot = QDir::rootPath();
    if (m_fsRoot.isEmpty()) {
        m_fsRoot = QLatin1String("/");
    }
    m_fsModel->setRootPath(m_fsRoot);
}

void SidebarNavigator::revealPathInFs(const QString &absPath)
{
    if (!m_view || !m_fsModel) return;
    if (absPath.trimmed().isEmpty()) return;
    const QString clean = QDir::cleanPath(absPath);
    if (!QDir(clean).exists()) return;

    // Раскрываем все предки до целевого каталога (внутри текущего корня ФС).
    QModelIndex idx = m_fsModel->index(clean);
    if (!idx.isValid()) return;

    QModelIndex cur = idx;
    while (cur.isValid()) {
        m_view->expand(cur);
        if (cur == m_view->rootIndex()) break;
        cur = cur.parent();
    }
    m_view->scrollTo(idx, QAbstractItemView::PositionAtCenter);
}

void SidebarNavigator::buildFileSystemView(bool /*restoreState*/)
{
    if (!m_view) return;
    resetView();
    refreshFsRoot();

    m_view->setModel(m_fsModel);
    const QModelIndex rootIdx = m_fsModel->index(m_fsRoot);
    if (m_view->header()) m_view->header()->setVisible(false);
    m_view->setRootIndex(rootIdx.isValid() ? m_fsModel->index(m_fsRoot) : QModelIndex());
    m_view->setUniformRowHeights(true);
    // Скрываем служебные колонки
    for (int c = 1; c < m_fsModel->columnCount(); ++c) m_view->setColumnHidden(c, true);
    captureCurrentState();

    // Гарантируем видимость каталога проекта в полной файловой системе.
    // (Если модель уже дочитала корень — directoryLoaded повторно не сработает.)
    revealPathInFs(m_projectRoot);
}

void SidebarNavigator::buildChangesView()
{
    if (!m_view) return;
    ensureModels();
    if (!m_changesModel) {
        m_changesModel = new QStandardItemModel(this);
        m_changesModel->setHorizontalHeaderLabels({QStringLiteral("Статус"), QStringLiteral("Файл"), QStringLiteral("Изменён")});
    }
    resetView();
    m_view->setModel(m_changesModel);
    if (m_view->header()) m_view->header()->setVisible(true);
    m_view->setUniformRowHeights(true);
    if (m_git) {
        if (!m_git->isRepository()) {
            m_changesModel->removeRows(0, m_changesModel->rowCount());
            auto *item = new QStandardItem(QStringLiteral("Проект не является git-репозиторием"));
            item->setEditable(false);
            m_changesModel->appendRow(item);
        } else {
            m_git->setRepositoryRoot(m_projectRoot);
            m_git->refreshStatus();
        }
    }
    m_view->expandAll();
    captureCurrentState();
}

void SidebarNavigator::buildGitLogView()
{
    if (!m_view) return;
    ensureModels();
    if (!m_logModel) {
        m_logModel = new QStandardItemModel(this);
        m_logModel->setHorizontalHeaderLabels({QStringLiteral("Git Log")});
    }
    resetView();

    // Одноколоночный вид в стиле IDE: заголовок скрыт, кастомный делегат.
    if (!m_gitLogDelegate) {
        m_gitLogDelegate = new GitLogDelegate(this);
    }
    if (!m_filterProxy) {
        m_filterProxy = new QSortFilterProxyModel(this);
        m_filterProxy->setRecursiveFilteringEnabled(true);
        m_filterProxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
        m_filterProxy->setFilterKeyColumn(0);
        m_filterProxy->setFilterRole(GitLogDelegate::SubjectRole);
    }
    m_filterProxy->setFilterRole(GitLogDelegate::SubjectRole);
    m_filterProxy->setSourceModel(m_logModel);

    m_view->setModel(m_filterProxy);
    m_view->setItemDelegate(m_gitLogDelegate);
    m_view->setHeaderHidden(true);
    m_view->setRootIsDecorated(true);
    m_view->setItemsExpandable(true);
    m_view->setUniformRowHeights(true);
    m_view->setIndentation(14);
    m_view->setRootIndex(QModelIndex());
    if (m_view->header()) {
        m_view->header()->setStretchLastSection(true);
        m_view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    }
    m_view->setColumnWidth(0, m_view->viewport()->width());

    if (m_git) {
        // Для Git Log используем репозиторий самой программы: setRepositoryRoot ставит,
        // refreshLog сам выберет движковый .git (gitRootForLog), а фолбэк — репозиторий проекта.
        m_git->setRepositoryRoot(m_projectRoot);
        const QString branch = m_git->mainBranchName();
        const bool hasRepo = !m_git->engineGitRoot().isEmpty() || m_git->isRepository();
        if (!hasRepo) {
            m_logModel->clear();
            m_logModel->setHorizontalHeaderLabels({QStringLiteral("Git Log")});
            auto *item = new QStandardItem(QStringLiteral("Git-репозиторий не найден"));
            item->setEditable(false);
            item->setData(int(GitLogDelegate::NodeRepo), GitLogDelegate::NodeTypeRole);
            m_logModel->appendRow(item);
        } else {
            m_git->refreshLog(200);
            m_view->setToolTip(branch.isEmpty()
                ? QStringLiteral("История git")
                : QStringLiteral("История основной ветки: %1").arg(branch));
        }
    }
    captureCurrentState();
}

void SidebarNavigator::buildBranchesView()
{
    if (!m_view) return;
    ensureModels();
    if (!m_branchesModel) {
        m_branchesModel = new QStandardItemModel(this);
        m_branchesModel->setHorizontalHeaderLabels({QStringLiteral("Ветки Git")});
    }
    resetView();

    // Делегат в стиле IDE + фильтр-прокси поверх модели веток.
    if (!m_branchDelegate) m_branchDelegate = new GitBranchDelegate(this);
    if (!m_filterProxy) {
        m_filterProxy = new QSortFilterProxyModel(this);
        m_filterProxy->setRecursiveFilteringEnabled(true);
        m_filterProxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
        m_filterProxy->setFilterKeyColumn(0);
        m_filterProxy->setFilterRole(Qt::DisplayRole);
    }
    m_filterProxy->setSourceModel(m_branchesModel);

    m_view->setModel(m_filterProxy);
    m_view->setItemDelegate(m_branchDelegate);
    m_view->setHeaderHidden(true);
    m_view->setRootIsDecorated(true);
    m_view->setItemsExpandable(true);
    m_view->setUniformRowHeights(true);
    m_view->setIndentation(14);
    m_view->setRootIndex(QModelIndex());
    if (m_view->header()) {
        m_view->header()->setStretchLastSection(true);
        m_view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    }
    m_view->setColumnWidth(0, m_view->viewport()->width());

    if (m_git) {
        // Ветки берём из репозитория программы (фолбэк — проект).
        m_git->setRepositoryRoot(m_projectRoot);
        const bool hasRepo = !m_git->engineGitRoot().isEmpty() || m_git->isRepository();
        if (!hasRepo) {
            m_branchesModel->clear();
            m_branchesModel->setHorizontalHeaderLabels({QStringLiteral("Ветки Git")});
            auto *item = new QStandardItem(QStringLiteral("Git-репозиторий не найден"));
            item->setEditable(false);
            item->setData(int(GitBranchDelegate::NodeRepo), GitBranchDelegate::NodeTypeRole);
            m_branchesModel->appendRow(item);
        } else {
            m_git->refreshBranches();
        }
    }
    m_view->expandAll();
    captureCurrentState();
}

void SidebarNavigator::setFilterText(const QString &text)
{
    if (!m_filterProxy) return;
    m_filterProxy->setFilterFixedString(text.trimmed());
    if (m_view) m_view->expandAll();
}

bool SidebarNavigator::supportsFilter() const
{
    return m_mode == SidebarMode::GitLog || m_mode == SidebarMode::Branches;
}

void SidebarNavigator::buildTestsView()
{
    if (!m_view) return;
    if (!m_testsModel) {
        m_testsModel = new QStandardItemModel(this);
        m_testsModel->setHorizontalHeaderLabels({QStringLiteral("Тест"), QStringLiteral("Строка")});
    }
    resetView();
    m_view->setModel(m_testsModel);
    if (m_view->header()) m_view->header()->setVisible(true);
    m_view->setUniformRowHeights(true);

    m_testsModel->removeRows(0, m_testsModel->rowCount());

    if (m_projectRoot.isEmpty()) {
        auto *item = new QStandardItem(QStringLiteral("Проект не открыт — тесты не обнаружены"));
        item->setEditable(false);
        m_testsModel->appendRow(item);
    } else {
        const auto files = findTestFiles(m_projectRoot);
        if (files.isEmpty()) {
            auto *item = new QStandardItem(QStringLiteral("Тесты не найдены (test_*.py, *_test.py, tests/)"));
            item->setEditable(false);
            m_testsModel->appendRow(item);
        } else {
            for (const auto &pair : files) {
                const QString path = pair.first;
                const QFileInfo fi(path);
                QString rel = QDir(m_projectRoot).relativeFilePath(path);

                auto *fileItem = new QStandardItem(QStringLiteral("📄 %1 (%2)").arg(rel).arg(pair.second));
                fileItem->setEditable(false);
                fileItem->setData(path, Qt::UserRole);
                m_testsModel->appendRow(fileItem);

                const auto tests = parseTestItems(path);
                for (const auto &t : tests) {
                    auto *testItem = new QStandardItem(QStringLiteral("%1%2").arg(t.isClass ? QStringLiteral("🧩 ") : QStringLiteral("• "), t.name));
                    testItem->setEditable(false);
                    testItem->setData(path, Qt::UserRole);
                    testItem->setData(t.line, Qt::UserRole + 1);
                    auto *lineItem = new QStandardItem(QString::number(t.line));
                    lineItem->setEditable(false);
                    fileItem->appendRow({testItem, lineItem});
                }
            }
        }
    }
    if (m_view->header()) {
        m_view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_view->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    }
    m_view->expandAll();
    captureCurrentState();
}

void SidebarNavigator::setMode(SidebarMode mode)
{
    if (m_switching) return;

    if (m_view && m_view->model()) {
        captureCurrentState();
    }

    m_switching = true;
    m_mode = mode;

    switch (mode) {
    case SidebarMode::Projects:
        if (m_states[static_cast<int>(mode)].ready && m_projectModel) buildProjectsView();
        else buildProjectsView();
        break;
    case SidebarMode::OpenDocuments:   buildOpenDocumentsView(true); break;
    case SidebarMode::FileSystem:      buildFileSystemView(true); break;
    case SidebarMode::Changes:         buildChangesView(); break;
    case SidebarMode::GitLog:          buildGitLogView(); break;
    case SidebarMode::Branches:        buildBranchesView(); break;
    case SidebarMode::Tests:           buildTestsView(); break;
    }

    m_switching = false;
}

void SidebarNavigator::refresh()
{
    switch (m_mode) {
    case SidebarMode::Projects:
        buildProjectsView();
        break;
    case SidebarMode::OpenDocuments:
        buildOpenDocumentsView(false);
        break;
    case SidebarMode::FileSystem:
        refreshFsRoot();
        if (m_view) m_view->setRootIndex(m_fsModel ? m_fsModel->index(m_fsRoot) : QModelIndex());
        break;
    case SidebarMode::Changes:
        buildChangesView();
        break;
    case SidebarMode::GitLog:
        buildGitLogView();
        break;
    case SidebarMode::Branches:
        buildBranchesView();
        break;
    case SidebarMode::Tests:
        buildTestsView();
        break;
    }
}

void SidebarNavigator::refreshIfActive(SidebarMode m)
{
    if (m_mode == m) refresh();
}

void SidebarNavigator::restoreSavedMode()
{
    QSettings s(QStringLiteral("PyTorchStudio"), QStringLiteral("IDE"));
    const int saved = s.value(QString::fromLatin1(kFormatKey), static_cast<int>(SidebarMode::Projects)).toInt();
    if (saved >= static_cast<int>(SidebarMode::Projects) && saved <= static_cast<int>(SidebarMode::Tests)) {
        SidebarMode target = static_cast<SidebarMode>(saved);
        // Без загруженной модели проекта возвращаемся на «Проекты», иначе дерево
        // останется с пустой моделью до первого initProjectTreeModel().
        if (!m_projectModel && target != SidebarMode::Projects) {
            target = SidebarMode::Projects;
        }
        setMode(target);
    }
}

void SidebarNavigator::saveCurrentMode() const
{
    QSettings s(QStringLiteral("PyTorchStudio"), QStringLiteral("IDE"));
    s.setValue(QString::fromLatin1(kFormatKey), static_cast<int>(m_mode));
}

void SidebarNavigator::onDoubleClicked(const QModelIndex &index)
{
    if (!index.isValid()) return;
    if (!m_view) return;

    // Открытые документы — активируем существующую вкладку по ключу
    if (m_mode == SidebarMode::OpenDocuments) {
        activateOpenDocument(index);
        return;
    }

    if (m_mode == SidebarMode::Projects) {
        // Логику открытия файла дерева проекта реализует Neuro_programm::onFileDoubleClicked
        return;
    }

    if (m_mode == SidebarMode::Changes) {
        // путь файла хранится в Qt::UserRole второй колонки
        QModelIndex pathIdx = index.siblingAtColumn(1);
        const QString abs = pathIdx.data(Qt::UserRole).toString();
        if (!abs.isEmpty() && QFileInfo::exists(abs)) {
            emit fileActivated(abs);
        } else if (!abs.isEmpty()) {
            emit statusMessage(QStringLiteral("Файл отсутствует на диске: %1").arg(abs), QStringLiteral("#c62828"));
        }
        return;
    }

    if (m_mode == SidebarMode::GitLog) {
        const int nodeType = index.data(GitLogDelegate::NodeTypeRole).toInt();
        if (nodeType == GitLogDelegate::NodeFile) {
            // Открываем файл в редакторе (путь хранится в AbsPathRole).
            const QString abs = index.data(GitLogDelegate::AbsPathRole).toString();
            if (!abs.isEmpty() && abs != QStringLiteral("loading")) {
                if (QFileInfo::exists(abs)) {
                    emit fileActivated(abs);
                } else {
                    emit statusMessage(QStringLiteral("Файл отсутствует на диске: %1").arg(abs),
                                       QStringLiteral("#c62828"));
                }
            }
        } else if (nodeType == GitLogDelegate::NodeCommit) {
            // Двойной клик по коммиту — раскрыть/свернуть его файлы.
            if (m_view->isExpanded(index)) m_view->collapse(index);
            else m_view->expand(index);
        }
        return;
    }

    if (m_mode == SidebarMode::Branches) {
        const QModelIndex nameIdx = index.siblingAtColumn(0);
        const QString branchName = nameIdx.data(Qt::DisplayRole).toString().trimmed();
        if (!branchName.isEmpty()) {
            emit statusMessage(QStringLiteral("Ветка: %1 (только чтение)").arg(branchName), QStringLiteral("#0057b7"));
        }
        return;
    }

    if (m_mode == SidebarMode::FileSystem) {
        const QModelIndex src = index;
        if (!m_fsModel) return;
        const QFileInfo fi = m_fsModel->fileInfo(src);
        if (fi.isDir()) {
            m_fsRoot = fi.absoluteFilePath();
            m_view->setRootIndex(src);
            QSettings s(QStringLiteral("PyTorchStudio"), QStringLiteral("IDE"));
            s.setValue(QString::fromLatin1(kFsRootKey), m_fsRoot);
        } else if (fi.isFile()) {
            emit fileActivated(fi.absoluteFilePath());
        }
        return;
    }

    if (m_mode == SidebarMode::Tests) {
        const QString path = index.data(Qt::UserRole).toString();
        const int line = index.data(Qt::UserRole + 1).toInt();
        if (!path.isEmpty()) {
            emit testActivated(path, line);
        }
        return;
    }
}

void SidebarNavigator::onGitLogExpanded(const QModelIndex &index)
{
    if (m_mode != SidebarMode::GitLog || !m_view || !m_git) return;
    if (!index.isValid()) return;
    if (index.data(GitLogDelegate::NodeTypeRole).toInt() != GitLogDelegate::NodeCommit) return;

    // У узла-коммита есть только заглушка-ребёнок («…»)? Тогда грузим файлы.
    if (index.model()->rowCount(index) != 1) return;
    const QModelIndex child = index.model()->index(0, 0, index);
    if (child.data(GitLogDelegate::AbsPathRole).toString() != QStringLiteral("loading")) return;

    const QString hash = index.data(GitLogDelegate::HashRole).toString();
    if (hash.isEmpty()) return;
    // Не дублируем одновременные запросы.
    if (m_gitLogLoadingHash == hash) return;
    m_gitLogLoadingHash = hash;
    m_git->requestCommitFiles(hash);
}

QStandardItem *SidebarNavigator::gitLogCommitItemByHash(const QString &hash) const
{
    if (!m_logModel || hash.isEmpty()) return nullptr;
    // Индексы: 0 — репозиторий, далее его дети — коммиты.
    for (int r = 0; r < m_logModel->rowCount(); ++r) {
        QStandardItem *repo = m_logModel->item(r);
        if (!repo) continue;
        for (int c = 0; c < repo->rowCount(); ++c) {
            QStandardItem *commit = repo->child(c);
            if (commit && commit->data(GitLogDelegate::HashRole).toString() == hash) {
                return commit;
            }
        }
    }
    return nullptr;
}

void SidebarNavigator::activateOpenDocument(const QModelIndex &index)
{
    if (!index.isValid()) return;
    // Строка «Открытые документы»: display — имя, key хранится в Qt::UserRole (DocumentManager)
    QString key = index.data(Qt::UserRole).toString().trimmed();
    if (key.isEmpty()) {
        // fallback — попытаемся сопоставить по тексту через itemText
        key = index.data(Qt::DisplayRole).toString().trimmed();
    }
    if (key.isEmpty()) return;

    if (isServiceKey(key)) {
        emit documentKeyActivated(key);
    } else {
        emit documentKeyActivated(key);
    }
}
