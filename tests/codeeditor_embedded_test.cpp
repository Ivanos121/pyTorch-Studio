// codeeditor_embedded_test.cpp
// Изолированные автотесты embedded-режима CodeEditor.
//
// ЦЕЛЬ: подтвердить, что setEmbeddedMode(true) ведёт себя как заявлено, и —
// главное — что setEmbeddedMode(false) (режим .py-вкладки) НЕ меняется.
//
// Запуск:
//   QT_QPA_PLATFORM=offscreen ./build/local-debug/codeeditor-tests

#include "codeeditor.h"

#include <QApplication>
#include <QJsonObject>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTest>
#include <QSignalSpy>
#include <QWheelEvent>

class CodeEditorEmbeddedTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    // Нерегрессия обычного (.py) режима
    void defaultIsNotEmbedded();
    void defaultGutterWidthReservesFourDigits();
    void defaultKeepsMinimapFlag();
    void defaultKeepsScrollBars();

    // Embedded-режим
    void embeddedGutterIsNarrower();
    void embeddedHidesMinimap();
    void embeddedHasNoVerticalScrollBar();
    void embeddedHeightFollowsContent();
    void embeddedHeightIsClampedToMax();
    void embeddedHeightReturnsToDefaultOnDisable();

    // Гуттер-иконки
    void gutterMarksStoredAndCleared();
    void gutterMarkClickEmitsRunSignal();
    void gutterMarkClickOnPlainLineDoesNothing();
    void gutterMarksIgnoredInNonEmbedded();
};

void CodeEditorEmbeddedTest::initTestCase()
{
    // Не требуем реального дисплея: тест запускается с QT_QPA_PLATFORM=offscreen.
    QVERIFY(QCoreApplication::instance() != nullptr);
}

// ---------------------------------------------------------------------------
// Нерегрессия обычного режима
// ---------------------------------------------------------------------------
void CodeEditorEmbeddedTest::defaultIsNotEmbedded()
{
    CodeEditor editor;
    QVERIFY(!editor.isEmbeddedMode());
    QCOMPARE(editor.cellId(), QString());
}

void CodeEditorEmbeddedTest::defaultGutterWidthReservesFourDigits()
{
    CodeEditor editor;
    const int width = editor.lineNumberAreaWidth();
    const int digitWidth = editor.fontMetrics().horizontalAdvance(QLatin1Char('9'));
    // Обычный режим: 10 (отступ) + 4 цифры * ширина + зона фолдинга.
    const int expected = 10 + digitWidth * 4 + CodeEditor::kFoldZoneWidth;
    QCOMPARE(width, expected);
}

void CodeEditorEmbeddedTest::defaultKeepsMinimapFlag()
{
    CodeEditor editor;
    // Миникарта по умолчанию включена; setEmbeddedMode(false) не должен её менять.
    QVERIFY(editor.isMinimapEnabled());
    editor.setEmbeddedMode(false);
    QVERIFY(editor.isMinimapEnabled());
}

