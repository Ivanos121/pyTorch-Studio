// notebookdocument.cpp
#include "notebookdocument.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

// ---------------------------------------------------------------------------
// Вспомогательные функции для CellType
// ---------------------------------------------------------------------------
QString cellTypeToString(CellType type)
{
    switch (type) {
    case CellType::Code:     return QStringLiteral("code");
    case CellType::Markdown: return QStringLiteral("markdown");

    }
    return QStringLiteral("code");
}

CellType cellTypeFromString(const QString &type)
{
    const QString t = type.trimmed().toLower();
    if (t == QLatin1String("markdown") || t == QLatin1String("heading"))
        return CellType::Markdown;
    // "json"/"yaml" — маркеры прежних версий проекта (тип «ячейка-конфиг»).
    // Теперь Json — только режим просмотра, поэтому в модели это обычный код.
    if (t == QLatin1String("json") || t == QLatin1String("yaml"))
        return CellType::Code;
    return CellType::Code;
}

// ---------------------------------------------------------------------------
// Статические утилиты
// ---------------------------------------------------------------------------
QString NotebookDocument::joinSource(const QJsonValue &source)
{
    // Стандарт Jupyter: source — либо строка, либо массив строк, которые
    // склеиваются БЕЗ разделителя (переводы строк уже внутри элементов).
    if (source.isString())
        return source.toString();
    if (source.isArray()) {
        QString result;
        const QJsonArray arr = source.toArray();
        result.reserve(arr.size() * 40);
        for (const QJsonValue &v : arr)
            result += v.toString();
        return result;
    }
    return QString();
}

QJsonArray NotebookDocument::splitSource(const QString &text)
{
    // Разбиваем так же, как nbformat: линии до последней оканчиваются '\n'.
    // Это минимизирует git-diff (одна логическая строка кода = один элемент).
    //
    // Особый случай (встречается в файлах, созданных вручную): текст сам
    // заканчивается '\n'. Тогда финальный '\n' должен быть отдельным элементом
    // массива, а не «приклеенным» к последней строке — иначе Jupyter и наш
    // собственный joinSource() трактуют файл неодинаково.
    QJsonArray arr;
    if (text.isEmpty())
        return arr;

    int start = 0;
    const int len = text.size();
    for (int i = 0; i < len; ++i) {
        if (text.at(i) == QLatin1Char('\n')) {
            arr.append(text.mid(start, i - start + 1));   // вместе с '\n'
            start = i + 1;
        }
    }
    if (start < len)
        arr.append(text.mid(start));                      // последняя — без '\n'
    return arr;
}

