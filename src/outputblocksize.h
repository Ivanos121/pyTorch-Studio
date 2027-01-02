// outputblocksize.h
#ifndef OUTPUTBLOCKSIZE_H
#define OUTPUTBLOCKSIZE_H

// =========================================================================
// Высота блока вывода в карточке ячейки (stdout / stderr / трейсбек).
//
// ПОЧЕМУ ОТДЕЛЬНЫЙ ФАЙЛ — здесь была пара живых дефектов, которые тесты на
// виджетах не ловили:
//
// 1. Высота считалась как document()->size().height(). До первой раскладки
//    QTextDocument отдаёт в size() НЕ пиксели, а число строк. В трейсбеке
//    это значило «height = 2» — блок получал 40 px и был обрезан по концу
//    первой строки. Ровно та же ловушка, что в embeddedheight.h у ячейки.
//
// 2. Потолок стоял в 200 px, а таблица стилей блока добавляет padding 6 px
//    СВЕРХУ И СНИЗУ. Итог: видимая область текста = 200 − 12 = 188 px, то
//    есть на 4 строки меньше ожидаемого, и последняя строка обрезалась
//    пополам. Теперь padding вычитается из содержательной части.
//
// Функции чистые: считают по числам, покрываются тестом без GUI.
// =========================================================================

#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextDocument>

#include <QtMath>

namespace OutputBlockSize {

// Высота документа в пикселях. Никогда не 0: пустой блок — одна строка.
inline int documentHeightPx(QTextDocument *doc, int lineHeight)
{
    const int fallback = qMax(1, lineHeight);
    if (!doc)
        return fallback;

    int total = 0;
    if (QAbstractTextDocumentLayout *lay = doc->documentLayout()) {
        for (QTextBlock b = doc->firstBlock(); b.isValid(); b = b.next())
            total += qCeil(lay->blockBoundingRect(b).height());
    }
    // Ленивая раскладка может отдать 0 — подстрахуемся по числу блоков.
    if (total <= 0)
        total = qMax(1, doc->blockCount()) * fallback;
    return total;
}

// Итоговая высота виджета блока.
//   contentPx — documentHeightPx();
//   chromePx  — padding + рамка (QSS), они съедают место внутри виджета;
//   maxHeight — потолок блока целиком.
//
// Возвращает высоту, при которой внутри помещается min(контента, потолок)
// и НИ ОДНА строка не обрезается посередине.
inline int compute(int contentPx, int lineHeight, int maxHeight, int chromePx)
{
    const int lineH = qMax(1, lineHeight);
    const int chrome = qMax(0, chromePx);
    // Круглим вверх до целых строк: иначе последняя строка видна наполовину.
    const int contentLines = qMax(1, qCeil(double(qMax(0, contentPx)) / lineH));
    const int cap = qMax(1, (maxHeight - chrome) / lineH);   // сколько строк влезает

    const int lines = qMin(contentLines, cap);
    return lines * lineH + chrome;
}

} // namespace OutputBlockSize

#endif // OUTPUTBLOCKSIZE_H
