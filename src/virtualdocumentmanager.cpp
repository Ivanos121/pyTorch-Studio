// virtualdocumentmanager.cpp
#include "virtualdocumentmanager.h"

#include "notebookdocument.h"

#include <QDebug>

// ---------------------------------------------------------------------------
// Вспомогательные функции
// ---------------------------------------------------------------------------
namespace {

// Число строк, которые занимает текст. Пустая строка — 0 строк.
// "a\nb" → 2, "a\n" → 1 (трейлинг-повтор не считается отдельной строкой,
// как в QTextDocument::blockCount() без пустого последнего блока).
int lineCountOf(const QString &text)
{
    if (text.isEmpty())
        return 0;
    int count = 1;
    for (int i = 0; i < text.size(); ++i)
        if (text.at(i) == QLatin1Char('\n'))
            ++count;
    // Финальный '\n' не создаёт ещё одну содержательную строку.
    if (text.endsWith(QLatin1Char('\n')))
        --count;
    return qMax(0, count);
}

// Убираем финальный '\n', чтобы при склейке не копились пустые строки.
QString stripTrailingNewline(QString text)
{
    while (text.endsWith(QLatin1Char('\n')))
        text.chop(1);
    return text;
}

} // namespace

QString VirtualDocumentManager::markerFor(const QString &cellId)
{
    return QStringLiteral("# %% [cell_id: %1]").arg(cellId);
}

// ---------------------------------------------------------------------------
// Пересборка
// ---------------------------------------------------------------------------
void VirtualDocumentManager::clear()
{
    m_ranges.clear();
    m_idToIndex.clear();
    m_sourceSnapshot.clear();
    m_virtualText.clear();
    m_totalLines = 0;
}

void VirtualDocumentManager::rebuild(const NotebookDocument &document)
{
    m_ranges.clear();
    m_idToIndex.clear();
    m_sourceSnapshot.clear();
    m_ranges.reserve(document.cellCount());

    int lineCursor = 0;
    for (int i = 0; i < document.cellCount(); ++i) {
        CellRange range;
        range.cellIndex = i;
        range.cellId = document.cell(i).cellId;

        if (document.cell(i).isCode()) {
            range.markerLine = lineCursor;              // '# %% [cell_id: ...]'
            range.virtualStartLine = lineCursor + 1;    // код начинается после маркера
            range.lineCount = lineCountOf(document.cell(i).source);
            range.virtualEndLine = range.lineCount > 0
                                       ? range.virtualStartLine + range.lineCount - 1
                                       : range.virtualStartLine - 1;  // пустая ячейка
            lineCursor = range.virtualStartLine + range.lineCount;
            m_sourceSnapshot.insert(range.cellId, stripTrailingNewline(document.cell(i).source));
        } else {
            // Markdown/raw в виртуальный .py не попадают — диапазон пустой.
            range.markerLine = -1;
            range.virtualStartLine = lineCursor;
            range.virtualEndLine = lineCursor - 1;
            range.lineCount = 0;
        }

        m_idToIndex.insert(range.cellId, m_ranges.size());
        m_ranges.append(range);
    }

    m_totalLines = lineCursor;
    rebuildVirtualText();
}

// Пересборка виртуального текста из снимков исходников ячеек (m_sourceSnapshot).
void VirtualDocumentManager::rebuildVirtualText()
{
    QStringList lines;
    lines.reserve(m_totalLines);

    for (const CellRange &range : std::as_const(m_ranges)) {
        if (range.markerLine < 0)
            continue;   // не кодовая ячейка

        lines.append(markerFor(range.cellId));

        const QString source = m_sourceSnapshot.value(range.cellId);
        if (!source.isEmpty()) {
            // Разбиваем на строки ровно так, как в QTextDocument: без
            // завершающей пустой строки.
            const QStringList srcLines = source.split(QLatin1Char('\n'));
            for (const QString &line : srcLines)
                lines.append(line);
        }
    }

    m_virtualText = lines.join(QLatin1Char('\n'));
    m_totalLines = lines.size();
}

void VirtualDocumentManager::recount()
{
    int total = 0;
    for (const CellRange &range : std::as_const(m_ranges)) {
        if (range.markerLine < 0)
            continue;
        total = qMax(total, range.virtualStartLine + range.lineCount);
    }
    m_totalLines = total;
}

