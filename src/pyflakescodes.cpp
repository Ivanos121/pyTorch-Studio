// pyflakescodes.cpp
#include "pyflakescodes.h"

#include <QList>
#include <QPair>

namespace {

struct Rule {
    const char *needle;   // подстрока сообщения pyflakes/pycodestyle
    const char *code;
};

// Порядок важен: более специфичные шаблоны идут раньше общих.
// Источник — каталог сообщений pyflakes, pycodestyle и коды правил pylint.
const QList<QPair<const char *, const char *>> &rules()
{
    static const QList<QPair<const char *, const char *>> list = {
        // --- pyflakes (F0xxx) -------------------------------------------
        { "imported but unused",                       "W0611" }, // pylint-код, как в Jupyter
        { "redefinition of unused",                    "W0612" },
        { "imported as",                               "W0611" },
        { "undefined name",                            "E0602" },
        { "assigned to but never used",                "W0612" },
        { "redefinition of",                           "W0612" },
        { "invalid syntax",                            "E201" },
        { "unexpected indentation",                    "E202" },
        { "unexpected unindent",                       "E203" },
        { "unexpected EOF while parsing",              "E204" },
        { "unmatched",                                 "E205" },
        { "duplicate argument",                        "W0622" },
        { "is not defined",                            "E0602" },
        { "f-string is missing placeholders",          "F541" },
        { "percent format string has",                 "F502" },
        { "syntax error",                              "E201" },

        // --- pycodestyle (E/W) ------------------------------------------
        { "line too long",                             "E501" },
        { "missing whitespace after",                  "E231" },
        { "multiple spaces before operator",           "E221" },
        { "expected 2 blank lines",                    "E302" },
        { "expected 1 blank line",                     "E301" },
        { "unexpectedly indented",                     "E111" },
        { "trailing whitespace",                       "W291" },
        { "whitespace before",                         "E203" },
        { "comparison to None",                        "E711" },
        { "test for membership",                       "E713" },
        { "continuation line",                         "E12" },
        { "missing whitespace around operator",        "E225" },
        // --- radon (сложность) --------------------------------------
        // Модуль radon приходит в pylsp плагином и кода не присылает вовсе
        // («cyclomatic complexity too high: 16»). Своей номенклатуры у него
        // нет, поэтому берём коды pylint того же смысла: они документированы
        // и узнаваемы программистом с опытом Python.
        { "cyclomatic complexity",                     "R0912" }, // too many branches
        { "too many arguments",                        "R0913" },
        { "too many local variables",                  "R0914" },
    };
    return list;
}

} // namespace

QString PyflakesCodes::codeForMessage(const QString &message)
{
    if (message.isEmpty())
        return QString();

    // Длинное правило W0612 намеренно стоит ПЕРВЫМ по специфичности:
    // «local variable 'critical' is assigned to but never used» — это
    // неиспользуемая переменная, хотя начинается со слов «local variable»
    // (короткий шаблон до неё не достаёт: имя вставлено внутрь фразы).
    // Обратное раньше не работало: подстрочный поиск «assigned to but never
    // used» не находил фразу с именем в середине, и код терялся.
    for (const auto &rule : rules()) {
        if (message.contains(QLatin1String(rule.first), Qt::CaseInsensitive))
            return QString::fromLatin1(rule.second);
    }
    return QString();
}
