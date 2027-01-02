// celljsonview_test.cpp
//
// Режим просмотра «Json»: вид ячейки должен полностью совпадать с разметкой
// её объекта в .ipynb (скобки, отступы, "source": [ "...\n" ]). Тест проверяет
// именно текст, а не пиксели: подсветка — украшение, разметка — контракт.

#include <QtTest/QtTest>

#include "celljsonview.h"
#include "notebookdocument.h"

class CellJsonViewTest : public QObject
{
    Q_OBJECT

private slots:
    void renderMarkdownCellMatchesFile();
    void renderCodeCellHasExecutionCountAndOutputs();
    void parseReturnsSameSource();
    void parseRejectsBrokenJson();
    void parseRejectsCellTypeChange();
    void joinSourceStringAndArray();
    // Отступ в виде Json — 2 пробела на уровень, как в .ipynb и Kate.
    void renderIndentsTwoSpacesPerLevel();
};

// Рендер markdown-ячейки — ровно как объект в .ipynb.
void CellJsonViewTest::renderMarkdownCellMatchesFile()
{
    QJsonObject cell;
    // Порядок ключей как в .ipynb: QJsonObject при печати их сортирует.
    cell.insert(QStringLiteral("cell_type"), QStringLiteral("markdown"));
    cell.insert(QStringLiteral("id"), QStringLiteral("m1"));
    cell.insert(QStringLiteral("metadata"), QJsonObject());
    cell.insert(QStringLiteral("source"), QJsonArray{QStringLiteral("# Заметки")});

    const QString text = CellJsonView::render(cell);
    // QJsonDocument печатает ключи в алфавитном порядке — как и сам .ipynb,
    // который пишет NotebookDocument::toJson.
    // Отступ — 2 пробела на уровень, как в .ipynb и Kate.
    QVERIFY2(text.startsWith(QStringLiteral("{\n  \"cell_type\": \"markdown\",")),
             qPrintable(text.left(80)));
    QVERIFY2(text.contains(QStringLiteral("\"source\": [\n    \"# Заметки\"\n  ]")),
             qPrintable(text));
    QVERIFY(text.contains(QStringLiteral("\"metadata\": {}")));
    // Китайских/юникодных \uXXXX быть не должно: ensure_ascii=false.
    QVERIFY(!text.contains(QStringLiteral("\\u")));
}

void CellJsonViewTest::renderCodeCellHasExecutionCountAndOutputs()
{
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(QByteArrayLiteral(
                 "{\"cells\":[{\"cell_type\":\"code\",\"id\":\"c1\","
                 "\"execution_count\":null,\"metadata\":{},"
                 "\"outputs\":[],\"source\":[\"x = 1\\n\",\"print(x)\"]}],"
                 "\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}")),
             NotebookDocument::LoadStatus::Ok);

    const QString text = CellJsonView::render(doc.cellToJson(0));
    QVERIFY(text.contains(QStringLiteral("\"cell_type\": \"code\"")));
    QVERIFY(text.contains(QStringLiteral("\"execution_count\": null")));
    // Пустые массивы Qt печатает сокращённо — "outputs": [].
    QVERIFY2(text.contains(QStringLiteral("\"outputs\": []")), qPrintable(text));
    QVERIFY(text.contains(QStringLiteral("\"x = 1\\n\"")));
}

// render → parseEdited: текст ячейки не меняется.
void CellJsonViewTest::parseReturnsSameSource()
{
    const QString source = QStringLiteral("x = 1\nprint(x)");
    QJsonObject cell;
    cell.insert(QStringLiteral("cell_type"), QStringLiteral("code"));
    cell.insert(QStringLiteral("source"), source.toUtf8().isEmpty()
                                                   ? QJsonArray{}
                                                   : QJsonArray{QStringLiteral("x = 1\n"),
                                                                QStringLiteral("print(x)")});

    const QString text = CellJsonView::render(cell);
    const CellJsonView::ParsedEdit parsed =
        CellJsonView::parseEdited(text, QStringLiteral("code"));
    QVERIFY2(parsed.ok, qPrintable(parsed.error));
    QCOMPARE(parsed.source, source);
    QCOMPARE(parsed.cellType, QStringLiteral("code"));
}

void CellJsonViewTest::parseRejectsBrokenJson()
{
    const CellJsonView::ParsedEdit parsed =
        CellJsonView::parseEdited(QStringLiteral("{ \"source\": [ "),
                                  QStringLiteral("code"));
    QVERIFY(!parsed.ok);
    QVERIFY(!parsed.error.isEmpty());
}

void CellJsonViewTest::parseRejectsCellTypeChange()
{
    const CellJsonView::ParsedEdit parsed =
        CellJsonView::parseEdited(QStringLiteral(
                                      "{ \"cell_type\": \"markdown\","
                                      " \"source\": [\"x\"] }"),
                                  QStringLiteral("code"));
    QVERIFY(!parsed.ok);
    QVERIFY(parsed.error.contains(QStringLiteral("cell_type")));
}

void CellJsonViewTest::joinSourceStringAndArray()
{
    QCOMPARE(CellJsonView::joinSourceValue(QJsonValue(QStringLiteral("ab"))),
             QStringLiteral("ab"));
    QCOMPARE(CellJsonView::joinSourceValue(
                 QJsonValue(QJsonArray{QStringLiteral("a\n"),
                                       QStringLiteral("b")})),
             QStringLiteral("a\nb"));
}

// Геометрия вида «Json»: 2 пробела на уровень (как nbformat/Kate), пустые
// контейнеры — в одну строку. Это то, что пользователь сверяет глазами
// с файлом.
void CellJsonViewTest::renderIndentsTwoSpacesPerLevel()
{
    QJsonObject cell;
    cell.insert(QStringLiteral("cell_type"), QStringLiteral("code"));
    cell.insert(QStringLiteral("metadata"), QJsonObject());
    cell.insert(QStringLiteral("source"),
                QJsonArray{QStringLiteral("    x = 1\n")});

    const QString text = CellJsonView::render(cell);
    // Уровень 1 (ключи объекта ячейки) — ровно один шаг = 2 пробела.
    QVERIFY2(text.contains(QLatin1String("\n  \"cell_type\": \"code\"")), qPrintable(text));
    QVERIFY2(!text.contains(QLatin1String("\n \"cell_type\"")), qPrintable(text));
    // Уровень 2 ("source": [ → элементы массива) — 4 пробела.
    QVERIFY2(text.contains(QLatin1String("\n    \"    x = 1\\n\"")), qPrintable(text));
    // Пустой объект — в одну строку, без переноса.
    QVERIFY2(text.contains(QLatin1String("\"metadata\": {}")), qPrintable(text));
}

QTEST_MAIN(CellJsonViewTest)
#include "celljsonview_test.moc"
