// problemlines_test.cpp
// Слияние проблем ячейки из двух источников: синтаксис (ast) и логика (LSP).
//
// Главный баг, который здесь закреплён: LSP публикует пустой список, пока
// файл ещё не разобран, и раньше это стирало найденную синтаксическую
// ошибку — то есть ровно ту, которая запрещает запуск. Слои хранятся
// раздельно, объединение считается чистой функцией.

#include "problemlines.h"

#include <QTest>

using ProblemLines::Line;

class ProblemLinesTest : public QObject
{
    Q_OBJECT

private slots:
    void syntaxCodesAreRecognised();
    void lspCodesAreNotSyntax();
    void errorGoesBeforeWarning();
    void insideLevelSortedByLine();
    void emptyLspDoesNotEraseSyntax();
    void bothLayersSurvive();
};

void ProblemLinesTest::syntaxCodesAreRecognised()
{
    // E1xx — SyntaxCheck, E2xx — парсер CPython.
    QVERIFY(ProblemLines::isSyntaxCode(QStringLiteral("E101")));
    QVERIFY(ProblemLines::isSyntaxCode(QStringLiteral("E104")));
    QVERIFY(ProblemLines::isSyntaxCode(QStringLiteral("E201")));
    QVERIFY(ProblemLines::isSyntaxCode(QStringLiteral("E299")));

    // Границы диапазона не должны считаться синтаксисом.
    QVERIFY(!ProblemLines::isSyntaxCode(QStringLiteral("E099")));
    QVERIFY(!ProblemLines::isSyntaxCode(QStringLiteral("E300")));
}

void ProblemLinesTest::lspCodesAreNotSyntax()
{
    for (const char *code : { "E0602", "W0611", "F401", "E501", "W291", "" }) {
        QVERIFY2(!ProblemLines::isSyntaxCode(QString::fromLatin1(code)), code);
    }
    QVERIFY(!ProblemLines::isSyntaxCode(QString()));
    QVERIFY(!ProblemLines::isSyntaxCode(QStringLiteral("E10")));
}

void ProblemLinesTest::errorGoesBeforeWarning()
{
    // Предупреждение пришло первым, но ошибка важнее — она выше в списке.
    const QVector<Line> syntax;
    const QVector<Line> lsp = {
        { QStringLiteral("W0611"), QStringLiteral("imported but unused"), 1, 2 },
        { QStringLiteral("E0602"), QStringLiteral("undefined name"), 4, 1 },
    };
    const QVector<Line> merged = ProblemLines::merge(syntax, lsp);
    QCOMPARE(merged.size(), 2);
    QCOMPARE(merged.at(0).code, QStringLiteral("E0602"));
    QCOMPARE(merged.at(1).code, QStringLiteral("W0611"));
}

void ProblemLinesTest::insideLevelSortedByLine()
{
    const QVector<Line> lsp = {
        { QStringLiteral("W0611"), QStringLiteral("b"), 9, 2 },
        { QStringLiteral("W0611"), QStringLiteral("a"), 2, 2 },
    };
    const QVector<Line> merged = ProblemLines::merge({}, lsp);
    QCOMPARE(merged.at(0).line1Based, 2);
    QCOMPARE(merged.at(1).line1Based, 9);
}

void ProblemLinesTest::emptyLspDoesNotEraseSyntax()
{
    // Синтаксическая ошибка — единственное, что мешает запуску; пустой
    // список LSP не имеет права её убрать.
    const QVector<Line> syntax = {
        { QStringLiteral("E104"), QStringLiteral("после «+» не хватает выражения"), 3, 1 },
    };
    const QVector<Line> merged = ProblemLines::merge(syntax, {});
    QCOMPARE(merged.size(), 1);
    QCOMPARE(merged.at(0).code, QStringLiteral("E104"));
    QCOMPARE(merged.at(0).line1Based, 3);
}

void ProblemLinesTest::bothLayersSurvive()
{
    // Два источника одновременно: под ячейкой — обе строки, в правильном
    // порядке (синтаксис выше, если это тоже ошибка).
    const QVector<Line> syntax = {
        { QStringLiteral("E201"), QStringLiteral("invalid syntax"), 3, 1 },
    };
    const QVector<Line> lsp = {
        { QStringLiteral("W0611"), QStringLiteral("imported but unused"), 1, 2 },
    };
    const QVector<Line> merged = ProblemLines::merge(syntax, lsp);
    QCOMPARE(merged.size(), 2);
    QCOMPARE(merged.at(0).code, QStringLiteral("E201"));
    QCOMPARE(merged.at(1).code, QStringLiteral("W0611"));
    // Сортировка не должна терять ни одной строки и подменять текст.
    QCOMPARE(merged.at(0).message, QStringLiteral("invalid syntax"));
    QCOMPARE(merged.at(1).message, QStringLiteral("imported but unused"));
}

QTEST_MAIN(ProblemLinesTest)
#include "problemlines_test.moc"
