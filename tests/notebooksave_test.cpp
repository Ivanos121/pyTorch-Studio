// notebooksave_test.cpp
// Сохранение блокнота: запись НЕ должна менять файл, которого не правили.
//
// Контракт (согласован с заказчиком):
//   1. Открыл .ipynb -> Ctrl+S без правок -> файл на диске БАЙТ-В-БАЙТ тот же.
//      Порядок ключей, разбиение source, отступы, перевод строки в конце — как
//      в файле. Иначе git-diff на весь блокнот после каждого сохранения.
//   2. Правил одну ячейку -> она пересобрана, остальные пишутся дословно.
//   3. Ошибка записи не портит оригинал, lastError() объясняет причину.
//   4. Запись снимает метку изменений; повторное сохранение даёт тот же файл.
//   5. outputs и execution_count по умолчанию НЕ теряются.
//
// Запуск:
//   cmake --build build/local-debug --target notebooksave-tests
//   QT_QPA_PLATFORM=offscreen ./build/local-debug/notebooksave-tests

#include "notebookdocument.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class NotebookSaveTest : public QObject
{
    Q_OBJECT

private slots:
    void saveWithoutEditsKeepsBytes();
    void realNotebookRoundTrips();
    void editTouchesOnlyThatCell();
    void outputsSurviveByDefault();
    void splitSourceRoundTripsIndent();
    void saveToFileReportsBadPath();
    void saveToFileClearsModified();
    void resaveProducesSameBytes();
    void saveToFileAppendsTrailingNewline();
    void editedCellKeepsFileIndent();
    void oneLineNotebookStaysOneLine();

private:
    // Блокнот с «как в Jupyter» порядком ключей (source последним), outputs
    // и вложенными отступами в source — самый неудобный случай для записи.
    static QByteArray sampleNotebook();
    static QString writeTemp(const QByteArray &data, const QTemporaryDir &dir,
                             const QString &name);
};

QByteArray NotebookSaveTest::sampleNotebook()
{
    return QByteArrayLiteral(
        "{\n"
        " \"cells\": [\n"
        "  {\n"
        "   \"cell_type\": \"code\",\n"
        "   \"execution_count\": 7,\n"
        "   \"id\": \"c1\",\n"
        "   \"metadata\": {\n"
        "    \"tags\": [\n"
        "     \"train\"\n"
        "    ]\n"
        "   },\n"
        "   \"outputs\": [\n"
        "    {\n"
        "     \"name\": \"stdout\",\n"
        "     \"output_type\": \"stream\",\n"
        "     \"text\": [\n"
        "      \"epoch 1\\n\"\n"
        "     ]\n"
        "    }\n"
        "   ],\n"
        "   \"source\": [\n"
        "    \"def train(model):\\n\",\n"
        "    \"    for epoch in range(3):\\n\",\n"
        "    \"        model.step()\\n\"\n"
        "   ]\n"
        "  },\n"
        "  {\n"
        "   \"cell_type\": \"markdown\",\n"
        "   \"id\": \"m1\",\n"
        "   \"metadata\": {},\n"
        "   \"source\": [\n"
        "    \"# Заметки\\n\",\n"
        "    \"\",\n"
        "    \"Текст с отступом:\\n\",\n"
        "    \"    внутри строки\"\n"
        "   ]\n"
        "  }\n"
        " ],\n"
        " \"metadata\": {\n"
        "  \"kernelspec\": {\n"
        "   \"display_name\": \"Python 3\",\n"
        "   \"language\": \"python\",\n"
        "   \"name\": \"python3\"\n"
        "  }\n"
        " },\n"
        " \"nbformat\": 4,\n"
        " \"nbformat_minor\": 5\n"
        "}\n");
}

QString NotebookSaveTest::writeTemp(const QByteArray &data, const QTemporaryDir &dir,
                                    const QString &name)
{
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QString();
    file.write(data);
    file.close();
    return path;
}

// 1. Главный контракт: сохранение нетронутого блокнота не меняет ни байта.
void NotebookSaveTest::saveWithoutEditsKeepsBytes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray original = sampleNotebook();
    const QString path = writeTemp(original, dir, QStringLiteral("in.ipynb"));
    QVERIFY(!path.isEmpty());

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    QVERIFY(!doc.isModified());

    QVERIFY2(doc.saveToFile(path), qPrintable(doc.lastError()));

    QFile after(path);
    QVERIFY(after.open(QIODevice::ReadOnly));
    QCOMPARE(after.readAll(), original);
}

