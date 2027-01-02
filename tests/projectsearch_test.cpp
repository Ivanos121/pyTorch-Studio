// projectsearch_test.cpp
//
// Тесты чистого ядра глобального поиска (projectsearch.h).
//
// Что фиксируем: разбор запроса (экранирование, регистр, слово целиком),
// правила маски/обхода, матчинг строк, отсутствие зацикливания на регулярках
// нулевой длины, обрезку превью и построение мини-предпросмотра.
// Виджеты не нужны — цель линкуется только с Qt6::Core.

#include <QtTest>
#include <QTextDocument>

#include "projectsearch.h"

using namespace ProjectSearch;

namespace {

QStringList capturedTexts(const QString &text, const QRegularExpression &re)
{
    QStringList out;
    QRegularExpressionMatchIterator it = re.globalMatch(text);
    while (it.hasNext())
        out << it.next().captured(0);
    return out;
}

} // namespace

class ProjectSearchTest : public QObject
{
    Q_OBJECT

private slots:
    // --- Разбор запроса ---------------------------------------------------
    void literalQueryIsEscaped();
    void regexQueryStaysRaw();
    void matchCaseOption();
    void wholeWordWrapsBoundaries();
    void emptyQueryIsInvalid();

    // --- Маска и обход ----------------------------------------------------
    void searchableMask();
    void skippedDirectories();
    void binaryDetection();

    // --- Матчинг ----------------------------------------------------------
    void findsAllMatchesOnLine();
    void reportsZeroBasedLines();
    void zeroLengthRegexDoesNotHang();
    void perFileLimitTruncates();
    void previewIsTruncatedAroundMatch();

    // --- Документ и предпросмотр ------------------------------------------
    void findsInOpenDocument();
    void previewAroundRespectsBounds();
};

// -------------------------------------------------------------------------
void ProjectSearchTest::literalQueryIsEscaped()
{
    Query q;
    q.text = QStringLiteral("torch.nn");

    const QRegularExpression re = compilePattern(q);
    QVERIFY2(re.isValid(), "экранированный литерал должен быть валидной регуляркой");

    // Точка — литерал, а не «любой символ».
    QCOMPARE(capturedTexts(QStringLiteral("import torch.nn as nn"), re),
             QStringList{QStringLiteral("torch.nn")});
    QCOMPARE(capturedTexts(QStringLiteral("torchXnn"), re), QStringList{});
}

void ProjectSearchTest::regexQueryStaysRaw()
{
    Query q;
    q.text = QStringLiteral("dma_\\w+");
    q.regex = true;

    const QRegularExpression re = compilePattern(q);
    QVERIFY(re.isValid());
    QCOMPARE(capturedTexts(QStringLiteral("self.dma_buffer_size"), re),
             QStringList{QStringLiteral("dma_buffer_size")});
}

void ProjectSearchTest::matchCaseOption()
{
    Query lower;
    lower.text = QStringLiteral("DMA");
    QCOMPARE(capturedTexts(QStringLiteral("dma and DMA"), compilePattern(lower)).size(), 2);

    lower.matchCase = true;
    QCOMPARE(capturedTexts(QStringLiteral("dma and DMA"), compilePattern(lower)),
             QStringList{QStringLiteral("DMA")});
}

void ProjectSearchTest::wholeWordWrapsBoundaries()
{
    Query q;
    q.text = QStringLiteral("dma");
    q.wholeWord = true;

    const QRegularExpression re = compilePattern(q);
    QCOMPARE(capturedTexts(QStringLiteral("dma dma_buffer_size"), re),
             QStringList{QStringLiteral("dma")});
}

void ProjectSearchTest::emptyQueryIsInvalid()
{
    // Пустой запрос не должен превращаться в «совпадает всё»: QRegularExpression()
    // по умолчанию валиден и матчится на каждой позиции.
    const QRegularExpression re = compilePattern(Query());
    QVERIFY(!re.match(QStringLiteral("любой текст")).hasMatch());
    QVERIFY2(!findInText(QStringLiteral("abc\n"), re).size(),
             "пустой запрос не должен давать совпадений");
}

// -------------------------------------------------------------------------
void ProjectSearchTest::searchableMask()
{
    QVERIFY(isSearchableFile(QStringLiteral("/p/train.py")));
    QVERIFY(isSearchableFile(QStringLiteral("/p/kalman_filter.ipynb")));
    QVERIFY(isSearchableFile(QStringLiteral("/p/Core/Src/adc_dma.c")));
    QVERIFY(isSearchableFile(QStringLiteral("/p/Core/Inc/adc_dma.h")));
    QVERIFY(isSearchableFile(QStringLiteral("/p/README.md")));
    QVERIFY(isSearchableFile(QStringLiteral("/p/requirements.txt")));
    // Расширение сверху регистр не учитывает: .IPYNB приходит из архивов.
    QVERIFY(isSearchableFile(QStringLiteral("/p/NOTEBOOK.IPYNB")));

    QVERIFY(!isSearchableFile(QStringLiteral("/p/model.pt")));
    QVERIFY(!isSearchableFile(QStringLiteral("/p/logo.svg")));
    QVERIFY(!isSearchableFile(QStringLiteral("/p/notes.txt")));
}

void ProjectSearchTest::skippedDirectories()
{
    for (const QString &name : skippedDirectoryNames())
        QVERIFY2(isSkippedDirectory(name), qPrintable(name));

    QVERIFY(!isSkippedDirectory(QStringLiteral("src")));
    QVERIFY(!isSkippedDirectory(QStringLiteral("firmware")));
}

