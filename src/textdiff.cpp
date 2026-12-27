#include "textdiff.h"

#include <QVector>
#include <algorithm>

namespace {

// Разбиение текста на строки (нормализуем CRLF/CR -> '\n').
QStringList splitLines(const QString &text)
{
    QString normalized = text;
    normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return normalized.split(QLatin1Char('\n'));
}

// -----------------------------------------------------------------------------
// Построчный LCS через DP. Возвращает выровненные пары (i, j):
//   equal == true  -> строки a[i] == b[j]
//   equal == false -> либо i >= 0, j < 0 (удаление), либо i < 0, j >= 0 (вставка)
// Для больших файлов (n*m > kMaxCells) — грубая замена: весь «хвост» считается
// удалённым, затем добавленным (чтобы не подвешивать UI).
// -----------------------------------------------------------------------------
struct RowOp {
    bool equal = false;
    int i = -1;
    int j = -1;
};

static QList<RowOp> lcsRows(const QStringList &a, const QStringList &b)
{
    const int n = a.size();
    const int m = b.size();
    QList<RowOp> ops;

    constexpr qint64 kMaxCells = 4000000; // ~4M ячеек DP — потолок для отзывчивости

    if (static_cast<qint64>(n) * static_cast<qint64>(m) > kMaxCells) {
        // Грубый fallback: общий префикс, общий суффикс, середина — remove+add.
        int prefix = 0;
        while (prefix < n && prefix < m && a.at(prefix) == b.at(prefix)) ++prefix;
        int suffix = 0;
        while (suffix < (n - prefix) && suffix < (m - prefix)
               && a.at(n - 1 - suffix) == b.at(m - 1 - suffix)) ++suffix;

        for (int i = 0; i < prefix; ++i) ops.append({ true, i, i });
        for (int i = prefix; i < n - suffix; ++i) ops.append({ false, i, -1 });
        for (int j = prefix; j < m - suffix; ++j) ops.append({ false, -1, j });
        for (int s = 1; s <= suffix; ++s) ops.append({ true, n - s, m - s });
        return ops;
    }

    // DP: dp[i][j] = LCS длина для a[i..] и b[j..].
    QVector<int> dp((static_cast<size_t>(n) + 1) * (static_cast<size_t>(m) + 1), 0);
    auto at = [&](int i, int j) -> int& {
        return dp[static_cast<size_t>(i) * (m + 1) + static_cast<size_t>(j)];
    };
    for (int i = n - 1; i >= 0; --i) {
        for (int j = m - 1; j >= 0; --j) {
            if (a.at(i) == b.at(j))
                at(i, j) = at(i + 1, j + 1) + 1;
            else
                at(i, j) = qMax(at(i + 1, j), at(i, j + 1));
        }
    }

    int i = 0, j = 0;
    while (i < n && j < m) {
        if (a.at(i) == b.at(j)) {
            ops.append({ true, i, j });
            ++i; ++j;
        } else if (at(i + 1, j) >= at(i, j + 1)) {
            ops.append({ false, i, -1 });  // удаление a[i]
            ++i;
        } else {
            ops.append({ false, -1, j });  // вставка b[j]
            ++j;
        }
    }
    while (i < n) { ops.append({ false, i, -1 }); ++i; }
    while (j < m) { ops.append({ false, -1, j }); ++j; }
    return ops;
}

// -----------------------------------------------------------------------------
// Посимвольный LCS для одной пары строк -> диапазоны изменений в левой и правой.
// Общий префикс/суффикс снимается, далее DP по остатку.
// -----------------------------------------------------------------------------
static void charDiff(const QString &a, const QString &b,
                     QList<TextDiff::CharRange> &outLeft,
                     QList<TextDiff::CharRange> &outRight)
{
    const int n = a.size();
    const int m = b.size();

    int prefix = 0;
    while (prefix < n && prefix < m && a.at(prefix) == b.at(prefix)) ++prefix;
    int suffix = 0;
    while (suffix < (n - prefix) && suffix < (m - prefix)
           && a.at(n - 1 - suffix) == b.at(m - 1 - suffix)) ++suffix;

    const int as = prefix, ae = n - suffix;
    const int bs = prefix, be = m - suffix;
    const int aLen = ae - as;
    const int bLen = be - bs;

    if (aLen <= 0 && bLen <= 0)
        return;

    // Слишком большой остаток — помечаем целиком удалённым/добавленным.
    if (static_cast<qint64>(aLen) * static_cast<qint64>(bLen) > 1000000) {
        if (aLen > 0) outLeft.append({ as, ae });
        if (bLen > 0) outRight.append({ bs, be });
        return;
    }

    QVector<int> dp((static_cast<size_t>(aLen) + 1) * (static_cast<size_t>(bLen) + 1), 0);
    auto at = [&](int i, int j) -> int& {
        return dp[static_cast<size_t>(i) * (bLen + 1) + static_cast<size_t>(j)];
    };
    for (int i = aLen - 1; i >= 0; --i) {
        for (int j = bLen - 1; j >= 0; --j) {
            if (a.at(as + i) == b.at(bs + j))
                at(i, j) = at(i + 1, j + 1) + 1;
            else
                at(i, j) = qMax(at(i + 1, j), at(i, j + 1));
        }
    }

    int i = 0, j = 0;
    int aRunStart = -1, bRunStart = -1;
    auto flushRuns = [&](int ai, int bj) {
        if (aRunStart >= 0 && ai > aRunStart)
            outLeft.append({ as + aRunStart, as + ai });
        if (bRunStart >= 0 && bj > bRunStart)
            outRight.append({ bs + bRunStart, bs + bj });
        aRunStart = -1;
        bRunStart = -1;
    };

    while (i < aLen && j < bLen) {
        if (a.at(as + i) == b.at(bs + j)) {
            flushRuns(i, j);
            ++i; ++j;
        } else if (at(i + 1, j) >= at(i, j + 1)) {
            if (aRunStart < 0) aRunStart = i;
            ++i;
        } else {
            if (bRunStart < 0) bRunStart = j;
            ++j;
        }
    }
    if (i < aLen && aRunStart < 0) aRunStart = i;
    if (j < bLen && bRunStart < 0) bRunStart = j;
    flushRuns(aLen, bLen);
}

} // namespace

