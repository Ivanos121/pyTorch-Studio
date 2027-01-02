// problemlines.cpp
#include "problemlines.h"

#include <algorithm>

bool ProblemLines::isSyntaxCode(const QString &code)
{
    if (code.size() != 4 || code.at(0) != QLatin1Char('E'))
        return false;
    bool ok = false;
    const int number = code.mid(1).toInt(&ok);
    if (!ok)
        return false;
    // E1xx — SyntaxCheck (см. syntaxcheck.h, Codes), E2xx — парсер CPython.
    return number >= 100 && number < 300;
}

QVector<ProblemLines::Line> ProblemLines::merge(const QVector<Line> &syntax,
                                                const QVector<Line> &other)
{
    QVector<Line> merged = syntax;
    merged += other;
    std::sort(merged.begin(), merged.end(),
              [](const Line &a, const Line &b) {
                  if (a.severity != b.severity)
                      return a.severity < b.severity;
                  return a.line1Based < b.line1Based;
              });
    return merged;
}
