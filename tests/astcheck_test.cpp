// astcheck_test.cpp
// Точная проверка через ast.parse — только перед запуском.
//
// Ключевые требования:
//   1. корректный код проходит;
//   2. ошибка от CPython приходит с номером ячейки и строки;
//   3. если Python недоступен — проверка НЕ блокирует запуск
//      (unavailable=true, problems пусто): это наша поломка, а не пользователя.

#include "astcheck.h"

#include <QProcess>
#include <QStandardPaths>
#include <QTest>

using namespace AstCheck;

class AstCheckTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void emptyNotebookIsOk();
    void validCodeIsOk();
    void syntaxErrorIsReported();
    void indentationErrorIsReported();
    void grammarErrorIsReported();
    void reportsCellIndex();
    void missingPythonDoesNotBlock();
    void helperScriptIsValidPython();

private:
    bool m_havePython = false;
};

void AstCheckTest::initTestCase()
{
    m_havePython = !QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty();
    if (!m_havePython)
        QSKIP("python3 не найден — проверки парсера пропущены");
}

void AstCheckTest::emptyNotebookIsOk()
{
    Request request;
    request.cellSources = {};
    const Result r = check(request);
    QVERIFY(r.ok());
    QVERIFY(!r.unavailable);
}

void AstCheckTest::validCodeIsOk()
{
    Request request;
    request.cellSources = {
        QStringLiteral("def f(x):\n    return x * 2\n"),
        QStringLiteral("import os\nprint(f(3))\n"),
    };
    const Result r = check(request);
    QVERIFY2(!r.unavailable, qPrintable(r.unavailableReason));
    QVERIFY2(r.ok(), qPrintable(r.summary()));
}

void AstCheckTest::syntaxErrorIsReported()
{
    Request request;
    request.cellSources = { QStringLiteral("def f(x)\n    return x\n") };
    const Result r = check(request);
    QVERIFY2(!r.unavailable, qPrintable(r.unavailableReason));
    QVERIFY(!r.ok());
    QCOMPARE(r.problems.first().cellIndex, 0);
    QCOMPARE(r.problems.first().line, 1);
    QVERIFY(r.problems.first().message.contains(QStringLiteral("SyntaxError")));
}

void AstCheckTest::indentationErrorIsReported()
{
    Request request;
    request.cellSources = { QStringLiteral("class A:\n    def f(self):\n    return 1\n") };
    const Result r = check(request);
    QVERIFY2(!r.unavailable, qPrintable(r.unavailableReason));
    QVERIFY(!r.ok());
    QVERIFY(r.problems.first().message.contains(QStringLiteral("IndentationError")));
}

// То, чего C++-чекер не умеет: грамматика без скобок и отступов.
// («return» вне функции ast.parse пропускает — это ловит уже compile(),
// поэтому берём настоящую грамматическую ошибку.)
void AstCheckTest::grammarErrorIsReported()
{
    Request request;
    request.cellSources = { QStringLiteral("x = 1 +\n") };
    const Result r = check(request);
    QVERIFY2(!r.unavailable, qPrintable(r.unavailableReason));
    QVERIFY(!r.ok());
    QVERIFY(r.problems.first().message.contains(QStringLiteral("SyntaxError")));
}

void AstCheckTest::reportsCellIndex()
{
    Request request;
    request.cellSources = {
        QStringLiteral("a = 1\n"),
        QStringLiteral("b = 2\n"),
        QStringLiteral("c = (3\n"),
    };
    const Result r = check(request);
    QVERIFY2(!r.unavailable, qPrintable(r.unavailableReason));
    QCOMPARE(r.problems.size(), 1);
    QCOMPARE(r.problems.first().cellIndex, 2);
    QVERIFY(r.summary().contains(QStringLiteral("ячейка 3")));
}

void AstCheckTest::missingPythonDoesNotBlock()
{
    Request request;
    request.pythonPath = QStringLiteral("/nonexistent/python-for-test");
    request.cellSources = { QStringLiteral("x = 1\n") };
    const Result r = check(request);
    // Запуск не блокируется: проблем нет, но помечено «проверка недоступна».
    QVERIFY(r.ok());
    QVERIFY(r.unavailable);
    QVERIFY(!r.unavailableReason.isEmpty());
}

void AstCheckTest::helperScriptIsValidPython()
{
    QProcess process;
    process.start(QStringLiteral("python3"),
                  { QStringLiteral("-I"), QStringLiteral("-c"),
                    QStringLiteral("import ast,sys; ast.parse(sys.stdin.read()); print('OK')") });
    QVERIFY(process.waitForStarted(3000));
    process.write(helperScript().toUtf8());
    process.closeWriteChannel();
    QVERIFY(process.waitForFinished(5000));
    QCOMPARE(process.readAllStandardOutput().trimmed(), QByteArray("OK"));
}

QTEST_MAIN(AstCheckTest)
#include "astcheck_test.moc"