namespace TextDiff {

Result compute(const QString &leftText, const QString &rightText, int limitLines)
{
    Result result;

    const QStringList leftLines  = splitLines(leftText);
    const QStringList rightLines = splitLines(rightText);

    const QList<RowOp> ops = lcsRows(leftLines, rightLines);
    const bool doCharDiff = (leftLines.size() + rightLines.size()) <= limitLines;

    int idx = 0;
    const int opCount = ops.size();
    int rowIndex = 0;

    auto isRemove = [](const RowOp &op) { return !op.equal && op.i >= 0 && op.j < 0; };
    auto isInsert = [](const RowOp &op) { return !op.equal && op.j >= 0 && op.i < 0; };

    while (idx < opCount) {
        const RowOp &op = ops.at(idx);
        if (op.equal) {
            LinePair lp;
            lp.kind = LineKind::Equal;
            lp.leftLine = op.i;
            lp.rightLine = op.j;
            lp.leftText = leftLines.at(op.i);
            lp.rightText = rightLines.at(op.j);
            result.lines.append(lp);
            ++rowIndex;
            ++idx;
            continue;
        }

        // Собираем подряд идущие не-equal операции (один hunk), делим по типу.
        QList<RowOp> removes;
        QList<RowOp> inserts;
        while (idx < opCount && !ops.at(idx).equal) {
            const RowOp &r = ops.at(idx);
            if (isRemove(r))      removes.append(r);
            else if (isInsert(r)) inserts.append(r);
            ++idx;
        }

        // Пары «удаление/добавление» на одинаковых позициях => Changed.
        const int paired = qMin(removes.size(), inserts.size());
        for (int p = 0; p < paired; ++p) {
            const int li = removes.at(p).i;
            const int ri = inserts.at(p).j;
            LinePair lp;
            lp.kind = LineKind::Changed;
            lp.leftLine = li;
            lp.rightLine = ri;
            lp.leftText = leftLines.at(li);
            lp.rightText = rightLines.at(ri);
            if (doCharDiff) {
                charDiff(lp.leftText, lp.rightText,
                         lp.leftChangedRanges, lp.rightChangedRanges);
            } else {
                if (!lp.leftText.isEmpty())
                    lp.leftChangedRanges.append({ 0, static_cast<int>(lp.leftText.size()) });
                if (!lp.rightText.isEmpty())
                    lp.rightChangedRanges.append({ 0, static_cast<int>(lp.rightText.size()) });
            }
            result.lines.append(lp);
            ++rowIndex;
            ++result.changedCount;
        }
        for (int p = paired; p < removes.size(); ++p) {
            const int li = removes.at(p).i;
            LinePair lp;
            lp.kind = LineKind::Removed;
            lp.leftLine = li;
            lp.leftText = leftLines.at(li);
            result.lines.append(lp);
            ++rowIndex;
            ++result.removedCount;
        }
        for (int p = paired; p < inserts.size(); ++p) {
            const int ri = inserts.at(p).j;
            LinePair lp;
            lp.kind = LineKind::Added;
            lp.rightLine = ri;
            lp.rightText = rightLines.at(ri);
            result.lines.append(lp);
            ++rowIndex;
            ++result.addedCount;
        }
    }

    // Карты «логическая строка -> позиция в выровненном списке».
    result.leftToRow.fill(-1, leftLines.size());
    result.rightToRow.fill(-1, rightLines.size());
    for (int r = 0; r < result.lines.size(); ++r) {
        const LinePair &lp = result.lines.at(r);
        if (lp.leftLine >= 0 && lp.leftLine < result.leftToRow.size())
            result.leftToRow[lp.leftLine] = r;
        if (lp.rightLine >= 0 && lp.rightLine < result.rightToRow.size())
            result.rightToRow[lp.rightLine] = r;
    }

    return result;
}

} // namespace TextDiff
