// pyflakescodes_test.cpp
// Код диагностики по тексту сообщения.
//
// Нужно потому, что pylsp присылает для pyflakes сообщение БЕЗ кода
// («'pandas as pd' imported but unused»), и бейдж над ячейкой оставался
// пустым. Правило — договор с пользователем: один текст — один код.

#include "pyflakescodes.h"

#include <QTest>

class PyflakesCodesTest : public QObject
{
    Q_OBJECT

private slots:
    void pyflakesMessages();
    void pycodestyleMessages();
    void unknownIsEmpty();
    void emptyMessage();
};

void PyflakesCodesTest::pyflakesMessages()
{
    struct Case { const char *message; const char *code; } cases[] = {
        { "'pandas as pd' imported but unused", "W0611" },
        { "'os' imported but unused",           "W0611" },
        { "undefined name 'x'",                 "E0602" },
        { "local variable 'i' is assigned to but never used", "W0612" },
        // Фразы СО СКРИНШОТА заказчика: имя переменной вставлено внутрь
        // правила, и подстрочный поиск раньше их не находил.
        { "local variable 'critical' is assigned to but never used", "W0612" },
        { "local variable 'scale' is assigned to but never used",    "W0612" },
        // radon: кода у плагина нет вовсе, ставим pylint-коды того же смысла.
        { "cyclomatic complexity too high: 16 (threshold 15)",       "R0912" },
        { "too many arguments (9 > 5)",                              "R0913" },
        { "too many local variables (24 > 15)",                      "R0914" },
        { "invalid syntax",                     "E201" },
        { "unexpected EOF while parsing",       "E204" },
    };
    for (const Case &c : cases) {
        QCOMPARE(PyflakesCodes::codeForMessage(QString::fromUtf8(c.message)),
                 QString::fromLatin1(c.code));
    }
}

void PyflakesCodesTest::pycodestyleMessages()
{
    // pylsp эти коды обычно кладёт в начало текста сам, но если передал
    // только текст — таблица тоже должна сработать.
    QCOMPARE(PyflakesCodes::codeForMessage(
                 QStringLiteral("line too long (89 > 79 characters)")),
             QStringLiteral("E501"));
    QCOMPARE(PyflakesCodes::codeForMessage(
                 QStringLiteral("trailing whitespace")),
             QStringLiteral("W291"));
    QCOMPARE(PyflakesCodes::codeForMessage(
                 QStringLiteral("missing whitespace after ','")),
             QStringLiteral("E231"));
}

void PyflakesCodesTest::unknownIsEmpty()
{
    // Неизвестное правило — лучше без кода, чем ложный код: пользователь
    // увидит «Ошибка» и текст, а не чужую номенклатуру.
    QCOMPARE(PyflakesCodes::codeForMessage(QStringLiteral("что-то своё от pylsp")),
             QString());
    QCOMPARE(PyflakesCodes::codeForMessage(QStringLiteral("даже не английский")),
             QString());
}

void PyflakesCodesTest::emptyMessage()
{
    QCOMPARE(PyflakesCodes::codeForMessage(QString()), QString());
}

QTEST_MAIN(PyflakesCodesTest)
#include "pyflakescodes_test.moc"
