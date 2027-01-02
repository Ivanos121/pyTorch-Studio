// syntaxcheck_test.cpp
// Проверка Python-кода ячейки перед сохранением.
//
// Правило заказчика: «если в ячейках ошибки синтаксиса, всё останавливается».
// Поэтому тесты фиксируют две вещи:
//   1. реальный корректный код (из train_model.ipynb) НЕ признаётся ошибочным —
//      иначе сохранение блокировалось бы всегда;
//   2. настоящие опечатки ловятся, с номером строки.
//
// Запуск:
//   cmake --build build/local-debug --target syntaxcheck-tests
//   QT_QPA_PLATFORM=offscreen ./build/local-debug/syntaxcheck-tests

#include "syntaxcheck.h"

#include <QTest>

using namespace SyntaxCheck;

class SyntaxCheckTest : public QObject
{
    Q_OBJECT

private slots:
    void emptyIsOk();
    void simpleCodeIsOk();
    void commentsAndStringsAreOk();
    void tripleQuotedStringIsOk();
    void fStringWithBracesIsOk();
    void unbalancedBracketIsError();
    void unclosedBracketReportsOpenLine();
    void extraClosingBracketIsError();
    void unclosedQuoteIsError();
    void codesAreStable();
    void trailingOperatorIsError();
    void trailingOperatorNotFalsePositive();
    void unclosedTripleQuoteIsError();
    void printWithoutParenIsError();
    void missingColonIsError();
    void colonWithBodyIsOk();
    void elseBlockIsOk();
    void mixedTabsAndSpacesIsError();
    void brokenIndentIsError();
    void oneIndentStepIsOk();
    void realNotebookCodeIsOk();
    void lineContinuationIsOk();
};

void SyntaxCheckTest::emptyIsOk()
{
    QVERIFY(check(QString()).ok());
    QVERIFY(check(QStringLiteral("   \n\n  ")).ok());
}

void SyntaxCheckTest::simpleCodeIsOk()
{
    QVERIFY2(check(QStringLiteral("x = 1\ny = x + 2\nprint(y)\n")).ok(),
             qPrintable(check(QStringLiteral("x = 1\ny = x + 2\nprint(y)\n")).summary()));
}

void SyntaxCheckTest::commentsAndStringsAreOk()
{
    const QString code = QStringLiteral(
        "# скобка в комментарии ( не считается\n"
        "s = \"a ( b\"\n"
        "t = 'a ) b'\n"
        "u = \"\\\" escaped quote\"\n");
    QVERIFY2(check(code).ok(), qPrintable(check(code).summary()));
}

void SyntaxCheckTest::tripleQuotedStringIsOk()
{
    const QString code = QStringLiteral(
        "docs = \"\"\"\n"
        "class Foo:\n"
        "    def bad(:\n"
        "\"\"\"\n"
        "x = 1\n");
    QVERIFY2(check(code).ok(), qPrintable(check(code).summary()));
}

void SyntaxCheckTest::fStringWithBracesIsOk()
{
    const QString code = QStringLiteral(
        "name = \"x\"\n"
        "msg = f'{name}: {len(name)}'\n"
        "print(f\"{msg!r:>{10}}\")\n");
    QVERIFY2(check(code).ok(), qPrintable(check(code).summary()));
}

void SyntaxCheckTest::unbalancedBracketIsError()
{
    const Result r = check(QStringLiteral("print(1\n"));
    QVERIFY(!r.ok());
    QCOMPARE(r.problems.first().line, 1);
    QVERIFY(r.problems.first().message.contains(QStringLiteral("незакрытая скобка")));
}

void SyntaxCheckTest::unclosedBracketReportsOpenLine()
{
    const Result r = check(QStringLiteral("x = 1\ny = [1,\n     2,\nprint(y)\n"));
    QVERIFY(!r.ok());
    QCOMPARE(r.problems.first().line, 2);
}

void SyntaxCheckTest::extraClosingBracketIsError()
{
    const Result r = check(QStringLiteral("x = (1))\n"));
    QVERIFY(!r.ok());
    QVERIFY(r.problems.first().message.contains(QStringLiteral("лишняя")));
}

