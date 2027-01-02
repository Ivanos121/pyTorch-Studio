// celllinemap.h
#ifndef CELLLINEMAP_H
#define CELLLINEMAP_H

// =========================================================================
// Чистые функции обратного маппинга диагностик блокнота.
//
// Вынесены из NotebookLspBridge отдельным заголовком специально, чтобы:
//   1) их можно было тестировать без Neuro_programm/нейропрограммы (мост
//      включает neuro_programm.h ради friend-доступа к LSP-транспорту,
//      а эти функции зависимостей не имеют вовсе);
//   2) логику «overlayLine → localLine внутри ячейки» можно использовать
//      где угодно (NotebookExecutor для pytest тоже её переиспользует).
//
// Правило:
//   overlayLine <  contextLineCount → это код вышестоящих ячеек, НЕ наша
//                                     строка (диагностику отбрасываем);
//   overlayLine >= contextLineCount → localLine = overlayLine - context.
// =========================================================================

namespace CellLineMap {

// Возвращает true, если overlay-строка относится к самой ячейке.
// При true и localLine != nullptr записывает 0-based строку внутри ячейки.
inline bool overlayLineToLocal(int overlayLine, int contextLineCount, int *localLine)
{
    if (overlayLine < 0)
        return false;
    if (contextLineCount < 0)
        contextLineCount = 0;
    if (overlayLine < contextLineCount)
        return false;
    if (localLine)
        *localLine = overlayLine - contextLineCount;
    return true;
}

} // namespace CellLineMap

#endif // CELLLINEMAP_H
