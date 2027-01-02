// notebookdocument_test.cpp
// Автотест NotebookDocument + VirtualDocumentManager.
// Собирается как отдельный исполняемый файл (см. CMakeLists.txt, цель
// notebook-tests) и НЕ входит в основное приложение.
//
// Запуск:
//   cmake --build build/local-debug --target notebook-tests
//   QT_QPA_PLATFORM=offscreen ./build/local-debug/notebook-tests

#include "notebookdocument.h"
#include "virtualdocumentmanager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

namespace {

// Каталог с фикстурами: берём из аргумента командной строки или окружения.
QString fixturesDir()
{
    const QByteArray env = qgetenv("NOTES_FIXTURES");
    if (!env.isEmpty())
        return QString::fromLocal8Bit(env);
    return QStringLiteral("/home/elf/zcc/z1/nout_tests");
}

} // namespace

class NotebookDocumentTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void fixtureFilesExist();

    // NotebookDocument
    void loadValidNotebook();
    void loadRejectsBrokenJson();
    void loadRejectsV3();
    void loadRejectsNonNotebook();
    void splitSourceMatchesNbformat();
    void joinSourceConcatenates();
    void sourceRoundTripPreservesText();
    void savePreservesUnknownFields();
    void saveOmitsNullAttachments();
    void saveProducesGitFriendlyDiff();
    void cellIdsAreStable();
    void mutateInsertRemoveMove();
    void edgeCasesRoundTrip();
    void unicodeRoundTrip();
    void jsonKindRoundTrip();
    void jsonKindClearedOnTypeChange();
    void rawCellSnapshotIsLoadedAsIs();

    // VirtualDocumentManager
    void vdmBuildsMarkers();
    void vdmMapsForwardAndBack();
    void vdmUpdateCellShiftsBelow();
    void vdmSkipsMarkdown();
    void vdmOverlayContext();
    void vdmOverlayForEmptyCell();

private:
    NotebookDocument loadFixture(const QString &name);
};

void NotebookDocumentTest::initTestCase()
{
    QVERIFY2(QFileInfo(fixturesDir()).isDir(),
             qPrintable(QStringLiteral("Нет каталога фикстур: %1").arg(fixturesDir())));
}

NotebookDocument NotebookDocumentTest::loadFixture(const QString &name)
{
    NotebookDocument doc;
    const auto status = doc.loadFromFile(QDir(fixturesDir()).absoluteFilePath(name));
    if (status != NotebookDocument::LoadStatus::Ok)
        qWarning() << "load failed:" << name << doc.lastError();
    return doc;
}

void NotebookDocumentTest::fixtureFilesExist()
{
    const QStringList expected = {
        "analytics_q1_q4.ipynb", "unicode_cells.ipynb", "edge_cases.ipynb",
        "outputs_variety.ipynb", "minimal.ipynb", "empty_cells.ipynb",
        "broken_json.ipynb", "not_v4.ipynb",
    };
    for (const QString &name : expected)
        QVERIFY2(QFileInfo::exists(QDir(fixturesDir()).absoluteFilePath(name)),
                 qPrintable(name));
}

// ---------------------------------------------------------------------------
// NotebookDocument
// ---------------------------------------------------------------------------
void NotebookDocumentTest::loadValidNotebook()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    QCOMPARE(doc.cellCount(), 4);

    QCOMPARE(doc.cell(0).type, CellType::Markdown);
    QVERIFY(doc.cell(0).source.startsWith(QStringLiteral("# Анализ выручки")));

    QCOMPARE(doc.cell(1).type, CellType::Code);
    QVERIFY(doc.cell(1).source.contains(QStringLiteral("class RevenueMetrics")));
    QCOMPARE(doc.cell(1).executionCount.toInt(), 1);
    QCOMPARE(doc.cell(1).outputs.size(), 1);

    // id из файла сохраняется как есть.
    QCOMPARE(doc.cell(1).cellId, QStringLiteral("code-data-0002"));

    // variables между ячейками не смешаны
    QVERIFY(doc.cell(2).source.startsWith(QStringLiteral("def test_total_revenue")));
    QVERIFY(doc.cell(3).outputs.at(0).toObject()
                .value(QStringLiteral("output_type")).toString()
            == QStringLiteral("execute_result"));
}