// Python не разберёт «x = 1 +», а раньше такой блокнот сохранялся
// (проверка скобок и кавычек не ловила оборванное выражение).
// Коды нужны для пилюли над ячейкой («Ошибка E101»). Они обязаны быть
// стабильными: один и тот же дефект — один и тот же код на любом блокноте.
void SyntaxCheckTest::codesAreStable()
{
    struct Case { const char *code; const char *expected; } cases[] = {
        { "for i in range(10:",         Codes::UnclosedBracket },
        { "y = )",                      Codes::StrayBracket },
        { "s = 'abc\n",                 Codes::UnclosedQuote },
        { "s = '''abc\n",               Codes::UnclosedQuote },
        { "x = 1 +",                    Codes::TrailingOperator },
        { "if x\n    pass\n",           Codes::MissingColon },
        { "x = 1\n \ty = 2\n",          Codes::IndentTabs },
    };
    for (const Case &c : cases) {
        const Result r = check(QString::fromUtf8(c.code));
        QVERIFY2(!r.ok(), c.code);
        QCOMPARE(r.problems.first().code, QString::fromLatin1(c.expected));
    }

    // Код у ошибки всегда непустой и из диапазона E1xx — иначе пилюля
    // над ячейкой показала бы «Ошибка» без кода.
    for (const char *code : { "for i in range(10:", "x = 1 +", "s = 'abc\n" }) {
        const Result r = check(QString::fromUtf8(code));
        QVERIFY(!r.ok());
        QVERIFY(r.problems.first().code.startsWith(QLatin1Char('E')));
    }
}

void SyntaxCheckTest::trailingOperatorIsError()
{
    for (const char *code : { "x = 1 +", "y = a and", "z = 1 -",
                              "r = a or", "w = 5 /", "v = a == " }) {
        const Result r = check(QString::fromUtf8(code));
        QVERIFY2(!r.ok(), code);
        QVERIFY2(r.problems.first().message.contains(QStringLiteral("выражения")),
                 qPrintable(r.summary()));
    }
    // Комментарий не спасает: «x = 1 +  # todo» — та же ошибка Python.
    QVERIFY(!check(QStringLiteral("x = 1 +  # todo")).ok());
    // «return» в конце строки законен (return None) — на это не ругаемся.
    QVERIFY(check(QStringLiteral("def f():\n    return\n")).ok());
    QVERIFY(check(QStringLiteral("x = a not in b")).ok());
}

void SyntaxCheckTest::trailingOperatorNotFalsePositive()
{
    // Обычный код не должен задеваться: оператор в середине строки — норма.
    QVERIFY(check(QStringLiteral("x = 1 + 2\ny = a and b\nz = -1")).ok());
    QVERIFY(check(QStringLiteral("s = 'abc' + 'def'")).ok());
    // Перенос строки бэкслешем законен.
    QVERIFY(check(QStringLiteral("v = 1 + \\\n    2")).ok());
    // Срезовое двоеточие и блок с двоеточием.
    QVERIFY(check(QStringLiteral("if x:\n    pass")).ok());
}

void SyntaxCheckTest::unclosedQuoteIsError()
{
    const Result r = check(QStringLiteral("x = 1\ns = \"abc\n"));
    QVERIFY(!r.ok());
    QCOMPARE(r.problems.first().line, 2);
    QVERIFY(r.problems.first().message.contains(QStringLiteral("кавычка")));
}

void SyntaxCheckTest::unclosedTripleQuoteIsError()
{
    const Result r = check(QStringLiteral("s = '''abc\ndef\n"));
    QVERIFY(!r.ok());
    QVERIFY(r.problems.first().message.contains(QStringLiteral("тройная")));
}

void SyntaxCheckTest::printWithoutParenIsError()
{
    // «print(1» — незакрытая скобка; «x = (1 + 2» — тоже.
    QVERIFY(!check(QStringLiteral("print(1\n")).ok());
    QVERIFY(!check(QStringLiteral("x = (1 + 2\n")).ok());
}