void ProjectSearchTest::binaryDetection()
{
    QVERIFY(!looksBinary(QByteArray("def main():\n    pass\n")));
    QVERIFY(looksBinary(QByteArray("\x89PNG\r\n\x1a\n\0\0\0", 12)));
}

// -------------------------------------------------------------------------
void ProjectSearchTest::findsAllMatchesOnLine()
{
    Query q;
    q.text = QStringLiteral("dma_buffer_size");

    const QString text = QStringLiteral(
        "static uint16_t dma_buffer_size = 256;\n"
        "memset(&dma_buffer_size, 0, sizeof(dma_buffer_size));\n");

    const QVector<Match> matches = findInText(text, compilePattern(q));
    QCOMPARE(matches.size(), 3);
    QCOMPARE(matches.at(0).line, 0);
    QCOMPARE(matches.at(1).line, 1);
    QCOMPARE(matches.at(2).line, 1);
    // Два совпадения во второй строке идут по возрастанию колонки,
    // а колонка во второй строке не может быть меньше, чем в первой.
    QVERIFY(matches.at(2).startCol > matches.at(1).startCol);
    QCOMPARE(matches.at(0).startCol, 16);   // "static uint16_t " — ровно 16 символов
}

void ProjectSearchTest::reportsZeroBasedLines()
{
    Query q;
    q.text = QStringLiteral("needle");

    const QString text = QStringLiteral("first\nsecond\nneedle here\n");
    const QVector<Match> matches = findInText(text, compilePattern(q));

    QCOMPARE(matches.size(), 1);
    QCOMPARE(matches.at(0).line, 2);           // 0-based: третья строка
    QCOMPARE(matches.at(0).startCol, 0);
    QCOMPARE(matches.at(0).endCol, 6);
    QCOMPARE(matches.at(0).preview, QStringLiteral("needle here"));
}

void ProjectSearchTest::zeroLengthRegexDoesNotHang()
{
    // "$" и ".*" дают совпадения нулевой длины — раньше такой запрос
    // подвешивал поиск внутри файла. Проверяем, что обход завершается
    // и не отдаёт пустых совпадений.
    for (const QString &pattern : {QStringLiteral(".*"), QStringLiteral("^"), QStringLiteral("x*")}) {
        Query q;
        q.text = pattern;
        q.regex = true;

        const QVector<Match> matches = findInText(QStringLiteral("abc\ndef\n"), compilePattern(q));
        for (const Match &m : matches)
            QVERIFY2(m.endCol > m.startCol, qPrintable(pattern));
    }
}

void ProjectSearchTest::perFileLimitTruncates()
{
    Query q;
    q.text = QStringLiteral("x");

    QString text;
    for (int i = 0; i < 50; ++i)
        text += QStringLiteral("x\n");

    Limits limits;
    limits.maxMatchesPerFile = 10;

    bool truncated = false;
    const QVector<Match> matches = findInText(text, compilePattern(q), limits, 0, &truncated);

    QCOMPARE(matches.size(), 10);
    QVERIFY2(truncated, "флаг «обрезано» должен подниматься при упоре в лимит");
}

void ProjectSearchTest::previewIsTruncatedAroundMatch()
{
    Query q;
    q.text = QStringLiteral("needle");

    QString line(400, QLatin1Char('a'));
    line += QStringLiteral("needle");
    line += QString(400, QLatin1Char('b'));

    Limits limits;
    limits.previewLimit = 40;

    const QVector<Match> matches = findInText(line, compilePattern(q), limits);
    QCOMPARE(matches.size(), 1);
    QVERIFY2(matches.at(0).preview.size() <= 40, "превью должно быть обрезано");
    QVERIFY2(matches.at(0).preview.contains(QStringLiteral("needle")),
             "обрезка не должна выкидывать само совпадение");
}

// -------------------------------------------------------------------------
void ProjectSearchTest::findsInOpenDocument()
{
    Query q;
    q.text = QStringLiteral("epoch");

    QTextDocument doc;
    doc.setPlainText(QStringLiteral("for epoch in range(3):\n    loss = train()\nepochs = 3\n"));

    const QVector<Match> matches = findInDocument(&doc, compilePattern(q));
    QCOMPARE(matches.size(), 2);
    QCOMPARE(matches.at(0).line, 0);
    QCOMPARE(matches.at(1).line, 2);
    QCOMPARE(matches.at(1).preview, QStringLiteral("epochs = 3"));
}

void ProjectSearchTest::previewAroundRespectsBounds()
{
    const QStringList lines = {
        QStringLiteral("self.sample_rate = sample_rate"),
        QStringLiteral("self.dma_buffer_size = 256"),
        QStringLiteral("self.estimate = 0.0")
    };

    const QVector<PreviewLine> all = previewAround(lines, 1, 1);
    QCOMPARE(all.size(), 3);
    QCOMPARE(all.at(0).line1, 1);
    QCOMPARE(all.at(1).line1, 2);
    QCOMPARE(all.at(1).text, QStringLiteral("self.dma_buffer_size = 256"));

    // Первая строка: сверху ничего не выдумываем.
    const QVector<PreviewLine> top = previewAround(lines, 0, 2);
    QCOMPARE(top.size(), 3);
    QCOMPARE(top.first().line1, 1);

    // Номер за пределами файла — пустой результат, а не мусор.
    QVERIFY(previewAround(lines, 99, 1).isEmpty());
    QVERIFY(previewAround(QStringList(), 0, 1).isEmpty());
}

QTEST_MAIN(ProjectSearchTest)
#include "projectsearch_test.moc"