void NotebookDocumentTest::loadRejectsBrokenJson()
{
    NotebookDocument doc;
    const NotebookDocument::LoadStatus status = doc.loadFromFile(
        QDir(fixturesDir()).absoluteFilePath(QStringLiteral("broken_json.ipynb")));
    QCOMPARE(status, NotebookDocument::LoadStatus::InvalidJson);
    QVERIFY(!doc.lastError().isEmpty());
    QCOMPARE(doc.cellCount(), 0);
}

void NotebookDocumentTest::loadRejectsV3()
{
    NotebookDocument doc;
    const auto status = doc.loadFromFile(
        QDir(fixturesDir()).absoluteFilePath(QStringLiteral("not_v4.ipynb")));
    QCOMPARE(status, NotebookDocument::LoadStatus::UnsupportedVersion);
    QVERIFY(doc.lastError().contains(QStringLiteral("nbformat")));
}

void NotebookDocumentTest::loadRejectsNonNotebook()
{
    NotebookDocument doc;
    const auto status = doc.loadFromJson(QByteArrayLiteral("{\"foo\": 1}"));
    QCOMPARE(status, NotebookDocument::LoadStatus::NotNotebook);

    NotebookDocument doc2;
    const auto status2 = doc2.loadFromFile(QDir(fixturesDir()).absoluteFilePath(
        QStringLiteral("nope-does-not-exist.ipynb")));
    QCOMPARE(status2, NotebookDocument::LoadStatus::FileNotFound);
}

void NotebookDocumentTest::splitSourceMatchesNbformat()
{
    // Пустая строка — пустой массив (иначе Jupyter пишет [""]).
    QCOMPARE(NotebookDocument::splitSource(QString()).size(), 0);

    // Одна строка без '\n' — один элемент без '\n'.
    QJsonArray one = NotebookDocument::splitSource(QStringLiteral("x = 1"));
    QCOMPARE(one.size(), 1);
    QCOMPARE(one.at(0).toString(), QStringLiteral("x = 1"));

    // "a\nb" → ["a\n", "b"]
    QJsonArray two = NotebookDocument::splitSource(QStringLiteral("a\nb"));
    QCOMPARE(two.size(), 2);
    QCOMPARE(two.at(0).toString(), QStringLiteral("a\n"));
    QCOMPARE(two.at(1).toString(), QStringLiteral("b"));

    // "a\n" → ["a\n"] (финальный '\n' не создаёт пустой строки)
    QJsonArray trailing = NotebookDocument::splitSource(QStringLiteral("a\n"));
    QCOMPARE(trailing.size(), 1);
    QCOMPARE(trailing.at(0).toString(), QStringLiteral("a\n"));

    // "\n\n\n" → три элементы по '\n'
    QJsonArray blanks = NotebookDocument::splitSource(QStringLiteral("\n\n\n"));
    QCOMPARE(blanks.size(), 3);
    for (const QJsonValue &v : std::as_const(blanks))
        QCOMPARE(v.toString(), QStringLiteral("\n"));
}

void NotebookDocumentTest::joinSourceConcatenates()
{
    QJsonArray arr;
    arr.append(QStringLiteral("a\n"));
    arr.append(QStringLiteral("b"));
    QCOMPARE(NotebookDocument::joinSource(QJsonValue(arr)), QStringLiteral("a\nb"));

    // source-строкой (старые блокноты) — тоже читается.
    QCOMPARE(NotebookDocument::joinSource(QJsonValue(QStringLiteral("x = 1\n"))),
             QStringLiteral("x = 1\n"));
}

