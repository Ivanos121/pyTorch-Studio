// tests/lspdiagnosticselections_test.cpp
//
// Преобразование диагностик pylsp в селекции редактора
// (src/lspdiagnosticselections.h) на настоящем QTextDocument.
//
// Главный риск этой функции — координаты от сервера, которые приходят
// после правки кода или за концом строки: QTextCursor::setPosition()
// на неверной позиции падает. Тест держит именно эти границы.

#include <QtTest>

#include <QSet>
#include <QTextCursor>
#include <QTextDocument>

#include "lspdiagnosticselections.h"

class LspDiagnosticSelectionsTest : public QObject
{
    Q_OBJECT

private slots:
    void emptyInputGivesNoSelections();
    void nullDocumentIsSafe();
    void selectsRequestedRange();
    void waveColorBySeverity();
    void everySeverityGetsOwnUnderlineColor();
    void lineOutOfDocumentIsSkipped();
    void startBeyondDocumentIsSkipped();
    void endIsClampedToDocument();
    void zeroLengthRangeStillProducesWave();
    void tooltipCarriesMessage();
    void diagnosticAtVeryLastCharIsSafe();
};

namespace {

QTextDocument *makeDoc(const QString &text, QObject *owner)
{
    auto *doc = new QTextDocument(owner);
    doc->setPlainText(text);
    return doc;
}

NotebookLspBridge::CellDiagnostic diag(int line, int start, int end,
                                       int severity = 1,
                                       const QString &msg = QStringLiteral("err"))
{
    NotebookLspBridge::CellDiagnostic d;
    d.line = line;
    d.startChar = start;
    d.endChar = end;
    d.severity = severity;
    d.message = msg;
    d.code = QStringLiteral("E1");
    return d;
}

} // namespace

void LspDiagnosticSelectionsTest::emptyInputGivesNoSelections()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("x = 1"), &owner);
    QVERIFY(LspDiagnostics::forDocument(doc, {}).isEmpty());
}

void LspDiagnosticSelectionsTest::nullDocumentIsSafe()
{
    // Без документа функция должна вернуть пусто, а не упасть.
    QVERIFY(LspDiagnostics::forDocument(nullptr, { diag(0, 0, 1) }).isEmpty());
}

void LspDiagnosticSelectionsTest::selectsRequestedRange()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("abc def\nsecond"), &owner);
    const auto sel = LspDiagnostics::forDocument(doc, { diag(0, 4, 7) });
    QCOMPARE(sel.size(), 1);

    const QTextCursor cur = sel.at(0).cursor;
    QCOMPARE(cur.selectedText(), QStringLiteral("def"));
}

// Уровни LSP окрашены ЧЕТЫРЬМЯ разными цветами: раньше «информация» (3) и
// «подсказка» (4) были неотличимы от предупреждения.
void LspDiagnosticSelectionsTest::waveColorBySeverity()
{
    QCOMPARE(LspDiagnostics::waveColor(1), QColor(224, 62, 62));    // ошибка
    QCOMPARE(LspDiagnostics::waveColor(2), QColor(235, 145, 15));   // предупр.
    QCOMPARE(LspDiagnostics::waveColor(3), QColor(50, 130, 220));   // инфо
    QCOMPARE(LspDiagnostics::waveColor(4), QColor(130, 138, 148));  // подсказка

    // Без severity сервер диагностику не присылает — считаем ошибкой.
    QCOMPARE(LspDiagnostics::waveColor(0), LspDiagnostics::waveColor(1));

    // Главное: соседние уровни РАЗЛИЧИМЫ, а не «всё оранжевое».
    QSet<QRgb> colors;
    for (int severity = 1; severity <= 4; ++severity)
        colors.insert(LspDiagnostics::waveColor(severity).rgb());
    QCOMPARE(colors.size(), 4);
}

