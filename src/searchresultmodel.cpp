// searchresultmodel.cpp
#include "searchresultmodel.h"

#include <QDir>
#include <QFileInfo>

// Узел дерева: либо файл (дети — совпадения), либо совпадение (лист).
struct SearchResultModel::Node {
    Node *parent = nullptr;
    QVector<Node*> children;

    bool isFile = false;
    QString path;                    // абсолютный путь
    QString relativePath;            // для подписи в дереве
    QString dirLabel;                // каталог относительно корня проекта
    QString cellId;
    QString preview;
    int line0 = 0;
    int startCol = 0;
    int endCol = 0;
    bool truncated = false;
};

SearchResultModel::SearchResultModel(QObject *parent)
    : QAbstractItemModel(parent)
    , m_root(new Node())
{
}

namespace {

QString relativeToRoot(const QString &path, const QString &root)
{
    if (root.isEmpty())
        return QFileInfo(path).fileName();
    return QDir(root).relativeFilePath(path);
}

} // namespace

void SearchResultModel::clear()
{
    beginResetModel();
    delete m_root;
    m_root = new Node();
    m_stats = ProjectSearch::Stats();
    endResetModel();
}

void SearchResultModel::setStats(const ProjectSearch::Stats &stats)
{
    m_stats = stats;
}

void SearchResultModel::addResults(const QVector<ProjectSearch::FileResult> &results)
{
    if (results.isEmpty())
        return;

    // Ищем файл по пути среди уже показанных, чтобы дописывать совпадения
    // в существующий узел, а не плодить второй заголовок.
    QHash<QString, Node*> existing;
    for (Node *child : m_root->children)
        existing.insert(child->path, child);

    for (const ProjectSearch::FileResult &fr : results) {
        Node *fileNode = existing.value(fr.path, nullptr);

        if (!fileNode) {
            const int insertRow = m_root->children.size();
            beginInsertRows(QModelIndex(), insertRow, insertRow);

            fileNode = new Node();
            fileNode->parent = m_root;
            fileNode->isFile = true;
            fileNode->path = fr.path;
            fileNode->relativePath = QFileInfo(fr.path).fileName();
            fileNode->truncated = fr.truncated;
            m_root->children.append(fileNode);
            existing.insert(fr.path, fileNode);

            endInsertRows();
        }

        if (fr.matches.isEmpty())
            continue;

        const int first = fileNode->children.size();
        beginInsertRows(index(m_root->children.indexOf(fileNode), 0), first,
                        first + fr.matches.size() - 1);

        for (const ProjectSearch::Match &m : fr.matches) {
            Node *matchNode = new Node();
            matchNode->parent = fileNode;
            matchNode->path = fr.path;
            matchNode->cellId = m.cellId;
            matchNode->preview = m.preview;
            matchNode->line0 = m.line;
            matchNode->startCol = m.startCol;
            matchNode->endCol = m.endCol;
            fileNode->children.append(matchNode);
        }

        endInsertRows();
    }
}

void SearchResultModel::setFileExpanded(const QModelIndex &fileIndex, bool expanded)
{
    Q_UNUSED(fileIndex);
    Q_UNUSED(expanded);
    // Разворачиванием занимается QTreeView (свойство expanded). Модель
    // хранит все совпадения сразу, поэтому отдельного состояния не нужно.
}

SearchResultModel::Node *SearchResultModel::nodeFromIndex(const QModelIndex &index) const
{
    if (!index.isValid())
        return m_root;
    return static_cast<Node*>(index.internalPointer());
}

QModelIndex SearchResultModel::index(int row, int column, const QModelIndex &parent) const
{
    if (column != 0 || row < 0)
        return QModelIndex();

    Node *parentNode = nodeFromIndex(parent);
    if (!parentNode || row >= parentNode->children.size())
        return QModelIndex();

    return createIndex(row, column, parentNode->children.at(row));
}

QModelIndex SearchResultModel::parent(const QModelIndex &child) const
{
    if (!child.isValid())
        return QModelIndex();

    Node *node = nodeFromIndex(child);
    if (!node || !node->parent || node->parent == m_root)
        return QModelIndex();

    Node *parentNode = node->parent;
    Node *grandParent = parentNode->parent;
    if (!grandParent)
        return QModelIndex();

    const int row = grandParent->children.indexOf(parentNode);
    if (row < 0)
        return QModelIndex();
    return createIndex(row, 0, parentNode);
}

int SearchResultModel::rowCount(const QModelIndex &parent) const
{
    if (parent.column() > 0)
        return 0;
    Node *node = nodeFromIndex(parent);
    return node ? node->children.size() : 0;
}

int SearchResultModel::columnCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    return 1;
}

QVariant SearchResultModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    const Node *node = nodeFromIndex(index);
    if (!node)
        return QVariant();

    // Флаги-идентификаторы уровня проверяем ДО ролевых switch'ей: файл и
    // совпадение отвечают на один и тот же набор ролей, но по-разному.
    if (role == IsFileRole)
        return node->isFile;
    if (role == PathRole)
        return node->path;
    if (role == CellIdRole)
        return node->cellId;
    if (role == PreviewRole)
        return node->isFile ? QVariant() : QVariant(node->preview);
    if (role == Line0Role)
        return node->isFile ? QVariant() : QVariant(node->line0);
    if (role == StartColRole)
        return node->isFile ? QVariant() : QVariant(node->startCol);
    if (role == EndColRole)
        return node->isFile ? QVariant() : QVariant(node->endCol);

    if (node->isFile) {
        switch (role) {
        case Qt::DisplayRole:
            return node->relativePath;
        case MatchesCountRole:
            return node->children.size();
        case TruncatedRole:
            return node->truncated;
        case Qt::ToolTipRole:
            return node->path;
        case LineRole:
            return QVariant();
        case StartColRole:
        case EndColRole:
            return 0;
        default:
            return QVariant();
        }
    }

    switch (role) {
    case Qt::DisplayRole:
        return node->preview;
    case LineRole:
        return node->line0 + 1;          // людям показываем 1-based
    case Qt::ToolTipRole:
        return QStringLiteral("%1:%2").arg(node->path).arg(node->line0 + 1);
    case MatchesCountRole:
        return QVariant();
    case TruncatedRole:
        return false;
    case StartColRole:
        return node->startCol;
    case EndColRole:
        return node->endCol;
    default:
        return QVariant();
    }
}

QVariant SearchResultModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section == 0)
        return QStringLiteral("Результаты поиска");
    return QVariant();
}

QModelIndex SearchResultModel::indexForPath(const QString &path) const
{
    for (int i = 0; i < m_root->children.size(); ++i) {
        if (m_root->children.at(i)->path == path)
            return createIndex(i, 0, m_root->children.at(i));
    }
    return QModelIndex();
}

QVector<QModelIndex> SearchResultModel::allMatchIndexes() const
{
    QVector<QModelIndex> out;
    for (int f = 0; f < m_root->children.size(); ++f) {
        Node *fileNode = m_root->children.at(f);
        const QModelIndex fileIndex = createIndex(f, 0, fileNode);
        for (int m = 0; m < fileNode->children.size(); ++m)
            out.append(createIndex(m, 0, fileNode->children.at(m)));
        Q_UNUSED(fileIndex);
    }
    return out;
}