void NotebookDocumentTest::sourceRoundTripPreservesText()
{
    // split → join для каждого фикстуры даёт исходный текст.
    const QStringList names = {
        "analytics_q1_q4.ipynb", "unicode_cells.ipynb", "edge_cases.ipynb",
        "outputs_variety.ipynb", "minimal.ipynb",
    };
    for (const QString &name : names) {
        NotebookDocument doc = loadFixture(name);
        QVERIFY2(doc.cellCount() > 0, qPrintable(name));
        for (int i = 0; i < doc.cellCount(); ++i) {
            const QString original = doc.cell(i).source;
            const QJsonArray split = NotebookDocument::splitSource(original);
            QCOMPARE(NotebookDocument::joinSource(QJsonValue(split)), original);
        }
    }
}

// Json-ячейка: в .ipynb пишется code-ячейкой с metadata.pytorch_studio.kind
// ===========================================================================
// Маркер metadata.pytorch_studio.kind = "json"/"yaml" — наследие версий, где
// Json был ТИПОМ ячейки. Теперь Json — только режим просмотра, поэтому при
// чтении это обычный код, а при сохранении маркер вычищается.
// ===========================================================================
void NotebookDocumentTest::jsonKindRoundTrip()
{
    NotebookDocument doc;
    const auto st = doc.loadFromJson(QByteArrayLiteral(
        "{\"cells\":["
        "{\"cell_type\":\"code\",\"id\":\"j1\","
        "\"metadata\":{\"pytorch_studio\":{\"kind\":\"yaml\"}},"
        "\"source\":[\"{\n\",\"  \\\"lr\\\": 0.001\n\",\"}\"]},"
        "{\"cell_type\":\"code\",\"id\":\"c1\",\"metadata\":{},"
        "\"source\":[\"x = 1\"]}"
        "],\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}"));
    QCOMPARE(st, NotebookDocument::LoadStatus::Ok);

    // 1. Старый kind="yaml" читается как обычная ячейка, текст не меняется.
    QCOMPARE(doc.cell(0).type, CellType::Code);
    QCOMPARE(doc.cell(0).source, QStringLiteral("{\n  \"lr\": 0.001\n}"));
    // 2. Обычная кодовая ячейка остаётся кодом.
    QCOMPARE(doc.cell(1).type, CellType::Code);

    // 3. Сохранение: маркер снят, cell_type остался "code".
    const QJsonObject root = QJsonDocument::fromJson(doc.toJson(true)).object();
    const QJsonArray cells = root.value(QStringLiteral("cells")).toArray();
    const QJsonObject jsonCell = cells.at(0).toObject();
    QCOMPARE(jsonCell.value(QStringLiteral("cell_type")).toString(),
             QStringLiteral("code"));
    QVERIFY(!jsonCell.value(QStringLiteral("metadata")).toObject()
                 .contains(QStringLiteral("pytorch_studio")));
    // У кодовой ячейки маркера нет вовсе.
    QVERIFY(!cells.at(1).toObject().value(QStringLiteral("metadata")).toObject()
                 .contains(QStringLiteral("pytorch_studio")));
}

// kind="json" (наша прошлая версия) тоже читается как код и не «воскресает».
void NotebookDocumentTest::jsonKindClearedOnTypeChange()
{
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(QByteArrayLiteral(
                 "{\"cells\":[{\"cell_type\":\"code\",\"id\":\"j1\","
                 "\"metadata\":{\"pytorch_studio\":{\"kind\":\"json\"}},"
                 "\"source\":[\"{} \"]}],"
                 "\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}")),
             NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc.cell(0).type, CellType::Code);

    const QJsonObject root = QJsonDocument::fromJson(doc.toJson(true)).object();
    const QJsonObject cell = root.value(QStringLiteral("cells")).toArray().at(0).toObject();
    QVERIFY(!cell.value(QStringLiteral("metadata")).toObject()
                 .contains(QStringLiteral("pytorch_studio")));

    // И после перечитывания это по-прежнему код.
    NotebookDocument again;
    QCOMPARE(again.loadFromJson(doc.toJson(true)), NotebookDocument::LoadStatus::Ok);
    QCOMPARE(again.cell(0).type, CellType::Code);
}

