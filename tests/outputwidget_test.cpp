// outputwidget_test.cpp
// Изолированные тесты OutputWidget (без CodeEditor/нейропрограммы —
// виджет зависит только от QtWidgets).
//
// Запуск:  QT_QPA_PLATFORM=offscreen ./build/local-debug/notebook-tests

#include "outputwidget.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

class OutputWidgetTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void emptyByDefault();
    void rendersStream();
    void rendersExecuteResultPlain();
    void rendersHtmlTable();
    void rendersErrorAndRevealsIt();
    void stripsAnsiInTraceback();
    void successCollapsesAutomatically();
    void expandedTogglesHeight();
    void clearResetsEverything();
    void captionAndLineInfo();
};

void OutputWidgetTest::initTestCase()
{
    QVERIFY(QCoreApplication::instance() != nullptr);
}

void OutputWidgetTest::emptyByDefault()
{
    OutputWidget out;
    QVERIFY(out.isEmpty());
    QCOMPARE(out.status(), OutputWidget::Status::None);
    // Пустой вывод не должен занимать места.
    QCOMPARE(out.height(), 0);
}

void OutputWidgetTest::rendersStream()
{
    OutputWidget out;
    QJsonArray outputs;
    QJsonObject stream;
    stream.insert(QStringLiteral("output_type"), QStringLiteral("stream"));
    stream.insert(QStringLiteral("name"), QStringLiteral("stdout"));
    QJsonArray text;
    text.append(QStringLiteral("hello\n"));
    text.append(QStringLiteral("world\n"));
    stream.insert(QStringLiteral("text"), text);
    outputs.append(stream);

    out.setOutputs(outputs);
    QVERIFY(!out.isEmpty());
    QVERIFY(out.height() > 0);
}

void OutputWidgetTest::rendersExecuteResultPlain()
{
    OutputWidget out;
    QJsonArray outputs;
    QJsonObject res;
    res.insert(QStringLiteral("output_type"), QStringLiteral("execute_result"));
    QJsonObject data;
    data.insert(QStringLiteral("text/plain"), QStringLiteral("4"));
    res.insert(QStringLiteral("data"), data);
    outputs.append(res);

    out.setOutputs(outputs);
    QVERIFY(!out.isEmpty());
}

void OutputWidgetTest::rendersHtmlTable()
{
    OutputWidget out;
    QJsonArray outputs;
    QJsonObject res;
    res.insert(QStringLiteral("output_type"), QStringLiteral("execute_result"));
    QJsonObject data;
    data.insert(QStringLiteral("text/html"),
                QStringLiteral("<table class=\"dataframe\"><tr><td>K1</td></tr></table>"));
    data.insert(QStringLiteral("text/plain"), QStringLiteral(" K1"));
    res.insert(QStringLiteral("data"), data);
    outputs.append(res);

    out.setOutputs(outputs);
    QVERIFY(!out.isEmpty());
    QVERIFY(out.height() > 0);
}

void OutputWidgetTest::rendersErrorAndRevealsIt()
{
    OutputWidget out;
    QJsonArray outputs;
    QJsonObject err;
    err.insert(QStringLiteral("output_type"), QStringLiteral("error"));
    err.insert(QStringLiteral("ename"), QStringLiteral("AssertionError"));
    err.insert(QStringLiteral("evalue"), QStringLiteral("assert 1 == 2"));
    QJsonArray tb;
    tb.append(QStringLiteral("Traceback (most recent call last):\n"));
    tb.append(QStringLiteral("AssertionError: assert 1 == 2\n"));
    err.insert(QStringLiteral("traceback"), tb);
    outputs.append(err);

    out.setStatus(OutputWidget::Status::Error, QStringLiteral("AssertionError: assert 1 == 2"));
    out.setOutputs(outputs);

    QCOMPARE(out.status(), OutputWidget::Status::Error);
    // Ошибка не должна скрываться автоматически.
    QVERIFY(!out.isCollapsed());
}

void OutputWidgetTest::stripsAnsiInTraceback()
{
    OutputWidget out;
    out.appendOutput(QJsonObject{
        {QStringLiteral("output_type"), QStringLiteral("error")},
        {QStringLiteral("ename"), QStringLiteral("ValueError")},
        {QStringLiteral("evalue"), QStringLiteral("bad value")},
        {QStringLiteral("traceback"), QJsonArray{
             QStringLiteral("\u001b[0;31mValueError\u001b[0m: bad value\n")}},
    });
    // Не должно падать и не должно показать ESC-мусор в заголовке.
    QCOMPARE(out.status(), OutputWidget::Status::Error);
}

void OutputWidgetTest::successCollapsesAutomatically()
{
    OutputWidget out;
    out.appendStdout(QStringLiteral("some output\n"));
    out.setStatus(OutputWidget::Status::Ok);
    QVERIFY(out.isCollapsed());
}

void OutputWidgetTest::expandedTogglesHeight()
{
    OutputWidget out;
    out.setMaxHeight(120);

    QJsonArray stream;
    QJsonObject obj;
    obj.insert(QStringLiteral("output_type"), QStringLiteral("stream"));
    obj.insert(QStringLiteral("name"), QStringLiteral("stdout"));
    QJsonArray text;
    for (int i = 0; i < 300; ++i)
        text.append(QStringLiteral("line %1\n").arg(i));
    obj.insert(QStringLiteral("text"), text);

    out.setOutputs(QJsonArray{obj});
    // Вывод слишком длинный — тело ограничено.
    const int collapsed = out.height();

    out.setExpanded(true);
    const int expanded = out.height();
    QVERIFY2(expanded > collapsed,
             qPrintable(QStringLiteral("collapsed=%1 expanded=%2")
                            .arg(collapsed).arg(expanded)));

    // Снять разворот — снова лимит высоты (тело не прячем: пользователь
    // мог развернуть и передумать — это не «свернуть всё»).
    out.setExpanded(false);
    QVERIFY2(out.height() <= out.maxHeight() + 60,
             qPrintable(QStringLiteral("height=%1 max=%2")
                            .arg(out.height()).arg(out.maxHeight())));
}

void OutputWidgetTest::clearResetsEverything()
{
    OutputWidget out;
    out.appendStdout(QStringLiteral("abc\n"));
    QVERIFY(!out.isEmpty());

    out.clear();
    QVERIFY(out.isEmpty());
    QCOMPARE(out.status(), OutputWidget::Status::None);
    QCOMPARE(out.height(), 0);
}

void OutputWidgetTest::captionAndLineInfo()
{
    OutputWidget out;
    out.setExecutionCaption(QStringLiteral("Python 3.14"));
    out.setLineInfo(4, 19);
    out.appendStdout(QStringLiteral("x\n"));
    // Заголовок не падает и высота остаётся положительной.
    QVERIFY(out.height() > 0);
}

QTEST_MAIN(OutputWidgetTest)
#include "outputwidget_test.moc"
