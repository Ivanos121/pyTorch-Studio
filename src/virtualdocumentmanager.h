// virtualdocumentmanager.h
#ifndef VIRTUALDOCUMENTMANAGER_H
#define VIRTUALDOCUMENTMANAGER_H

// =========================================================================
// VirtualDocumentManager — «склейка» кодовых ячеек блокнота в единый .py
// и карта смещений (Source Map) между виртуальными и локальными строками.
//
// Зачем нужно:
//   pylsp (jedi/pyflakes) и статический анализ (ast) работают с ФАЙЛОМ, а не
//   с набором фрагментов. Чтобы в нижней ячейке понимались импорты и
//   переменные из верхних, все Code-ячейки склеиваются в один виртуальный
//   скрипт с маркерами '# %% [cell_id: uuid]'.
//
// Обратный маппинг:
//   pylsp возвращает диагностику со строкой ВИРТУАЛЬНОГО файла. SourceMap
//   пересчитывает её в (cellId, localLine) — и подсветка рисуется только в
//   нужном CellWidget.
//
// Дополнительно строится «overlay» для отдельной ячейки: замороженный
// контекст предыдущих ячеек + код самой ячейки. Он нужен, чтобы отдавать в
// pylsp по одному файлу на ячейку (изоляция диагностик и hover по ячейкам).
// =========================================================================

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

struct CellRange {
    int     cellIndex      = -1;   // позиция ячейки в NotebookDocument
    QString cellId;                // стабильный id ячейки
    int     virtualStartLine = 0;  // 0-based: первая строка кода ячейки в .py
    int     virtualEndLine   = -1; // 0-based: последняя строка кода (-1 = пусто)
    int     markerLine       = -1; // 0-based: строка маркера '# %% [cell_id: ...]'
    int     lineCount        = 0;  // сколько строк занимает код ячейки

    bool isEmpty() const { return lineCount == 0; }
};

// Результат обратного маппинга: к какой ячейке и строке относится
// виртуальная строка.
struct VirtualLocation {
    bool    valid        = false;
    int     cellIndex    = -1;
    QString cellId;
    int     localLine    = -1;   // 0-based строка внутри ячейки
    bool    onMarker     = false; // виртуальная строка — это '# %% [cell_id: ...]'
};

class NotebookDocument;

class VirtualDocumentManager
{
public:
    VirtualDocumentManager() = default;

    // --- Склейка виртуального .py ----------------------------------------
    // Полная пересборка из документа (загрузка/большие структурные правки).
    void rebuild(const NotebookDocument &document);

    // Инкрементальное обновление: меняется диапазон строк одной ячейки,
    // остальные диапазоны сдвигаются. Возвращает дельту строк (>0 — текст
    // вырос, <0 — сократился). Маркеры ячеек ниже тоже перестраиваются.
    int updateCell(int cellIndex, const QString &newSource);

    // Обновление по cellId (удобно для сигналов CellWidget).
    int updateCellById(const QString &cellId, const QString &newSource);

    void clear();

    // --- Чтение результата ------------------------------------------------
    const QString &virtualText() const { return m_virtualText; }
    QStringList virtualLines() const;
    int totalLineCount() const { return m_totalLines; }
    const QVector<CellRange> &ranges() const { return m_ranges; }

    // --- Прямой маппинг: (ячейка, строка) → виртуальная строка ------------
    int virtualLineFor(int cellIndex, int localLine) const;
    int virtualLineForCellId(const QString &cellId, int localLine) const;

    // --- Обратный маппинг: виртуальная строка → (ячейка, строка) ----------
    VirtualLocation mapVirtualLine(int virtualLine) const;

    // --- Overlay для LSP (файл на одну ячейку) ----------------------------
    // Замороженный контекст: код всех Code-ячеек ВЫШЕ заданной, без маркеров.
    // Возвращает смещение в строках, чтобы пересчитать диагностику обратно.
    struct CellOverlay {
        QString text;
        int     contextLineCount = 0;  // localLine = diagLine - contextLineCount
        int     cellIndex        = -1;
        QString cellId;
        bool    valid            = false;
    };
    CellOverlay buildCellOverlay(int cellIndex) const;
    CellOverlay buildCellOverlayById(const QString &cellId) const;

    // Маркер ячейки в виртуальном файле.
    static QString markerFor(const QString &cellId);

private:
    // Сборка виртуального текста из снимков исходников (m_sourceSnapshot).
    void rebuildVirtualText();

    // Пересчёт общих счётчиков по m_ranges.
    void recount();

    QVector<CellRange>  m_ranges;
    QString             m_virtualText;
    int                 m_totalLines = 0;
    QHash<QString, int> m_idToIndex;
    // Снимок «чистого» текста ячеек (без финального '\n') — чтобы пересборка
    // виртуального файла не требовала доступа к NotebookDocument.
    QHash<QString, QString> m_sourceSnapshot;
};

#endif // VIRTUALDOCUMENTMANAGER_H