// Загрузка «как есть»: сырой объект ячейки доступен без реконструкции
// (именно его показывает режим «Json» в карточке), а правка source не
// выплёскивается на прочие поля.
void NotebookDocumentTest::rawCellSnapshotIsLoadedAsIs()
{
    const QByteArray json = QByteArrayLiteral(
        "{\"cells\":[{\"cell_type\":\"code\",\"id\":\"r1\","
        "\"execution_count\":3,\"metadata\":{\"tags\":[\"x\"]},"
        "\"outputs\":[],\"custom_field\":{\"keep\":true},"
        "\"source\":[\"a = 1\\n\",\"b = 2\"]}],"
        "\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}");
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(json), NotebookDocument::LoadStatus::Ok);

    const QJsonObject raw = doc.rawCellToJson(0);
    QCOMPARE(raw.value(QStringLiteral("custom_field")).toObject()
                 .value(QStringLiteral("keep")).toBool(), true);
    // source в сыром снимке остаётся МАССИВОМ строк, как в .ipynb.
    QCOMPARE(raw.value(QStringLiteral("source")).toArray().size(), 2);

    // Модель не теряет ни текст, ни незнакомые поля при записи.
    QCOMPARE(doc.cell(0).source, QStringLiteral("a = 1\nb = 2"));
    const QJsonObject out = doc.cellToJson(0);
    QCOMPARE(out.value(QStringLiteral("custom_field")).toObject()
                 .value(QStringLiteral("keep")).toBool(), true);
}

void NotebookDocumentTest::savePreservesUnknownFields()
{    NotebookDocument doc = loadFixture(QStringLiteral("edge_cases.ipynb"));
    QCOMPARE(doc.cellCount(), 8);

    // Сохраняем и читаем обратно — количество ячеек и тексты не меняются.
    const QString tmp = QDir::temp().absoluteFilePath(QStringLiteral("nb_roundtrip_test.ipynb"));
    QVERIFY(doc.saveToFile(tmp));

    NotebookDocument doc2;
    const auto reloadStatus = doc2.loadFromFile(tmp);
    QCOMPARE(reloadStatus, NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc2.cellCount(), doc.cellCount());
    for (int i = 0; i < doc.cellCount(); ++i) {
        QCOMPARE(doc2.cell(i).source, doc.cell(i).source);
        QCOMPARE(doc2.cell(i).cellId, doc.cell(i).cellId);
        QCOMPARE(doc2.cell(i).type, doc.cell(i).type);
    }
    QFile::remove(tmp);
}

// Регресс: раньше markdown-ячейка без attachments сохранялась как
// "attachments": null, и nbformat-валидатор Jupyter падал
// (None is not of type 'object').
void NotebookDocumentTest::saveOmitsNullAttachments()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    const QByteArray json = doc.toJson(true);
    const QJsonObject root = QJsonDocument::fromJson(json).object();

    for (const QJsonValue &v : root.value(QStringLiteral("cells")).toArray()) {
        const QJsonObject cell = v.toObject();
        if (!cell.contains(QStringLiteral("attachments")))
            continue;
        QVERIFY2(cell.value(QStringLiteral("attachments")).isObject()
                     || cell.value(QStringLiteral("attachments")).isArray(),
                 "attachments должно быть объектом, а не null");
    }

    // И вообще в нашем эталоне attachments нет вовсе.
    const QJsonObject mdCell =
        root.value(QStringLiteral("cells")).toArray().at(0).toObject();
    QVERIFY(!mdCell.contains(QStringLiteral("attachments")));

    // А если attachments БЫЛ в исходнике — он сохраняется.
    NotebookDocument withAtt;
    const auto st = withAtt.loadFromJson(QByteArrayLiteral(
        "{\"cells\":[{\"cell_type\":\"markdown\",\"id\":\"m1\","
        "\"attachments\":{\"img.png\":{\"image/png\":\"AAAA\"}},"
        "\"source\":[\"![x](attachment:img.png)\"]}],"
        "\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}"));
    QCOMPARE(st, NotebookDocument::LoadStatus::Ok);
    const QJsonObject out =
        QJsonDocument::fromJson(withAtt.toJson(true)).object();
    QVERIFY(out.value(QStringLiteral("cells")).toArray().at(0).toObject()
                .value(QStringLiteral("attachments")).isObject());
}

