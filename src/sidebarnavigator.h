#ifndef SIDEBARNAVIGATOR_H
#define SIDEBARNAVIGATOR_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <QPointer>
#include <QPersistentModelIndex>
#include <QMetaObject>
#include <QProcess>

class QTreeView;
class QFileSystemModel;
class QAbstractItemModel;
class QStandardItemModel;
class QStandardItem;
class QModelIndex;
class QSortFilterProxyModel;
class GitManager;
class GitLogDelegate;
class GitBranchDelegate;

// Режимы комбобокса над левой панелью.
// ВСЕ режимы отображаются в одном и том же QTreeView (ui->treeView).
enum class SidebarMode {
    Projects = 0,       // текущее дерево проекта (projectModel + projectRootProxyModel)
    OpenDocuments = 1,  // список открытых документов
    FileSystem = 2,     // обзор файловой системы
    Changes = 3,        // изменённые файлы (git status)
    GitLog = 4,         // история коммитов
    Branches = 5,       // ветки репозитория (только чтение)
    Tests = 6           // обнаруженные тесты проекта
};

Q_DECLARE_METATYPE(SidebarMode)

class SidebarNavigator : public QObject
{
    Q_OBJECT
public:
    explicit SidebarNavigator(QTreeView *view, QObject *parent = nullptr);
    ~SidebarNavigator() override;

    SidebarMode mode() const { return m_mode; }
    QString projectRoot() const { return m_projectRoot; }

    // Модель проекта (владение остаётся у Neuro_programm)
    void setProjectModel(QAbstractItemModel *model, const QModelIndex &rootIndex);
    // Активный корень проекта (вызывается при смене проекта)
    void setProjectRoot(const QString &root);
    // Модель «Открытые документы» (владение остаётся у QListWidget)
    void setOpenDocumentsModel(QAbstractItemModel *model);

    void setMode(SidebarMode mode);
    void refresh();                     // перечитать данные текущего режима
    void refreshIfActive(SidebarMode m);
    void restoreSavedMode();
    void saveCurrentMode() const;

    // Фильтр над списком (Git Log / Ветки Git). Пустая строка — без фильтра.
    void setFilterText(const QString &text);
    // true, если для текущего режима имеет смысл показывать строку фильтра.
    bool supportsFilter() const;

signals:
    // Открыть документ по абсолютному пути
    void fileActivated(const QString &absoluteFilePath);
    // Активировать уже открытый документ по ключу (путь / MAIN_SCREEN / AI_CHAT_SCREEN)
    void documentKeyActivated(const QString &key);
    // Тестовый файл: открыть и перейти к строке
    void testActivated(const QString &absoluteFilePath, int lineNumber);
    // Статусное сообщение (в нижнюю панель)
    void statusMessage(const QString &text, const QString &color);

private:
    struct ViewState {
        QPointer<QAbstractItemModel> model;
        QPersistentModelIndex rootIndex;
        QList<int> hiddenColumns;
        QList<int> columnWidths;
        bool headerHidden = true;
        bool uniformRowHeights = false;
        bool ready = false;
    };

    void captureCurrentState();
    void applyState(SidebarMode mode);
    void ensureModels();

    void buildProjectsView();
    void buildOpenDocumentsView(bool restoreState);
    void buildFileSystemView(bool restoreState);
    void buildChangesView();
    void buildGitLogView();
    void buildBranchesView();
    void buildTestsView();

    void onDoubleClicked(const QModelIndex &index);
    void activateOpenDocument(const QModelIndex &index);

    // Git Log: раскрытие коммита подгружает его файлы
    void onGitLogExpanded(const QModelIndex &index);
    QStandardItem *gitLogCommitItemByHash(const QString &hash) const;

    void refreshFsRoot();
    // Раскрывает все предки до absPath и прокручивает к нему (режим «Файловая система»)
    void revealPathInFs(const QString &absPath);
    void resetView();

    QTreeView *m_view = nullptr;
    SidebarMode m_mode = SidebarMode::Projects;
    QString m_projectRoot;

    // Модель проекта (владение — Neuro_programm)
    QPointer<QAbstractItemModel> m_projectModel;
    QPersistentModelIndex m_projectRootIndex;

    // Модель открытых документов (владение — QListWidget «Открытые документы»)
    QPointer<QAbstractItemModel> m_openDocsModel;

    // Файловая система
    QFileSystemModel *m_fsModel = nullptr;
    QString m_fsRoot;

    // Изменения / Git Log / Ветки
    GitManager *m_git = nullptr;
    QStandardItemModel *m_changesModel = nullptr;
    QStandardItemModel *m_logModel = nullptr;
    QStandardItemModel *m_branchesModel = nullptr;

    // Git Log: делегат в стиле IDE (ставится только в режиме Git Log)
    GitLogDelegate *m_gitLogDelegate = nullptr;
    // Хеш коммита, чьи файлы сейчас загружаются (чтобы не дублировать запросы)
    QString m_gitLogLoadingHash;

    // Ветки Git: делегат в стиле IDE
    GitBranchDelegate *m_branchDelegate = nullptr;

    // Фильтр (Git Log / Ветки): QSortFilterProxyModel поверх текущей модели
    QSortFilterProxyModel *m_filterProxy = nullptr;

    // Тесты
    QStandardItemModel *m_testsModel = nullptr;
    QProcess *m_testProcess = nullptr;

    ViewState m_states[7];
    bool m_switching = false;
};

#endif // SIDEBARNAVIGATOR_H