// ---------------------------------------------------------------------------
// Инкрементальное обновление
// ---------------------------------------------------------------------------
int VirtualDocumentManager::updateCell(int cellIndex, const QString &newSource)
{
    if (cellIndex < 0 || cellIndex >= m_ranges.size())
        return 0;

    const QString stripped = stripTrailingNewline(newSource);
    const int oldLineCount = m_ranges.at(cellIndex).lineCount;
    const int newLineCount = lineCountOf(stripped);
    const int delta = newLineCount - oldLineCount;

    // Пересчитываем диапазон изменённой ячейки.
    CellRange &changed = m_ranges[cellIndex];
    changed.lineCount = newLineCount;
    changed.virtualEndLine = newLineCount > 0
                                 ? changed.virtualStartLine + newLineCount - 1
                                 : changed.virtualStartLine - 1;

    // Сдвигаем всё, что ниже.
    for (int i = cellIndex + 1; i < m_ranges.size(); ++i) {
        CellRange &r = m_ranges[i];
        if (r.markerLine >= 0) r.markerLine += delta;
        r.virtualStartLine += delta;
        if (r.virtualEndLine >= 0) r.virtualEndLine += delta;
    }

    m_sourceSnapshot.insert(changed.cellId, stripped);
    if (delta != 0)
        m_totalLines += delta;

    // Текст мог измениться без смены числа строк — пересобираем дешёво
    // (один join по снимкам; на динамических правках это оправданно: строк
    // в ноутбуке сотни, а не миллионы).
    rebuildVirtualText();
    return delta;
}

int VirtualDocumentManager::updateCellById(const QString &cellId, const QString &newSource)
{
    const auto it = m_idToIndex.constFind(cellId);
    if (it == m_idToIndex.constEnd())
        return 0;
    return updateCell(it.value(), newSource);
}

QStringList VirtualDocumentManager::virtualLines() const
{
    return m_virtualText.split(QLatin1Char('\n'));
}

// ---------------------------------------------------------------------------
// Маппинг
// ---------------------------------------------------------------------------
int VirtualDocumentManager::virtualLineFor(int cellIndex, int localLine) const
{
    if (cellIndex < 0 || cellIndex >= m_ranges.size())
        return -1;
    const CellRange &range = m_ranges.at(cellIndex);
    if (range.markerLine < 0)
        return -1;
    if (localLine < 0 || localLine >= range.lineCount)
        return -1;
    return range.virtualStartLine + localLine;
}

int VirtualDocumentManager::virtualLineForCellId(const QString &cellId, int localLine) const
{
    const auto it = m_idToIndex.constFind(cellId);
    if (it == m_idToIndex.constEnd())
        return -1;
    return virtualLineFor(it.value(), localLine);
}

VirtualLocation VirtualDocumentManager::mapVirtualLine(int virtualLine) const
{
    VirtualLocation loc;
    if (virtualLine < 0)
        return loc;

    for (const CellRange &range : m_ranges) {
        if (range.markerLine < 0)
            continue;

        if (virtualLine == range.markerLine) {
            loc.valid = true;
            loc.cellIndex = range.cellIndex;
            loc.cellId = range.cellId;
            loc.localLine = -1;
            loc.onMarker = true;
            return loc;
        }

        if (range.lineCount > 0
            && virtualLine >= range.virtualStartLine
            && virtualLine <= range.virtualEndLine) {
            loc.valid = true;
            loc.cellIndex = range.cellIndex;
            loc.cellId = range.cellId;
            loc.localLine = virtualLine - range.virtualStartLine;
            return loc;
        }
    }
    return loc;
}

// ---------------------------------------------------------------------------
// Overlay для отдельной ячейки
// ---------------------------------------------------------------------------
VirtualDocumentManager::CellOverlay
VirtualDocumentManager::buildCellOverlay(int cellIndex) const
{
    CellOverlay overlay;
    if (cellIndex < 0 || cellIndex >= m_ranges.size())
        return overlay;

    const CellRange &range = m_ranges.at(cellIndex);
    if (range.markerLine < 0)
        return overlay;              // markdown/yaml в LSP не отдаём

    // Замороженный контекст: все строки виртуального файла ДО кода этой ячейки.
    // Маркеры '# %% [cell_id: ...]' из контекста убираем, чтобы они не влияли
    // на нумерацию и не сбивали парсер Python (хотя это валидные комментарии,
    // оставлять их вредно — даёт ложные «ячейки» в диагностике jedi).
    QStringList ctxLines;
    const QStringList allLines = virtualLines();
    for (int i = 0; i < range.virtualStartLine && i < allLines.size(); ++i) {
        const QString line = allLines.at(i);
        if (line.startsWith(QLatin1String("# %%")))
            continue;                // пропускаем маркеры, строки не тратятся
        ctxLines.append(line);
    }

    overlay.contextLineCount = ctxLines.size();
    overlay.cellIndex = cellIndex;
    overlay.cellId = range.cellId;
    overlay.valid = true;

    QString text;
    text.reserve(overlay.contextLineCount * 40 + 256);
    for (const QString &line : std::as_const(ctxLines)) {
        text += line;
        text += QLatin1Char('\n');
    }
    // Сам код ячейки: берём строки виртуального файла в её диапазоне.
    for (int i = range.virtualStartLine; i <= range.virtualEndLine && i < allLines.size(); ++i) {
        text += allLines.at(i);
        if (i < range.virtualEndLine)
            text += QLatin1Char('\n');
    }

    overlay.text = text;
    return overlay;
}

VirtualDocumentManager::CellOverlay
VirtualDocumentManager::buildCellOverlayById(const QString &cellId) const
{
    const auto it = m_idToIndex.constFind(cellId);
    if (it == m_idToIndex.constEnd())
        return CellOverlay{};
    return buildCellOverlay(it.value());
}