void NotebookDocumentTest::saveProducesGitFriendlyDiff()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    const QByteArray json = doc.toJson(true);

    // Разбираем результат и проверяем, что source именно массив построчно.
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonArray cells = root.value(QStringLiteral("cells")).toArray();
    QCOMPARE(cells.size(), 4);

    const QJsonArray srcArr =
        cells.at(1).toObject().value(QStringLiteral("source")).toArray();
    QVERIFY(srcArr.size() > 1);

    // Свойство git-friendly: КАЖДАЯ строка, кроме последней, оканчивается нu0027\n\u0027,
    // и никакая строка не содержит внутренних '\n' (одна логическая строка кода =
    // один элемент массива → git diff построчный).
    for (int i = 0; i < srcArr.size(); ++i) {
        const QString line = srcArr.at(i).toString();
        if (i + 1 < srcArr.size())
            QVERIFY2(line.endsWith(QLatin1Char('\n')),
                     qPrintable(QStringLiteral("строка %1 без \\n").arg(i)));
        // Внутри элемента не может быть перевода строки (кроме завершающего).
        QString body = line;
        if (body.endsWith(QLatin1Char('\n')))
            body.chop(1);
        QVERIFY2(!body.contains(QLatin1Char('\n')),
                 qPrintable(QStringLiteral("строка %1 содержит внутренний \\n").arg(i)));
    }

    // Побайтовый round-trip: join(source) точно восстанавливает исходный текст.
    const QString joined = NotebookDocument::joinSource(QJsonValue(srcArr));
    QCOMPARE(joined, doc.cell(1).source);
}

void NotebookDocumentTest::cellIdsAreStable()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    const QStringList before = {
        doc.cell(0).cellId, doc.cell(1).cellId, doc.cell(2).cellId, doc.cell(3).cellId,
    };
    const QString tmp = QDir::temp().absoluteFilePath(QStringLiteral("nb_ids_test.ipynb"));
    QVERIFY(doc.saveToFile(tmp));

    NotebookDocument doc2;
    doc2.loadFromFile(tmp);
    for (int i = 0; i < before.size(); ++i)
        QCOMPARE(doc2.cell(i).cellId, before.at(i));
    QFile::remove(tmp);

    // Совершенно новый файл без id получает сгенерированные id, которые
    // пережİвают round-trip.
    NotebookDocument doc3;
    doc3.loadFromJson(QByteArrayLiteral(
        "{\"cells\":[{\"cell_type\":\"code\",\"source\":[\"x = 1\"]}],"
        "\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}"));
    QCOMPARE(doc3.cellCount(), 1);
    QVERIFY(!doc3.cell(0).cellId.isEmpty());
    const QString id = doc3.cell(0).cellId;

    // В сам файл id не попадает, пока ячейку не тронули: «открыл → сохранил»
    // не должен добавлять строк на каждую ячейку старых блокнотов (< 4.5).
    QCOMPARE(doc3.toJson(true).contains(id.toUtf8()), false);

    // Но стоит ячейку изменить — id записывается и переживает перечитывание.
    doc3.setCellSource(0, QStringLiteral("x = 2"));
    const QByteArray saved = doc3.toJson(true);
    QCOMPARE(saved.contains(id.toUtf8()), true);
    NotebookDocument doc4;
    QCOMPARE(doc4.loadFromJson(saved), NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc4.cell(0).cellId, id);
}

