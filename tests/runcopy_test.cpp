// runcopy_test.cpp
// Копия блокнота в <папка>/out/<имя>.ipynb.back перед запуском.
//
// Требования заказчика:
//   * папка out — рядом с блокнотом, создаётся автоматически;
//   * имя: расширение остаётся, суффикс «.back» после него;
//   * каждый запуск перезаписывает копию;
//   * ошибка записи = ошибка запуска (проверяется отдельно в виджете).

#include "runcopy.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class RunCopyTest : public QObject
{
    Q_OBJECT

private slots:
    void targetPathKeepsNameAndAddsBack();
    void createsOutDirectoryAndCopies();
    void overwritesPreviousCopy();
    void copyIsByteIdentical();
    void createsMissingDirectoryDeep();
    void failsWhenSourceMissing();
    void emptyPathIsRejected();
};

void RunCopyTest::targetPathKeepsNameAndAddsBack()
{
    QCOMPARE(RunCopy::targetPath(QStringLiteral("/home/elf/zcc/z1/nout_tests/analytics_q1_q4.ipynb")),
             QStringLiteral("/home/elf/zcc/z1/nout_tests/out/analytics_q1_q4.ipynb.back"));
    // Имя с точками внутри не должно пострадать.
    QCOMPARE(RunCopy::targetPath(QStringLiteral("/data/v1.2/train_model.ipynb")),
             QStringLiteral("/data/v1.2/out/train_model.ipynb.back"));
}

void RunCopyTest::createsOutDirectoryAndCopies()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString nb = dir.filePath(QStringLiteral("train_model.ipynb"));
    QFile f(nb);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{\"cells\": [], \"nbformat\": 4}");
    f.close();

    const RunCopy::Result r = RunCopy::make(nb);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.path, dir.filePath(QStringLiteral("out/train_model.ipynb.back")));
    QVERIFY(QFileInfo::exists(r.path));
}

void RunCopyTest::overwritesPreviousCopy()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString nb = dir.filePath(QStringLiteral("nb.ipynb"));

    QFile f(nb);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("first");
    f.close();
    QVERIFY(RunCopy::make(nb).ok);

    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("second-version");
    f.close();
    QVERIFY(RunCopy::make(nb).ok);

    QFile copy(RunCopy::targetPath(nb));
    QVERIFY(copy.open(QIODevice::ReadOnly));
    // Перезапись, а не «первая победила».
    QCOMPARE(copy.readAll(), QByteArray("second-version"));
}

void RunCopyTest::copyIsByteIdentical()
{
    // Копируем файл, а не модель в памяти: в out/ обязан лежать ровно тот
    // байт-в-байт файл, который исполнится.
    const QByteArray payload = QByteArray(
        "{\n \"cells\": [\n  {\"cell_type\": \"code\", \"source\": [\"x = 1\\n\"]}\n ],\n"
        " \"nbformat\": 4,\n \"nbformat_minor\": 5\n}\n");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString nb = dir.filePath(QStringLiteral("exact.ipynb"));
    QFile f(nb);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(payload);
    f.close();

    QVERIFY(RunCopy::make(nb).ok);
    QFile copy(RunCopy::targetPath(nb));
    QVERIFY(copy.open(QIODevice::ReadOnly));
    QCOMPARE(copy.readAll(), payload);
}

void RunCopyTest::createsMissingDirectoryDeep()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // Никакой папки не существует — out должен появиться.
    const QString nb = dir.filePath(QStringLiteral("deep.ipynb"));
    QFile f(nb);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
    f.close();
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("out"))));
    QVERIFY(RunCopy::make(nb).ok);
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("out/deep.ipynb.back"))));
}

void RunCopyTest::failsWhenSourceMissing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const RunCopy::Result r = RunCopy::make(dir.filePath(QStringLiteral("nope.ipynb")));
    QVERIFY(!r.ok);
    QVERIFY(!r.error.isEmpty());
}

void RunCopyTest::emptyPathIsRejected()
{
    QCOMPARE(RunCopy::targetPath(QString()), QString());
    QVERIFY(!RunCopy::make(QString()).ok);
}

QTEST_MAIN(RunCopyTest)
#include "runcopy_test.moc"
