#ifndef GITBRANCHDELEGATE_H
#define GITBRANCHDELEGATE_H

#include <QStyledItemDelegate>
#include <QColor>

// Делегат для режима «Ветки Git» в левом дереве (QTreeView).
//
// Одноколоночное дерево в стиле IDE:
//   • корневой узел — путь репозитория (жирный);
//   • группы «Локальные ветки» / «Внешние ветки» (жирные);
//   • под-группа remote (напр. «origin») для внешних веток;
//   • строка ветки: [HEAD-галка] имя (+ жирный, если текущая) +N −M [upstream] … справа дата.
//
// Тип узла и данные берутся из ролей Qt::UserRole (см. BranchRole).
class GitBranchDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    enum BranchRole {
        NodeTypeRole = Qt::UserRole + 1, // int : BranchNode
        NameRole,          // QString : имя ветки (без декораций)
        IsCurrentRole,     // bool : текущая (checked-out) ветка
        IsRemoteRole,      // bool : внешняя ветка
        AheadRole,         // int : коммитов впереди upstream
        BehindRole,        // int : коммитов позади upstream
        UpstreamRole,      // QString : upstream, напр. "origin/main"
        DateRole,          // QString : дата коммита
        ShortHashRole      // QString : короткий хеш
    };

    enum BranchNode {
        NodeRepo = 0,
        NodeGroup,
        NodeRemoteGroup,
        NodeBranch
    };

    explicit GitBranchDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;

private:
    int paintPill(QPainter *painter, int x, int y, int h,
                  const QString &text, const QColor &bg, const QColor &fg,
                  bool bold) const;
};

#endif // GITBRANCHDELEGATE_H
