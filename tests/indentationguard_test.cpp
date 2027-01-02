// indentationguard_test.cpp
// Страж отступов: сохранение не должно затирать файл кодом без отступов.
//
// Заказчик опасается именно этого сценария: отступы «где-то теряются», а
// Ctrl+S записывает сломанный код поверх рабочего .ipynb. Тест фиксирует
// правила барьера: «было > 0, стало 0» — это блокировка, а не предупреждение.
//
// Запуск:
//   cmake --build build/local-debug --target indentationguard-tests
//   QT_QPA_PLATFORM=offscreen ./build/local-debug/indentationguard-tests

#include "indentationguard.h"

#include <QTest>

using namespace IndentationGuard;

class IndentationGuardTest : public QObject
{
    Q_OBJECT

private slots:
    void countsOnlyRealIndentedLines();
    void countsAcrossChunks();
    void noIndentsIsOk();
    void preservedIndentsIsOk();
    void growthIsOk();
    void lostIndentsBlocksSave();
    void heavyDropIsSuspicious();
    void smallEditIsOk();
    void realPythonSample();
};

void IndentationGuardTest::countsOnlyRealIndentedLines()
{
    const QString code =
        "def f():\n"          // 0 — без отступа
        "    return 1\n"      // 1
        "\n"                  // пустая — не считается
        "    \n"              // только пробелы — не считается
        "\tpass\n";           // таб — считается
    QCOMPARE(countIndentedLines(code), 2);
}

void IndentationGuardTest::countsAcrossChunks()
{
    QCOMPARE(countIndentedLines(QStringList{
                 QStringLiteral("    a\n"), QStringLiteral("b\n"),
                 QStringLiteral("  c\n")}),
             2);
}

void IndentationGuardTest::noIndentsIsOk()
{
    QCOMPARE(check(0, 0).verdict, Verdict::Ok);
    // Добавили отступ — это не потеря.
    QCOMPARE(check(0, 5).verdict, Verdict::Ok);
}

void IndentationGuardTest::preservedIndentsIsOk()
{
    QCOMPARE(check(71, 71).verdict, Verdict::Ok);
    QCOMPARE(check(71, 90).verdict, Verdict::Ok);
}

void IndentationGuardTest::growthIsOk()
{
    QCOMPARE(check(10, 30).verdict, Verdict::Ok);
}

void IndentationGuardTest::lostIndentsBlocksSave()
{
    // Главный случай: файл был с блоками, а пишем без единого отступа.
    const Result r = check(71, 0);
    QCOMPARE(r.verdict, Verdict::Lost);
    QVERIFY(!r.message.isEmpty());
    QVERIFY(r.message.contains(QStringLiteral("71")));
}

void IndentationGuardTest::heavyDropIsSuspicious()
{
    // Было 60, стало 5 — просело больше чем втрое.
    const Result r = check(60, 5);
    QCOMPARE(r.verdict, Verdict::Suspicious);
    QVERIFY(!r.message.isEmpty());
}

void IndentationGuardTest::smallEditIsOk()
{
    // Убрали один блок из десяти — правка, а не поломка.
    QCOMPARE(check(30, 20).verdict, Verdict::Ok);
    QCOMPARE(check(3, 1).verdict, Verdict::Ok);
}

// Проверка на кусках кода, а не на числах: так работает реальное сохранение.
void IndentationGuardTest::realPythonSample()
{
    const QString before = QStringLiteral(
        "class Logger:\n"
        "    def __init__(self):\n"
        "        self.out = []\n");
    const QString broken = QStringLiteral(
        "class Logger:\n"
        "def __init__(self):\n"
        "self.out = []\n");

    QCOMPARE(check(QStringList{before}, QStringList{before}).verdict, Verdict::Ok);
    QCOMPARE(check(QStringList{before}, QStringList{broken}).verdict, Verdict::Lost);
}

QTEST_MAIN(IndentationGuardTest)
#include "indentationguard_test.moc"