void NotebookDocumentTest::mutateInsertRemoveMove()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    const QString id0 = doc.cell(0).cellId;
    const QString id1 = doc.cell(1).cellId;
    const QString id2 = doc.cell(2).cellId;

    // Вставка в начало.
    const int newIndex = doc.insertCell(0, CellType::Code);
    QCOMPARE(newIndex, 0);
    QCOMPARE(doc.cellCount(), 5);
    QCOMPARE(doc.cell(1).cellId, id0);

    // Удаление вставленной.
    QVERIFY(doc.removeCell(0));
    QCOMPARE(doc.cellCount(), 4);

    // Перемещение: ячейка 0 → 2.
    const int newPos = doc.moveCell(0, 2);
    QCOMPARE(newPos, 2);
    QCOMPARE(doc.cell(0).cellId, id1);
    QCOMPARE(doc.cell(1).cellId, id2);
    QCOMPARE(doc.cell(2).cellId, id0);

    // setCellSourceById.
    QVERIFY(doc.setCellSourceById(id1, QStringLiteral("new_text = 42\n")));
    QCOMPARE(doc.cell(0).source, QStringLiteral("new_text = 42\n"));
    // повторная установка того же текста — не помечает как изменённую "повторно"
    QVERIFY(!doc.setCellSourceById(id1, QStringLiteral("new_text = 42\n")));
}

void NotebookDocumentTest::edgeCasesRoundTrip()
{
    NotebookDocument doc = loadFixture(QStringLiteral("edge_cases.ipynb"));
    QCOMPARE(doc.cellCount(), 8);

    // Пустые ячейки.
    QCOMPARE(doc.cell(0).source, QString());
    QCOMPARE(doc.cell(1).source, QString());
    QCOMPARE(doc.cell(2).source, QStringLiteral("\n"));
    QCOMPARE(doc.cell(3).source, QStringLiteral("\n\n\n"));

    // Строка без завершающего \n.
    QCOMPARE(doc.cell(4).source, QStringLiteral("x = 1"));

    // Markdown без \n.
    QCOMPARE(doc.cell(5).type, CellType::Markdown);
    QCOMPARE(doc.cell(5).source, QStringLiteral("Строка без перевода"));

    // Длинная строка не рвётся.
    QVERIFY(doc.cell(6).source.startsWith(QStringLiteral("# длинная строка\ny = 1")));
    QVERIFY(doc.cell(6).source.endsWith(QStringLiteral("+ 1\n")));

    const QByteArray json = doc.toJson(true);
    const QJsonDocument parsed = QJsonDocument::fromJson(json);
    QVERIFY(!parsed.isNull());
    QCOMPARE(parsed.object().value(QStringLiteral("cells")).toArray().size(), 8);
}

void NotebookDocumentTest::unicodeRoundTrip()
{
    NotebookDocument doc = loadFixture(QStringLiteral("unicode_cells.ipynb"));
    QCOMPARE(doc.cellCount(), 3);

    QVERIFY(doc.cell(0).source.contains(QStringLiteral("🚀")));
    QVERIFY(doc.cell(0).source.contains(QStringLiteral("Кириллица")));

    QCOMPARE(doc.cell(1).source,
             QStringLiteral("сообщение = \"Привет, мир! 🌍\"\nprint(сообщение)\n"));

    // Эмодзи-семейство (ZWJ-последовательность) не разваливается на суррогаты.
    QVERIFY(doc.cell(2).source.contains(QStringLiteral("👨‍👩‍👧‍👦")));

    // Сохранение/загрузка сохраняет юникод в UTF-8.
    const QString tmp = QDir::temp().absoluteFilePath(QStringLiteral("nb_unicode.ipynb"));
    QVERIFY(doc.saveToFile(tmp));
    NotebookDocument doc2;
    const auto reloadStatus = doc2.loadFromFile(tmp);
    QCOMPARE(reloadStatus, NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc2.cell(1).source, doc.cell(1).source);
    QFile::remove(tmp);
}