void CodeEditorEmbeddedTest::defaultKeepsScrollBars()
{
    CodeEditor editor;
    QCOMPARE(editor.verticalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
    QCOMPARE(editor.horizontalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
    QCOMPARE(editor.lineWrapMode(), QPlainTextEdit::WidgetWidth);
}

// ---------------------------------------------------------------------------
// Embedded-режим
// ---------------------------------------------------------------------------
void CodeEditorEmbeddedTest::embeddedGutterIsNarrower()
{
    CodeEditor editor;
    const int normalWidth = editor.lineNumberAreaWidth();
    editor.setEmbeddedMode(true);
    const int embeddedWidth = editor.lineNumberAreaWidth();
    QVERIFY2(embeddedWidth < normalWidth,
             qPrintable(QStringLiteral("embedded=%1 normal=%2")
                            .arg(embeddedWidth).arg(normalWidth)));

    const int digitWidth = editor.fontMetrics().horizontalAdvance(QLatin1Char('9'));
    QCOMPARE(embeddedWidth, 10 + digitWidth * 3 + CodeEditor::kFoldZoneWidth);
}

void CodeEditorEmbeddedTest::embeddedHidesMinimap()
{
    CodeEditor editor;
    QVERIFY(editor.isMinimapEnabled());
    editor.setEmbeddedMode(true);
    QVERIFY(!editor.isMinimapEnabled());
}

void CodeEditorEmbeddedTest::embeddedHasNoVerticalScrollBar()
{
    CodeEditor editor;
    editor.setEmbeddedMode(true);
    QCOMPARE(editor.verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    // Горизонтальная полоса нужна: строки не переносятся.
    QCOMPARE(editor.lineWrapMode(), QPlainTextEdit::NoWrap);
    QCOMPARE(editor.horizontalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
}

void CodeEditorEmbeddedTest::embeddedHeightFollowsContent()
{
    CodeEditor editor;
    editor.setEmbeddedMaxHeight(5000);
    editor.setEmbeddedMode(true);
    editor.setPlainText(QStringLiteral("x = 1"));

    const int oneLine = editor.updateEmbeddedHeight();
    QCOMPARE(editor.height(), oneLine);

    // 15 строк — высота должна заметно подрасти.
    QStringList lines;
    for (int i = 0; i < 15; ++i)
        lines << QStringLiteral("var_%1 = %1").arg(i);
    editor.setPlainText(lines.join(QLatin1Char('\n')));

    const int fifteenLines = editor.updateEmbeddedHeight();
    QVERIFY2(fifteenLines > oneLine,
             qPrintable(QStringLiteral("1стр=%1 15стр=%2").arg(oneLine).arg(fifteenLines)));
    QCOMPARE(editor.height(), fifteenLines);

    // Пустой текст не должен схлопнуться в ноль: минимум = высота одной строки.
    editor.setPlainText(QString());
    const int emptyHeight = editor.updateEmbeddedHeight();
    QVERIFY(emptyHeight > 0);
    QVERIFY(emptyHeight <= oneLine);   // меньше или равно одной строке, но не 0
}

void CodeEditorEmbeddedTest::embeddedHeightIsClampedToMax()
{
    CodeEditor editor;
    const int kMax = 120;
    editor.setEmbeddedMaxHeight(kMax);
    editor.setEmbeddedMode(true);

    QStringList lines;
    for (int i = 0; i < 500; ++i)
        lines << QStringLiteral("line_%1").arg(i);
    editor.setPlainText(lines.join(QLatin1Char('\n')));

    const int height = editor.updateEmbeddedHeight();
    QVERIFY2(height <= kMax,
             qPrintable(QStringLiteral("высота %1 > max %2").arg(height).arg(kMax)));
    QCOMPARE(editor.height(), kMax);
}

void CodeEditorEmbeddedTest::embeddedHeightReturnsToDefaultOnDisable()
{
    CodeEditor editor;
    editor.setEmbeddedMaxHeight(100);
    editor.setEmbeddedMode(true);
    editor.setPlainText(QStringLiteral("a\nb\nc\nd\ne"));
    editor.updateEmbeddedHeight();
    const int clamped = editor.height();
    QVERIFY(clamped <= 100);

    // Выключение возвращает свободный размер: maximumHeight не должен
    // остаться зажат на 100 px.
    editor.setEmbeddedMode(false);
    editor.resize(400, 300);
    QVERIFY2(editor.maximumHeight() > 100,
             qPrintable(QStringLiteral("max=%1").arg(editor.maximumHeight())));
    QVERIFY(editor.height() > clamped || editor.height() >= 100);
}

// ---------------------------------------------------------------------------
// Гуттер-иконки
// ---------------------------------------------------------------------------
void CodeEditorEmbeddedTest::gutterMarksStoredAndCleared()
{
    CodeEditor editor;
    QMap<int, CodeEditor::GutterMark> marks;
    marks.insert(1, CodeEditor::GutterMark::Runnable);
    marks.insert(3, CodeEditor::GutterMark::TestPassed);
    marks.insert(7, CodeEditor::GutterMark::TestFailed);

    editor.setGutterMarks(marks);
    QCOMPARE(editor.gutterMarkAt(1), CodeEditor::GutterMark::Runnable);
    QCOMPARE(editor.gutterMarkAt(3), CodeEditor::GutterMark::TestPassed);
    QCOMPARE(editor.gutterMarkAt(7), CodeEditor::GutterMark::TestFailed);
    QCOMPARE(editor.gutterMarkAt(2), CodeEditor::GutterMark::None);

    editor.clearGutterMarks();
    QCOMPARE(editor.gutterMarkAt(1), CodeEditor::GutterMark::None);
    QCOMPARE(editor.gutterMarkAt(7), CodeEditor::GutterMark::None);
}

void CodeEditorEmbeddedTest::gutterMarkClickEmitsRunSignal()
{
    CodeEditor editor;
    editor.setEmbeddedMode(true);
    editor.setCellId(QStringLiteral("cell-42"));

    QMap<int, CodeEditor::GutterMark> marks;
    marks.insert(2, CodeEditor::GutterMark::Runnable);
    editor.setGutterMarks(marks);

    QSignalSpy spy(&editor, &CodeEditor::gutterRunRequested);
    QVERIFY(editor.handleGutterIconClick(2));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("cell-42"));
    QCOMPARE(spy.at(0).at(1).toInt(), 2);

    // Упавший тест тоже «кликабелен» (повторный запуск).
    marks.insert(5, CodeEditor::GutterMark::TestFailed);
    editor.setGutterMarks(marks);
    QSignalSpy spy2(&editor, &CodeEditor::gutterRunRequested);
    QVERIFY(editor.handleGutterIconClick(5));
    QCOMPARE(spy2.count(), 1);
}

void CodeEditorEmbeddedTest::gutterMarkClickOnPlainLineDoesNothing()
{
    CodeEditor editor;
    editor.setEmbeddedMode(true);
    QMap<int, CodeEditor::GutterMark> marks;
    marks.insert(1, CodeEditor::GutterMark::Runnable);
    editor.setGutterMarks(marks);

    QSignalSpy spy(&editor, &CodeEditor::gutterRunRequested);
    // Строка без значка — клик не наш, брейкпоинт/обычный клик.
    QVERIFY(!editor.handleGutterIconClick(9));
    QCOMPARE(spy.count(), 0);

    // TestPassed — не «запустить», клик ничего не эмитит.
    marks.clear();
    marks.insert(2, CodeEditor::GutterMark::TestPassed);
    editor.setGutterMarks(marks);
    QVERIFY(!editor.handleGutterIconClick(2));
    QCOMPARE(spy.count(), 0);
}

void CodeEditorEmbeddedTest::gutterMarksIgnoredInNonEmbedded()
{
    CodeEditor editor;
    // Обычный файл: маркеры не применяются (даже если кто-то их выставил).
    QMap<int, CodeEditor::GutterMark> marks;
    marks.insert(1, CodeEditor::GutterMark::Runnable);
    editor.setGutterMarks(marks);

    QSignalSpy spy(&editor, &CodeEditor::gutterRunRequested);
    QVERIFY(!editor.handleGutterIconClick(1));
    QCOMPARE(spy.count(), 0);
}

QTEST_MAIN(CodeEditorEmbeddedTest)
#include "codeeditor_embedded_test.moc"
