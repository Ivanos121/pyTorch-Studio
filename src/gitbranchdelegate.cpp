#include "gitbranchdelegate.h"

#include <QPainter>
#include <QApplication>
#include <QFontMetrics>
#include <QStyle>

namespace {
// Палитра в духе Breeze Light (общая с GitLogDelegate).
const QColor kText        (0x23, 0x26, 0x29);
const QColor kMuted       (0x8a, 0x8f, 0x94);
const QColor kRemoteText  (0x3a, 0x4a, 0x7a); // внешние ветки — приглушённо-синий
const QColor kCurrentText (0x1b, 0x3d, 0x8f); // текущая ветка — акцент
const QColor kPillBg      (0xd7, 0xdb, 0xdf); // фон бейджа [upstream]
const QColor kPillFg      (0x44, 0x4a, 0x50);
const QColor kAddFg       (0x2e, 0x7d, 0x32); // зелёный «+N»
const QColor kDelFg       (0xc6, 0x28, 0x28); // красный «−M»
} // namespace

GitBranchDelegate::GitBranchDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

int GitBranchDelegate::paintPill(QPainter *painter, int x, int y, int h,
                                 const QString &text, const QColor &bg, const QColor &fg,
                                 bool bold) const
{
    QFont f = painter->font();
    f.setBold(bold);
    if (f.pointSizeF() > 0) f.setPointSizeF(f.pointSizeF() - 0.5);
    painter->save();
    painter->setFont(f);
    const QFontMetrics fm(f);
    const int padX = 5;
    const int w = fm.horizontalAdvance(text) + padX * 2;
    const QRect r(x, y, w, h);
    painter->setPen(Qt::NoPen);
    painter->setBrush(bg);
    painter->drawRoundedRect(r, 3, 3);
    painter->setPen(fg);
    painter->drawText(r, Qt::AlignCenter, text);
    painter->restore();
    return w;
}

void GitBranchDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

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

    // --- Репозиторий ---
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

    // --- Группа («Локальные ветки» / «Внешние ветки») и remote-группа («origin») ---
    if (nodeType == NodeGroup || nodeType == NodeRemoteGroup) {
        QFont f = option.font;
        f.setBold(true);
        painter->setFont(f);
        painter->setPen(selected ? Qt::white : kText);
        const QString text = index.data(Qt::DisplayRole).toString();
        painter->drawText(r, Qt::AlignVCenter | Qt::AlignLeft, text);
        painter->restore();
        return;
    }

    // --- Ветка ---
    {
        const bool isCurrent = index.data(IsCurrentRole).toBool();
        const bool isRemote  = index.data(IsRemoteRole).toBool();
        const int ahead      = index.data(AheadRole).toInt();
        const int behind     = index.data(BehindRole).toInt();
        const QString upstream = index.data(UpstreamRole).toString();
        const QString date     = index.data(DateRole).toString();
        const QString name     = index.data(NameRole).toString();

        int x = r.left();
        const int badgeH = qMin(16, rowH - 4);
        const int badgeY = r.top() + (rowH - badgeH) / 2;

        // Справа — дата (серым).
        QFont small = option.font;
        if (small.pointSizeF() > 0) small.setPointSizeF(small.pointSizeF() - 0.5);
        QFontMetrics smallFm(small);
        const int dateW = date.isEmpty() ? 0 : smallFm.horizontalAdvance(date);
        const int dateX = r.right() - dateW;

        // HEAD-галка у текущей ветки.
        QString prefix;
        if (isCurrent) prefix = QStringLiteral("● ");

        // Имя ветки.
        QFont nameFont = option.font;
        nameFont.setBold(isCurrent);
        painter->setFont(nameFont);
        QColor nameColor = kText;
        if (selected) nameColor = Qt::white;
        else if (isCurrent) nameColor = kCurrentText;
        else if (isRemote) nameColor = kRemoteText;
        painter->setPen(nameColor);

        const QString nameText = prefix + name;
        const QFontMetrics nameFm(nameFont);
        int nameW = nameFm.horizontalAdvance(nameText);

        // Счётчики ahead/behind.
        QFont statFont = small;
        painter->setFont(statFont);
        QString aheadText, behindText;
        if (ahead > 0)  aheadText  = QStringLiteral("+%1").arg(ahead);
        if (behind > 0) behindText = QStringLiteral("−%1").arg(behind);
        const QFontMetrics statFm(statFont);
        const int aheadW  = aheadText.isEmpty()  ? 0 : statFm.horizontalAdvance(aheadText);
        const int behindW = behindText.isEmpty() ? 0 : statFm.horizontalAdvance(behindText);

        // Бейдж upstream.
        const bool hasUpstream = !upstream.isEmpty();
        const QString upText = hasUpstream ? QStringLiteral("[%1]").arg(upstream) : QString();
        const int upW = hasUpstream ? statFm.horizontalAdvance(upText) : 0;

        // Приоритеты по ширине: имя > счётчики +N −M > upstream > дата.
        // Дата рисуется справа; при нехватке места имя эллиптируется, а upstream-бейдж
        // и (в крайнем случае) дата отбрасываются.
        int nameBudget = dateX - x;
        // Оставляем место под счётчики (они сразу после имени).
        nameBudget -= aheadW + behindW
                    + (aheadText.isEmpty() ? 0 : 6) + (behindText.isEmpty() ? 0 : 6);
        nameBudget = qMax(0, nameBudget - 4);

        painter->setFont(nameFont);
        painter->setPen(nameColor);
        const QString shownName = nameFm.elidedText(nameText, Qt::ElideRight, nameBudget);
        const int shownNameW = nameFm.horizontalAdvance(shownName);
        painter->drawText(QRect(x, r.top(), qMax(nameBudget, shownNameW), rowH),
                          Qt::AlignVCenter | Qt::AlignLeft, shownName);
        x += shownNameW;

        // +N −M
        if (!aheadText.isEmpty()) {
            x += 6;
            painter->setFont(statFont);
            painter->setPen(selected ? QColor(240, 240, 240) : kAddFg);
            painter->drawText(QRect(x, r.top(), aheadW, rowH),
                              Qt::AlignVCenter | Qt::AlignLeft, aheadText);
            x += aheadW;
        }
        if (!behindText.isEmpty()) {
            x += 6;
            painter->setFont(statFont);
            painter->setPen(selected ? QColor(240, 240, 240) : kDelFg);
            painter->drawText(QRect(x, r.top(), behindW, rowH),
                              Qt::AlignVCenter | Qt::AlignLeft, behindText);
            x += behindW;
        }

        // [upstream] — только если осталось место до даты.
        if (hasUpstream && x + 8 + upW < dateX) {
            x += 8;
            paintPill(painter, x, badgeY, badgeH, upText, kPillBg, kPillFg, false);
            x += upW;
        }

        // Дата справа (если для неё есть место после контента).
        if (!date.isEmpty() && x < dateX) {
            painter->setFont(small);
            painter->setPen(selected ? QColor(240, 240, 240) : kMuted);
            painter->drawText(QRect(dateX, r.top(), dateW, rowH),
                              Qt::AlignVCenter | Qt::AlignRight, date);
        }
        painter->restore();
        return;
    }
}

QSize GitBranchDelegate::sizeHint(const QStyleOptionViewItem &option,
                                  const QModelIndex &index) const
{
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    s.setHeight(qMax(22, s.height()));
    s.setWidth(0);
    return s;
}
