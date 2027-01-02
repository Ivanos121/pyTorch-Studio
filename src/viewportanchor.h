// tests/viewportanchor.h
#ifndef VIEWPORTANCHOR_H
#define VIEWPORTANCHOR_H

// =========================================================================
// «Какая ячейка видна в центре вьюпорта» и «куда прокрутить, чтобы её
// показать» — чистая арифметика без виджетов.
//
// ПОЧЕМУ ОТДЕЛЬНЫЙ ФАЙЛ — здесь был живой дефект, который не ловился ни
// тестами, ни сборкой: при смене типа ячейки прокрутку «перекидывало на
// ячейку №2 в любом случае».
//
// Причина: координаты брались в СИСТЕМЕ КОНТЕЙНЕРА, а центр считался как
// scrollValue + высота/2, то есть в системе документа. Для ячейки в
// контейнере mapTo(container) даёт небольшое число (она физически лежит
// в верху списка), а центр — большое; «ближайшей» всегда оказывалась
// первая-вторая карточка, и прокрутка уезжала в начало.
//
// Правильная система — ВЬЮПОРТ: он уже сдвинут на текущую прокрутку.
// Тогда «виден в центре» — просто пересечение прямоугольников.
// =========================================================================

#include <QPoint>
#include <QRect>
#include <QVector>

#include <climits>

