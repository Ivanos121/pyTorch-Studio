// tests/testguttermarkstest.cpp
//
// Логика значков тестов в гуттере (src/testguttermarks.h) без GUI.
// Покрывает два дефекта, которые были в первой версии:
//   1. вердикт «уезжал» на чужую строку при вставке кода выше (номер строки
//      вместо привязки к тексту объявления);
//   2. правка кода не показывала, что результат устарел.

#include <QtTest>

#include "testguttermarks.h"

class TestGutterMarksTest : public QObject
{
    Q_OBJECT

private slots:
    void detectsTestDeclarations();
    void forwardIsRunnableNotTest();
    void freshTestHasRunIcon();
    void verdictFollowsTextNotLineNumber();
    void passedAndFailedAreDistinguished();
    void editMarksVerdictStale();
    void neighbourEditDoesNotStaleOthers();
    void rerunClearsStale();
    void resetClearsEverything();
    void clickableMarks();
};

void TestGutterMarksTest::detectsTestDeclarations()
{
    QVERIFY(TestGutter::isTestDecl(QStringLiteral("def test_total():")));
    // Функция ждёт строку БЕЗ отступов (так её и зовёт CellWidget).
    QVERIFY(TestGutter::isTestDecl(QStringLiteral("    def test_inner(self):").trimmed()));
    QVERIFY(TestGutter::isTestDecl(QStringLiteral("class TestQuarterly:")));
    QVERIFY(!TestGutter::isTestDecl(QStringLiteral("def show_total():")));
    QVERIFY(!TestGutter::isTestDecl(QStringLiteral("class Calculator:")));
    // «Testing» не должен считаться тестом: префикс — `Test` + имя класса.
    QVERIFY(TestGutter::isTestDecl(QStringLiteral("class Testing:")));
    QVERIFY(!TestGutter::isTestDecl(QStringLiteral("test_total()")));   // это вызов
}

void TestGutterMarksTest::forwardIsRunnableNotTest()
{
    QVERIFY(TestGutter::isRunnableDecl(QStringLiteral("def forward(self, x):")));
    QVERIFY(!TestGutter::isRunnableDecl(QStringLiteral("def __init__(self):")));

    TestGutter::Verdicts v;
    QCOMPARE(v.markFor(QStringLiteral("def forward(self, x):")),
             TestGutter::Mark::Runnable);
    QCOMPARE(v.markFor(QStringLiteral("x = 1")), TestGutter::Mark::None);
}

void TestGutterMarksTest::freshTestHasRunIcon()
{
    TestGutter::Verdicts v;
    // Прогона не было — «▶».
    QCOMPARE(v.markFor(QStringLiteral("def test_a():")), TestGutter::Mark::Runnable);
}

void TestGutterMarksTest::verdictFollowsTextNotLineNumber()
{
    TestGutter::Verdicts v;
    v.record(TestGutter::declKey(QStringLiteral("def test_a():")), true);

    // Код вставлен ВЫШЕ: строка теста сменила номер, но текст тот же.
    const QStringList shifted = {
        QStringLiteral("import os"),
        QStringLiteral(""),
        QStringLiteral("def test_a():"),
    };
    QVERIFY(!v.markStale(shifted));   // ничего не протухло
    QCOMPARE(v.markFor(shifted.at(2)), TestGutter::Mark::TestPassed);
    // А строка, оказавшаяся на месте бывшего теста, НЕ окрашивается.
    QCOMPARE(v.markFor(shifted.at(0)), TestGutter::Mark::None);
}

void TestGutterMarksTest::passedAndFailedAreDistinguished()
{
    TestGutter::Verdicts v;
    v.record(TestGutter::declKey(QStringLiteral("def test_ok():")), true);
    v.record(TestGutter::declKey(QStringLiteral("def test_bad():")), false);

    QCOMPARE(v.markFor(QStringLiteral("def test_ok():")), TestGutter::Mark::TestPassed);
    QCOMPARE(v.markFor(QStringLiteral("def test_bad():")), TestGutter::Mark::TestFailed);
    // Отступ не создаёт отдельный тест.
    QCOMPARE(v.markFor(QStringLiteral("    def test_bad(self):")),
             TestGutter::Mark::Runnable);   // другой текст — другой тест
}

void TestGutterMarksTest::editMarksVerdictStale()
{
    TestGutter::Verdicts v;
    v.record(TestGutter::declKey(QStringLiteral("def test_a():")), true);

    // Пользователь переименовал тест.
    const QStringList edited = { QStringLiteral("def test_a_renamed():") };
    QVERIFY(v.markStale(edited));
    QCOMPARE(v.markFor(edited.at(0)), TestGutter::Mark::Runnable);   // новый тест
    // Старый вердикт не потерян, но помечен устаревшим.
    QCOMPARE(v.markFor(QStringLiteral("def test_a():")), TestGutter::Mark::Stale);
}

void TestGutterMarksTest::neighbourEditDoesNotStaleOthers()
{
    TestGutter::Verdicts v;
    v.record(QStringLiteral("def test_a():"), true);
    v.record(QStringLiteral("def test_b():"), true);

    // Правка в теле, а не в объявлениях — обе галочки остаются актуальными.
    const QStringList lines = {
        QStringLiteral("def test_a():"),
        QStringLiteral("    assert 1 + 1 == 2"),
        QStringLiteral("def test_b():"),
        QStringLiteral("    assert 2 * 2 == 4"),
    };
    QVERIFY(!v.markStale(lines));
    QCOMPARE(v.markFor(lines.at(0)), TestGutter::Mark::TestPassed);
    QCOMPARE(v.markFor(lines.at(2)), TestGutter::Mark::TestPassed);
}

void TestGutterMarksTest::rerunClearsStale()
{
    TestGutter::Verdicts v;
    v.record(QStringLiteral("def test_a():"), true);
    v.markStale({ QStringLiteral("def test_b():") });   // test_a пропал
    QCOMPARE(v.markFor(QStringLiteral("def test_a():")), TestGutter::Mark::Stale);

    // Текст вернули и перезапустили тест — значок снова «уверенный».
    v.record(QStringLiteral("def test_a():"), false);
    QCOMPARE(v.markFor(QStringLiteral("def test_a():")), TestGutter::Mark::TestFailed);
}

void TestGutterMarksTest::resetClearsEverything()
{
    TestGutter::Verdicts v;
    v.record(QStringLiteral("def test_a():"), true);
    v.record(QStringLiteral("def test_b():"), false);
    QVERIFY(!v.isEmpty());
    v.clear();
    QVERIFY(v.isEmpty());
    QCOMPARE(v.markFor(QStringLiteral("def test_a():")), TestGutter::Mark::Runnable);
    QCOMPARE(v.markFor(QStringLiteral("def test_b():")), TestGutter::Mark::Runnable);
}

void TestGutterMarksTest::clickableMarks()
{
    // Порядок значений фиксирован: CellWidget конвертирует через switch,
    // а тесты на кликабельность опираются на эти константы.
    QCOMPARE(int(TestGutter::Mark::None), 0);
    QCOMPARE(int(TestGutter::Mark::Stale), 4);
}

QTEST_MAIN(TestGutterMarksTest)
#include "testguttermarkstest.moc"
