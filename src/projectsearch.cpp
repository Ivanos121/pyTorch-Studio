// projectsearch.cpp
#include "projectsearch.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QTextBlock>
#include <QTextDocument>

namespace ProjectSearch {

QRegularExpression compilePattern(const Query &query)
{
    // Пустой запрос — это НЕ «валидная пустая регулярка»: QRegularExpression()
    // по умолчанию валиден и совпадает на каждой позиции, что дало бы
    // бесконечный поток пустых совпадений. Возвращаем явно невалидный объект.
    if (query.text.isEmpty())
        return QRegularExpression(QStringLiteral("(?!)"));

    QString pattern = query.text;
    if (!query.regex)
        pattern = QRegularExpression::escape(pattern);

    if (query.wholeWord) {
        // \b вокруг экранированного литерала: «слово целиком» без риска
        // съесть соседние идентификаторы (dma_buffer_size_2 не совпадёт).
        pattern = QStringLiteral("\\b(?:%1)\\b").arg(pattern);
    }

    QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
    if (!query.matchCase)
        options |= QRegularExpression::CaseInsensitiveOption;

    const QRegularExpression re(pattern, options);
    // Пустой запрос отсекаем выше, поэтому «валидность» здесь означает
    // ровно «шаблон компилируется». Проверять isValid() на «(?!)» смысла нет:
    // это законная регулярка, которая просто никогда не совпадает.
    return re;
}

QStringList skippedDirectoryNames()
{
    return {
        QStringLiteral("venv"),
        QStringLiteral(".venv"),
        QStringLiteral(".git"),
        QStringLiteral("__pycache__"),
        QStringLiteral("build"),
        QStringLiteral("node_modules"),
        QStringLiteral("models"),
        QStringLiteral("Logs")
    };
}

bool isSkippedDirectory(const QString &dirName)
{
    static const QStringList skipped = skippedDirectoryNames();
    return skipped.contains(dirName, Qt::CaseInsensitive);
}

bool isSearchableFile(const QString &filePath)
{
    const QFileInfo info(filePath);
    const QString suffix = info.suffix().toLower();

    if (suffix == QLatin1String("py")
        || suffix == QLatin1String("ipynb")
        || suffix == QLatin1String("c")
        || suffix == QLatin1String("h")
        || suffix == QLatin1String("md")) {
        return true;
    }

    // requirements.txt лежит то как requirements.txt, то как requirements-dev.txt.
    return info.fileName().compare(QLatin1String("requirements.txt"), Qt::CaseInsensitive) == 0;
}

bool looksBinary(const QByteArray &head)
{
    return head.contains('\0');
}

namespace {

// Обрезка строки превью вокруг начала совпадения: длинные строки кода
// (например, HAL_ADC_Start_DMA(...)) не должны раздувать модель.
// Обрезаем СЛЕВА так, чтобы совпадение осталось видимым.
QString makePreview(const QString &line, int startCol, int limit)
{
    if (limit <= 0 || line.size() <= limit)
        return line;

    int from = 0;
    if (startCol > limit / 2)
        from = startCol - limit / 2;
    if (from + limit > line.size())
        from = qMax(0, line.size() - limit);

    return line.mid(from, limit);
}

bool addMatch(QVector<Match> &out, const QString &line, int line0,
              int startCol, int endCol, const QString &cellId,
              const Limits &limits, bool *truncated)
{
    if (out.size() >= limits.maxMatchesPerFile) {
        if (truncated)
            *truncated = true;
        return false;
    }

    Match m;
    m.line     = line0;
    m.startCol = startCol;
    m.endCol   = endCol;
    m.preview  = makePreview(line, startCol, limits.previewLimit);
    m.cellId   = cellId;
    out.append(m);
    return true;
}

} // namespace

QVector<Match> findInText(const QString &text,
                          const QRegularExpression &pattern,
                          const Limits &limits,
                          int startLineOffset,
                          bool *truncated)
{
    QVector<Match> result;
    if (truncated)
        *truncated = false;
    if (!pattern.isValid() || text.isEmpty())
        return result;

    int line0 = startLineOffset;
    int lineStart = 0;
    const int n = text.size();

    // Идём построчно: так мы заодно получаем номер строки, не пересчитывая
    // его поиском назад по \n (это O(n^2) на больших файлах).
    while (lineStart <= n) {
        int lineEnd = text.indexOf(QLatin1Char('\n'), lineStart);
        const bool lastLine = (lineEnd < 0);
        if (lastLine)
            lineEnd = n;

        const QString line = text.mid(lineStart, lineEnd - lineStart);

        if (!line.isEmpty()) {
            QRegularExpressionMatchIterator it = pattern.globalMatch(line);
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                const int s = m.capturedStart();
                const int e = m.capturedEnd();

                // Совпадение нулевой длины ("^", ".*", "a*") — не повод
                // крутиться на месте: пропускаем его, как это делает
                // updateCodeSearch(). globalMatch сам двигается вперёд,
                // поэтому здесь только отбрасываем пустое совпадение.
                if (e <= s)
                    continue;

                if (!addMatch(result, line, line0, s, e, QString(), limits, truncated))
                    return result;
            }
        }

        if (lastLine)
            break;

        lineStart = lineEnd + 1;
        ++line0;
    }

    return result;
}

QVector<Match> findInDocument(const QTextDocument *document,
                              const QRegularExpression &pattern,
                              const Limits &limits)
{
    QVector<Match> result;
    if (!document || !pattern.isValid())
        return result;

    int line0 = 0;
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next(), ++line0) {
        const QString line = block.text();
        if (line.isEmpty())
            continue;

        QRegularExpressionMatchIterator it = pattern.globalMatch(line);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const int s = m.capturedStart();
            const int e = m.capturedEnd();
            if (e <= s)
                continue;

            if (!addMatch(result, line, line0, s, e, QString(), limits, nullptr))
                return result;
        }
    }

    return result;
}

QVector<PreviewLine> previewAround(const QStringList &lines, int line0, int context)
{
    QVector<PreviewLine> out;
    if (lines.isEmpty() || context < 0)
        return out;

    const int from = qMax(0, line0 - context);
    const int to   = qMin(lines.size() - 1, line0 + context);
    out.reserve(to - from + 1);

    for (int i = from; i <= to; ++i) {
        PreviewLine pl;
        pl.line1 = i + 1;
        pl.text  = lines.at(i);
        out.append(pl);
    }
    return out;
}

} // namespace ProjectSearch
