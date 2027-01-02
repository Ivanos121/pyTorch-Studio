// notebookdiagnosticfilter_test.cpp
//
// Что проверяем и почему:
//   1. Классификация кодов — единственное место, где решается «это ошибка,
//      стиль или артефакт». Ошибка здесь = красным сверкает весь блокнот
//      (замер на train_model.ipynb: 236 видимых проблем, из них 19 реальных).
//   2. E402 — артефакт склейки ячеек: в блокноте импорт ниже класса нормален.
//   3. При включённом флаге стиль возвращается, но помечается isStyle, чтобы
//      рисоваться серым и не попадать в пилюли.
//   4. Маппинг overlay-строк — контекст выше ячейки не принадлежит ячейке.
#include <QtTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>

#include "celllinemap.h"
#include "lspdiagnosticselections.h"
#include "notebookdiagnosticfilter.h"

class NotebookDiagnosticFilterTest : public QObject
{
    Q_OBJECT

private slots:
    void pyflakesStaysAsRealProblem();
    void pycodestyleIsStyle();
    void e402IsNotebookArtifact();
    void styleReturnsWhenEnabled();
    void infoAndHintAreSoftLayers();
    void unknownCodeIsKept();

    void overlayContextIsNotTheCell();
    void issuesAtPositionFindsHoveredIssue();
    void issuesAtPositionPrefersSeverity();
    void issuesAtPositionIgnoresOtherLines();
};

void NotebookDiagnosticFilterTest::pyflakesStaysAsRealProblem()
{
    // pyflakes code — строка «F821» или пустой (тогда source=pyflakes).
    QCOMPARE(NotebookDiagnosticFilter::classify(QStringLiteral("F821"), 1, false),
             NotebookDiagnosticFilter::Verdict::Keep);
    QCOMPARE(NotebookDiagnosticFilter::classify(QString(), 1, false),
             NotebookDiagnosticFilter::Verdict::Keep);
    QCOMPARE(NotebookDiagnosticFilter::classify(QString(), 2, false),
             NotebookDiagnosticFilter::Verdict::Keep);
}

void NotebookDiagnosticFilterTest::pycodestyleIsStyle()
{
    // Именно эти коды дали 217 из 236 «проблем» на train_model.ipynb.
    for (const QString &code : {QStringLiteral("E501"), QStringLiteral("W293"),
                                QStringLiteral("W291"), QStringLiteral("E701"),
                                QStringLiteral("E261"), QStringLiteral("E301"),
                                QStringLiteral("E302"), QStringLiteral("E305")}) {
        QCOMPARE(NotebookDiagnosticFilter::classify(code, 2, false),
                 NotebookDiagnosticFilter::Verdict::Drop);
        QCOMPARE(NotebookDiagnosticFilter::classify(code, 2, true),
                 NotebookDiagnosticFilter::Verdict::Style);
    }
}

void NotebookDiagnosticFilterTest::e402IsNotebookArtifact()
{
    // Не показываем никогда — даже когда стиль включён: в блокноте это не код.
    QCOMPARE(NotebookDiagnosticFilter::classify(QStringLiteral("E402"), 2, false),
             NotebookDiagnosticFilter::Verdict::Drop);
    QCOMPARE(NotebookDiagnosticFilter::classify(QStringLiteral("E402"), 2, true),
             NotebookDiagnosticFilter::Verdict::Drop);
}

void NotebookDiagnosticFilterTest::styleReturnsWhenEnabled()
{
    // Флаг один на весь слой: без него ни один стилевой код не проходит.
    int kept = 0;
    for (const QString &code : {QStringLiteral("E501"), QStringLiteral("W391"),
                                QStringLiteral("E731")}) {
        if (NotebookDiagnosticFilter::classify(code, 2, false)
            != NotebookDiagnosticFilter::Verdict::Drop)
            ++kept;
    }
    QCOMPARE(kept, 0);
}

void NotebookDiagnosticFilterTest::infoAndHintAreSoftLayers()
{
    // Плагины присылают 3/4 (информация/подсказка). В блокноте их слой тоже
    // «мягкий»: без флага не показываем, чтобы не конкурировать с ошибками.
    QCOMPARE(NotebookDiagnosticFilter::classify(QStringLiteral("X100"), 3, false),
             NotebookDiagnosticFilter::Verdict::Drop);
    QCOMPARE(NotebookDiagnosticFilter::classify(QStringLiteral("X100"), 4, false),
             NotebookDiagnosticFilter::Verdict::Drop);
    QCOMPARE(NotebookDiagnosticFilter::classify(QStringLiteral("X100"), 3, true),
             NotebookDiagnosticFilter::Verdict::Keep);
}

