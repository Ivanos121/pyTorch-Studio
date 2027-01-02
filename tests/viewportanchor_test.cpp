// tests/viewportanchor_test.cpp
//
// «Какая ячейка в центре вьюпорта» и «куда прокрутить» (src/viewportanchor.h).
//
// РЕГРЕССИЯ, ради которой тест существует: при смене типа ячейки прокрутка
// «перекидывала на ячейку №2 в любом случае».
//
// Причина: координаты карточек брались в системе КОНТЕЙНЕРА (где ячейка лежит
// на своей реальной длине в документе), а центр вычислялся в системе
// ДОКУМЕНТА (scrollValue + высота/2). Числа несравнимы, и «ближайшей» всегда
// оказывалась одна из первых карточек. Тест фиксирует правильную систему
// координат — ВЬЮПОРТ, который уже смещён на текущую прокрутку.

#include <QtTest>

#include "viewportanchor.h"

using ViewportAnchor::CellRect;

class ViewportAnchorTest : public QObject
{
    Q_OBJECT

private slots:
    void findsCellOverCentre();
    void picksNearestWhenBetweenCells();
    void emptyListGivesNoIndex();
    void scrolledViewportPicksMiddleNotFirst();
    void scrollValueIsClampedAndNonNegative();
    void keepsIntraCellOffset();
    void intraOffsetIsZeroAboveCell();
    void restoreKeepsCellWhereItWas();
    void restoreIsStableAcrossRepeatedToggles();
    void restoreWithoutAnchorKeepsScroll();
    void viewportTopPicksCardUnderEdge();
};

namespace {

CellRect makeCell(int top, int height, int id)
{
    CellRect c;
    c.rect = QRect(0, top, 600, height);
    c.id = id;
    return c;
}

} // namespace

void ViewportAnchorTest::findsCellOverCentre()
{
    // Вьюпорт 800 px → центр 400. Третья карточка (300..600) накрывает его.
    const QVector<CellRect> cells{makeCell(0, 200, 0), makeCell(210, 80, 1),
                                  makeCell(300, 300, 2), makeCell(610, 200, 3)};
    QCOMPARE(ViewportAnchor::indexAtCenter(cells, 800), 2);
}

void ViewportAnchorTest::picksNearestWhenBetweenCells()
{
    // Между карточками отступ: центр 400 ни одну не накрывает.
    const QVector<CellRect> cells{makeCell(0, 100, 0), makeCell(500, 100, 1)};
    // До нижней (500) ближе: 100 против 300.
    QCOMPARE(ViewportAnchor::indexAtCenter(cells, 800), 1);
}

void ViewportAnchorTest::emptyListGivesNoIndex()
{
    QCOMPARE(ViewportAnchor::indexAtCenter({}, 800), -1);
    // Нулевой вьюпорт — тоже нет ответа.
    QCOMPARE(ViewportAnchor::indexAtCenter({makeCell(0, 100, 0)}, 0), -1);
}

void ViewportAnchorTest::scrolledViewportPicksMiddleNotFirst()
{
    // Документ: 10 карточек по 300 px, прокрутка на 1500 px, вьюпорт 700 px.
    // В координатах ВЬЮПОРТА карточки лежат так:
    //   i=5 (top 1500) → 0..300
    //   i=6 (top 1800) → 300..600   ← центр 350 здесь
    //   i=7 (top 2100) → 600..900
    QVector<CellRect> viewportRects;
    for (int i = 0; i < 10; ++i) {
        const int topInDoc = i * 300;
        viewportRects.append(makeCell(topInDoc - 1500, 300, i));
    }
    QCOMPARE(ViewportAnchor::indexAtCenter(viewportRects, 700), 6);

    // А теперь та самая ошибка: те же карточки в координатах КОНТЕЙНЕРА,
    // но центр посчитан в координатах документа.
    QVector<CellRect> containerRects;
    for (int i = 0; i < 10; ++i)
        containerRects.append(makeCell(i * 300, 300, i));

    // Если бы мы (ошибочно) кормили контейнер, центр пришлось бы задать
    // документом 1500+350=1850 — но indexAtCenter берёт centerY из
    // viewportHeight, поэтому «центр контейнера» = 350 и это карточка №1.
    QCOMPARE(ViewportAnchor::indexAtCenter(containerRects, 700), 1);
    // Вот он, «перекидывает на №2 в любом случае»: номер ячейки не зависит
    // от прокрутки. Правильная система даёт 6, ошибочная — всегда 1–2.
    QVERIFY(ViewportAnchor::indexAtCenter(containerRects, 700)
            != ViewportAnchor::indexAtCenter(viewportRects, 700));
}

void ViewportAnchorTest::scrollValueIsClampedAndNonNegative()
{
    QCOMPARE(ViewportAnchor::scrollValueFor(1500, 4000), 1500);
    QCOMPARE(ViewportAnchor::scrollValueFor(-50, 4000), 0);
    QCOMPARE(ViewportAnchor::scrollValueFor(9000, 4000), 4000);
    QCOMPARE(ViewportAnchor::scrollValueFor(100, 0), 0);
    QCOMPARE(ViewportAnchor::scrollValueFor(0, 4000), 0);
}

