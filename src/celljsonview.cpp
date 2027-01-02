// celljsonview.cpp
#include "celljsonview.h"

#include <QJsonDocument>
#include <QJsonParseError>

namespace CellJsonView {

// ---------------------------------------------------------------------------
// CellJsonView::render
//
// Печатаем QJsonDocument::Indented — тот же способ, которым .ipynb пишется
// на диск (NotebookDocument::toJson). Отступы, скобки и массивы строк
// получаются точно как в файле; текст ячейки ничем не переформатируется
// сверх этого.
// ---------------------------------------------------------------------------
QString render(const QJsonObject &cellObj)
{
    if (cellObj.isEmpty())
        return QString();
    // Compact с ручной вставкой отступа нельзя (нужны переносы), а Indented
    // даёт 4 пробела. Поэтому печатаем Indented и ужимаем отступ до 2 пробелов
    // на уровень — так же выглядит .ipynb в системе Jupyter и Kate.
    const QByteArray compact =
        QJsonDocument(cellObj).toJson(QJsonDocument::Compact);

    // Печать своими руками: QJsonDocument не отдаёт настройку отступа, а
    // Indented() даёт 4 пробела и вложенный отступ у пустых массивов
    // ("outputs": [\n    ]). .ipynb и Kate печатают 2 пробела на уровень и
    // пустые контейнеры в одну строку — к этому и приводим.
    QByteArray out;
    out.reserve(compact.size() * 2);
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    // Отступ — 2 пробела на уровень, как в .ipynb и в Kate: вид Json должен
    // совпадать с файлом визуально, иначе сверка «как в файле» не видна глазами.
    constexpr int kIndentWidth = kJsonIndentWidth;
    const auto newline = [&out, &depth]() {
        out.append('\n');
        out.append(QByteArray(depth * kIndentWidth, ' ').constData(),
                   depth * kIndentWidth);
    };

    for (int i = 0; i < compact.size(); ++i) {
        const char ch = compact.at(i);

        if (inString) {
            out.append(ch);
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                inString = false;
            }
            continue;
        }

        switch (ch) {
        case '"':
            inString = true;
            out.append(ch);
            break;
        case '{':
        case '[': {
            // Пустой контейнер — в одну строку, как в .ipynb.
            const char close = (ch == '{') ? '}' : ']';
            if (i + 1 < compact.size() && compact.at(i + 1) == close) {
                out.append(ch);
                out.append(close);
                ++i;
                break;
            }
            out.append(ch);
            ++depth;
            newline();
            break;
        }
        case '}':
        case ']':
            --depth;
            newline();
            out.append(ch);
            break;
        case ',':
            out.append(ch);
            newline();
            break;
        case ':':
            out.append(": ");
            break;
        default:
            out.append(ch);
            break;
        }
    }

    return QString::fromUtf8(out).trimmed() + QLatin1Char('\n');
}

QString joinSourceValue(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    if (value.isArray()) {
        QString text;
        const QJsonArray lines = value.toArray();
        text.reserve(lines.size() * 40);
        for (const QJsonValue &line : lines)
            text += line.toString();
        return text;
    }
    return QString();
}

// ---------------------------------------------------------------------------
// CellJsonView::parseEdited
//
// Правка Json-вида возвращается в модель. Разрешено менять только:
//   * source (и это главное — здесь и лежит текст ячейки);
//   * metadata, outputs, execution_count — если пользователь их правил.
// Тип ячейки (cell_type) менять нельзя: это режим просмотра, а не смена
// типа — иначе пользователь одним переключением сломал бы структуру файла.
// ---------------------------------------------------------------------------
ParsedEdit parseEdited(const QString &text,
                                                   const QString &expectedCellType)
{
    ParsedEdit result;

    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError) {
        result.error = QStringLiteral("Некорректный JSON: %1 (позиция %2)")
                           .arg(error.errorString())
                           .arg(error.offset);
        return result;
    }
    if (!doc.isObject()) {
        result.error = QStringLiteral("Ожидался JSON-объект ячейки { ... }");
        return result;
    }

    const QJsonObject obj = doc.object();
    const QString cellType = obj.value(QStringLiteral("cell_type")).toString();
    if (!expectedCellType.isEmpty() && cellType != expectedCellType) {
        result.error = QStringLiteral(
                           "Менять cell_type в режиме Json нельзя (было \"%1\", "
                           "стало \"%2\"). Тип меняется пунктом «Код»/«Текст».")
                           .arg(expectedCellType, cellType);
        return result;
    }
    if (!obj.contains(QStringLiteral("source"))) {
        result.error = QStringLiteral("В объекте нет поля \"source\"");
        return result;
    }

    result.cellType = cellType;
    result.source = joinSourceValue(obj.value(QStringLiteral("source")));

    if (obj.contains(QStringLiteral("metadata"))) {
        result.metadata = obj.value(QStringLiteral("metadata")).toObject();
        result.hasMetadata = true;
    }
    if (obj.contains(QStringLiteral("outputs"))) {
        result.outputs = obj.value(QStringLiteral("outputs")).toArray();
        result.hasOutputs = true;
    }
    if (obj.contains(QStringLiteral("execution_count"))) {
        result.executionCount = obj.value(QStringLiteral("execution_count"));
        result.hasExecutionCount = true;
    }

    result.ok = true;
    return result;
}

} // namespace CellJsonView