void NotebookDiagnosticFilterTest::unknownCodeIsKept()
{
    // Неопознанный код — не повод прятать настоящую проблему.
    QCOMPARE(NotebookDiagnosticFilter::classify(QStringLiteral("mypy-attr"), 1, false),
             NotebookDiagnosticFilter::Verdict::Keep);
}

void NotebookDiagnosticFilterTest::overlayContextIsNotTheCell()
{
    int local = -1;
    // Строки 0..2 — код вышестоящих ячеек.
    QVERIFY(!CellLineMap::overlayLineToLocal(2, 3, &local));
    // Первая строка самой ячейки — overlay 3 → local 0.
    QVERIFY(CellLineMap::overlayLineToLocal(3, 3, &local));
    QCOMPARE(local, 0);
}

// Собирает документ и селекции тем же путём, что и блокнот: forDocument().
static QList<QTextEdit::ExtraSelection>
selectionsFor(QTextDocument *doc, const QVector<NotebookLspBridge::CellDiagnostic> &diags)
{
    return LspDiagnostics::forDocument(doc, diags);
}

void NotebookDiagnosticFilterTest::issuesAtPositionFindsHoveredIssue()
{
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("import torch\nx = undefined_name\n"));

    QVector<NotebookLspBridge::CellDiagnostic> diags;
    NotebookLspBridge::CellDiagnostic cd;
    cd.line = 1;
    cd.startChar = 4;
    cd.endChar = 18;
    cd.severity = 1;
    cd.code = QStringLiteral("undefined-name");
    cd.message = QStringLiteral("undefined name 'undefined_name'");
    diags.append(cd);

    const auto sel = selectionsFor(&doc, diags);
    QCOMPARE(sel.size(), 1);

    // Внутри волны — попадание.
    const auto hits = LspDiagnostics::issuesAtPosition(sel, 1, 6);
    QCOMPARE(hits.size(), 1);
    QCOMPARE(hits.first().severity, 1);
    // Код и текст восстанавливаются из tooltip (см. forDocument).
    QCOMPARE(hits.first().code, QStringLiteral("undefined-name"));
    QVERIFY(hits.first().message.contains(QStringLiteral("undefined name")));

    // Мимо волны — пусто.
    QVERIFY(LspDiagnostics::issuesAtPosition(sel, 1, 19).isEmpty());
    QVERIFY(LspDiagnostics::issuesAtPosition(sel, 0, 6).isEmpty());
}

void NotebookDiagnosticFilterTest::issuesAtPositionPrefersSeverity()
{
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("value = compute()\n"));

    // На одном фрагменте — предупреждение (добавлено первым) и ошибка.
    QVector<NotebookLspBridge::CellDiagnostic> diags;
    NotebookLspBridge::CellDiagnostic warn;
    warn.line = 0;
    warn.startChar = 8;
    warn.endChar = 15;
    warn.severity = 2;
    warn.code = QStringLiteral("W001");
    warn.message = QStringLiteral("warning text");
    diags.append(warn);

    NotebookLspBridge::CellDiagnostic err;
    err.line = 0;
    err.startChar = 8;
    err.endChar = 15;
    err.severity = 1;
    err.code = QStringLiteral("E001");
    err.message = QStringLiteral("error text");
    diags.append(err);

    const auto sel = selectionsFor(&doc, diags);
    const auto hits = LspDiagnostics::issuesAtPosition(sel, 0, 9);
    QCOMPARE(hits.size(), 2);
    // Карточка показывает первую — ошибку, несмотря на порядок добавления.
    QCOMPARE(hits.first().severity, 1);
    QCOMPARE(hits.first().code, QStringLiteral("E001"));
}

void NotebookDiagnosticFilterTest::issuesAtPositionIgnoresOtherLines()
{
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("aaa\nbbb\n"));

    QVector<NotebookLspBridge::CellDiagnostic> diags;
    NotebookLspBridge::CellDiagnostic cd;
    cd.line = 0;
    cd.startChar = 0;
    cd.endChar = 3;
    cd.severity = 2;
    cd.code = QStringLiteral("W002");
    cd.message = QStringLiteral("text");
    diags.append(cd);

    const auto sel = selectionsFor(&doc, diags);
    // Символ с тем же смещением, но на следующей строке — не наша проблема.
    QVERIFY(LspDiagnostics::issuesAtPosition(sel, 1, 0).isEmpty());
}

QTEST_MAIN(NotebookDiagnosticFilterTest)
#include "notebookdiagnosticfilter_test.moc"
