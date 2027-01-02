// tests/testtemplate_test.cpp
//
// Генератор заготовки тестов (src/testtemplate.h) без GUI.
// Проверяем правила, которые делают шаблон полезным:
//   * только объявления верхнего уровня (вложенные — не тесты);
//   * служебные імена на `_` пропускаются;
//   * класс даёт smoke-тест, функция — тест на результат;
//   * пустой вход даёт пустой результат (вызывающий покажет ошибку).

#include <QtTest>

#include "testtemplate.h"

class TestTemplateTest : public QObject
{
    Q_OBJECT

private slots:
    void findsTopLevelDeclarations();
    void skipsNestedAndUnderscored();
    void buildFunctionTemplate();
    void buildClassSmokeTemplate();
    void emptySourceGivesEmptyResult();
    void resultTextEndsWithNewline();
};

void TestTemplateTest::findsTopLevelDeclarations()
{
    const auto r = TestTemplate::scan(QStringLiteral(
        "def total():\n"
        "    return 1\n"
        "class Calc:\n"
        "    pass\n"));
    QCOMPARE(r.functions, QStringList() << QStringLiteral("total"));
    QCOMPARE(r.classes, QStringList() << QStringLiteral("Calc"));
    QVERIFY(!r.isEmpty());
}

void TestTemplateTest::skipsNestedAndUnderscored()
{
    const auto r = TestTemplate::scan(QStringLiteral(
        "def _helper():\n"
        "    pass\n"
        "class Calc:\n"
        "    def metode(self):\n"
        "        pass\n"
        "def outer():\n"
        "    def nermost():\n"
        "        pass\n"));
    // _helper пропущен, metode — внутри класса (отступ), nermost — внутри.
    QCOMPARE(r.functions, QStringList() << QStringLiteral("outer"));
    QCOMPARE(r.classes, QStringList() << QStringLiteral("Calc"));
    QVERIFY(!r.functions.contains(QStringLiteral("_helper")));
    QVERIFY(!r.functions.contains(QStringLiteral("metode")));
}

void TestTemplateTest::buildFunctionTemplate()
{
    TestTemplate::Result r;
    r.functions << QStringLiteral("revenue");
    const QString text = TestTemplate::build(r, 3);

    QVERIFY(text.contains(QStringLiteral("ячейки №3")));
    QVERIFY(text.contains(QStringLiteral("def test_revenue():")));
    QVERIFY(text.contains(QStringLiteral("result = revenue()")));
    QVERIFY(text.contains(QStringLiteral("assert result is not None")));
}

void TestTemplateTest::buildClassSmokeTemplate()
{
    TestTemplate::Result r;
    r.classes << QStringLiteral("RevenueMetrcs");
    const QString text = TestTemplate::build(r, 1);

    QVERIFY(text.contains(QStringLiteral("def test_RevenueMetrcs_smoke():")));
    QVERIFY(text.contains(QStringLiteral("obj = RevenueMetrcs()")));
}

void TestTemplateTest::emptySourceGivesEmptyResult()
{
    QVERIFY(TestTemplate::scan(QStringLiteral("x = 1\nprint(x)\n")).isEmpty());
    QVERIFY(TestTemplate::scan(QString()).isEmpty());
}

void TestTemplateTest::resultTextEndsWithNewline()
{
    TestTemplate::Result r;
    r.functions << QStringLiteral("f");
    const QString text = TestTemplate::build(r, 1);
    QVERIFY(text.endsWith(QLatin1Char('\n')));
    // Без двойных пустых строчек в конце журнал.
    QVERIFY(!text.endsWith(QStringLiteral("\n\n")));
}

QTEST_MAIN(TestTemplateTest)
#include "testtemplate_test.moc"
