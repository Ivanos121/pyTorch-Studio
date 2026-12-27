#ifndef TEXTDIFF_H
#define TEXTDIFF_H

#include <QList>
#include <QPair>
#include <QString>

// =============================================================================
// TextDiff — построчный + посимвольный diff двух версий текста.
//
// Назначение: сравнение содержимого двух панелей сплит-режима (одно и то же имя
// файла, разные версии). Результат используется для:
//   1) подсветки добавленных (зелёным) и удалённых (красным) строк;
//   2) посимвольной подсветки изменений внутри совпавших по положению строк;
//   3) выравнивания синхронной прокрутки по логическим строкам.
//
// Алгоритм: LCS (Myers, O((N+M)·D)) по строкам; внутри изменённых строк —
// посимвольный diff (общий префикс/суффикс + LCS по остатку).
// =============================================================================
namespace TextDiff {

// Тип строки в выровненном представлении:
//   Equal   — одинаковая строка в обеих панелях;
//   Removed — строка есть только слева (удалена);
//   Added   — строка есть только справа (добавлена);
//   Changed — строка есть в обеих панелях, но текст отличается.
enum class LineKind {
    Equal,
    Removed,
    Added,
    Changed,
};

// Диапазон символов [start, end) внутри одной строки, который изменён.
struct CharRange {
    int start = 0;
    int end = 0;
};

// Одна «строка» выровненного diff. Для Removed rightLine < 0, для Added
// leftLine < 0. Для Changed заполнены оба индекса и посимвольные диапазоны.
struct LinePair {
    LineKind kind = LineKind::Equal;
    int leftLine  = -1;   // номер строки (0-based) в левом тексте, -1 = нет
    int rightLine = -1;   // номер строки (0-based) в правом тексте, -1 = нет
    QString leftText;
    QString rightText;
    QList<CharRange> leftChangedRanges;   // изменённые фрагменты (левая строка)
    QList<CharRange> rightChangedRanges;  // изменённые фрагменты (правая строка)
};

struct Result {
    QList<LinePair> lines;          // выровненные пары строк (сверху вниз)
    int addedCount   = 0;           // число строк Added
    int removedCount = 0;           // число строк Removed
    int changedCount = 0;           // число строк Changed
    // Карта соответствия логических строк: для прокрутки по строкам.
    // leftToRow[leftLine]  -> индекс в lines (позиция в выровненном списке)
    // rightToRow[rightLine]-> индекс в lines
    QList<int> leftToRow;
    QList<int> rightToRow;
};

// Вычисляет diff между двумя текстами. Оба текста разбиваются по '\n'.
// limitLines — предохранитель: если суммарно строк больше, посимвольный diff
// внутри Changed-строк пропускается (остаётся только построчный), чтобы не
// подвешивать UI на огромных файлах.
Result compute(const QString &leftText, const QString &rightText,
               int limitLines = 20000);

} // namespace TextDiff

#endif // TEXTDIFF_H