void ViewportAnchorTest::keepsIntraCellOffset()
{
    // Пользователь читал середину карточки: документ прокручен на 2380,
    // карточка начинается на 1800 → внутри неё уехало 580 px.
    QCOMPARE(ViewportAnchor::intraOffsetAt(2380, 1800), 580);

    // После перестройки карточка стоит на том же месте — возвращаемся
    // на ту же строку, а не к шапке ячейки.
    QCOMPARE(ViewportAnchor::scrollValueForCell(1800, 580, 5000), 2380);

    // Прокрутка зажата концом документа.
    QCOMPARE(ViewportAnchor::scrollValueForCell(4000, 580, 4200), 4200);
}

void ViewportAnchorTest::intraOffsetIsZeroAboveCell()
{
    // Документ прокручен ВЫШЕ карточки — смещения внутри неё нет.
    QCOMPARE(ViewportAnchor::intraOffsetAt(500, 1800), 0);
    // Отрицательное смещение недопустимо и не сдвигает вверх.
    QCOMPARE(ViewportAnchor::scrollValueForCell(1800, -100, 5000), 1800);
}

void ViewportAnchorTest::restoreKeepsCellWhereItWas()
{
    // Было: прокрутка 2380, якорная (6-я) карточка начинается на 2000,
    // то есть её шапка уехала за верх на 380 px.
    const ViewportAnchor::ScrollAnchor a = ViewportAnchor::capture(6, 2000, 2380);

    // Стало: у YAML-ячейки высота больше, карточка начинается на 2050.
    // Верх карточки остаётся ровно на 380 px выше вьюпорта.
    QCOMPARE(ViewportAnchor::restore(a, 2050, 5000), 2430);

    // Зажато краями документа.
    QCOMPARE(ViewportAnchor::restore(a, 2000, 100), 100);
    QCOMPARE(ViewportAnchor::restore(ViewportAnchor::capture(0, 0, 0), 0, 5000), 0);
}

void ViewportAnchorTest::restoreIsStableAcrossRepeatedToggles()
{
    // Главный дефект: при каждом переключении типа вид сползал вверх
    // (замер в живом окне: 2380 → 2175 → 1970 → 1765 → 1560).
    // Правило должно давать НЕПОДВИЖНУЮ позицию, пока ячейка не меняет
    // размер.
    const int max = 5000;
    const int cellTop = 2000;
    int value = 2380;
    for (int step = 0; step < 5; ++step) {
        const ViewportAnchor::ScrollAnchor a =
            ViewportAnchor::capture(6, cellTop, value);
        value = ViewportAnchor::restore(a, cellTop, max);
    }
    QCOMPARE(value, 2380);
}

void ViewportAnchorTest::restoreWithoutAnchorKeepsScroll()
{
    // Ячейки нет (удалена) — прокрутка не должна прыгать в начало.
    const ViewportAnchor::ScrollAnchor none;   // cellId == -1
    QCOMPARE(ViewportAnchor::restore(none, -1, 5000), 0);

    ViewportAnchor::ScrollAnchor a;
    a.cellId = -1;
    a.scrollValue = 1500;
    QCOMPARE(ViewportAnchor::restore(a, -1, 5000), 1500);
    QCOMPARE(ViewportAnchor::restore(a, -1, 800), 800);
}

void ViewportAnchorTest::viewportTopPicksCardUnderEdge()
{
    // Якорь — карточка под ВЕРХОМ вьюпорта, а не «в центре»: она видна всегда
    // и не зависит от того, куда смотрит пользователь в середине экрана.
    //   топы: 0, 300, 600, 900, 1200   высоты: по 300
    const QVector<int> tops{0, 300, 600, 900, 1200};
    const QVector<int> heights{300, 300, 300, 300, 300};

    QCOMPARE(ViewportAnchor::indexAtViewportTop(tops, heights, 0), 0);
    QCOMPARE(ViewportAnchor::indexAtViewportTop(tops, heights, 299), 0);
    QCOMPARE(ViewportAnchor::indexAtViewportTop(tops, heights, 300), 1);
    QCOMPARE(ViewportAnchor::indexAtViewportTop(tops, heights, 1000), 3);

    // Прокрутка за концом списка — берём последнюю карточку, а не -1.
    QCOMPARE(ViewportAnchor::indexAtViewportTop(tops, heights, 9000), 4);

    // Прокрутка в отступе между карточками — ближайшая ниже.
    const QVector<int> gappedTops{0, 310, 620};
    const QVector<int> gappedHeights{300, 300, 300};
    QCOMPARE(ViewportAnchor::indexAtViewportTop(gappedTops, gappedHeights, 305), 1);
}

QTEST_MAIN(ViewportAnchorTest)
#include "viewportanchor_test.moc"