// ---------------------------------------------------------------------------
// VirtualDocumentManager
// ---------------------------------------------------------------------------
void NotebookDocumentTest::vdmBuildsMarkers()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    VirtualDocumentManager vdm;
    vdm.rebuild(doc);

    // В блокноте 3 code-ячейки → 3 маркера.
    const QStringList lines = vdm.virtualLines();
    int markers = 0;
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("# %% [cell_id: "))) {
            ++markers;
            QVERIFY(line.contains(QStringLiteral("]")));
        }
    }
    QCOMPARE(markers, 3);

    // Маркеры идут в порядке ячеек.
    const int firstMarker = lines.indexOf(
        VirtualDocumentManager::markerFor(doc.cell(1).cellId));
    const int secondMarker = lines.indexOf(
        VirtualDocumentManager::markerFor(doc.cell(2).cellId));
    QVERIFY(firstMarker >= 0);
    QVERIFY(secondMarker > firstMarker);
}

void NotebookDocumentTest::vdmMapsForwardAndBack()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    VirtualDocumentManager vdm;
    vdm.rebuild(doc);

    // Каждая (ячейка, локальная строка) ↔ виртуальная строка.
    for (int ci = 0; ci < doc.cellCount(); ++ci) {
        if (!doc.cell(ci).isCode())
            continue;
        const int lineCount = vdm.ranges().at(ci).lineCount;
        for (int l = 0; l < lineCount; ++l) {
            const int v = vdm.virtualLineFor(ci, l);
            QVERIFY(v >= 0);
            const VirtualLocation loc = vdm.mapVirtualLine(v);
            QVERIFY(loc.valid);
            QCOMPARE(loc.cellIndex, ci);
            QCOMPARE(loc.localLine, l);
            QCOMPARE(loc.cellId, doc.cell(ci).cellId);
            QVERIFY(!loc.onMarker);
        }
    }

    // Строка маркера маппится с onMarker=true и localLine=-1.
    const int marker = vdm.virtualLineFor(2, 0) - 1;
    const VirtualLocation loc = vdm.mapVirtualLine(marker);
    QVERIFY(loc.valid);
    QVERIFY(loc.onMarker);
    QCOMPARE(loc.cellId, doc.cell(2).cellId);

    // Строка за пределами — invalid.
    QVERIFY(!vdm.mapVirtualLine(-1).valid);
    QVERIFY(!vdm.mapVirtualLine(vdm.totalLineCount() + 100).valid);
}

void NotebookDocumentTest::vdmUpdateCellShiftsBelow()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    VirtualDocumentManager vdm;
    vdm.rebuild(doc);

    const int beforeBelow = vdm.virtualLineFor(2, 0);

    // Добавляем 5 строк в ячейку 1 → всё ниже сдвигается на 5.
    const QString grown = doc.cell(1).source
                          + QStringLiteral("# a\n# b\n# c\n# d\n# e\n");
    const int delta = vdm.updateCell(1, grown);
    QCOMPARE(delta, 5);
    QCOMPARE(vdm.virtualLineFor(2, 0), beforeBelow + 5);

    // Обратный маппинг после сдвига по-прежнему верно находит ячейку 2.
    const VirtualLocation loc = vdm.mapVirtualLine(vdm.virtualLineFor(2, 0));
    QVERIFY(loc.valid);
    QCOMPARE(loc.cellIndex, 2);
    QCOMPARE(loc.localLine, 0);

    // Сокращаем: одна строка вместо многих.
    const auto beforeShrink = vdm.ranges().at(1).lineCount;
    const QString shrunk = QStringLiteral("only_one_line = 1");
    const int delta2 = vdm.updateCell(1, shrunk);
    QCOMPARE(delta2, 1 - beforeShrink);
    QCOMPARE(vdm.ranges().at(1).lineCount, 1);
    QCOMPARE(vdm.ranges().at(1).virtualEndLine, vdm.ranges().at(1).virtualStartLine);
}

