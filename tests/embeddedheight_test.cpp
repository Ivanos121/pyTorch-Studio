// tests/embeddedheight_test.cpp
//
// Высота «окна просмотра» ячейки (src/embeddedheight.h) — чистая математика.
//
// РЕГРЕССИЯ, ради которой тест существует: высота считалась как
// document()->size().height(), а до первой раскладки это НЕ пиксели, а число
// строк. В живом приложении получалось blocks=3 / size().height()=3 при
// строке 15 px, карточка схлопывалась в 17 px, и было видно 2–3 строки
// вместо десяти. Тест держит два требования интерфейса:
//   * в карточке ВСЕГДА видно не меньше kVisibleLines строк;
//   * длинный код упирается в порог, и тогда включается прокрутка.

#include <QtTest>

#include <QTextDocument>

#include "embeddedheight.h"

class EmbeddedHeightTest : public QObject
{
    Q_OBJECT

private slots:
    void emptyDocumentIsOneLine();
    void documentHeightIsPixelsNotLines();
    void alwaysShowsTenLinesEvenForShortCode();
    void tallContentIsCappedByThreshold();
    void needsScrollOnlyAboveThreshold();
    void zeroLineHeightDoesNotReturnZero();
    void visibleLinesIsTen();
};

void EmbeddedHeightTest::emptyDocumentIsOneLine()
{
    QTextDocument doc;
    // Пустой документ: не ноль (иначе карточка исчезнет), и порядок величины —
    // одна строка. Точное значение Qt даёт чуть больше nomиналной высоты
    // строки (17 при 15 px) из-за высоты пустого блока, поэтому проверяем
    // диапазон, а не равенство.
    const int empty = EmbeddedHeight::documentHeightPx(&doc, 15);
    QVERIFY2(empty >= 15 && empty <= 25, qPrintable(QString::number(empty)));
    QCOMPARE(EmbeddedHeight::documentHeightPx(nullptr, 15), 15);
}

void EmbeddedHeightTest::documentHeightIsPixelsNotLines()
{
    // Главная проверка: 3 строки должны дать ~45 px, а не 3.
    // Именно здесь раньше возвращалось число строк.
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("a\nb\nc"));
    const int h = EmbeddedHeight::documentHeightPx(&doc, 15);
    QVERIFY2(h >= 45, qPrintable(QStringLiteral("height=%1, ожидалось >=45").arg(h)));
    QVERIFY2(h != doc.blockCount(), "высота не должна совпадать с числом строк");
}

void EmbeddedHeightTest::alwaysShowsTenLinesEvenForShortCode()
{
    const int lineH = 15;
    const int tenLines = EmbeddedHeight::kVisibleLines * lineH;   // 150

    // Одна строка кода -> всё равно окно в 10 строк.
    const auto r = EmbeddedHeight::compute(lineH, lineH, 350, 0);
    QVERIFY2(r.height >= tenLines,
             qPrintable(QStringLiteral("height=%1 < %2").arg(r.height).arg(tenLines)));
    QVERIFY(!r.needsScroll);
}

void EmbeddedHeightTest::tallContentIsCappedByThreshold()
{
    const int lineH = 15;
    const int threshold = 350;
    // 100 строк — намного больше порога.
    const auto r = EmbeddedHeight::compute(100 * lineH, lineH, threshold, 0);
    QCOMPARE(r.height, threshold);
    QVERIFY(r.needsScroll);
}

void EmbeddedHeightTest::needsScrollOnlyAboveThreshold()
{
    const int lineH = 15;
    const int threshold = 350;
    // Контент ровно по порогу — прокрутка не нужна.
    const auto fits = EmbeddedHeight::compute(threshold, lineH, threshold, 0);
    QVERIFY(!fits.needsScroll);
    QCOMPARE(fits.height, threshold);

    // На строку больше — уже нужна.
    const auto over = EmbeddedHeight::compute(threshold + lineH, lineH, threshold, 0);
    QVERIFY(over.needsScroll);
}

void EmbeddedHeightTest::zeroLineHeightDoesNotReturnZero()
{
    // Защита от деления/умножения на 0 в ранней инициализации шрифта.
    QVERIFY(EmbeddedHeight::documentHeightPx(nullptr, 0) > 0);
    const auto r = EmbeddedHeight::compute(0, 0, 350, 0);
    QVERIFY(r.height > 0);
}

void EmbeddedHeightTest::visibleLinesIsTen()
{
    // Требование интерфейса: 10 строк в карточке.
    QCOMPARE(EmbeddedHeight::kVisibleLines, 10);
}

QTEST_MAIN(EmbeddedHeightTest)
#include "embeddedheight_test.moc"