void SyntaxCheckTest::missingColonIsError()
{
    const Result r = check(QStringLiteral("def f(x)\n    return x\n"));
    QVERIFY2(!r.ok(), qPrintable(r.summary()));
    QCOMPARE(r.problems.first().line, 1);
    QVERIFY(r.problems.first().message.contains(QStringLiteral("ожидается")));
}

void SyntaxCheckTest::colonWithBodyIsOk()
{
    QVERIFY(check(QStringLiteral("if x:\n    pass\n")).ok());
    QVERIFY(check(QStringLiteral("if x: return 1\n")).ok());
    QVERIFY(check(QStringLiteral("def f(x):\n    return x\n")).ok());
}

void SyntaxCheckTest::elseBlockIsOk()
{
    const QString code = QStringLiteral(
        "if x:\n"
        "    pass\n"
        "else:\n"
        "    pass\n"
        "try:\n"
        "    pass\n"
        "except Exception as e:\n"
        "    pass\n"
        "finally:\n"
        "    pass\n");
    QVERIFY2(check(code).ok(), qPrintable(check(code).summary()));
}

void SyntaxCheckTest::mixedTabsAndSpacesIsError()
{
    const Result r = check(QStringLiteral("def f():\n \treturn 1\n"));
    QVERIFY2(!r.ok(), qPrintable(r.summary()));
    QCOMPARE(r.problems.first().line, 2);
}

void SyntaxCheckTest::brokenIndentIsError()
{
    // Ровно тот случай, которого боится заказчик: пробел «съеден».
    const Result r = check(QStringLiteral(
        "class A:\n"
        "    def f(self):\n"
        "    return 1\n"));          // возврат не глубже «def», но и не 0
    QVERIFY2(!r.ok(), qPrintable(r.summary()));
    QCOMPARE(r.problems.first().line, 3);
}

void SyntaxCheckTest::oneIndentStepIsOk()
{
    QVERIFY(check(QStringLiteral("def f():\n return 1\n")).ok());
    QVERIFY(check(QStringLiteral("def f():\n  return 1\n")).ok());
    QVERIFY(check(QStringLiteral("def f():\n    return 1\n")).ok());
}

// Самый важный тест: настоящий код из рабочего блокнота проходит проверку.
// Если он упадёт — мы блокировали бы сохранение на нормальном файле.
void SyntaxCheckTest::realNotebookCodeIsOk()
{
    const QString code = QStringLiteral(
        "class MultiStreamLogger:\n"
        "    def __init__(self, path: str, terminal):\n"
        "        self.terminal = terminal\n"
        "        self.out = open(path, 'w', encoding='utf-8')\n"
        "\n"
        "    def write(self, message):\n"
        "        self.terminal.write(message)\n"
        "        self.out.write(message)\n"
        "\n"
        "    def flush(self):\n"
        "        self.terminal.flush()\n"
        "        self.out.flush()\n"
        "\n"
        "SESSION_TEMPLATE = f'{prefix}_{name}_{time.strftime(\"%Y-%m-%d\")}'\n"
        "config = {'a': [1, 2, 3], 'b': {'c': None}}\n"
        "for i, item in enumerate(config['a']):\n"
        "    if item > 1:\n"
        "        print(f'{i}: {item}')\n"
        "    else:\n"
        "        continue\n"
        "try:\n"
        "    with open('x') as f:\n"
        "        data = f.read()\n"
        "except (IOError, OSError) as e:\n"
        "    data = ''\n"
        "print(lambda x: x ** 2)\n");
    const Result r = check(code);
    QVERIFY2(r.ok(), qPrintable(r.summary()));
}

void SyntaxCheckTest::lineContinuationIsOk()
{
    const QString code = QStringLiteral(
        "total = 1 + \\\n"
        "        2 + \\\n"
        "        3\n"
        "values = [\n"
        "    1,\n"
        "    2,\n"
        "]\n");
    QVERIFY2(check(code).ok(), qPrintable(check(code).summary()));
}

QTEST_MAIN(SyntaxCheckTest)
#include "syntaxcheck_test.moc"