// 2. То же на настоящем файле (train_model.ipynb), если он есть рядом.
void NotebookSaveTest::realNotebookRoundTrips()
{
    const QString real = QStringLiteral("/home/elf/zcc/z1/notebooks/train_model.ipynb");
    if (!QFile::exists(real))
        QSKIP("нет фикстуры train_model.ipynb");

    QFile src(real);
    QVERIFY(src.open(QIODevice::ReadOnly));
    const QByteArray original = src.readAll();
    src.close();

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTemp(original, dir, QStringLiteral("train_model.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    QVERIFY(!doc.isModified());
    QVERIFY2(doc.saveToFile(path), qPrintable(doc.lastError()));

    QFile after(path);
    QVERIFY(after.open(QIODevice::ReadOnly));
    const QByteArray written = after.readAll();
    QCOMPARE(written.size(), original.size());
    QCOMPARE(written, original);
}

// 3. Правка одной ячейки: меняется только она, остальные — дословно.
void NotebookSaveTest::editTouchesOnlyThatCell()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTemp(sampleNotebook(), dir, QStringLiteral("edit.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    const QString markdownSlice = doc.rawCellSlice(1);
    QVERIFY(!markdownSlice.isEmpty());

    QVERIFY(doc.setCellSource(0, QStringLiteral("print('hi')\n")));
    QVERIFY(doc.isModified());
    QVERIFY(doc.isCellUnchanged(1));
    QVERIFY(!doc.isCellUnchanged(0));

    const QByteArray out = doc.toJson(true);

    // Вторая ячейка осталась дословным срезом — с прежним порядком ключей.
    QVERIFY2(out.contains(markdownSlice.toUtf8()), "чужая ячейка пересобрана");

    // Первая — пересобрана: нового текста не было в файле.
    QVERIFY(out.contains("print('hi')"));
    QVERIFY(!out.contains("def train(model):"));

    QJsonParseError err{};
    const QJsonDocument reparsed = QJsonDocument::fromJson(out, &err);
    QCOMPARE(err.error, QJsonParseError::NoError);
    QCOMPARE(reparsed.object().value(QStringLiteral("cells")).toArray().size(), 2);
}

// 4. По умолчанию outputs и execution_count сохраняются (не теряются молча).
void NotebookSaveTest::outputsSurviveByDefault()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTemp(sampleNotebook(), dir, QStringLiteral("outputs.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    QCOMPARE(doc.cell(0).executionCount.toInt(), 7);
    QCOMPARE(doc.cell(0).outputs.size(), 1);

    const QJsonObject after = doc.cellToJson(0);
    QCOMPARE(after.value(QStringLiteral("execution_count")).toInt(), 7);
    QCOMPARE(after.value(QStringLiteral("outputs")).toArray().size(), 1);
}

// 5. splitSource/joinSource не съедают отступы, табы и перевод строки.
void NotebookSaveTest::splitSourceRoundTripsIndent()
{
    const QVector<QString> samples{
        QStringLiteral("def f():\n    return 1\n"),
        QStringLiteral("if x:\n\tfor y in z:\n\t\tpass"),
        QStringLiteral("# комментарий\n\n    отступ\n"),
        QStringLiteral("a = 1"),
        QString(),
        QStringLiteral("\n\n"),
        QStringLiteral("tail no newline"),
        QStringLiteral("x\r\ny\r\n"),
    };
    for (const QString &text : samples) {
        const QJsonArray array = NotebookDocument::splitSource(text);
        QCOMPARE(NotebookDocument::joinSource(array), text);
    }
}

// 6. Недоступный путь: false, причина в lastError, оригинал цел.
void NotebookSaveTest::saveToFileReportsBadPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray original = sampleNotebook();
    const QString path = writeTemp(original, dir, QStringLiteral("keep.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    doc.setCellSource(0, QStringLiteral("broken\n"));

    QVERIFY(!doc.saveToFile(QStringLiteral("/proc/definitely/not/here/x.ipynb")));
    QVERIFY(!doc.lastError().isEmpty());

    QFile after(path);
    QVERIFY(after.open(QIODevice::ReadOnly));
    QCOMPARE(after.readAll(), original);      // оригинал не тронут
    QVERIFY(doc.isModified());                // и метка правок осталась
}

// 7. Успешная запись снимает m_modified.
void NotebookSaveTest::saveToFileClearsModified()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTemp(sampleNotebook(), dir, QStringLiteral("mod.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    doc.setCellSource(1, QStringLiteral("# изменено\n"));
    QVERIFY(doc.isModified());

    QVERIFY2(doc.saveToFile(path), qPrintable(doc.lastError()));
    QVERIFY(!doc.isModified());
    QCOMPARE(doc.filePath(), path);
}

// 8. Повторное сохранение того же документа даёт те же байты (идемпотентность).
void NotebookSaveTest::resaveProducesSameBytes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTemp(sampleNotebook(), dir, QStringLiteral("twice.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);

    QFile first(path);
    QVERIFY(first.open(QIODevice::ReadOnly));
    const QByteArray once = first.readAll();
    first.close();

    QVERIFY(doc.saveToFile(path));

    QFile second(path);
    QVERIFY(second.open(QIODevice::ReadOnly));
    const QByteArray twice = second.readAll();
    second.close();

    QCOMPARE(twice, once);
}

// 9. В конце файла ровно один перевод строки (git не ругается на «No newline»).
void NotebookSaveTest::saveToFileAppendsTrailingNewline()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // Исходник БЕЗ перевода строки в конце — после записи он должен появиться.
    QByteArray withoutNl = sampleNotebook();
    withoutNl = withoutNl.trimmed();
    const QString path = writeTemp(withoutNl, dir, QStringLiteral("nl.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    doc.setCellSource(0, QStringLiteral("x = 2\n"));
    QVERIFY2(doc.saveToFile(path), qPrintable(doc.lastError()));

    QFile after(path);
    QVERIFY(after.open(QIODevice::ReadOnly));
    const QByteArray written = after.readAll();
    QVERIFY(written.endsWith('\n'));
    QVERIFY(!written.endsWith("\n\n"));
}

// 9. Отступ пересобранной ячейки совпадает с отступом файла: правиш одну
// ячейку — её `{` стоит в той же колонке, что у дословных соседей.
void NotebookSaveTest::editedCellKeepsFileIndent()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTemp(sampleNotebook(), dir, QStringLiteral("indent.ipynb"));
    QVERIFY(!path.isEmpty());

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    doc.setCellSource(0, QStringLiteral("print(1)\n"));

    const QByteArray out = doc.toJson(true);
    // Главное: '{' ячейки стоит в той колонке, что в файле (2 пробела), а не
    // в нулевой — иначе правка одной ячейки сдвигала бы весь блокнот влево.
    // Шаг вложенности тоже берётся из файла (в сэмпле — 1).
    QVERIFY2(out.contains("\n  {\n   \"cell_type\": \"code\","),
             qPrintable(QString::fromUtf8(out.left(400))));
    // Неизменённая соседка — дословный срез.
    QVERIFY2(out.contains("\n  {\n   \"cell_type\": \"markdown\","),
             qPrintable(QString::fromUtf8(out)));
    // Ни одна строка структуры не уехала в колонку 0.
    QVERIFY(!out.contains("\n{\n"));
}

// 10. Однострочный .ipynb (встречается у генераторов) не переформатируется:
// «открыл → сохранил» не должен превращать его в многострочный.
void NotebookSaveTest::oneLineNotebookStaysOneLine()
{
    const QByteArray oneLine = QByteArrayLiteral(
        "{\"cells\": [{\"cell_type\": \"code\",\"id\": \"c1\","
        "\"execution_count\": null,\"metadata\": {},"
        "\"outputs\": [],\"source\": [\"x = 1\\n\"]}],"
        "\"metadata\": {\"kernelspec\": {\"name\": \"python3\"}},"
        "\"nbformat\": 4,\"nbformat_minor\": 5}");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeTemp(oneLine, dir, QStringLiteral("one.ipynb"));

    NotebookDocument doc;
    QCOMPARE(doc.loadFromFile(path), NotebookDocument::LoadStatus::Ok);
    QVERIFY2(doc.saveToFile(path), qPrintable(doc.lastError()));

    QFile after(path);
    QVERIFY(after.open(QIODevice::ReadOnly));
    QCOMPARE(after.readAll(), oneLine + '\n');
}

QTEST_MAIN(NotebookSaveTest)
#include "notebooksave_test.moc"
