// wheeldispatch.h
#ifndef WHEELDISPATCH_H
#define WHEELDISPATCH_H

// =========================================================================
// Куда уходит колесо мыши над ячейкой блокнота.
//
// Зачем отдельная таблица: решение принимается по четырём признакам
// (режим, модификаторы, есть ли что прокручивать, упёрся ли скроллбар в
// край), и ошибка в одном из них делает прокрутку «залипшей» или
// непредсказуемой. Здесь оно записано один раз и покрывается тестом.
//
// Раскладка для ЯЧЕЙКИ (embedded):
//   обычное колесо   → документ (листаем блокнот), ячейка его не съедает,
//                      если прокручивать нечего или край достигнут;
//   Ctrl+колесо      → пролистать САМУ ячейку;
//   Ctrl+Shift+колесо→ масштаб шрифта.
//
// Для .py-вкладки всё историческое:
//   Ctrl+колесо      → масштаб шрифта (1:1 как раньше, не трогаем);
//   обычное колесо   → обычная прокрутка текста.
// =========================================================================

namespace WheelDispatch {

enum class Action {
    ScrollSelf,    // прокрутить саму ячейку (внутренний скроллбар)
    ScrollParent,  // отдать событие родительскому QScrollArea (документ)
    PassThrough,   // пусть обработает QPlainTextEdit как обычно
    ZoomIn,
    ZoomOut,
};

struct Context
{
    bool embedded = false;     // true — редактор живёт в карточке ячейки
    bool focused = false;      // в ячейке стоит курсор ввода (её редактируют)
    bool ctrl = false;
    bool shift = false;
    bool scrollable = false;   // внутренний скроллбар есть и реально может ездить
    bool atTop = false;
    bool atBottom = false;
    int  deltaY = 0;           // angleDelta().y()
};

inline Action decide(const Context &c)
{
    // --- Ctrl: зум или прокрутка ячейки ---------------------------------
    if (c.ctrl) {
        const bool zoom = !c.embedded || c.shift;
        if (zoom) {
            if (c.deltaY > 0) return Action::ZoomIn;
            if (c.deltaY < 0) return Action::ZoomOut;
            return Action::PassThrough;
        }
        // Ctrl+колесо в ячейке. Если прокручивать нечего — не съедаем
        // событие: пусть прочитает документ.
        return c.scrollable ? Action::ScrollSelf : Action::ScrollParent;
    }

    // --- Обычное колесо --------------------------------------------------
    if (c.embedded) {
        // Пользователь РЕДАКТИРУЕТ ячейку и колесо внутри её границ —
        // прокручиваем ячейку, плавно «перетекая» в документ на краю.
        // Если фокуса нет (читаем, а мышью просто навели) — колесо листает
        // документ целиком: иначе длинная ячейка «засасывает» прокрутку,
        // и до соседних карточек не добраться.
        if (!c.focused || !c.scrollable)
            return Action::ScrollParent;
        if ((c.deltaY > 0 && c.atTop) || (c.deltaY < 0 && c.atBottom))
            return Action::ScrollParent;
        return Action::ScrollSelf;
    }

    return Action::PassThrough;
}

// Сколько пикселей прокрутить за одно событие. Один щелчок колеса — 120
// единиц, и он должен сдвинуть kLinesPerNotch строк. Тачпад даёт мелкие
// дельты (10–40), поэтому считаем ПРОПОРЦИОНАЛЬНО, а не дискретно:
// сумма мелких дельт равна одному щелчку. Возвращает 0, если сдвиг
// меньше пикселя (тогда лучше отдать событие обычной прокрутке).
inline int scrollPixelsFor(int deltaY, int lineHeight, int linesPerNotch = 3)
{
    if (lineHeight <= 0 || deltaY == 0)
        return 0;
    const double px = deltaY / 120.0 * linesPerNotch * lineHeight;
    const int rounded = static_cast<int>(px < 0 ? px - 0.5 : px + 0.5);
    return rounded;
}

} // namespace WheelDispatch

#endif // WHEELDISPATCH_H
