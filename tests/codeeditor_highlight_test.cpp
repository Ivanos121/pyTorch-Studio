// codeeditor_highlight_test.cpp
//
// Жалоба: одиночный .py открывался БЕЗ подсветки — код серый, хотя свёртка,
// жёлоб и LSP работали. Перезапуск IDE лечил, то есть данные файла верные, а
// «красок» на блоках нет.
//
// Причина: QSyntaxHighlighter считает формат блока только когда его спросят,
// и запоминает результат. Документ, загруженный в ещё не разложенную вкладку
// (или пересозданный после загрузки), никто не запрашивал — форматов не
// осталось вовсе.
//
// Проверяем ровно то, что чинит пользователь, но без тяжёлого редактора:
// протокол «подсветка документа» на настоящем QSyntaxHighlighter из
// codeeditor.h. Полный CodeEditor в тест не линкуется (он тянет главное окно,
// WebEngine, libtorch и OpenCV), поэтому тот же сценарий гоняет живой прогон
// приложения: см. tools/run_tests.sh (подсветка открытого .py на снимке).

#include "codeeditor.h"

#include <QTest>
#include <QTextBlock>
#include <QTextDocument>

namespace {

// Наиболее частый цвет среди форматов блока, содержащего fragment.
// Пустой QColor означает «формата нет» — ровно то, что видел пользователь.
QColor colorOfLineContaining(QTextDocument *doc, const QString &fragment)
{
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (!b.text().contains(fragment))
            continue;
        const QTextLayout *layout = b.layout();
        if (!layout)
            return QColor();
        QHash<QRgb, int> votes;
        for (const QTextLayout::FormatRange &r : layout->formats()) {
            if (r.format.foreground().style() == Qt::NoBrush)
                continue;
            const QColor c = r.format.foreground().color();
            if (c.isValid())
                votes[c.rgb()] += qMax(1, r.length);
        }
        if (votes.isEmpty())
            return QColor();
        QRgb best = votes.constBegin().key();
        for (auto it = votes.constBegin(); it != votes.constEnd(); ++it)
            if (it.value() > votes.value(best))
                best = it.key();
        return QColor(best);
    }
    return QColor();
}

} // namespace

class CodeEditorHighlightTest : public QObject
{
    Q_OBJECT

private slots:
    void highlightsPythonOnceLaidOut();
    void detachedHighlighterIsReattached();
    void rehighlightIdempotent();
};

void CodeEditorHighlightTest::highlightsPythonOnceLaidOut()
{
    // Исходное состояние: документ «как после открытия файла» — текст уже
    // есть, но вкладку ещё не показывали.
    QTextDocument doc;
    PythonHighlighter hl(&doc);
    doc.setPlainText(QStringLiteral("import torch\nclass Model:\n    pass\n"));

    // Именно этот вызов делает живьём первый показ вкладки (CodeEditor).
    hl.rehighlight();

    // Раскладка нужна, чтобы QTextLayout содержал форматы (в живом окне её
    // делает QPlainTextEdit при отрисовке).
    doc.documentLayout()->documentSize();

    QVERIFY2(colorOfLineContaining(&doc, QStringLiteral("import")).isValid(),
             "ключевые слова не получили цвет — это и есть «серый файл»");
}

void CodeEditorHighlightTest::detachedHighlighterIsReattached()
{
    // Сломанное состояние из баг-репорта: хайлайтер отцепили от документа
    // (setDocument(nullptr) в setLanguage), после чего подсветки нет.
    QTextDocument doc;
    PythonHighlighter hl(&doc);
    doc.setPlainText(QStringLiteral("def forward(self):\n    return 1\n"));
    hl.setDocument(nullptr);

    // Лечение — повторно подключить хайлайтер к документу (так делает
    // CodeEditor::refreshHighlighting перед rehighlight()).
    hl.setDocument(&doc);
    hl.rehighlight();
    doc.documentLayout()->documentSize();

    QVERIFY2(colorOfLineContaining(&doc, QStringLiteral("def")).isValid(),
             "после повторного setDocument() подсветка не вернулась");
}

void CodeEditorHighlightTest::rehighlightIdempotent()
{
    // Повторный вызов (первый показ, затем смена вкладки, затем тема) не
    // должен ни падать, ни менять цвет — иначе «ремонт» мигал бы на глазах.
    QTextDocument doc;
    PythonHighlighter hl(&doc);
    doc.setPlainText(QStringLiteral("x = 1  # комментарий\n"));

    hl.rehighlight();
    doc.documentLayout()->documentSize();
    const QColor first = colorOfLineContaining(&doc, QStringLiteral("x = 1"));

    hl.rehighlight();
    hl.rehighlight();
    doc.documentLayout()->documentSize();
    const QColor second = colorOfLineContaining(&doc, QStringLiteral("x = 1"));

    QCOMPARE(second, first);
}

QTEST_MAIN(CodeEditorHighlightTest)
#include "codeeditor_highlight_test.moc"
