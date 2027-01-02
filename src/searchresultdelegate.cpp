// searchresultdelegate.cpp
#include "searchresultdelegate.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QPainter>

#include "searchresultmodel.h"

namespace {

// Цвета светлой темы — из uimetrics.h::Palette, чтобы панель поиска не
// выбивалась из остального интерфейса (там ровно та же жёлтая подсветка,
// что даёт Neuro_programm::updateCodeSearch()).
constexpr const char *kLightText      = "#232629";
constexpr const char *kLightDim       = "#9aa0a6";
constexpr const char *kLightCountBg   = "#f1f3f4";
constexpr const char *kLightCountFg   = "#5f6368";
constexpr const char *kLightHitBg     = "#ffeb9c";
constexpr const char *kLightHitFg     = "#7c4d00";

constexpr const char *kDarkText       = "#eff0f1";
constexpr const char *kDarkDim        = "#7f8c8d";
constexpr const char *kDarkCountBg    = "#31363b";
constexpr const char *kDarkCountFg    = "#bdc3c7";
constexpr const char *kDarkHitBg      = "#5c4a12";
constexpr const char *kDarkHitFg      = "#ffe082";

constexpr int kRowHeightFile  = 22;
constexpr int kRowHeightMatch = 22;
constexpr int kLeftPad        = 6;
constexpr int kRightPad       = 8;
constexpr int kChevWidth      = 12;
constexpr int kLineNumWidth   = 30;

} // namespace

SearchResultDelegate::SearchResultDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void SearchResultDelegate::setDarkTheme(bool dark)
{
    m_dark = dark;
}

QSize SearchResultDelegate::sizeHint(const QStyleOptionViewItem &option,
                                     const QModelIndex &index) const
{
    Q_UNUSED(option);
    const bool isFile = index.data(SearchResultModel::IsFileRole).toBool();
    return QSize(200, isFile ? kRowHeightFile : kRowHeightMatch);
}

void SearchResultDelegate::paint(QPainter *painter,
                                 const QStyleOptionViewItem &option,
                                 const QModelIndex &index) const
{
    if (!index.isValid())
        return;

    painter->save();
    painter->setClipRect(option.rect);

    // Фон выбранной строки: у совпадения — мягкая голубая заливка, у файла —
    // подсветка только по наведению/выбору, чтобы «шапки» не спорили с кодом.
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered  = option.state & QStyle::State_MouseOver;

    if (selected) {
        painter->fillRect(option.rect,
                          QColor(m_dark ? "#2c4a63" : "#dbeafe"));
    } else if (hovered) {
        painter->fillRect(option.rect,
                          QColor(m_dark ? "#2a2e32" : "#f5f6f7"));
    }

    if (index.data(SearchResultModel::IsFileRole).toBool())
        paintFileRow(painter, option, index);
    else
        paintMatchRow(painter, option, index);

    painter->restore();
}

void SearchResultDelegate::paintFileRow(QPainter *painter,
                                        const QStyleOptionViewItem &option,
                                        const QModelIndex &index) const
{
    const QRect r = option.rect;
    const bool dark = m_dark;

    // Шеврон: рисуем вручную, чтобы не тянуть стиль дерева.
    // Шрифт берём ЯВНО системный UI, а не option.font: у уменьшенного копии
    // редакторского шрифта (JetBrains Mono / DejaVu Mono) глифа ▾ может не
    // быть, и вместо стрелки в панели появлялся «квадратик» замены.
    QFont chevFont = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    chevFont.setPointSizeF(qMax(6.5, chevFont.pointSizeF() - 2.0));
    painter->setFont(chevFont);
    painter->setPen(QColor(dark ? kDarkDim : kLightDim));

    // Развёрнутый файл — ▾, свёрнутый — ▸: состояние берём у дерева, иначе
    // значок всегда «развёрнут» и вводит в заблуждение после клика.
    const bool expanded = option.state & QStyle::State_Open;
    painter->drawText(QRect(r.left() + kLeftPad, r.top(), kChevWidth, r.height()),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      expanded ? QStringLiteral("\u25BE")      // ▾
                               : QStringLiteral("\u25B8"));    // ▸

    QFont nameFont = option.font;
    nameFont.setBold(true);
    nameFont.setPointSizeF(qMax(7.0, option.font.pointSizeF() - 1.0));
    painter->setFont(nameFont);
    painter->setPen(QColor(dark ? kDarkText : kLightText));

    const QString name = index.data(Qt::DisplayRole).toString();

    // Счётчик — правый край, «пилюля» как в макете.
    const int count = index.data(SearchResultModel::MatchesCountRole).toInt();
    const QString countText = QString::number(count);
    const int countW = qMax(18, option.fontMetrics.horizontalAdvance(countText) + 10);
    const QRect countRect(r.right() - kRightPad - countW,
                          r.top() + (r.height() - 16) / 2, countW, 16);

    const int nameLeft = r.left() + kLeftPad + kChevWidth + 2;
    const int nameW = option.fontMetrics.horizontalAdvance(name) + 4;
    painter->drawText(QRect(nameLeft, r.top(), nameW, r.height()),
                      Qt::AlignLeft | Qt::AlignVCenter, name);

    // Каталог файла — серым, между именем и счётчиком.
    if (nameW + nameLeft + 12 < countRect.left()) {
        const QString dir = QFileInfo(index.data(SearchResultModel::PathRole).toString())
                                .absolutePath();
        QFont smallFont = option.font;
        smallFont.setPointSizeF(qMax(6.5, option.font.pointSizeF() - 2.0));
        painter->setFont(smallFont);
        painter->setPen(QColor(dark ? kDarkDim : kLightDim));
        const QRect dirRect(nameLeft + nameW + 6, r.top(),
                            countRect.left() - (nameLeft + nameW + 12), r.height());
        painter->drawText(dirRect, Qt::AlignLeft | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(QFileInfo(dir).fileName(),
                                                        Qt::ElideLeft, dirRect.width()));
    }

    // Счётчик совпадений в файле.
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(dark ? kDarkCountBg : kLightCountBg));
    painter->drawRoundedRect(countRect, 4, 4);
    painter->setBrush(Qt::NoBrush);
    QFont countFont = option.font;
    countFont.setPointSizeF(qMax(6.5, option.font.pointSizeF() - 2.0));
    painter->setFont(countFont);
    painter->setPen(QColor(dark ? kDarkCountFg : kLightCountFg));
    painter->drawText(countRect, Qt::AlignCenter, countText);
}

