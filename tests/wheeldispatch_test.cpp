// tests/wheeldispatch_test.cpp
//
// Куда уходит колесо мыши над ячейкой (src/wheeldispatch.h).
//
// Раскладка, которую держат тесты:
//   обычное колесо    → документ целиком (ячейка не «залипает»);
//   Ctrl+колесо       → пролистать САМУ ячейку;
//   Ctrl+Shift+колесо → масштаб шрифта;
//   .py-вкладка       → всё историческое (Ctrl = зум, колесо = текст).

#include <QtTest>

#include "wheeldispatch.h"

using A = WheelDispatch::Action;

class WheelDispatchTest : public QObject
{
    Q_OBJECT

private slots:
    void plainWheelOverCellScrollsParent();
    void plainWheelScrollsCellWhenFocusableAndInside();
    void plainWheelLeavesCellAtTopAndBottom();
    void ctrlWheelOverCellScrollsCellItself();
    void ctrlWheelOverCellFallsThroughWhenNothingToScroll();
    void ctrlShiftWheelZoomsInCell();
    void pyTabKeepsHistoricalBehaviour();
    void pyTabCtrlWheelStillZooms();
    void scrollPixelsAreProportional();
    void tinyDeltaGivesNoPixelShift();
};

namespace {

WheelDispatch::Context cell(int dy, bool ctrl = false, bool shift = false,
                            bool scrollable = true, bool atTop = false,
                            bool atBottom = false, bool focused = false)
{
    WheelDispatch::Context c;
    c.embedded = true;
    c.focused = focused;
    c.ctrl = ctrl;
    c.shift = shift;
    c.scrollable = scrollable;
    c.atTop = atTop;
    c.atBottom = atBottom;
    c.deltaY = dy;
    return c;
}

WheelDispatch::Context py(int dy, bool ctrl = false, bool shift = false)
{
    WheelDispatch::Context c;
    c.embedded = false;
    c.ctrl = ctrl;
    c.shift = shift;
    c.scrollable = true;
    c.deltaY = dy;
    return c;
}

} // namespace

void WheelDispatchTest::plainWheelOverCellScrollsParent()
{
    // Требование: обычное колесо листает весь документ. Ячейка прокручивается
    // только осознанно (Ctrl), иначе пользователь не понимает, куда уйдёт
    // прокрутка.
    QCOMPARE(WheelDispatch::decide(cell(-120)), A::ScrollParent);
    QCOMPARE(WheelDispatch::decide(cell(120)), A::ScrollParent);
}

void WheelDispatchTest::plainWheelScrollsCellWhenFocusableAndInside()
{
    // Исключение: ячейка в фокусе (в ней редактируют) и скроллбар не на
    // краю — крутим её содержимое. Так работает набор текста в длинной
    // ячейке.
    QCOMPARE(WheelDispatch::decide(cell(-120, false, false, true, false, false, true)),
             A::ScrollSelf);
    QCOMPARE(WheelDispatch::decide(cell(120, false, false, true, false, false, true)),
             A::ScrollSelf);
    // Нет фокуса — просто навели мышью: крутим документ.
    QCOMPARE(WheelDispatch::decide(cell(-120, false, false, true, false, false, false)),
             A::ScrollParent);
    // Фокус есть, но прокручивать нечего — тоже документ.
    QCOMPARE(WheelDispatch::decide(cell(-120, false, false, false, false, false, true)),
             A::ScrollParent);
}

void WheelDispatchTest::plainWheelLeavesCellAtTopAndBottom()
{
    // На краю ячейки прокрутка обязана «перетекать» в документ, даже если
    // ячейка в фокусе.
    QCOMPARE(WheelDispatch::decide(cell(120, false, false, true, true, false, true)),
             A::ScrollParent);
    QCOMPARE(WheelDispatch::decide(cell(-120, false, false, true, false, true, true)),
             A::ScrollParent);
}

void WheelDispatchTest::ctrlWheelOverCellScrollsCellItself()
{
    // Главное новое поведение: Ctrl+колесо листает именно ячейку.
    QCOMPARE(WheelDispatch::decide(cell(-120, true)), A::ScrollSelf);
    QCOMPARE(WheelDispatch::decide(cell(120, true)), A::ScrollSelf);
    // Даже на краю — это осознанное действие, событие не отдаём родителю.
    QCOMPARE(WheelDispatch::decide(cell(120, true, false, true, true, false, true)),
             A::ScrollSelf);
    // Фокус не нужен: Ctrl+колесо работает и по наведению.
    QCOMPARE(WheelDispatch::decide(cell(-120, true, false, true, false, false, false)),
             A::ScrollSelf);
}

void WheelDispatchTest::ctrlWheelOverCellFallsThroughWhenNothingToScroll()
{
    // Короткая ячейка: прокручивать нечего — не съедаем событие.
    QCOMPARE(WheelDispatch::decide(cell(-120, true, false, false)),
             A::ScrollParent);
}

void WheelDispatchTest::ctrlShiftWheelZoomsInCell()
{
    QCOMPARE(WheelDispatch::decide(cell(120, true, true)), A::ZoomIn);
    QCOMPARE(WheelDispatch::decide(cell(-120, true, true)), A::ZoomOut);
}

void WheelDispatchTest::pyTabKeepsHistoricalBehaviour()
{
    // .py-вкладка: обычное колесо — обычная прокрутка текста, не трогаем.
    QCOMPARE(WheelDispatch::decide(py(-120)), A::PassThrough);
    QCOMPARE(WheelDispatch::decide(py(120)), A::PassThrough);
}

void WheelDispatchTest::pyTabCtrlWheelStillZooms()
{
    // ИСТОРИЧЕСКОЕ ПОВЕДЕНИЕ .py: Ctrl+колесо = зум. Не должно измениться.
    QCOMPARE(WheelDispatch::decide(py(120, true)), A::ZoomIn);
    QCOMPARE(WheelDispatch::decide(py(-120, true)), A::ZoomOut);
    // Shift тут ничего не меняет — зум и так зум.
    QCOMPARE(WheelDispatch::decide(py(120, true, true)), A::ZoomIn);
}

void WheelDispatchTest::scrollPixelsAreProportional()
{
    const int lineH = 15;
    // Один щелчок = 3 строки.
    QCOMPARE(WheelDispatch::scrollPixelsFor(120, lineH), 45);
    QCOMPARE(WheelDispatch::scrollPixelsFor(-120, lineH), -45);
    // Тачпад: три мелких делты в сумме дают один щелчок.
    const int a = WheelDispatch::scrollPixelsFor(-40, lineH);
    const int b = WheelDispatch::scrollPixelsFor(-40, lineH);
    const int c = WheelDispatch::scrollPixelsFor(-40, lineH);
    QCOMPARE(a + b + c, -45);
}

void WheelDispatchTest::tinyDeltaGivesNoPixelShift()
{
    // Мельче пикселя — пусть обработает обычная прокрутка.
    QCOMPARE(WheelDispatch::scrollPixelsFor(1, 15), 0);
    QCOMPARE(WheelDispatch::scrollPixelsFor(0, 15), 0);
    QCOMPARE(WheelDispatch::scrollPixelsFor(120, 0), 0);
}

QTEST_MAIN(WheelDispatchTest)
#include "wheeldispatch_test.moc"