QString NotebookDocument::generateCellId()
{
    // QUuid по умолчанию пишет id в фигурных скобках — Jupyter их не любит.
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString NotebookDocument::sanitizeCellId(const QString &raw)
{
    // Схема Jupyter: id = 1-64 символа [a-zA-Z0-9_-].
    static const QRegularExpression invalidChars(QStringLiteral("[^A-Za-z0-9_-]"));
    QString id = raw.trimmed();
    id.replace(invalidChars, QStringLiteral("-"));
    if (id.size() > 64)
        id = id.left(64);
    if (id.isEmpty())
        id = generateCellId();
    return id;
}

// ---------------------------------------------------------------------------
// Загрузка
// ---------------------------------------------------------------------------
NotebookDocument::LoadStatus NotebookDocument::fail(LoadStatus status, const QString &message)
{
    m_lastError = message;
    m_cells.clear();
    m_rawCells.clear();
    m_rawCellSpans.clear();
    m_rawJson.clear();
    m_metadata = QJsonObject();
    return status;
}

// ---------------------------------------------------------------------------
// Срезы «как в файле»
//
// QJsonDocument не сообщает смещения объектов и не сохраняет порядок ключей,
// поэтому для вида «Json» исходный текст ячеек находим сами: идём по байтам,
// отслеживаем глубину фигурных скобок (пропуская содержимое строк) и
// запоминаем границы каждого объекта, лежащего непосредственно в массиве
// верхнего уровня "cells".
//
// Разбор терпимый: любой шум в файле → срезов просто нет, вид Json откатится
// к печати объекта (поведение до этой правки).
// ---------------------------------------------------------------------------
namespace {

constexpr char kNoSlice = 0;

// Найти значение "cells" верхнего уровня: массив и его содержимое.
// Возвращает true, если массив найден и границы его содержимого записаны в
// open/close. Ошибки разбора не считаются фатальными.
bool findCellsArray(const QByteArray &s, int &contentBegin, int &contentEnd)
{
    const int n = s.size();
    int i = 0;

    // Пропускаем строку: i указывает на открывающую кавычку.
    auto skipString = [&s, n, &i]() {
        ++i;                                    // "
        while (i < n) {
            const char c = s.at(i);
            if (c == '\\') { i += 2; continue; } // \" \\ \uXXXX — пара байт
            ++i;
            if (c == '"')
                return true;
        }
        return false;
    };

    int depth = 0;                              // глубина объектов/массивов
    bool inCells = false;                       // мы внутри массива cells
    int cellsDepth = -1;

    while (i < n) {
        const char c = s.at(i);
        if (c == '"') {
            // Ключ: depth == 1 (внутри корневого объекта) и сразу после него ':'.
            const int keyStart = i;
            if (!skipString())
                return false;
            if (depth == 1 && !inCells) {
                int j = i;
                while (j < n && (s.at(j) == ' ' || s.at(j) == '\t' || s.at(j) == '\r' || s.at(j) == '\n'))
                    ++j;
                if (j < n && s.at(j) == ':') {
                    const QByteArray key = s.mid(keyStart + 1, i - keyStart - 2);
                    if (key == "cells") {
                        j++;
                        while (j < n && (s.at(j) == ' ' || s.at(j) == '\t' || s.at(j) == '\r' || s.at(j) == '\n'))
                            ++j;
                        if (j >= n || s.at(j) != '[')
                            return false;
                        contentBegin = j + 1;
                        cellsDepth = depth;     // массив лежит на том же уровне
                        inCells = true;
                        i = j + 1;
                        ++depth;                // вошли в массив
                        continue;
                    }
                }
            }
            continue;
        }
        if (c == '[' || c == '{') {
            ++depth;
            ++i;
            continue;
        }
        if (c == ']' || c == '}') {
            --depth;
            if (inCells && depth == cellsDepth) {   // закрылся массив cells
                contentEnd = i;
                return true;
            }
            ++i;
            continue;
        }
        ++i;
    }
    return false;
}

} // namespace

// Статический вариант: берём список ячеек из уже разобранного буфера.
// Публичный — чтобы тест мог проверить срез без модели.
namespace {

QPair<int, int> rawCellSpanAt(const QByteArray &json, int index)
{
    if (index < 0)
        return {0, 0};

    int begin = 0;
    int end = 0;
    if (!findCellsArray(json, begin, end))
        return {0, 0};

    // Второй проход: границы объектов на глубине массива cells.
    int depth = 1;                              // внутри массива cells
    int seen = 0;
    int objStart = -1;
    for (int i = begin; i < end; ++i) {
        const char c = json.at(i);
        if (c == '"') {                         // строка — пропускаем целиком
            ++i;
            while (i < end) {
                if (json.at(i) == '\\') { i += 2; continue; }
                if (json.at(i) == '"') break;
                ++i;
            }
            continue;
        }
        if (c == '{') {
            if (depth == 1 && objStart < 0)
                objStart = i;                   // начало элемента массива
            ++depth;
            continue;
        }
        if (c == '}') {
            --depth;
            if (depth == 1 && objStart >= 0) {
                if (seen == index)
                    return {objStart, i + 1};
                ++seen;
                objStart = -1;
            }
            continue;
        }
        if (c == '[')
            ++depth;
        else if (c == ']')
            --depth;
    }
    return {0, 0};
}

} // namespace

QString NotebookDocument::rawCellSliceFor(const QByteArray &json, int index)
{
    const QPair<int, int> span = rawCellSpanAt(json, index);
    if (span.second <= span.first)
        return QString();
    return QString::fromUtf8(json.mid(span.first, span.second - span.first));
}

bool NotebookDocument::hasRawCellSlice(int index) const
{
    return index >= 0 && index < m_rawCellSpans.size()
           && m_rawCellSpans.at(index).second > m_rawCellSpans.at(index).first;
}

QString NotebookDocument::rawCellSlice(int index) const
{
    if (!hasRawCellSlice(index))
        return QString();
    const QPair<int, int> span = m_rawCellSpans.at(index);
    return QString::fromUtf8(m_rawJson.mid(span.first, span.second - span.first));
}

NotebookDocument::LoadStatus NotebookDocument::loadFromFile(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return fail(LoadStatus::FileNotFound,
                    QStringLiteral("Файл не найден: %1").arg(path));
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(LoadStatus::CannotRead,
                    QStringLiteral("Не удалось открыть %1: %2").arg(path, file.errorString()));
    }
    const QByteArray raw = file.readAll();
    file.close();

    const LoadStatus status = loadFromJson(raw, path);
    if (status == LoadStatus::Ok) {
        m_filePath = path;
        m_modified = false;
    }
    return status;
}