// В селекции реально попадает цвет своего уровня, а не только «красный».
void LspDiagnosticSelectionsTest::everySeverityGetsOwnUnderlineColor()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("alpha beta\ngamma delta"), &owner);
    QVector<NotebookLspBridge::CellDiagnostic> all;
    for (int severity = 1; severity <= 4; ++severity)
        all.append(diag(severity <= 2 ? 0 : 1, 0, 4, severity));

    const auto sel = LspDiagnostics::forDocument(doc, all);
    QCOMPARE(sel.size(), 4);
    for (int i = 0; i < 4; ++i) {
        QCOMPARE(sel.at(i).format.underlineStyle(),
                 QTextCharFormat::WaveUnderline);
        QCOMPARE(sel.at(i).format.underlineColor(),
                 LspDiagnostics::waveColor(i + 1));
    }
}

void LspDiagnosticSelectionsTest::lineOutOfDocumentIsSkipped()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("only one line"), &owner);
    // Строка 5 не существует — селекции быть не должно.
    QVERIFY(LspDiagnostics::forDocument(doc, { diag(5, 0, 3) }).isEmpty());
}

void LspDiagnosticSelectionsTest::startBeyondDocumentIsSkipped()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("short"), &owner);
    // Начало далеко за концом — не падаем и не выделяем.
    QVERIFY(LspDiagnostics::forDocument(doc, { diag(0, 999, 1005) }).isEmpty());
}

void LspDiagnosticSelectionsTest::endIsClampedToDocument()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("abc"), &owner);
    const auto sel = LspDiagnostics::forDocument(doc, { diag(0, 1, 500) });
    QCOMPARE(sel.size(), 1);
    // Выделение обрезано по концу документа, но не вылетело.
    QCOMPARE(sel.at(0).cursor.selectedText(), QStringLiteral("bc"));
}

void LspDiagnosticSelectionsTest::zeroLengthRangeStillProducesWave()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("abc"), &owner);
    // Сервер иногда присылает нулевую длину — волна всё равно должна
    // быть видна, иначе ошибка «невидима».
    const auto sel = LspDiagnostics::forDocument(doc, { diag(0, 2, 2) });
    QCOMPARE(sel.size(), 1);
    QVERIFY(!sel.at(0).cursor.selectedText().isEmpty());
}

void LspDiagnosticSelectionsTest::tooltipCarriesMessage()
{
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("abc"), &owner);
    const auto sel = LspDiagnostics::forDocument(
        doc, { diag(0, 0, 1, 1, QStringLiteral("undefined name 'x'")) });
    QCOMPARE(sel.size(), 1);
    // В подсказке виден уровень: «Ошибка — текст».
    QVERIFY(sel.at(0).format.toolTip().contains(
        QStringLiteral("undefined name 'x'")));
    QVERIFY(sel.at(0).format.toolTip().contains(QStringLiteral("Ошибка")));
}

void LspDiagnosticSelectionsTest::diagnosticAtVeryLastCharIsSafe()
{
    // РЕГРЕССИЯ (найдена живым прогоном): диагностика на последнем символе
    // документа. Внутри qBound(start + 1, end, maxPos) получалось min > max,
    // и Qt валил ПРИЛОЖЕНИЕ через ASSERT "!(max < min)". Тест держит эту
    // границу: либо селекция на последний символ, либо ничего — но без падения.
    QObject owner;
    QTextDocument *doc = makeDoc(QStringLiteral("abc"), &owner);
    const auto sel = LspDiagnostics::forDocument(doc, { diag(0, 2, 3) });
    QVERIFY(sel.size() <= 1);

    // Позиция 3 — конец строки («после c»), ещё валидная: селекция может
    // быть, но падать нельзя. Позиция 4 — уже за документом, её пропускаем.
    QVERIFY(LspDiagnostics::forDocument(doc, { diag(0, 3, 4) }).size() <= 1);
    QVERIFY(LspDiagnostics::forDocument(doc, { diag(0, 4, 5) }).isEmpty());
    QVERIFY(LspDiagnostics::forDocument(doc, { diag(0, 999, 1000) }).isEmpty());
}

QTEST_MAIN(LspDiagnosticSelectionsTest)
#include "lspdiagnosticselections_test.moc"
