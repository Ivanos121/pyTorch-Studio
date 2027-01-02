// notebookdocument.h
#ifndef NOTEBOOKDOCUMENT_H
#define NOTEBOOKDOCUMENT_H

// =========================================================================
// NotebookDocument — модель Jupyter Notebook (формат v4) без привязки к UI.
//
// Задачи класса:
//   1. Загрузка .ipynb из QJsonDocument (nbformat 4.x) с сохранением ВСЕГО,
//      что мы не понимаем (metadata, outputs, произвольные поля ячеек), чтобы
//      запись обратно не теряла данные.
//   2. Сериализация обратно в .ipynb с минимизацией git-diff: массив source
//      разбивается по строкам так же, как это делает jupyter/nbformat
//      (каждая строка, кроме последней, оканчивается '\n').
//   3. Стабильные идентификаторы ячеек (id / metadata.id / собственный uuid).
//
// Класс НЕ создаёт виджетов и не знает про pylsp — это чистые данные.
// =========================================================================

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

class QJsonDocument;

// Тип ячейки в файле .ipynb: ровно два, как в nbformat.
//   Code      — «Код»: исполняется в ядре, участвует в виртуальном .py;
//   Markdown  — «Текст»: заметки, рендерится в карточке.
//
// «Json» — это НЕ тип, а РЕЖИМ ПРОСМОТРА карточки (см. CellWidget):
// в нём показывается объект ячейки ровно так, как он лежит в .ipynb,
// с подсветкой JSON и без переформатирования исходника. Переключение
// режима в файл ничего не пишет.
enum class CellType {
    Code,
    Markdown,
};

QString cellTypeToString(CellType type);
CellType cellTypeFromString(const QString &type);

struct NotebookCell {
    QString     cellId;                    // стабильный id (uuid, 36 символов)
    CellType    type = CellType::Code;
    QString     source;                    // полный текст (склеенный из массива)
    QJsonValue  executionCount;            // QJsonValue: null или число
    QJsonArray  outputs;                   // как пришло из файла (round-trip)
    QJsonObject metadata;                  // как пришло из файла
    QJsonValue  attachments;               // есть у markdown-ячеек v4.1+
    QString     rawCellType;               // исходный cell_type ("raw", "heading"...)

    bool isCode() const     { return type == CellType::Code; }
    bool isMarkdown() const { return type == CellType::Markdown; }
};

class NotebookDocument
{
public:
    enum class LoadStatus {
        Ok,
        FileNotFound,
        CannotRead,
        InvalidJson,
        NotNotebook,
        UnsupportedVersion,   // nbformat < 4
    };

    NotebookDocument() = default;

    // --- Загрузка / сохранение -------------------------------------------
    // Разбор готового JSON-документа. При ошибке возвращает статус, причина
    // остаётся в lastError().
    LoadStatus loadFromJson(const QByteArray &json, const QString &sourcePath = QString());
    LoadStatus loadFromFile(const QString &path);

    // Запись в файл атомарно (QTemporaryFile + rename) — чтобы обрыв не оставил
    // полуразобранный блокнот.
    bool saveToFile(const QString &path);

    // JSON-представление (для тестов и для сохранения «в никуда»).
    QByteArray toJson(bool indented = true) const;
    // Объект ОДНОЙ ячейки в том виде, в каком он ложится в .ipynb.
    // Его же печатает режим просмотра «Json» в карточке (celljsonview.h),
    // поэтому запись в файл и то, что видит пользователь, не расходятся.
    // Основа — СЫРОЙ объект, прочитанный из файла: незнакомые поля, порядок
    // и содержимое сохраняются, а накладываются только реальные правки.
    QJsonObject cellToJson(int index) const;

    // Объект ячейки ровно таким, каким он пришёл из файла (без наложенных
    // правок). Для новой ячейки — пустой QJsonObject.
    QJsonObject rawCellToJson(int index) const;

    // «Ячейку не трогали»: тип, source, metadata, outputs, execution_count,
    // attachments совпадают с тем, что пришло из файла. Используется при
    // записи — неизменённую ячейку пишем дословным срезом, — и в тестах.
    bool isCellUnchanged(int index) const;

    // --- Доступ к ячейкам ------------------------------------------------
    int  cellCount() const { return m_cells.size(); }
    const NotebookCell &cell(int index) const { return m_cells.at(index); }
    NotebookCell       &cell(int index)       { return m_cells[index]; }
    const QVector<NotebookCell> &cells() const { return m_cells; }