NotebookDocument::LoadStatus NotebookDocument::loadFromJson(const QByteArray &json,
                                                            const QString &sourcePath)
{
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return fail(LoadStatus::InvalidJson,
                    QStringLiteral("%1 (смещение %2)")
                        .arg(parseError.errorString())
                        .arg(parseError.offset));
    }
    if (!doc.isObject())
        return fail(LoadStatus::NotNotebook, QStringLiteral("Корень JSON — не объект"));

    const QJsonObject root = doc.object();
    if (!root.contains(QStringLiteral("cells")) && !root.contains(QStringLiteral("worksheets")))
        return fail(LoadStatus::NotNotebook, QStringLiteral("Нет поля 'cells' — это не .ipynb"));

    const int nbformat = root.value(QStringLiteral("nbformat")).toInt(0);
    if (nbformat < 4) {
        return fail(LoadStatus::UnsupportedVersion,
                    QStringLiteral("Поддерживается только nbformat 4, найден %1").arg(nbformat));
    }

    m_cells.clear();
    m_rawCells.clear();
    m_rawCellSpans.clear();
    m_lastError.clear();
    m_rawJson = json;
    m_nbformat = nbformat;
    m_nbformatMinor = root.value(QStringLiteral("nbformat_minor")).toInt(5);
    m_metadata = root.value(QStringLiteral("metadata")).toObject();
    m_filePath = sourcePath;

    const QJsonArray cells = root.value(QStringLiteral("cells")).toArray();
    m_cells.reserve(cells.size());
    m_rawCells.reserve(cells.size());

    // Индекс элемента массива, который сейчас читаем. Нужен, чтобы взять
    // дословный срез: у "мусорных" не-объектов среза нет, но индекс в
    // массиве увеличивается, поэтому счётчик ведём отдельно от ячеек.
    int arrayIndex = -1;
    for (const QJsonValue &value : cells) {
        ++arrayIndex;
        if (!value.isObject())
            continue;                       // мусор в массиве — пропускаем без падения
        const QJsonObject obj = value.toObject();

        NotebookCell cell;
        cell.rawCellType = obj.value(QStringLiteral("cell_type")).toString();
        cell.type = cellTypeFromString(cell.rawCellType);

        // Маркер kind = "json"/"yaml" — наследие версий, где Json был типом
        // ячейки. Теперь это обычная ячейка; маркер снимем при сохранении
        // (см. cellToJson), чтобы файл оставался чистым.
        cell.metadata = obj.value(QStringLiteral("metadata")).toObject();

        cell.source = joinSource(obj.value(QStringLiteral("source")));
        cell.executionCount = obj.contains(QStringLiteral("execution_count"))
                                  ? obj.value(QStringLiteral("execution_count"))
                                  : QJsonValue(QJsonValue::Null);
        cell.outputs = obj.value(QStringLiteral("outputs")).toArray();
        if (obj.contains(QStringLiteral("attachments")))
            cell.attachments = obj.value(QStringLiteral("attachments"));

        // id: сначала поле "id" (v4.5+), затем metadata.id, иначе генерируем.
        QString id = obj.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            id = cell.metadata.value(QStringLiteral("id")).toString();
        cell.cellId = sanitizeCellId(id);

        // Снимок «как в файле»: при записи он станет основой объекта, а
        // правки наложатся сверху (см. cellToJson). Так незнакомые поля и
        // экзотические значения переживут round-trip без потерь.
        m_cells.append(cell);
        m_rawCells.append(obj);

        // Дословный срез объекта в исходном буфере: [begin, end).
        m_rawCellSpans.append(rawCellSpanAt(json, arrayIndex));
    }

    m_modified = false;
    return LoadStatus::Ok;
}

