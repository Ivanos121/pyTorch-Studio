#ifndef AISESSIONSPAGE_H
#define AISESSIONSPAGE_H

#include <QWidget>
#include <QString>
#include <QDateTime>
#include <QList>

class QVBoxLayout;
class QLabel;
class QToolButton;
class QScrollArea;

// Одна сессия агента (из ACP session/list).
struct AiSessionInfo {
    QString   id;
    QString   title;
    QString   cwd;        // каталог проекта
    QDateTime updatedAt;
};

// ---------------------------------------------------------------------------
//  Экран «Сессии» (третий скриншот).
//
//  Сверху — «Startup Project (<cwd>)» с текущим проектом и кнопкой
//  «+ New Session in <имя>», затем сессии проекта, затем свёрнутые группы
//  других каталогов («> /home/elf»), «Load More…» и «New Session in Directory…».
//
//  Чистый UI: данные приходят через setSessions(), действия — сигналами.
// ---------------------------------------------------------------------------
class AiSessionsPage : public QWidget {
    Q_OBJECT

public:
    explicit AiSessionsPage(QWidget *parent = nullptr);

    // Каталог, который считается «Startup Project».
    void setProjectRoot(const QString &root);
    // Полный список сессий (сортировка внутри — по updatedAt, новые сверху).
    void setSessions(const QList<AiSessionInfo> &sessions);
    // Сколько сессий показывать в каждой группе до «Load More…».
    void setPageSize(int n) { m_pageSize = qMax(1, n); }
    // Показать состояние «сессий нет».
    void setEmptyHint(const QString &text);

signals:
    // Открыть существующую сессию.
    void sessionActivated(const QString &sessionId);
    // Удалить сессию (запрос уже подтверждён пользователем).
    void sessionDeleteRequested(const QString &sessionId);
    // «+ New Session» в текущем проекте.
    void newSessionRequested(const QString &cwd);
    // «New Session in Directory…» — cwd уже выбран пользователем.
    void newSessionInDirectoryRequested(const QString &cwd);
    // «New Session in Directory…» нажат — UI просит выбрать каталог.
    void chooseDirectoryRequested();

private slots:
    void onLoadMore();
    void onCreateInDirectory();

private:
    void rebuild();
    // Кнопка «+ New Session» сверху (нужна и для пустого списка).
    void rebuildPrimaryAction();
    // Строка «Startup Project (<root>) — сессий пока нет».
    void rebuildProjectHint();
    void addGroup(const QString &cwd, const QList<AiSessionInfo> &items, bool expanded,
                  int limit);
    static QString formatRelative(const QDateTime &when);

    QScrollArea *m_scroll = nullptr;
    QWidget     *m_content = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
    QLabel      *m_emptyHint = nullptr;

    QString m_projectRoot;
    QList<AiSessionInfo> m_sessions;
    int m_pageSize = 12;
    // Счётчик «показать ещё»: сколько сессий в группе «Startup Project» показано.
    int m_visibleInProject = 0;
    QList<QString> m_expandedDirs;   // какие «чужие» каталоги раскрыты
};

#endif // AISESSIONSPAGE_H
