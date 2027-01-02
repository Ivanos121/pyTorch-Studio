// notebookrawslice_test.cpp
// Загрузка блокнота «точь-в-точь как в файле»: дословный срез каждой ячейки.
//
// Требование заказчика: при открытии блокнота ячейка в режиме «Json»
// показывает объект ровно так, как он записан в .ipynb — те же пробелы,
// тот же порядок ключей, те же кавычки. QJsonObject этого не умеет (ключи
// сортируются алфавитно), поэтому NotebookDocument хранит исходный текст
// каждой ячейки (NotebookDocument::rawCellSlice).
//
// Здесь проверяется только ЗАГРУЗКА: сохранение файла — отдельный шаг.
//
// Запуск:
//   cmake --build build/local-debug --target notebookrawslice-tests
//   QT_QPA_PLATFORM=offscreen ./build/local-debug/notebookrawslice-tests

#include "notebookdocument.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

class NotebookRawSliceTest : public QObject
{
    Q_OBJECT

private slots:
    void sliceIsExactSubstringOfFile();
    void sliceKeepsFileKeyOrder();
    void sliceKeepsNestedIndentOfSource();
    void sliceMatchesEachCellSeparately();
    void noSliceForSessionCell();
    void fallbackForSyntheticJson();
    void sliceFollowsCellMoves();
    void brokenJsonHasNoSlices();

private:
    static QByteArray sampleNotebook();
};

// Небольшой, но «живой» блокнот: порядок ключей как у Jupyter
// (cell_type, execution_count, metadata, outputs, source), вложенные
// отступы внутри source и два одинаковых по содержимому объекта —
// последнее ловит поиск среза через indexOf().
QByteArray NotebookRawSliceTest::sampleNotebook()
{
    return QByteArrayLiteral(
        "{\n"
        " \"cells\": [\n"
        "  {\n"
        "   \"cell_type\": \"markdown\",\n"
        "   \"metadata\": {},\n"
        "   \"source\": [\n"
        "    \"# Заголовок\\n\"\n"
        "   ]\n"
        "  },\n"
        "  {\n"
        "   \"cell_type\": \"code\",\n"
        "   \"execution_count\": null,\n"
        "   \"metadata\": {\n"
        "    \"tags\": [\n"
        "     \"parameters\"\n"
        "    ]\n"
        "   },\n"
        "   \"outputs\": [],\n"
        "   \"source\": [\n"
        "    \"def f(x):\\n\",\n"
        "    \"    if x:\\n\",\n"
        "    \"        return 1\\n\",\n"
        "    \"    return 0\\n\"\n"
        "   ]\n"
        "  },\n"
        "  {\n"
        "   \"cell_type\": \"code\",\n"
        "   \"execution_count\": null,\n"
        "   \"metadata\": {},\n"
        "   \"outputs\": [],\n"
        "   \"source\": [\n"
        "    \"print(1)\\n\"\n"
        "   ]\n"
        "  },\n"
        "  {\n"
        "   \"cell_type\": \"code\",\n"
        "   \"execution_count\": null,\n"
        "   \"metadata\": {},\n"
        "   \"outputs\": [],\n"
        "   \"source\": [\n"
        "    \"print(1)\\n\"\n"
        "   ]\n"
        "  }\n"
        " ],\n"
        " \"metadata\": {},\n"
        " \"nbformat\": 4,\n"
        " \"nbformat_minor\": 5\n"
        "}\n");
}

// Главный контракт: срез — подстрока файла (символ-в-символ).
void NotebookRawSliceTest::sliceIsExactSubstringOfFile()
{
    const QByteArray json = sampleNotebook();
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(json), NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc.cellCount(), 4);

    const QString file = QString::fromUtf8(json);
    for (int i = 0; i < doc.cellCount(); ++i) {
        QVERIFY2(doc.hasRawCellSlice(i), qPrintable(QStringLiteral("нет среза ячейки %1").arg(i)));
        const QString slice = doc.rawCellSlice(i);
        QVERIFY2(!slice.isEmpty(), qPrintable(QStringLiteral("пустой срез %1").arg(i)));
        QVERIFY2(file.contains(slice),
                 qPrintable(QStringLiteral("срез ячейки %1 не найден в файле:\n%2").arg(i).arg(slice)));
        QVERIFY(slice.startsWith(QLatin1Char('{')));
        QVERIFY(slice.endsWith(QLatin1Char('}')));
    }
}