// ---------------------------------------------------------------------------
// Сериализация
// ---------------------------------------------------------------------------
QJsonObject NotebookDocument::rawCellToJson(int index) const
{
    if (index < 0 || index >= m_rawCells.size())
        return QJsonObject();
    return m_rawCells.at(index);
}

QJsonObject NotebookDocument::cellToJson(int index) const
{
    const NotebookCell &cell = m_cells.at(index);

    // Основа — объект, прочитанный из файла: незнакомые поля и их значения
    // остаются, накладываем только то, что реально поменялось в модели.
    QJsonObject obj = (index < m_rawCells.size()) ? m_rawCells.at(index)
                                                  : QJsonObject();

    obj.insert(QStringLiteral("cell_type"), cellTypeToString(cell.type));
    // id пишем, если он был в файле или лежит в metadata. У блокнотов
    // nbformat < 4.5 его нет, и для НЕТРОНУТОЙ ячейки мы не добавляем строку
    // зря (файл пишется дословным срезом). Но как только ячейку изменили,
    // пересборка идёт с id — стабильность id нужна сессии и LSP.
    const bool hadId = obj.contains(QStringLiteral("id"))
                       || cell.metadata.contains(QStringLiteral("id"));
    if (hadId || !isCellUnchanged(index))
        obj.insert(QStringLiteral("id"), cell.cellId);
    else
        obj.remove(QStringLiteral("id"));

    QJsonObject metadata = cell.metadata;
    // Маркер kind = "json"/"yaml" (из версий, где Json был типом ячейки)
    // при сохранении снимается: в файле остаются только настоящие типы.
    {
        QJsonObject kindMeta = metadata.value(QStringLiteral("pytorch_studio")).toObject();
        const QString kind = kindMeta.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("json") || kind == QLatin1String("yaml")) {
            kindMeta.remove(QStringLiteral("kind"));
            if (kindMeta.isEmpty())
                metadata.remove(QStringLiteral("pytorch_studio"));
            else
                metadata.insert(QStringLiteral("pytorch_studio"), kindMeta);
        }
    }
    obj.insert(QStringLiteral("metadata"), metadata);

    if (cell.isCode()) {
        obj.insert(QStringLiteral("execution_count"), cell.executionCount);
        obj.insert(QStringLiteral("outputs"), cell.outputs);
    } else {
        // У markdown-ячейки этих полей в nbformat нет — не тащим их из
        // сырого объекта, если раньше она была кодом.
        obj.remove(QStringLiteral("execution_count"));
        obj.remove(QStringLiteral("outputs"));
    }
    // attachments есть только у markdown v4.1+, и только если он был в исходнике.
    // QJsonValue по умолчанию — тип Null, поэтому проверяем isObject()/isArray().
    if (cell.type == CellType::Markdown
        && (cell.attachments.isObject() || cell.attachments.isArray())) {
        obj.insert(QStringLiteral("attachments"), cell.attachments);
    }

    // source — массив строк как в файле; пересобираем только он (текст ячейки
    // хранится строкой, а nbformat режет её по строкам).
    obj.insert(QStringLiteral("source"), splitSource(cell.source));
    return obj;
}

