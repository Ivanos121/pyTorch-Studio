// tests/outputblocksize_test.cpp
//
// Высота блока вывода в карточке (src/outputblocksize.h) — чистая математика.
//
// РЕГРЕССИИ, ради которых тест существует:
//  * высота считалась как document()->size().height(), а до первой раскладки
//    это ЧИСЛО СТРОК, не пиксели. Трейсбек получал 40 px и обрезался по концу
//    первой строки — описание ошибки становилось нечитаемым;
//  * потолок 200 px не учитывал padding 6+6 из QSS, и последняя видимая
//    строка обрезалась посередине.

#include <QtTest>

#include <QTextDocument>

#include "outputblocksize.h"

class OutputBlockSizeTest : public QObject
{
    Q_OBJECT

private slots:
    void documentHeightIsPixelsNotLines();
    void emptyDocumentIsOneLine();
    void nullDocumentDoesNotCrash();
    void shortTracebackFitsWithoutScroll();
    void tallTracebackIsCappedTerriblyByCap();
    void paddingIsSubtractedFromCap();
    void heightIsAlwaysMultipleOfLinesPlusChrome();
};

void OutputBlockSizeTest::documentHeightIsPixelsNotLines()
{
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("a\nb\nc"));
    const int h = OutputBlockSize::documentHeightPx(&doc, 15);
    QVERIFY2(h >= 45, qPrintable(QString::number(h)));
    // Главная проверка: не «3» вместо «~45».
    QVERIFY2(h != doc.blockCount(), "высота не должна быть числом строк");
}

void OutputBlockSizeTest::emptyDocumentIsOneLine()
{
    QTextDocument doc;
    const int h = OutputBlockSize::documentHeightPx(&doc, 15);
    QVERIFY2(h > 0, "пустой блок не должен схлопываться в ноль");
    QVERIFY(h <= 30);
}

void OutputBlockSizeTest::nullDocumentDoesNotCrash()
{
    QCOMPARE(OutputBlockSize::documentHeightPx(nullptr, 15), 15);
    QVERIFY(OutputBlockSize::documentHeightPx(nullptr, 0) > 0);
}

void OutputBlockSizeTest::shortTracebackFitsWithoutScroll()
{
    // Две строки при lineH=15 и chrome=12: 2*15+12 = 42.
    QCOMPARE(OutputBlockSize::compute(30, 15, 200, 12), 42);
}

void OutputBlockSizeTest::tallTracebackIsCappedTerriblyByCap()
{
    // 60 строк — намного больше потолка. Высота не превышает потолок.
    const int h = OutputBlockSize::compute(60 * 15, 15, 200, 12);
    QVERIFY2(h <= 200, qPrintable(QString::number(h)));
    // И при этом используется почти весь потолок, а не одна строка.
    QVERIFY2(h >= 180, qPrintable(QString::number(h)));
}

void OutputBlockSizeTest::paddingIsSubtractedFromCap()
{
    // РЕГРЕССИЯ: раньше в 200 px помещалось 188 px текста, и последняя
    // строка обрезалась. Теперь высота кратна строке с учётом padding.
    const int h = OutputBlockSize::compute(60 * 15, 15, 200, 12);
    QCOMPARE((h - 12) % 15, 0);
    // Строк внутри — ровно столько, сколько влезает в (200-12).
    QCOMPARE((h - 12) / 15, (200 - 12) / 15);
}

void OutputBlockSizeTest::heightIsAlwaysMultipleOfLinesPlusChrome()
{
    for (int lines = 1; lines <= 20; ++lines) {
        const int h = OutputBlockSize::compute(lines * 15, 15, 10000, 12);
        QCOMPARE((h - 12) % 15, 0);
        QCOMPARE((h - 12) / 15, lines);
    }
}

QTEST_MAIN(OutputBlockSizeTest)
#include "outputblocksize_test.moc"
