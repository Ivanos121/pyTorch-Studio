// embeddedheight.h
#ifndef EMBEDDEDHEIGHT_H
#define EMBEDDEDHEIGHT_H

// =========================================================================
// Высота «окна просмотра» для встроенных в карточку редакторов.
//
// ПОЧЕМУ ОТДЕЛЬНЫЙ ФАЙЛ — здесь был живой дефект, который не ловился тестами
// на виджетах: высота считалась как document()->size().height().
//
// Ловушка QTextDocument: пока документ ни разу не разложен (редактор ещё не
// показан, как это бывает сразу после загрузки блокнота), size() возвращает
// НЕ пиксели, а число строк. Замер в живом приложении:
//     blocks = 3   document()->size().height() = 3   при строке 15 px
// Отсюда карточка схлопывалась в 17 пикселей, и в ячейке было видно 2–3
// строки вместо десяти.
//
// Правильный способ — сумма blockBoundingRect() по блокам: это всегда
// пиксели и не зависит от того, показан ли виджет.
//
// Функция чистая: считает по уже известным числам, поэтому покрывается
// тестом без GUI.
// =========================================================================

#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextDocument>

#include <QtMath>

namespace EmbeddedHeight {

// Сколько строк ГАРАНТИРОВАННО видно в карточке, даже если код короче.
inline constexpr int kVisibleLines = 10;

// Суммарная высота документа в пикселях. Никогда не 0: пустой документ
// оформляется как одна строка, иначе карточка «исчезнет».
inline int documentHeightPx(QTextDocument *doc, int lineHeight)
{
    if (!doc || lineHeight <= 0)
        return qMax(1, lineHeight);

    int total = 0;
    if (QAbstractTextDocumentLayout *lay = doc->documentLayout()) {
        for (QTextBlock b = doc->firstBlock(); b.isValid(); b = b.next())
            total += qCeil(lay->blockBoundingRect(b).height());
    }
    // Ленивая раскладка может отдать 0 — подстрахуемся по числу блоков.
    if (total <= 0)
        total = qMax(1, doc->blockCount()) * lineHeight;
    return total;
}

// Итоговая высота виджета:
//   contentPx   — documentHeightPx();
//   threshold   — потолок «естественной» высоты (m_embeddedMaxHeight);
//   chromePx    — отступы документа + рамка;
//   scrollbarPx — ширина вертикальной полосы (0, если она не нужна).
//
// Видимое окно — не меньше kVisibleLines строк. Полосу включаем, только
// если контент не влез в порог.
struct Result
{
    int height = 0;
    bool needsScroll = false;
};

inline Result compute(int contentPx, int lineHeight, int threshold, int chromePx)
{
    const int minVisible = kVisibleLines * qMax(1, lineHeight);
    const int natural = qMax(contentPx, minVisible) + chromePx;

    Result r;
    r.needsScroll = natural > threshold + chromePx;
    r.height = qMin(natural, threshold + chromePx);
    return r;
}

} // namespace EmbeddedHeight

#endif // EMBEDDEDHEIGHT_H
