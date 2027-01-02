// syntaxcheck.cpp
#include "syntaxcheck.h"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <QStringList>

namespace SyntaxCheck {
namespace {

// Ключевые слова, после которых Python требует блок с «:».
bool opensBlock(const QString &keyword)
{
    static const QSet<QString> kWords = {
        QStringLiteral("if"),      QStringLiteral("elif"),   QStringLiteral("else"),
        QStringLiteral("for"),     QStringLiteral("while"),  QStringLiteral("def"),
        QStringLiteral("class"),   QStringLiteral("try"),    QStringLiteral("except"),
        QStringLiteral("finally"), QStringLiteral("with"),   QStringLiteral("match"),
        QStringLiteral("case"),
    };
    return kWords.contains(keyword);
}

// Ведущие пробелы/табы строки.
QString leadingWhitespace(const QString &line)
{
    int i = 0;
    while (i < line.size()
           && (line.at(i) == QLatin1Char(' ') || line.at(i) == QLatin1Char('\t')))
        ++i;
    return line.left(i);
}

// Отрезать «# комментарий» вне строк. Простая версия: кавычки внутри тела
// нас интересуют только чтобы не принять «#» внутри строки за комментарий.
QString stripComment(const QString &text)
{
    QChar quote;
    bool escaped = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (!quote.isNull()) {
            if (c == QLatin1Char('\\') && !escaped) {
                escaped = true;
                continue;
            }
            if (c == quote && !escaped)
                quote = QChar();
            escaped = false;
            continue;
        }
        if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
            quote = c;
            continue;
        }
        if (c == QLatin1Char('#'))
            return text.left(i);
    }
    return text;
}

// Строка начинается со знака операции — значит это продолжение выражения.
bool startsWithOperator(const QString &body)
{
    static const QString kOps = QStringLiteral("+-*/%&|^~<>=.,:)]}");
    return !body.isEmpty() && kOps.contains(body.at(0));
}

// Насколько строка углубляет вложенность скобок (уже вне строк/комментариев).
int countUnbalanced(const QString &text)
{
    const QString body = stripComment(text);
    int delta = 0;
    QChar quote;
    bool escaped = false;
    for (const QChar c : body) {
        if (!quote.isNull()) {
            if (c == QLatin1Char('\\') && !escaped) { escaped = true; continue; }
            if (c == quote && !escaped) quote = QChar();
            escaped = false;
            continue;
        }
        if (c == QLatin1Char('\'') || c == QLatin1Char('"')) { quote = c; continue; }
        if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
            ++delta;
        else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}'))
            --delta;
    }
    return delta;
}


// Позиция последнего «:» вне строковых литералов. Нужна, чтобы отличить
// однострочный блок («if x: y = 1») от двоеточия внутри f-строки.
int lastCodeColon(const QString &text)
{
    int pos = -1;
    QChar quote;
    bool escaped = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (!quote.isNull()) {
            if (c == QLatin1Char('\\') && !escaped) { escaped = true; continue; }
            if (c == quote && !escaped) quote = QChar();
            escaped = false;
            continue;
        }
        if (c == QLatin1Char('\'') || c == QLatin1Char('"')) { quote = c; continue; }
        if (c == QLatin1Char('#')) break;
        if (c == QLatin1Char(':')) pos = i;
    }
    return pos;
}

QString whereLine(int line)
{
    return QStringLiteral("строка %1").arg(line);
}

} // namespace

QString Result::summary() const
{
    QStringList parts;
    parts.reserve(problems.size());
    for (const Problem &p : problems) {
        if (p.line > 0)
            parts << QStringLiteral("%1: %2").arg(whereLine(p.line), p.message);
        else
            parts << p.message;
    }
    return parts.join(QStringLiteral("; "));
}