    int indexOfCellId(const QString &cellId) const;

    // --- Мутации модели (без QUndoStack — откаты делает вызывающий) -------
    // Вставка копии-заготовки новой ячейки в позицию index (0..size).
    int insertCell(int index, CellType type = CellType::Code);
    bool removeCell(int index);
    // Перемещение ячейки from → to; возвращает фактический новый индекс.
    int moveCell(int from, int to);

    // Замена текста ячейки (без рекурсии в сигналы — это чистые данные).
    bool setCellSource(int index, const QString &source);
    bool setCellSourceById(const QString &cellId, const QString &source);

    // --- Пути / состояние ------------------------------------------------
    QString filePath() const { return m_filePath; }
    void    setFilePath(const QString &path) { m_filePath = path; }
    QString fileName() const;

    bool isModified() const { return m_modified; }
    void setModified(bool modified) { m_modified = modified; }

    QString lastError() const { return m_lastError; }

    // --- Вспомогательное --------------------------------------------------
    // Склейка массивных source (или строки) в единый текст.
    static QString joinSource(const QJsonValue &source);
    // Разбивка текста на массив строк «как nbformat», чтобы git-diff был
    // построчным: последняя строка без '\n', остальные — с '\n'.
    static QJsonArray splitSource(const QString &text);

    // --- Дословный срез ячейки из файла --------------------------------
    // Текст объекта ячейки ровно в том виде, в каком он лежит в .ipynb:
    // те же пробелы, порядок ключей, кавычки. Пустая строка — среза нет
    // (ячейка добавлена в сессии или файл собран программно); тогда вид
    // Json печатает объект из rawCellToJson/cellToJson.
    //
    // Нужно виду «Json» в карточке: заказчик требует точь-в-точь файл,
    // а QJsonObject порядок ключей не сохраняет.
    QString rawCellSlice(int index) const;
    bool    hasRawCellSlice(int index) const;
    static QString rawCellSliceFor(const QByteArray &json, int index);

    // Новый стабильный id ячейки (uuid без фигурных скобок).
    static QString generateCellId();
    // Нормализация id: только [A-Za-z0-9_-], остальное заменяется на '-'.
    static QString sanitizeCellId(const QString &raw);

    // Версия формата: сохраняем ту, что прочитали (по умолчанию 4/5).
    int nbformat() const { return m_nbformat; }
    int nbformatMinor() const { return m_nbformatMinor; }

private:
    LoadStatus fail(LoadStatus status, const QString &message);

    // Шаг отступа для пересобранных ячеек: 2 пробела на уровень (как .ipynb
    // в Jupyter и как вид «Json» в карточке — CellJsonView::kJsonIndentWidth).
    int indentStep() const;
    // Отступ элементов массива "cells" в исходном файле (обычно 2). Для
    // блокнота, набранного в сессии, — стандартный для nbformat.
    int cellIndentWidth() const;
    // Отступ ключа "cells" в исходном файле.
    int rootIndentWidth() const;
    // Все ячейки неизменны — можно отдать исходный буфер дословно, сохранив
    // форматирование корня (однострочные файлы тоже).
    bool fileFormattingPreserved() const;
    // Отступ перед '{' ячейки в исходном файле (0, если среза нет).
    int lineIndentBeforeCell(int index) const;
    // Печать значения с заданным шагом отступа: QJsonDocument не даёт
    // настроить отступ, а для diff нужен ровно файловый.
    static QByteArray formatJson(const QJsonValue &value, int indentWidth,
                                 int nestedStep);
    // Компактный JSON всего блокнота (для отладки и тестов).
    QByteArray compactJson() const;

    QVector<NotebookCell> m_cells;
    QJsonObject m_metadata;
    QString     m_filePath;
    QString     m_lastError;
    int         m_nbformat = 4;
    int         m_nbformatMinor = 5;
    bool        m_modified = false;

    // Ячейки «как прочитаны» — снимок объекта из файла. При записи берём
    // его и накладываем только изменённые поля, поэтому неизвестные ключи,
    // порядок содержимого и экзотические значения не теряются.
    QVector<QJsonObject> m_rawCells;

    // Срезы «дословно»: индексы [begin, end) в буфере файла для каждого
    // элемента массива "cells" — параллельно m_cells (и m_rawCells).
    // Пустая пара — среза нет.
    QVector<QPair<int, int>> m_rawCellSpans;
    QByteArray               m_rawJson;   // исходный буфер (для rawCellSlice)
};

#endif // NOTEBOOKDOCUMENT_H