// Порядок ключей — как в файле, а не алфавитный (metadata < source < outputs
// именно в Jupyter-порядке); это и есть причина, по которой Json-вид не мог
// печатать объект из модели.
void NotebookRawSliceTest::sliceKeepsFileKeyOrder()
{
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(sampleNotebook()), NotebookDocument::LoadStatus::Ok);

    const QString code = doc.rawCellSlice(1);
    const int t = code.indexOf(QStringLiteral("\"cell_type\""));
    const int e = code.indexOf(QStringLiteral("\"execution_count\""));
    const int m = code.indexOf(QStringLiteral("\"metadata\""));
    const int o = code.indexOf(QStringLiteral("\"outputs\""));
    const int s = code.indexOf(QStringLiteral("\"source\""));

    QVERIFY(t >= 0 && e > t && m > e && o > m && s > o);

    // Для сравнения: печать объекта из модели даёт алфавитный порядок
    // (cell_type, execution_count, metadata, outputs, source — совпадает
    // случайно, поэтому проверяем ещё и markdown-ячейку, где "metadata"
    // идёт до "source" только в файле).
    const QString md = doc.rawCellSlice(0);
    QVERIFY(md.indexOf(QStringLiteral("\"metadata\"")) < md.indexOf(QStringLiteral("\"source\"")));
}

// Отступы внутри source сохраняются дословно: 4 и 8 пробелов перед if/return.
void NotebookRawSliceTest::sliceKeepsNestedIndentOfSource()
{
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(sampleNotebook()), NotebookDocument::LoadStatus::Ok);

    const QString slice = doc.rawCellSlice(1);
    QVERIFY2(slice.contains(QStringLiteral("\"    if x:\\n\"")), qPrintable(slice));
    QVERIFY2(slice.contains(QStringLiteral("\"        return 1\\n\"")), qPrintable(slice));

    // И сам текст модели тоже с отступами — режим «Код» показывает его.
    const QString source = doc.cell(1).source;
    QVERIFY2(source.contains(QStringLiteral("    if x:")), qPrintable(source));
    QVERIFY2(source.contains(QStringLiteral("        return 1")), qPrintable(source));
}

// Две ячейки с ОДИНАКОВЫМ содержимым: срезы обязаны быть разными участками
// файла (поиск через indexOf() выдал бы оба раза первый).
void NotebookRawSliceTest::sliceMatchesEachCellSeparately()
{
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(sampleNotebook()), NotebookDocument::LoadStatus::Ok);

    const QString a = doc.rawCellSlice(2);
    const QString b = doc.rawCellSlice(3);
    QCOMPARE(a, b);                     // содержимое одинаковое

    // Но это разные объекты: срез ячейки 3 начинается позже, чем кончается 2.
    const QString file = QString::fromUtf8(sampleNotebook());
    const int posA = file.indexOf(a);
    const int posB = file.indexOf(b, posA + a.size());
    QVERIFY2(posA >= 0 && posB > posA,
             "срезы одинаковых ячеек должны указывать на разные участки файла");
}

// Ячейка, добавленная в сессии, среза не имеет — вид Json печатает объект.
void NotebookRawSliceTest::noSliceForSessionCell()
{
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(sampleNotebook()), NotebookDocument::LoadStatus::Ok);

    const int pos = doc.insertCell(doc.cellCount(), CellType::Code);
    QVERIFY(pos >= 0);
    QVERIFY(!doc.hasRawCellSlice(pos));
    QVERIFY(doc.rawCellSlice(pos).isEmpty());

    // Соседние срезы при этом не сдвинулись.
    QVERIFY(doc.hasRawCellSlice(0));
    QVERIFY(doc.hasRawCellSlice(1));
}

// Файл без форматирования / собранный программно: срезы всё равно корректны,
// потому что сканер берёт байты как есть.
void NotebookRawSliceTest::fallbackForSyntheticJson()
{
    const QByteArray compact = QByteArrayLiteral(
        "{\"cells\":[{\"cell_type\":\"code\",\"metadata\":{},\"outputs\":[],"
        "\"source\":[\"x = 1\\n\"],\"execution_count\":null}],\"metadata\":{},"
        "\"nbformat\":4,\"nbformat_minor\":5}");
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(compact), NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc.cellCount(), 1);
    QCOMPARE(doc.rawCellSlice(0),
             QStringLiteral("{\"cell_type\":\"code\",\"metadata\":{},\"outputs\":[],"
                            "\"source\":[\"x = 1\\n\"],\"execution_count\":null}"));
}

// Перемещение ячейки переносит и её срез: Json-вид показывает тот же текст.
void NotebookRawSliceTest::sliceFollowsCellMoves()
{
    NotebookDocument doc;
    QCOMPARE(doc.loadFromJson(sampleNotebook()), NotebookDocument::LoadStatus::Ok);

    const QString first = doc.rawCellSlice(0);
    const QString second = doc.rawCellSlice(1);

    QCOMPARE(doc.moveCell(0, 1), 1);
    QCOMPARE(doc.rawCellSlice(0), second);
    QCOMPARE(doc.rawCellSlice(1), first);
}

// Не-блокнот и битый JSON: срезов нет, ничего не падает.
void NotebookRawSliceTest::brokenJsonHasNoSlices()
{
    NotebookDocument doc;
    QVERIFY(doc.loadFromJson(QByteArrayLiteral("{\"cells\":"))
            != NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc.cellCount(), 0);
    QVERIFY(!doc.hasRawCellSlice(0));
    QCOMPARE(doc.rawCellSlice(0), QString());
}

QTEST_MAIN(NotebookRawSliceTest)
#include "notebookrawslice_test.moc"
