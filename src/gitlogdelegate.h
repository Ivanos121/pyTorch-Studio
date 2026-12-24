#ifndef GITLOGDELEGATE_H
#define GITLOGDELEGATE_H

#include <QStyledItemDelegate>
#include <QColor>

// Делегат для режима «Git Log» в левом дереве (QTreeView).
//
// Рисует одноколоночное дерево в стиле IDE (как GitLens/VS Code):
//   • корневой узел — путь репозитория (жирный);
//   • узел коммита — [бейджи веток] [сообщение] … справа [короткий хеш] [дата];
//   • узел файла   — [буква статуса] [путь] … справа [+N] [−M].
//
// Тип узла и данные берутся из ролей Qt::UserRole (см. GitLogRole).
class GitLogDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    enum GitLogRole {
        NodeTypeRole = Qt::UserRole + 1, // int : GitLogNode
        HashRole,          // QString : полный хеш коммита
        ShortHashRole,     // QString : короткий хеш (для показа)
        DateRole,          // QString : дата
        DecorationsRole,   // QStringList : имена веток/меток для бейджей
        IsHeadRole,        // bool : коммит — текущая HEAD
        StatusRole,        // QChar : статус файла (M/A/D/R/…)
        AdditionsRole,     // int : добавлено строк (-1 = бинарный)
        DeletionsRole,     // int : удалено строк (-1 = бинарный)
        AbsPathRole,       // QString : абсолютный путь файла
        SubjectRole        // QString : текст сообщения коммита
    };

    enum GitLogNode {
        NodeRepo = 0,
        NodeCommit,
        NodeFile
    };

    explicit GitLogDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;

private:
    // Рисует «бейдж»-пилюлю (скруглённый прямоугольник с текстом).
    // Возвращает ширину нарисованного бейджа.
    int paintBadge(QPainter *painter, int x, int y, int h,
                   const QString &text, const QColor &bg, const QColor &fg,
                   bool bold) const;
};

#endif // GITLOGDELEGATE_H