bool NotebookDocument::isCellUnchanged(int index) const
{
    if (index < 0 || index >= m_cells.size() || index >= m_rawCells.size())
        return false;
    // Срез — единственное, что делает запись дословной. Нет среза (ячейка
    // добавлена в сессии или набрана вручную) — пересборка.
    if (!hasRawCellSlice(index))
        return false;

    const NotebookCell &cell = m_cells.at(index);
    const QJsonObject &raw = m_rawCells.at(index);

    // Тип: сравниваем по строке файла, чтобы "heading" (nbformat 3-стиль)
    // не считался изменением, пока пользователь правда не сменил тип.
    const QString rawType = raw.value(QStringLiteral("cell_type")).toString();
    if (cellTypeToString(cell.type) != rawType
        && !(cell.type == CellType::Markdown && rawType == QLatin1String("heading")))
        return false;

    // id: у файлов nbformat < 4.5 поля "id" нет вовсе — тогда id живёт в
    // metadata, и сверка по metadata покроет его.
    if (raw.contains(QStringLiteral("id"))
        && raw.value(QStringLiteral("id")).toString() != cell.cellId)
        return false;
    // Сгенерированный id (файл без "id" и без metadata.id) в файл НЕ пишем:
    // иначе «открыл → сохранил» добавлял бы по строке на каждую ячейку.
    // id нужен только внутри сессии — он переживёт её в m_cells.

    if (joinSource(raw.value(QStringLiteral("source"))) != cell.source)
        return false;
    if (raw.value(QStringLiteral("metadata")).toObject() != cell.metadata)
        return false;

    // Устаревший маркер kind = "json"/"yaml" (из версий, где Json был типом
    // ячейки) при сохранении снимается — значит ячейку надо пересобрать,
    // иначе дословный срез вернёт его в файл навсегда.
    {
        const QJsonObject kindMeta = cell.metadata
                                         .value(QStringLiteral("pytorch_studio"))
                                         .toObject();
        const QString kind = kindMeta.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("json") || kind == QLatin1String("yaml"))
            return false;
    }

    if (cell.isCode()) {
        // В файле поля может не быть вовсе (Undefined), а модель держит Null:
        // для nbformat это одно и то же «не исполнялась».
        const QJsonValue rawCount =
            raw.contains(QStringLiteral("execution_count"))
                ? raw.value(QStringLiteral("execution_count"))
                : QJsonValue(QJsonValue::Null);
        if (rawCount != cell.executionCount)
            return false;
        if (raw.value(QStringLiteral("outputs")).toArray() != cell.outputs)
            return false;
    } else if (raw.contains(QStringLiteral("outputs"))
               || raw.contains(QStringLiteral("execution_count"))) {
        // Была кодом, стала markdown — состав полей меняется, нужна пересборка.
        return false;
    }

    if (raw.contains(QStringLiteral("attachments"))) {
        if (raw.value(QStringLiteral("attachments")) != cell.attachments)
            return false;
    } else if (cell.attachments.isObject() || cell.attachments.isArray()) {
        return false;
    }

    return true;
}

