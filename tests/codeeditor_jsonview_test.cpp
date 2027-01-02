// codeeditor_jsonview_test.cpp
// Вид «Json» в редакторе карточки: пробелы показываются, перенос строк
// отключён — без этого отступ кода внутри "source" неотличим от отступа
// структуры JSON (замечание заказчика к скриншоту).
//
// Побочный контракт: режим выключается и возвращает прежние настройки,
// поэтому .py-вкладки и режим «Код» не меняются.

#include "codeeditor.h"

#include <QTest>
#include <QTextDocument>
#include <QTextOption>

class CodeEditorJsonViewTest : public QObject
{
    Q_OBJECT

private slots:
    void spacesVisibleOnlyInJsonView();
    void wordWrapDisabledOnlyInJsonView();
    void repeatedToggleIsStable();
    void showsIndentOfJsonSource();
};

void CodeEditorJsonViewTest::spacesVisibleOnlyInJsonView()
{
    CodeEditor editor;
    editor.setPlainText(QStringLiteral("{\n \"source\": [\n  \"    x = 1\\n\"\n ]\n}"));

    // По умолчанию — как .py-вкладка: точки вместо пробелов не рисуются.
    QVERIFY(!editor.jsonViewMode());
    QVERIFY(!editor.document()->defaultTextOption().flags().testFlag(
        QTextOption::ShowTabsAndSpaces));

    editor.setJsonViewMode(true);
    QVERIFY(editor.jsonViewMode());
    QVERIFY(editor.document()->defaultTextOption().flags().testFlag(
        QTextOption::ShowTabsAndSpaces));

    editor.setJsonViewMode(false);
    QVERIFY(!editor.jsonViewMode());
    QVERIFY(!editor.document()->defaultTextOption().flags().testFlag(
        QTextOption::ShowTabsAndSpaces));
}

void CodeEditorJsonViewTest::wordWrapDisabledOnlyInJsonView()
{
    CodeEditor editor;
    const QTextOption::WrapMode normal = editor.wordWrapMode();
    QCOMPARE(normal, QTextOption::WrapAtWordBoundaryOrAnywhere);

    editor.setJsonViewMode(true);
    QCOMPARE(editor.wordWrapMode(), QTextOption::NoWrap);

    editor.setJsonViewMode(false);
    QCOMPARE(editor.wordWrapMode(), normal);
}

// Повторные включения/выключения не должны «терять» исходный режим переноса.
void CodeEditorJsonViewTest::repeatedToggleIsStable()
{
    CodeEditor editor;
    for (int i = 0; i < 3; ++i) {
        editor.setJsonViewMode(true);
        QCOMPARE(editor.wordWrapMode(), QTextOption::NoWrap);
        editor.setJsonViewMode(false);
        QCOMPARE(editor.wordWrapMode(), QTextOption::WrapAtWordBoundaryOrAnywhere);
    }
}

// Текст не переформатируется: отступы остаются в содержимом как есть —
// именно это видит пользователь точками.
void CodeEditorJsonViewTest::showsIndentOfJsonSource()
{
    const QString raw =
        QStringLiteral("{\n"
                       " \"source\": [\n"
                       "  \"def f(x):\\n\",\n"
                       "  \"    if x:\\n\",\n"
                       "  \"        return 1\\n\"\n"
                       " ]\n"
                       "}");
    CodeEditor editor;
    editor.setPlainText(raw);
    editor.setJsonViewMode(true);

    QCOMPARE(editor.toPlainText(), raw);
    QVERIFY(editor.toPlainText().contains(QStringLiteral("  \"    if x:\\n\"")));
    QVERIFY(editor.toPlainText().contains(QStringLiteral("  \"        return 1\\n\"")));
}

QTEST_MAIN(CodeEditorJsonViewTest)
#include "codeeditor_jsonview_test.moc"