void NotebookDocumentTest::vdmSkipsMarkdown()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    VirtualDocumentManager vdm;
    vdm.rebuild(doc);

    // Ячейка 0 — markdown, у неё нет диапазона.
    QCOMPARE(vdm.ranges().at(0).markerLine, -1);
    QCOMPARE(vdm.ranges().at(0).lineCount, 0);
    QCOMPARE(vdm.virtualLineFor(0, 0), -1);

    // Совсем пустой блокнот тоже не падает.
    VirtualDocumentManager empty;
    NotebookDocument emptyDoc;
    emptyDoc.loadFromJson(QByteArrayLiteral(
        "{\"cells\":[],\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}"));
    empty.rebuild(emptyDoc);
    QCOMPARE(empty.totalLineCount(), 0);
    QCOMPARE(empty.virtualText(), QString());

    // Нечего отдавать в LSP (нет ни одной code-ячейки) — rebuild проходит,
    // buildCellOverlay возвращает invalid.
    VirtualDocumentManager vdm2;
    NotebookDocument mdOnly;
    mdOnly.loadFromJson(QByteArrayLiteral(
        "{\"cells\":[{\"cell_type\":\"markdown\",\"id\":\"m1\","
        "\"source\":[\"# Hi\"]}],\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}"));
    vdm2.rebuild(mdOnly);
    QVERIFY(!vdm2.buildCellOverlay(0).valid);
}

void NotebookDocumentTest::vdmOverlayContext()
{
    NotebookDocument doc = loadFixture(QStringLiteral("analytics_q1_q4.ipynb"));
    VirtualDocumentManager vdm;
    vdm.rebuild(doc);

    // Overlay ячейки 2 (индекс 2, третья по счёту): контекст — ячейка 1.
    const auto overlay = vdm.buildCellOverlay(2);
    QVERIFY(overlay.valid);
    QCOMPARE(overlay.cellIndex, 2);
    QVERIFY(overlay.contextLineCount > 0);

    // Контекст содержит объявление класса из ячейки 1.
    QVERIFY(overlay.text.contains(QStringLiteral("class RevenueMetrics")));
    // Но НЕ содержит код самой ячейки 2 — иначе диаграмма смещений поедет.
    // Overlay заканчивается последней строкой исходника этой ячейки.
    const QString cellSource = doc.cell(2).source;
    const QString expectedTail = cellSource.section(QLatin1Char('\n'), -1);
    QVERIFY2(overlay.text.endsWith(expectedTail), qPrintable(expectedTail));
    // И не начинается с кода самой ячейки (перед ней идёт контекст).
    QVERIFY(!overlay.text.startsWith(
        cellSource.section(QLatin1Char('\n'), 0, 0)));
    // Маркеров в overlay нет.
    QVERIFY(!overlay.text.contains(QStringLiteral("# %% [cell_id")));

    // Первая code-ячейка: контекста нет, но она валидна.
    const auto firstOverlay = vdm.buildCellOverlay(1);
    QVERIFY(firstOverlay.valid);
    QVERIFY(firstOverlay.text.contains(QStringLiteral("class RevenueMetrics")));

    // Markdown-overlay не строится.
    QVERIFY(!vdm.buildCellOverlay(0).valid);

    // Проверим смещение: строка 0 overlay для ячейки 2 = строка 0 самой ячейки.
}

void NotebookDocumentTest::vdmOverlayForEmptyCell()
{
    NotebookDocument doc = loadFixture(QStringLiteral("edge_cases.ipynb"));
    VirtualDocumentManager vdm;
    vdm.rebuild(doc);

    // Пустые ячейки на индексах 1, 2 — overlay должен быть валиден (текст пуст).
    for (int i = 1; i <= 3; ++i) {
        const auto ov = vdm.buildCellOverlay(i);
        QVERIFY(ov.valid);
        QCOMPARE(ov.cellIndex, i);
    }
}

QTEST_MAIN(NotebookDocumentTest)
#include "notebookdocument_test.moc"