QByteArray NotebookDocument::toJson(bool indented) const
{
    // Если ни одна ячейка не менялась — всё равно идём общим путём ниже.
    // Срезы неизменённых ячеек дословны, поэтому файл получается байт-в-байт
    // тем же; а если какая-то ячейка требует пересборки (сгенерирован id,
    // снят устаревший маркер kind), мы это применим. Отдавать исходный буфер
    // целиком нельзя: такие правки молча терялись бы.

    if (!indented)
        return compactJson();

    // indented: собираем как ТЕКСТ, а не через QJsonDocument. Причина:
    // QJsonDocument печатает отступ в 4 пробела и сортирует ключи, а .ipynb
    // пишется с отступом файла и в порядке Jupyter (source последним).
    // Неизменённая ячейка вставляется дословным срезом, изменённая —
    // текстом cellToJson с тем же отступом, что уже принят в файле.
    // Отступы берём из самого файла: у разных генераторов шаг бывает 1, 2
    // или 4, и угадывать его нельзя — иначе правленая ячейка съедет.
    // Если блокнот держали нетронутым и файл ни разу не менялся — отдаём
    // буфер как есть. Это единственный способ гарантировать «открыл →
    // сохранил → ни байта разницы» для файлов любого формата (одна строка,
    // отступ 1/2/4, свои пробелы). Сработает, когда ни одна ячейка не
    // требует пересборки и корень не правили.
    if (!m_modified && !m_rawJson.isEmpty() && fileFormattingPreserved())
        return m_rawJson;

    const int cellIndent = cellIndentWidth();
    const int rootIndent = rootIndentWidth();
    const int step = indentStep();
    const QByteArray indRoot(rootIndent, ' ');

    QByteArray out;
    out.append("{\n");

    out.append(indRoot);
    out.append("\"cells\": [");
    for (int i = 0; i < m_cells.size(); ++i) {
        out.append(i == 0 ? "\n" : ",\n");
        const QByteArray cellText =
            (!rawCellSlice(i).isEmpty() && isCellUnchanged(i))
                // Дословно из файла. Срез начинается с '{' — возвращаем сдвиг,
                // который был перед ним в строке, чтобы ячейка встала на своё
                // место в массиве (иначе весь блокнот съезжает влево).
                ? QByteArray(lineIndentBeforeCell(i), ' ')
                      + rawCellSlice(i).toUtf8()
                // Пересобранная ячейка печатается на своей колонке — так же,
                // как дословный срез выше.
                : QByteArray(cellIndent, ' ')
                      + formatJson(QJsonValue(cellToJson(i)), cellIndent, step);
        out.append(cellText);
    }
    if (!m_cells.isEmpty()) {
        out.append('\n');
        out.append(indRoot);
    }
    out.append("],\n");

    out.append(indRoot);
    out.append("\"metadata\": ");
    // Колонка строки, где стоит '{', — отступ корня; ключи внутри на шаг глубже.
    out.append(formatJson(QJsonValue(m_metadata), rootIndent, step));
    out.append(",\n");

    out.append(indRoot);
    out.append("\"nbformat\": ");
    out.append(QByteArray::number(m_nbformat));
    out.append(",\n");

    out.append(indRoot);
    out.append("\"nbformat_minor\": ");
    out.append(QByteArray::number(m_nbformatMinor));
    out.append("\n}\n");
    return out;
}

bool NotebookDocument::fileFormattingPreserved() const
{
    // Ни одна ячейка не требует пересборки — тогда файл можно отдать
    // дословно, вместе с его собственным форматированием корня.
    for (int i = 0; i < m_cells.size(); ++i) {
        if (!isCellUnchanged(i))
            return false;
    }
    // Корень (metadata/nbformat) правили — формат пересоберём сами.
    return true;
}

int NotebookDocument::lineIndentBeforeCell(int index) const
{
    // Сколько пробелов стоит перед '{' ячейки в исходном файле. Срез хранит
    // сам объект, начиная с '{', поэтому сдвиг восстанавливаем отдельно.
    if (!hasRawCellSlice(index))
        return 0;
    int lineStart = m_rawCellSpans.at(index).first;
    while (lineStart > 0 && m_rawJson.at(lineStart - 1) != '\n')
        --lineStart;
    int spaces = 0;
    while (lineStart + spaces < m_rawJson.size()
           && m_rawJson.at(lineStart + spaces) == ' ')
        ++spaces;
    return spaces;
}

int NotebookDocument::rootIndentWidth() const
{
    // Отступ ключа "cells" в исходном файле — по нему выравниваем ключи корня.
    if (m_rawJson.isEmpty())
        return indentStep();
    const int pos = m_rawJson.indexOf("\"cells\"");
    if (pos < 0)
        return indentStep();
    int lineStart = pos;
    while (lineStart > 0 && m_rawJson.at(lineStart - 1) != '\n')
        --lineStart;
    int spaces = 0;
    while (lineStart + spaces < m_rawJson.size()
           && m_rawJson.at(lineStart + spaces) == ' ')
        ++spaces;
    return spaces;
}

