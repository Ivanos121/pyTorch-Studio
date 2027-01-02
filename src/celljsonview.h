// celljsonview.h
#ifndef CELLJSONVIEW_H
#define CELLJSONVIEW_H

// =========================================================================
// Режим просмотра «Json» в карточке ячейки.
//
// Требование заказчика: содержимое ячейки в этом режиме должно полностью
// совпадать с разметкой JSON, как она лежит в .ipynb (см. Kate-скриншот):
// скобки, отступы, элементы "source": [ "...\n", ... ] — как есть.
//
// Здесь только ЧИСТЫЕ функции: ни виджетов, ни модели. Их вызывают
// CellWidget (показать вид) и тест (celljsonview_test).
//
//   render()        — NotebookCell → текст JSON-объекта ячейки;
//   parseEdited()   — обратный разбор при правке (только source/metadata/
//                     outputs/execution_count; cell_type менять нельзя).
// =========================================================================

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QJsonValue>

#include "notebookdocument.h"

namespace CellJsonView {

// Текст Json-вида ячейки. cellObj — объект ровно в том виде, в каком он
// пишется в .ipynb (NotebookDocument::cellToJson), поэтому вид и файл
// не расходятся. Отступ — 1 пробел, как в файлах nbformat.
QString render(const QJsonObject &cellObj);

// Результат разбора правки.
struct ParsedEdit {
    bool ok = false;
    QString error;          // текст для баннера при ошибке
    QString source;         // склеенный source (строки массива → текст)
    QJsonObject metadata;
    QJsonArray outputs;
    QJsonValue executionCount;
    bool hasMetadata = false;
    bool hasOutputs = false;
    bool hasExecutionCount = false;
    QString cellType;       // для проверки «тип не меняли»
};

// Разбор отредактированного JSON. expectedCellType — значение cell_type,
// которое было у ячейки; менять его в режиме просмотра нельзя.
ParsedEdit parseEdited(const QString &text, const QString &expectedCellType);

// Склейка "source" (строка или массив строк) в единый текст: ровно то же,
// что делает nbformat при чтении.
QString joinSourceValue(const QJsonValue &value);

// Сколько пробелов на уровень в виде Json. Совпадает с .ipynb/nbformat и с
// тем, как файл показывает Kate: 2.
constexpr int kJsonIndentWidth = 2;

} // namespace CellJsonView

#endif // CELLJSONVIEW_H
