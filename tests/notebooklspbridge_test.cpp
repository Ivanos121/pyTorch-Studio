// notebooklspbridge_test.cpp
// Тесты чистой логики обратного маппинга диагностик блокнота
// (CellLineMap::overlayLineToLocal).
//
// Полный класс NotebookLspBridge зависит от Neuro_programm (friend-доступ),
// поэтому в тестовом бинарнике проверяем только статические части и
// контракт mapOverlayLine(), который отвечает за корректность переноса
// диагностики в нужную ячейку.
//
// Запуск:  QT_QPA_PLATFORM=offscreen ./build/local-debug/notebooklsp-tests

#include "notebookdocument.h"
#include "virtualdocumentmanager.h"
#include "celllinemap.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QTest>

namespace {
QString fixturesDir()
{
    const QByteArray env = qgetenv("NOTES_FIXTURES");
    if (!env.isEmpty())
        return QString::fromLocal8Bit(env);
    return QStringLiteral("/home/elf/zcc/z1/nout_tests");
}
} // namespace

// CellLineMap::overlayLineToLocal — чистая функция без зависимостей от
// Neuro_programm; NotebookLspBridge делегирует ей реализацию.
class NotebookLspBridgeTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void mapLineInContextRejected();
    void mapLineInCellAccepted();
    void mapLineNegativeRejected();
    void mapLineAtFirstCellNoContext();

    void sourceMapOffsetsAreConsistent();

private:
    NotebookDocument loadFixture(const QString &name);
};

void NotebookLspBridgeTest::initTestCase()
{
    QVERIFY(QFileInfo(fixturesDir()).isDir());
}

NotebookDocument NotebookLspBridgeTest::loadFixture(const QString &name)
{
    NotebookDocument doc;
    doc.loadFromFile(QDir(fixturesDir()).absoluteFilePath(name));
    return doc;
}

// Строка внутри «замороженного контекста» (выше ячейки) не должна
// превращаться в диагностику ячейки: иначе ошибка из первой ячейки
// подсветится в каждом нижестоящем блоке.
void NotebookLspBridgeTest::mapLineInContextRejected()
{
    int local = -1;
    QVERIFY(!CellLineMap::overlayLineToLocal(0, 10, &local));
    QVERIFY(!CellLineMap::overlayLineToLocal(9, 10, &local));
    QCOMPARE(local, -1);
}

// Строки самой ячейки (начиная с contextLineCount) маппятся в localLine.
void NotebookLspBridgeTest::mapLineInCellAccepted()
{
    int local = -1;
    QVERIFY(CellLineMap::overlayLineToLocal(10, 10, &local));
    QCOMPARE(local, 0);        // первая строка ячейки

    QVERIFY(CellLineMap::overlayLineToLocal(13, 10, &local));
    QCOMPARE(local, 3);        // четвёртая строка ячейки

    // без выходного указателя функция не падает
    QVERIFY(CellLineMap::overlayLineToLocal(15, 10, nullptr));
}

void NotebookLspBridgeTest::mapLineNegativeRejected()
{
    int local = -1;
    QVERIFY(!CellLineMap::overlayLineToLocal(-1, 5, &local));
    QVERIFY(!CellLineMap::overlayLineToLocal(-100, 0, &local));
}

// Первая кодовая ячейка: контекста нет, любая строка ≥ 0 — её собственная.
void NotebookLspBridgeTest::mapLineAtFirstCellNoContext()
{
    int local = -1;
    QVERIFY(CellLineMap::overlayLineToLocal(0, 0, &local));
    QCOMPARE(local, 0);
    QVERIFY(CellLineMap::overlayLineToLocal(7, 0, &local));
    QCOMPARE(local, 7);
}

// Консистентность SourceMap: overlay-строки ячейки N+1 распадаются на
// «контекст N» + «код N+1», и ни одна строка не теряется и не дублируется.
void NotebookLspBridgeTest::sourceMapOffsetsAreConsistent()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    QCOMPARE(doc.cellCount(), 4);

    VirtualDocumentManager vdm;
    vdm.rebuild(doc);

    // Ячейка 2 (третья по счёту, индексы 0..3, markdown = 0).
    const auto overlay = vdm.buildCellOverlay(2);
    QVERIFY(overlay.valid);
    QVERIFY(overlay.contextLineCount > 0);

    const QVector<CellRange> &ranges = vdm.ranges();
    const CellRange &range = ranges.at(2);

    // Все overlay-строки ячейки (>= contextLineCount) должны соответствовать
    // её собственным строкам в SourceMap.
    const int docLines = vdm.virtualLines().size();
    Q_UNUSED(docLines);
    for (int local = 0; local < range.lineCount; ++local) {
        const int overlayLine = overlay.contextLineCount + local;
        int mapped = -1;
        QVERIFY(CellLineMap::overlayLineToLocal(overlayLine,
                                                  overlay.contextLineCount,
                                                  &mapped));
        QCOMPARE(mapped, local);

        // Прямой маппинг SourceMap должен привести к той же ячейке.
        const int virtualLine = vdm.virtualLineFor(2, local);
        QVERIFY(virtualLine >= 0);
        const VirtualLocation loc = vdm.mapVirtualLine(virtualLine);
        QVERIFY(loc.valid);
        QCOMPARE(loc.cellIndex, 2);
        QCOMPARE(loc.localLine, local);
    }

    // Строк над ячейкой столько, сколько мы объявили контекстом.
    int contextAbove = 0;
    for (const CellRange &r : ranges) {
        if (r.cellIndex >= 2 || r.markerLine < 0)
            continue;
        contextAbove += r.lineCount;
    }
    QCOMPARE(overlay.contextLineCount, contextAbove);
}

QTEST_MAIN(NotebookLspBridgeTest)
#include "notebooklspbridge_test.moc"