int NotebookDocument::cellIndentWidth() const
{
    // Отступ элементов массива "cells" в исходном файле. Берём по первой
    // ячейке: остальные отформатированы так же (файл пишет один генератор).
    for (int i = 0; i < m_rawCellSpans.size(); ++i) {
        if (!hasRawCellSlice(i))
            continue;
        return lineIndentBeforeCell(i);
    }
    // Стандарт nbformat: "cells" на уровне 1, ячейка — на уровне 2.
    return indentStep() * 2;
}

int NotebookDocument::indentStep() const
{
    // Шаг вложенности берём из самого файла: у .ipynb из Jupyter это 2, у
    // файлов, переформатированных вручную, — 1 или 4. Угадывать нельзя:
    // правленая ячейка встанет «лесенкой» относительно дословных соседей.
    if (m_cells.isEmpty())
        return 2;
    const int cellIndent = cellIndentWidth();
    const int rootIndent = rootIndentWidth();
    const int step = cellIndent - rootIndent;
    return step > 0 ? step : 2;
}

QByteArray NotebookDocument::formatJson(const QJsonValue &value, int indentWidth,
                                        int nestedStep)
{
    // indentWidth — отступ ПЕРВОГО уровня значения (закрывающая скобка и
    // открывающая остаются на этом отступе). Печать своими руками: QJsonDocument
    // не умеет задавать отступ (Indented — всегда 4), а нам нужен ровно тот, с
    // каким файл написан. Пустые контейнеры печатаются в одну строку — так же,
    // как nbformat ("metadata": {}), иначе diff раздувается.
    QByteArray out;
    const auto pad = [&out](int n) { out.append(QByteArray(n, ' ').constData(), n); };

    // Compact-представление, по которому потом раскидываем строки: так
    // собственная реализация не расходится с QJsonDocument в экранировании.
    const QByteArray compact = QJsonDocument(
        value.isObject() ? QJsonDocument(value.toObject())
                         : QJsonDocument(value.toArray()))
        .toJson(QJsonDocument::Compact);

    // indentWidth — колонка самого значения; внутри него каждый уровень
    // добавляет шаг вложенности файла (у Jupyter обычно 2, у ручных — 1 или 4).
    const int step = nestedStep > 0 ? nestedStep : 2;
    const auto lineIndent = [&](int depth) { return indentWidth + step * depth; };

    int depth = 0;
    bool inString = false;
    for (int i = 0; i < compact.size(); ++i) {
        const char c = compact.at(i);
        if (inString) {
            out.append(c);
            if (c == '\\' && i + 1 < compact.size())
                out.append(compact.at(++i));
            else if (c == '"')
                inString = false;
            continue;
        }
        switch (c) {
        case '"':
            inString = true;
            out.append(c);
            break;
        case '{':
        case '[': {
            // Пустой контейнер — в одну строку.
            if (i + 1 < compact.size()
                && compact.at(i + 1) == (c == '{' ? '}' : ']')) {
                out.append(c);
                out.append(compact.at(++i));
                break;
            }
            ++depth;
            out.append(c);
            out.append('\n');
            pad(lineIndent(depth));
            break;
        }
        case '}':
        case ']':
            --depth;
            out.append('\n');
            pad(lineIndent(depth));
            out.append(c);
            break;
        case ',':
            out.append(c);
            out.append('\n');
            pad(lineIndent(depth));
            break;
        case ':':
            out.append(": ");
            break;
        default:
            out.append(c);
            break;
        }
    }
    return out;
}