namespace ViewportAnchor {

struct CellRect
{
    QRect rect;    // геометрия карточки в координатах вьюпорта
    int id = -1;   // любой стабильный идентификатор
};

// Индекс ближайшей к центру вьюпорта ячейки или -1.
// Ячейка, НАКРЫВАЮЩАЯ центр, выигрывает сразу. Если таких нет (между
// карточками — отступ), берём ближайшую по вертикали.
inline int indexAtCenter(const QVector<CellRect> &cells, int viewportHeight)
{
    if (cells.isEmpty() || viewportHeight <= 0)
        return -1;

    const int centerY = viewportHeight / 2;
    int best = -1;
    int bestDistance = INT_MAX;

    for (int i = 0; i < cells.size(); ++i) {
        const QRect &r = cells.at(i).rect;
        if (!r.isValid())
            continue;
        if (centerY >= r.top() && centerY <= r.bottom())
            return i;
        const int distance = qMin(qAbs(centerY - r.top()), qAbs(centerY - r.bottom()));
        if (distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

// Позиция scrollbar, при которой верх ячейки оказывается вверху вьюпорта.
//   cellTopY  — top карточки в КООРДИНАТАХ КОНТЕЙНЕРА (т.е. «длина документа
//               до этой ячейки»);
//   maximum   — максимум scrollbar (зажимаем, чтобы не уехать за конец).
inline int scrollValueFor(int cellTopY, int maximum)
{
    return qBound(0, qMax(0, cellTopY), qMax(0, maximum));
}

// Позиция с учётом того, что пользователь смотрел НЕ на шапку карточки.
//   intraOffset — сколько пикселей карточки уже уехало за верх вьюпорта
//                 ДО перестройки (0 — смотрели на шапку).
// Отрицательные значения не допускаются: выше шапки карточки ничего нет.
inline int scrollValueForCell(int cellTopY, int intraOffset, int maximum)
{
    return scrollValueFor(qMax(0, cellTopY) + qMax(0, intraOffset), maximum);
}

// Смещение внутри карточки по «было»: документ прокручен на scrollValue,
// карточка начинается на cellTopY.
inline int intraOffsetAt(int scrollValue, int cellTopY)
{
    return qMax(0, scrollValue - qMax(0, cellTopY));
}

// ---------------------------------------------------------------------------
// ЯКОРЬ ПРОКРУТКИ ПРИ ПЕРЕСБОРКЕ КАРТОЧЕК
//
// Дефект, ради которого это написано: при смене типа ячейки документ
// «дёргался и устанавливался в самое начало». Причин было три, и все три
// лежат в этой арифметике:
//
//   1) ячейка-якорь бралась ИЗМЕНЁННАЯ, а не видимая (пользователь правит
//      комбобокс в шапке карточки, которая давно уехала за верх экрана → вид
//      едет к ней, выглядит как «перебрасывает на первую»);
//   2) якорь снимался ПОСЛЕ перестройки, когда высоты карточек ещё не
//      посчитаны (0) → смещение внутри ячейки получалось 0;
//   3) при каждом переключении терялся недобор до 1 px, и вид медленно
//      полз вверх (2380 → 2175 → 1970 → 1765 → 1560).
//
// Здесь правило в чистом виде: «что было в центре экрана, то и остаётся
// в центре экрана» в пределах ячейки, зажатое краями документа.
// ---------------------------------------------------------------------------

struct ScrollAnchor
{
    int cellId = -1;      // индекс карточки-якоря, -1 — якоря нет
    int cellTop = 0;      // её top в координатах контейнера ДО перестройки
    int scrollValue = 0;  // position scrollbar ДО перестройки
};


// Снимок якоря по «было».
//   preserveInViewport — true: якорь — видимая ячейка, и после перестройки
//   она должна остаться примерно там же, где была во вьюпорте.
inline ScrollAnchor capture(int cellId, int cellTop, int scrollValue)
{
    ScrollAnchor a;
    a.cellId = cellId;
    a.cellTop = qMax(0, cellTop);
    a.scrollValue = qMax(0, scrollValue);
    return a;
}

// Позиция scrollbar по «стало».
//   newCellTop — top якорной карточки ПОСЛЕ перестройки (высоты могли
//                измениться: у YAML другая высота, чем у кода);
//   maximum    — максимум scrollbar после раскладки.
//
// Позиция сохраняется так, чтобы верх якорной карточки оставался на том же
// расстоянии от верха вьюпорта, как и до перестройки. Если ячейки нет
// (удалена), возвращается зажатое прежнее значение — вид не прыгает в начало.
inline int restore(const ScrollAnchor &anchor, int newCellTop, int maximum)
{
    const int maxValue = qMax(0, maximum);
    if (anchor.cellId < 0)
        return qBound(0, anchor.scrollValue, maxValue);

    // Сколько пикселей карточки было срезано верхом вьюпорта.
    const int wasVisible = anchor.scrollValue - anchor.cellTop;
    return qBound(0, qMax(0, newCellTop) + wasVisible, maxValue);
}

// Позиция по «было» с учётом того, что высоты карточек МОГЛИ ИЗМЕНИТЬСЯ:
// сохраняем ту долю карточки, что была под верхом вьюпорта. Верх карточки —
// самая устойчивая точка, он не зависит от того, выросла ли её высота.

// Какая карточка накрывает ВЕРХ вьюпорта: по ней всегда можно заякориться,
// даже если пользователь смотрит на середину списка (искать «то, что в
// центре» ненадёжно — центр может приходиться на отступ между карточками).
//   tops/height — в координатах ДОКУМЕНТА (0 = начало контейнера);
//   scrollValue — текущая прокрутка.
inline int indexAtViewportTop(const QVector<int> &tops,
                              const QVector<int> &heights,
                              int scrollValue)
{
    if (tops.isEmpty() || tops.size() != heights.size())
        return -1;

    int below = -1;
    int last = -1;
    for (int i = 0; i < tops.size(); ++i) {
        const int top = tops.at(i);
        const int bottom = top + heights.at(i);
        last = i;
        if (top <= scrollValue && scrollValue < bottom)
            return i;                       // накрывает верх вьюпорта
        if (top > scrollValue && (below < 0 || top < tops.at(below)))
            below = i;                      // ближайшая ниже
    }
    // Прокрутка за концом списка — якорем становится последняя карточка;
    // иначе якоря не было бы вовсе и прокрутка прыгала бы в начало.
    return below >= 0 ? below : last;
}

} // namespace ViewportAnchor

#endif // VIEWPORTANCHOR_H
