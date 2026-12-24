#include "gitlogdelegate.h"

#include <QPainter>
#include <QApplication>
#include <QFontMetrics>
#include <QStyle>

namespace {
// Палитра в духе Breeze Light (как на эталонном макете).
const QColor kText        (0x23, 0x26, 0x29);
const QColor kMuted       (0x8a, 0x8f, 0x94);
const QColor kBranchMainBg(0x63, 0xb8, 0x6e); // зелёный «main»
const QColor kBranchMainFg(0xff, 0xff, 0xff);
const QColor kBranchRemBg (0xa5, 0xb4, 0xfc); // сизый «origin/*»
const QColor kBranchRemFg (0x2b, 0x34, 0x4b);
const QColor kHeadBg      (0x8b, 0x9d, 0xd9);
const QColor kHeadFg      (0xff, 0xff, 0xff);
const QColor kAddFg       (0x2e, 0x7d, 0x32);
const QColor kDelFg       (0xc6, 0x28, 0x28);

QColor statusColor(QChar st)
{
    switch (st.unicode()) {
    case 'A': return QColor(0x2e, 0x7d, 0x32); // добавлен — зелёный
    case 'D': return QColor(0xc6, 0x28, 0x28); // удалён — красный
    case 'R':
    case 'C': return QColor(0x11, 0x66, 0xcc); // переименован/скопирован — синий
    case 'T': return QColor(0x8e, 0x24, 0xaa); // тип изменён — фиолетовый
    default:  return QColor(0xc0, 0x8a, 0x00); // изменён (M) — янтарный
    }
}
} // namespace

GitLogDelegate::GitLogDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

int GitLogDelegate::paintBadge(QPainter *painter, int x, int y, int h,
                               const QString &text, const QColor &bg, const QColor &fg,
                               bool bold) const
{
    QFont f = painter->font();
    f.setBold(bold);
    if (f.pointSizeF() > 0) f.setPointSizeF(f.pointSizeF() - 0.5);
    painter->save();
    painter->setFont(f);
    const QFontMetrics fm(f);
    const int padX = 6;
    const int textW = fm.horizontalAdvance(text);
    const int w = textW + padX * 2;
    const QRect r(x, y, w, h);
    painter->setPen(Qt::NoPen);
    painter->setBrush(bg);
    painter->drawRoundedRect(r, h / 2.0, h / 2.0);
    painter->setPen(fg);
    painter->drawText(r, Qt::AlignCenter, text);
    painter->restore();
    return w;
}

void GitLogDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                           const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // Фон строки: выделение — штатное, иначе — обычный.
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear(); // текст рисуем сами
    const QWidget *widget = opt.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

    const int nodeType = index.data(NodeTypeRole).toInt();
    const QRect r = option.rect.adjusted(4, 0, -6, 0);
    const bool selected = option.state & QStyle::State_Selected;
    const int rowH = r.height();
    const int badgeH = qMin(16, rowH - 4);
    const int badgeY = r.top() + (rowH - badgeH) / 2;

    if (nodeType == NodeRepo) {
        QFont f = option.font;
        f.setBold(true);
        painter->setFont(f);
        painter->setPen(selected ? Qt::white : kText);
        painter->drawText(r, Qt::AlignVCenter | Qt::AlignLeft,
                          QStringLiteral("📁 %1").arg(index.data(Qt::DisplayRole).toString()));
        painter->restore();
        return;
    }

    if (nodeType == NodeCommit) {
        int x = r.left();
        // Бейджи веток/меток
        const QStringList decos = index.data(DecorationsRole).toStringList();
        const bool isHead = index.data(IsHeadRole).toBool();
        QFont base = option.font;

        for (const QString &d : decos) {
            QColor bg = kBranchRemBg;
            QColor fg = kBranchRemFg;
            if (isHead && (d == QStringLiteral("HEAD"))) { bg = kHeadBg; fg = kHeadFg; }
            else if (d == QStringLiteral("main") || d == QStringLiteral("master")) { bg = kBranchMainBg; fg = kBranchMainFg; }
            // Обрезаем по ширине, чтобы не уехать за край
            if (x + 60 > r.right()) break;
            x += paintBadge(painter, x, badgeY, badgeH, d, bg, fg, true) + 4;
        }

        // Справа — короткий хеш и дата (серым).
        QFont small = base;
        if (small.pointSizeF() > 0) small.setPointSizeF(small.pointSizeF() - 0.5);
        QFontMetrics smallFm(small);
        const QString shortHash = index.data(ShortHashRole).toString();
        const QString date = index.data(DateRole).toString();
        QString rightText = date.isEmpty() ? shortHash
                                           : QStringLiteral("%1  %2").arg(shortHash, date);
        const int rightW = smallFm.horizontalAdvance(rightText);
        const int rightX = r.right() - rightW;

        // Сообщение между бейджами и правым блоком.
        painter->setFont(base);
        painter->setPen(selected ? Qt::white : kText);
        const int msgX = x + (decos.isEmpty() ? 0 : 2);
        QRect msgRect(msgX, r.top(), qMax(0, rightX - msgX - 8), rowH);
        painter->drawText(msgRect, Qt::AlignVCenter | Qt::AlignLeft,
                          QFontMetrics(base).elidedText(index.data(SubjectRole).toString(),
                                                        Qt::ElideRight, msgRect.width()));

        painter->setFont(small);
        painter->setPen(selected ? QColor(240, 240, 240) : kMuted);
        painter->drawText(QRect(rightX, r.top(), rightW, rowH), Qt::AlignVCenter | Qt::AlignRight, rightText);
        painter->restore();
        return;
    }

    // NodeFile
    {
        int x = r.left();
        const QChar st = index.data(StatusRole).toChar();
        // Цветная буква статуса
        QFont stFont = option.font;
        stFont.setBold(true);
        painter->setFont(stFont);
        painter->setPen(selected ? Qt::white : statusColor(st));
        const int stW = QFontMetrics(stFont).horizontalAdvance(QLatin1Char('W'));
        painter->drawText(QRect(x, r.top(), stW, rowH), Qt::AlignVCenter | Qt::AlignLeft,
                          st.isNull() ? QStringLiteral("?") : QString(st));
        x += stW + 6;

        // Справа — статистика +N −M
        QFont small = option.font;
        if (small.pointSizeF() > 0) small.setPointSizeF(small.pointSizeF() - 0.5);
        QFontMetrics smallFm(small);
        const int add = index.data(AdditionsRole).toInt();
        const int del = index.data(DeletionsRole).toInt();
        QString statText;
        QColor statColor = kMuted;
        if (add < 0 || del < 0) {
            statText = QStringLiteral("bin");
        } else {
            statText = QStringLiteral("+%1 −%2").arg(add).arg(del);
            statColor = add > 0 ? kAddFg : kMuted;
        }
        const int statW = statText.isEmpty() ? 0 : smallFm.horizontalAdvance(statText);
        const int statX = r.right() - statW;

        // Путь файла (эллипсис)
        painter->setFont(option.font);
        painter->setPen(selected ? Qt::white : kText);
        QRect pathRect(x, r.top(), qMax(0, statX - x - 8), rowH);
        painter->drawText(pathRect, Qt::AlignVCenter | Qt::AlignLeft,
                          QFontMetrics(option.font).elidedText(index.data(Qt::DisplayRole).toString(),
                                                              Qt::ElideMiddle, pathRect.width()));

        if (!statText.isEmpty()) {
            painter->setFont(small);
            painter->setPen(selected ? QColor(240, 240, 240) : statColor);
            painter->drawText(QRect(statX, r.top(), statW, rowH), Qt::AlignVCenter | Qt::AlignRight, statText);
        }
        painter->restore();
        return;
    }
}

QSize GitLogDelegate::sizeHint(const QStyleOptionViewItem &option,
                               const QModelIndex &index) const
{
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    s.setHeight(qMax(22, s.height()));
    // Ширина минимальная — колонка растянута по виду, эллипсис делает своё дело.
    s.setWidth(0);
    return s;
}