// ---------------------------------------------------------------------------
// Основная проверка: один проход по символам с учётом строк/комментариев.
// ---------------------------------------------------------------------------
Result check(const QString &code)
{
    Result result;
    if (code.trimmed().isEmpty())
        return result;

    // --- 1. Баланс скобок и кавычек ---------------------------------------
    // Стек открытых скобок: символ и строка, где он открыт — чтобы сообщить
    // «незакрытая скобка на строке 5», а не «на 12».
    struct Open {
        QChar ch;
        int line;
    };
    QVector<Open> stack;

    enum class InString { No, Single, Double, TripleSingle, TripleDouble };
    InString inString = InString::No;
    int stringLine = 0;
    bool inComment = false;
    bool escaped = false;

    int line = 1;
    for (int i = 0; i < code.size(); ++i) {
        const QChar c = code.at(i);

        if (c == QLatin1Char('\n')) {
            // Одиночная строка не может тянуться через перевод строки.
            if (inString == InString::Single || inString == InString::Double) {
                if (!escaped) {
                    result.problems.append(
                        { stringLine,
                          QStringLiteral("незакрытая кавычка"),
                          Severity::Error, QString::fromLatin1(Codes::UnclosedQuote) });
                }
            }
            inString = (inString == InString::TripleSingle || inString == InString::TripleDouble)
                           ? inString : InString::No;
            inComment = false;
            escaped = false;
            ++line;
            continue;
        }

        if (inComment)
            continue;

        if (inString != InString::No) {
            if (c == QLatin1Char('\\') && !escaped) {
                escaped = true;
                continue;
            }
            const QChar quote = (inString == InString::Single
                                 || inString == InString::TripleSingle)
                                    ? QLatin1Char('\'') : QLatin1Char('"');
            if (c == quote && !escaped) {
                const bool triple = (inString == InString::TripleSingle
                                     || inString == InString::TripleDouble);
                if (triple) {
                    // Тройная кавычка закрывается только тремя подряд.
                    if (i + 2 < code.size() && code.at(i + 1) == quote
                        && code.at(i + 2) == quote) {
                        i += 2;
                        inString = InString::No;
                    }
                } else {
                    inString = InString::No;
                }
            }
            escaped = false;
            continue;
        }

        switch (c.unicode()) {
        case '#':
            inComment = true;
            break;
        case '\'':
        case '"': {
            // Тройная кавычка?
            if (i + 2 < code.size() && code.at(i + 1) == c && code.at(i + 2) == c) {
                inString = (c == QLatin1Char('\'')) ? InString::TripleSingle
                                                    : InString::TripleDouble;
                stringLine = line;
                i += 2;
            } else {
                inString = (c == QLatin1Char('\'')) ? InString::Single : InString::Double;
                stringLine = line;
            }
            escaped = false;
            break;
        }
        case '(':
        case '[':
        case '{':
            stack.append({ c, line });
            break;
        case ')':
        case ']':
        case '}': {
            const QChar want = (c == QLatin1Char(')')) ? QLatin1Char('(')
                             : (c == QLatin1Char(']')) ? QLatin1Char('[')
                                                       : QLatin1Char('{');
            if (stack.isEmpty()) {
                result.problems.append(
                    { line, QStringLiteral("лишняя закрывающая скобка «%1»").arg(c),
                      Severity::Error, QString::fromLatin1(Codes::StrayBracket) });
            } else if (stack.last().ch != want) {
                result.problems.append(
                    { line,
                      QStringLiteral("несовпадение скобок: открыта «%1» на строке %2")
                          .arg(stack.last().ch)
                          .arg(stack.last().line),
                      Severity::Error, QString::fromLatin1(Codes::StrayBracket) });
                stack.removeLast();
            } else {
                stack.removeLast();
            }
            break;
        }
        default:
            break;
        }
    }

    // Хвост файла: незакрытая строка/скобка.
    if (inString == InString::TripleSingle || inString == InString::TripleDouble) {
        result.problems.append(
            { stringLine, QStringLiteral("незакрытая тройная кавычка"), Severity::Error,
              QString::fromLatin1(Codes::UnclosedQuote) });
    }
    for (const Open &o : stack) {
        result.problems.append(
            { o.line,
              QStringLiteral("незакрытая скобка «%1»").arg(o.ch),
              Severity::Error, QString::fromLatin1(Codes::UnclosedBracket) });
    }

    // Завершающий оператор: «x = 1 +», «y = a and». Python не примет такую строку,
    // а мы без этой проверки сохраняли файл, который потом не запускался
    // (найдено на живом примере: блокнот сохранён, а ast.parse потом отказал).
    // Скобки и кавычки уже проверены выше — если они не сходятся,
    // разбор строк даст мусор, и смотреть хвост нет смысла.
    if (result.problems.isEmpty()) {
        static const QRegularExpression trailingOperator(
            QStringLiteral("(?:[+\\-*/%&|^~<>!=]|\\band|\\bor|\\bnot|\\bin|\\bis|\\bif|\\belse|"
                           "\\blambda|\\bawait|\\byield|\\bfrom|\\bimport|"
                           "\\bglobal|\\bnonlocal|\\bassert|\\bdel|\\bas|\\bwith|"
                           "\\bfor|\\bwhile|\\bclass|\\bdef)\\s*$"));
        int lineNo = 0;
        for (const QString &raw : code.split(QLatin1Char('\n'))) {
            ++lineNo;
            // Продолжение строки бэкслешем — законно.
            if (raw.endsWith(QLatin1Char('\\')))
                continue;
            QString text = raw;
            // Комментарий в конце не спасает: «x = 1 +  # todo» — та же ошибка.
            const int hash = text.indexOf(QLatin1Char('#'));
            if (hash >= 0)
                text = text.left(hash);
            text = text.trimmed();
            if (text.isEmpty() || text.endsWith(QLatin1Char(':')))
                continue;
            const QRegularExpressionMatch m = trailingOperator.match(text);
            if (m.hasMatch()) {
                result.problems.append({ lineNo,
                    QObject::tr("после «%1» не хватает выражения")
                        .arg(m.captured(0).trimmed()),
                    Severity::Error,
                    QString::fromLatin1(Codes::TrailingOperator) });
                break;
            }
        }
    }

    // --- 2. Построчные проверки -------------------------------------------
    // Шаг отступа — минимальный положительный отступ среди строк кода.
    const QStringList lines = code.split(QLatin1Char('\n'));

    // Строки внутри многострочных строк ("..." / '"'"''"'"''"'"') — это ДАННЫЕ,
    // а не код: «def bad(:» внутри текста не должно считаться ошибкой.
    QVector<bool> inMultilineText(lines.size(), false);
    {
        QChar activeQuote;
        for (int i = 0; i < lines.size(); ++i) {
            if (!activeQuote.isNull()) {
                inMultilineText[i] = true;
                if (lines.at(i).count(QString(activeQuote).repeated(3)) % 2 == 1)
                    activeQuote = QChar();
                continue;
            }
            for (const QChar q : { QLatin1Char('"'), QLatin1Char('\'') }) {
                const QString triple = QString(q).repeated(3);
                const int n = lines.at(i).count(triple);
                if (n % 2 == 1) {
                    activeQuote = q;
                    inMultilineText[i] = true;
                    break;
                }
            }
        }
    }

    int step = 0;

    for (int li = 0; li < lines.size(); ++li) {
        const QString &raw = lines.at(li);
        if (raw.trimmed().isEmpty() || inMultilineText.at(li))
            continue;
        const QString indent = leadingWhitespace(raw);
        if (indent.isEmpty())
            continue;
        if (!indent.contains(QLatin1Char('\t'))) {
            const int width = int(indent.size());
            if (step == 0 || width < step)
                step = width;
        }
    }

    for (int li = 0; li < lines.size(); ++li) {
        const QString &raw = lines.at(li);
        const int lineNo = li + 1;
        if (raw.trimmed().isEmpty() || inMultilineText.at(li))
            continue;

        // 2.1 Табы и пробелы в одном отступе.
        const QString indent = leadingWhitespace(raw);
        if (indent.contains(QLatin1Char('\t')) && indent.contains(QLatin1Char(' '))) {
            result.problems.append(
                { lineNo,
                  QStringLiteral("в отступе смешаны табы и пробелы"),
                  Severity::Error, QString::fromLatin1(Codes::IndentTabs) });
            continue;
        }

        // 2.2 Отступ не кратен шагу (частый след «съеденного» пробела).
        if (step > 1 && !indent.contains(QLatin1Char('\t'))
            && indent.size() % step != 0) {
            result.problems.append(
                { lineNo,
                  QStringLiteral("отступ %1 не кратен шагу %2 — похоже на "
                                 "потерянный пробел")
                      .arg(indent.size())
                      .arg(step),
                  Severity::Error, QString::fromLatin1(Codes::IndentStep) });
            continue;
        }

        // 2.3 Блок без «:».
        const QString body = stripComment(raw.mid(indent.size())).trimmed();
        if (body.isEmpty())
            continue;

        // Продолжение выражения (строка началась со знака операции или
        // предыдущая кончалась на «\») — это не начало блока.
        if (startsWithOperator(body)
            || (li > 0
                && lines.at(li - 1).trimmed().endsWith(QLatin1Char('\\'))))
            continue;

        static const QRegularExpression kBlockStart(
            QStringLiteral("^(?:async\\s+)?(if|elif|else|for|while|def|class|try|except|"
                           "finally|with|match|case)\\b"));
        const auto m = kBlockStart.match(body);
        if (m.hasMatch() && opensBlock(m.captured(1))) {
            // Двоеточие может стоять в конце ЭТОЙ строки или ниже, если тело
            // перенесено в скобках. Поэтому смотрим накопленный текст до
            // конца логической строки.
            QString logical = body;
            for (int j = li + 1, depth = 0; j < lines.size(); ++j) {
                const QString next = stripComment(lines.at(j)).trimmed();
                if (next.isEmpty())
                    break;
                depth += countUnbalanced(next);
                logical += QLatin1Char(' ') + next;
                if (depth <= 0)
                    break;
            }
            Q_UNUSED(logical)
            // Двоеточие в конце ИМЕННО строки заголовка — значит тело идёт
            // блоком ниже. Иначе ищем «:» и хоть что-то после него
            // (однострочный блок «if x: y = 1»).
            const bool endsWithColon = body.endsWith(QLatin1Char(':'));
            const int colonPos = lastCodeColon(body);
            if (!endsWithColon
                && (colonPos < 0 || body.mid(colonPos + 1).trimmed().isEmpty())) {
                result.problems.append(
                    { lineNo,
                      QStringLiteral("после «%1» ожидается «:»").arg(m.captured(1)),
                      Severity::Error, QString::fromLatin1(Codes::MissingColon) });
                continue;
            }

            // Однострочный блок («if x: y = 1») тела на следующих строках не
            // требует — это легальный Python, и таких строк в рабочих
            // блокнотах полно.
            if (!endsWithColon)
                continue;

            // 2.4 Тело блока должно быть ГЛУБЖЕ заголовка. Если следующая
            // строка кода стоит на том же или меньшем отступе и это не
            // «else/elif/except/finally/case», блок пуст — типичный след
            // съеденного пробела:
            //     class A:
            //         def f(self):
            //     return 1          <- отступ упал, но не до нуля
            int nextCode = -1;
            for (int j = li + 1; j < lines.size(); ++j) {
                if (!lines.at(j).trimmed().isEmpty()) {
                    nextCode = j;
                    break;
                }
            }
            if (nextCode >= 0) {
                const QString nextBody =
                    stripComment(lines.at(nextCode)).trimmed();
                static const QRegularExpression kContinuation(
                    QStringLiteral("^(else|elif|except|finally|case)\\b"));
                if (!kContinuation.match(nextBody).hasMatch()) {
                    const int headerIndent = int(indent.size());
                    const int nextIndent =
                        int(leadingWhitespace(lines.at(nextCode)).size());
                    if (nextIndent <= headerIndent) {
                        result.problems.append(
                            { nextCode + 1,
                              QStringLiteral("после «%1» ожидается блок с отступом "
                                             "(возможно, потерян пробел)")
                                  .arg(m.captured(1)),
                              Severity::Error, QString::fromLatin1(Codes::MissingBlock) });
                    }
                }
            }
        }
    }

    std::sort(result.problems.begin(), result.problems.end(),
              [](const Problem &a, const Problem &b) { return a.line < b.line; });
    return result;
}

Result checkChunks(const QVector<QString> &chunks)
{
    Result all;
    for (const QString &chunk : chunks) {
        const Result r = check(chunk);
        for (const Problem &p : r.problems)
            all.problems.append(p);
    }
    return all;
}

} // namespace SyntaxCheck