void SearchResultDelegate::paintMatchRow(QPainter *painter,
                                         const QStyleOptionViewItem &option,
                                         const QModelIndex &index) const
{
    const QRect r = option.rect;
    const bool dark = m_dark;

    const int line1 = index.data(SearchResultModel::LineRole).toInt();
    const QString code = index.data(SearchResultModel::PreviewRole).toString();
    const int startCol = index.data(SearchResultModel::StartColRole).toInt();
    const int endCol   = index.data(SearchResultModel::EndColRole).toInt();

    QFont numFont = option.font;
    numFont.setPointSizeF(qMax(6.5, option.font.pointSizeF() - 2.0));

    // Номер строки справа перед кодом.
    painter->setFont(numFont);
    painter->setPen(QColor(dark ? kDarkDim : kLightDim));
    painter->drawText(QRect(r.left() + kLeftPad, r.top(),
                            kLineNumWidth - 6, r.height()),
                      Qt::AlignRight | Qt::AlignVCenter,
                      QString::number(line1));

    // Код — моноширинным шрифтом.
    QFont codeFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    codeFont.setPointSizeF(qMax(7.0, option.font.pointSizeF() - 1.0));
    painter->setFont(codeFont);
    const QFontMetrics fm(codeFont);

    const int codeLeft = r.left() + kLeftPad + kLineNumWidth + 6;
    const int codeRight = r.right() - kRightPad;
    const int maxWidth = qMax(0, codeRight - codeLeft);

    // Готовим три куска: до совпадения, совпадение, после. Так подсветка
    // рисуется отдельным фоном, и перенос/обрезка не «съедают» её.
    const QString before = code.left(qBound(0, startCol, code.size()));
    const QString hit    = code.mid(qBound(0, startCol, code.size()),
                                   qMax(0, endCol - startCol));
    const QString after  = code.mid(qBound(0, endCol, code.size()));

    int x = codeLeft;

    auto drawChunk = [&](const QString &text) {
        if (text.isEmpty() || x >= codeRight)
            return;
        const QString shown = fm.elidedText(text, Qt::ElideNone, codeRight - x);
        painter->setPen(QColor(dark ? kDarkText : kLightText));
        painter->drawText(QPointF(x, r.top() + (r.height() + fm.ascent() - fm.descent()) / 2.0),
                          shown);
        x += fm.horizontalAdvance(shown);
    };

    drawChunk(before);

    if (!hit.isEmpty() && x < codeRight) {
        const int hitW = qMin(fm.horizontalAdvance(hit), codeRight - x);
        const QRect hitRect(x - 1, r.top() + (r.height() - 17) / 2, hitW + 2, 17);
        painter->fillRect(hitRect, QColor(dark ? kDarkHitBg : kLightHitBg));

        painter->setPen(QColor(dark ? kDarkHitFg : kLightHitFg));
        const QString shown = fm.elidedText(hit, Qt::ElideNone, codeRight - x);
        painter->drawText(QPointF(x, r.top() + (r.height() + fm.ascent() - fm.descent()) / 2.0),
                          shown);
        x += fm.horizontalAdvance(shown);
    }

    drawChunk(after);
    Q_UNUSED(maxWidth);
}