QByteArray NotebookDocument::compactJson() const
{
    QJsonArray arr;
    for (int i = 0; i < m_cells.size(); ++i)
        arr.append(cellToJson(i));

    QJsonObject root;
    root.insert(QStringLiteral("cells"), arr);
    root.insert(QStringLiteral("metadata"), m_metadata);
    root.insert(QStringLiteral("nbformat"), m_nbformat);
    root.insert(QStringLiteral("nbformat_minor"), m_nbformatMinor);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool NotebookDocument::saveToFile(const QString &path)
{
    m_lastError.clear();
    if (path.trimmed().isEmpty()) {
        m_lastError = QStringLiteral("Не задан путь сохранения");
        return false;
    }

    const QByteArray data = toJson(true);
    const QByteArray out = data.endsWith('\n') ? data : data + '\n';

    // Самопроверка ДО записи: если собранный буфер не парсится — писать
    // нельзя, иначе на диске останется битый блокнот. Тест-страховка, в норме
    // не срабатывает.
    QJsonParseError parseError{};
    QJsonDocument::fromJson(out, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        m_lastError = QStringLiteral("Собранный JSON невалиден: %1 (смещение %2)")
                          .arg(parseError.errorString())
                          .arg(parseError.offset);
        return false;
    }

    // QSaveFile пишет во временный файл рядом и атомарно переименовывает.
    // Это важно: обрыв записи не оставит пользователя с полу-блокнотом,
    // а оригинал не пострадает ни при какой ошибке до commit().
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        m_lastError = QStringLiteral("Не удалось открыть %1: %2")
                          .arg(path, file.errorString());
        return false;
    }
    if (file.write(out) != out.size()) {
        m_lastError = QStringLiteral("Ошибка записи %1: %2")
                          .arg(path, file.errorString());
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        m_lastError = QStringLiteral("Не удалось заменить %1: %2")
                          .arg(path, file.errorString());
        return false;
    }

    m_filePath = path;
    m_modified = false;

    // Буфер перечитываем из того, что только что записали: срезы должны
    // указывать в актуальный текст, иначе следующий Ctrl+S «вернёт» старое.
    m_rawJson = out;
    m_rawCellSpans.clear();
    m_rawCellSpans.reserve(m_cells.size());
    for (int i = 0; i < m_cells.size(); ++i)
        m_rawCellSpans.append(rawCellSpanAt(m_rawJson, i));
    return true;
}

// ---------------------------------------------------------------------------
// Работа с ячейками
// ---------------------------------------------------------------------------
int NotebookDocument::indexOfCellId(const QString &cellId) const
{
    for (int i = 0; i < m_cells.size(); ++i)
        if (m_cells.at(i).cellId == cellId)
            return i;
    return -1;
}

int NotebookDocument::insertCell(int index, CellType type)
{
    const int pos = qBound(0, index, m_cells.size());

    NotebookCell cell;
    cell.cellId = generateCellId();
    cell.type = type;
    cell.source = QString();
    cell.executionCount = QJsonValue(QJsonValue::Null);

    m_cells.insert(pos, cell);
    m_rawCells.insert(pos, QJsonObject());
    m_rawCellSpans.insert(pos, {0, 0});
    m_modified = true;
    return pos;
}

bool NotebookDocument::removeCell(int index)
{
    if (index < 0 || index >= m_cells.size())
        return false;
    m_cells.removeAt(index);
    if (index < m_rawCells.size())
        m_rawCells.removeAt(index);
    if (index < m_rawCellSpans.size())
        m_rawCellSpans.removeAt(index);
    m_modified = true;
    return true;
}

int NotebookDocument::moveCell(int from, int to)
{
    if (from < 0 || from >= m_cells.size())
        return from;
    const int target = qBound(0, to, m_cells.size() - 1);
    if (from == target)
        return from;

    m_cells.move(from, target);
    if (from < m_rawCells.size() && target < m_rawCells.size())
        m_rawCells.move(from, target);
    if (from < m_rawCellSpans.size() && target < m_rawCellSpans.size())
        m_rawCellSpans.move(from, target);
    m_modified = true;
    return target;
}

bool NotebookDocument::setCellSource(int index, const QString &source)
{
    if (index < 0 || index >= m_cells.size())
        return false;
    if (m_cells.at(index).source == source)
        return false;
    m_cells[index].source = source;
    m_modified = true;
    return true;
}

bool NotebookDocument::setCellSourceById(const QString &cellId, const QString &source)
{
    return setCellSource(indexOfCellId(cellId), source);
}

QString NotebookDocument::fileName() const
{
    return m_filePath.isEmpty() ? QString() : QFileInfo(m_filePath).fileName();
}
