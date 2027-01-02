// indentationguard.cpp
#include "indentationguard.h"

namespace IndentationGuard {

bool lineHasIndent(const QString &line)
{
    if (line.isEmpty())
        return false;
    const QChar first = line.at(0);
    if (first != QLatin1Char(' ') && first != QLatin1Char('\t'))
        return false;
    // Строка только из пробелов — не «код с отступом», а пустая строка.
    for (const QChar &c : line) {
        if (c != QLatin1Char(' ') && c != QLatin1Char('\t'))
            return true;
    }
    return false;
}

int countIndentedLines(const QString &code)
{
    if (code.isEmpty())
        return 0;
    int count = 0;
    const QStringList lines = code.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (lineHasIndent(line))
            ++count;
    }
    return count;
}

int countIndentedLines(const QStringList &codeChunks)
{
    int count = 0;
    for (const QString &chunk : codeChunks)
        count += countIndentedLines(chunk);
    return count;
}

Result check(int before, int after)
{
    Result r;
    r.before = before;
    r.after = after;

    // Отступов не было и нет — обычный случай для блокнотов-«скриптов»
    // в одну строку и для markdown-only файлов.
    if (before == 0)
        return r;

    // Отступы на месте. Рост — нормальная правка (добавили блок).
    if (after > 0 && after * 3 >= before)
        return r;

    if (after == 0) {
        // Это ровно то, чего боимся: файл был с блоками, а пишем без единого
        // отступа. Такой .ipynb не запустится (IndentationError).
        r.verdict = Verdict::Lost;
        r.message = QStringLiteral(
                        "Сохранение отменено: обнаружена потеря отступов Python "
                        "(было %1 строк с отступом, стало 0). Файл на диске не "
                        "изменён.")
                        .arg(before);
        return r;
    }

    // Отступы просели, но не исчезли. Может быть и честной правкой (убрали
    // один блок), и признаком поломки — решать человеку.
    r.verdict = Verdict::Suspicious;
    r.message = QStringLiteral(
                    "Резко уменьшилось число строк с отступом: было %1, стало %2. "
                    "Если это не намеренно (удалён целый блок), проверьте ячейки "
                    "перед сохранением.")
                    .arg(before)
                    .arg(after);
    return r;
}

Result check(const QStringList &beforeChunks, const QStringList &afterChunks)
{
    return check(countIndentedLines(beforeChunks), countIndentedLines(afterChunks));
}

} // namespace IndentationGuard
