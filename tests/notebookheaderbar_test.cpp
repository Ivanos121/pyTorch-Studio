// notebookheaderbar_test.cpp
//
// Вторая строка общего заголовка окна (макет 2.png): пилюли проблем,
// «Диагностика (N)» как фильтр, «Все (N)» в конце ряда.
//
// Панель тестируется БЕЗ NotebookWidget: attachTo() принимает указатель,
// а NotebookHeaderBar не тянет neuro_programm.h. Это единственный способ
// держать её под тестами (NotebookWidget имеет циклическую зависимость от
// главного окна).

#include "notebookheaderbar.h"

#include <QAction>
#include <QLabel>
#include <QMenu>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

namespace {

QToolButton *chipById(QWidget *root, const QString &id)
{
    return root->findChild<QToolButton *>(id);
}

QAction *findAction(QMenu *menu, const QString &text)
{
    if (!menu)
        return nullptr;
    for (QAction *a : menu->actions())
        if (a->text() == text)
            return a;
    return nullptr;
}

} // namespace

class NotebookHeaderBarTest : public QObject
{
    Q_OBJECT

private slots:
    void hasAllElements();
    void copyrightSafeControlsAreSameHeight();
    void pillsAreGrayWhenEmpty();
    void pillsTurnRedAndAmber();
    void diagnosticsIsFilter();
    void filterIsLastAndShowsCounter();
    void everyFilterItemIsExclusive();
    void viewModeMenuIsTheOnlySwitch();
};

void NotebookHeaderBarTest::hasAllElements()
{
    NotebookHeaderBar bar;
    QVERIFY(chipById(&bar, QStringLiteral("HeaderAddCell")));
    // «Код ▾» — ГЛОБАЛЬНЫЙ переключатель режима всех ячеек (заказчик:
    // «первая работает со всеми ячейками сразу»). Значит у кнопки обязано
    // быть меню с двумя пунктами; раньше это был индикатор без меню, и
    // заказчик справедливо спрашивал, зачем она нужна.
    QToolButton *mode = chipById(&bar, QStringLiteral("HeaderViewMode"));
    QVERIFY(mode);
    QVERIFY(mode->menu());
    QCOMPARE(mode->menu()->actions().size(), 2);
    QVERIFY(bar.errorsPill());
    QVERIFY(bar.warningsPill());
    QVERIFY(bar.diagnosticsButton());
    QVERIFY(bar.filterButton());
}

// Пункт 2 замечаний: все кнопки и пилюли — одной высоты.
void NotebookHeaderBarTest::copyrightSafeControlsAreSameHeight()
{
    NotebookHeaderBar bar;
    bar.setDiagnosticsSummary(3, 7);
    bar.show();
    QCoreApplication::processEvents();

    const int h = chipById(&bar, QStringLiteral("HeaderAddCell"))->height();
    for (const QString &id : {QStringLiteral("HeaderViewMode"),
                              QStringLiteral("HeaderDiagnostics"),
                              QStringLiteral("HeaderFilter")}) {
        QCOMPARE(chipById(&bar, id)->height(), h);
    }
    QCOMPARE(bar.errorsPill()->height(), h);
    QCOMPARE(bar.warningsPill()->height(), h);
}

void NotebookHeaderBarTest::pillsAreGrayWhenEmpty()
{
    NotebookHeaderBar bar;
    bar.setDiagnosticsSummary(0, 0);
    QCOMPARE(bar.errorsPill()->text(), QStringLiteral("Ошибки: 0"));
    QCOMPARE(bar.warningsPill()->text(), QStringLiteral("Предупр.: 0"));
    // Нулевые пилюли видны, но неактивны — счётчик не исчезает из раскладки.
    QVERIFY(bar.errorsPill()->isVisibleTo(&bar));
    QVERIFY(!bar.errorsPill()->isEnabled());
    QVERIFY(!bar.warningsPill()->isEnabled());
    // «Диагностика» при нуле проблем недоступна.
    QVERIFY(!bar.diagnosticsButton()->isEnabled());
}

void NotebookHeaderBarTest::pillsTurnRedAndAmber()
{
    NotebookHeaderBar bar;
    bar.setDiagnosticsSummary(2, 5);
    QCOMPARE(bar.errorsPill()->text(), QStringLiteral("Ошибки: 2"));
    QCOMPARE(bar.warningsPill()->text(), QStringLiteral("Предупр.: 5"));
    QVERIFY(bar.errorsPill()->isEnabled());
    QVERIFY(bar.warningsPill()->isEnabled());
    QVERIFY(bar.diagnosticsButton()->isEnabled());
    QCOMPARE(bar.diagnosticsButton()->text(), QStringLiteral("Диагностика (7) ▾"));

    // Красная пилюля: в стиле есть красная палитра ошибок.
    QVERIFY(bar.errorsPill()->styleSheet().contains(QStringLiteral("#fdecea")));
    QVERIFY(bar.warningsPill()->styleSheet().contains(QStringLiteral("#fef7e0")));
}

void NotebookHeaderBarTest::diagnosticsIsFilter()
{
    NotebookHeaderBar bar;
    bar.setDiagnosticsSummary(2, 5);
    QSignalSpy spy(&bar, &NotebookHeaderBar::filterRequested);

    QMenu *menu = bar.diagnosticsButton()->menu();
    QVERIFY(menu);
    // Это ФИЛЬТР ячеек по критерию проблемы, а не список диагностик.
    QVERIFY(findAction(menu, QStringLiteral("Только с ошибками")));
    QVERIFY(findAction(menu, QStringLiteral("Только с ошибками")));
    QVERIFY(findAction(menu, QStringLiteral("Все ячейки")));

    QAction *failed = findAction(menu, QStringLiteral("Только с ошибками"));
    failed->trigger();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).value<NotebookHeaderBar::Filter>(),
             NotebookHeaderBar::Filter::Failed);

    // Повторный выбор того же пункта не плодит сигналов.
    failed->trigger();
    QCOMPARE(spy.count(), 1);
}

void NotebookHeaderBarTest::filterIsLastAndShowsCounter()
{
    NotebookHeaderBar bar;
    bar.setFilterText(NotebookHeaderBar::Filter::All, 10);
    QCOMPARE(bar.filterButton()->text(), QStringLiteral("Все (10) ▾"));

    bar.setFilterText(NotebookHeaderBar::Filter::Failed, 3);
    QCOMPARE(bar.filterButton()->text(), QStringLiteral("С ошибками (3) ▾"));
    QCOMPARE(bar.filter(), NotebookHeaderBar::Filter::Failed);

    // Ширина кнопки не меньше текста: иначе подпись обрежется.
    QVERIFY(bar.filterButton()->minimumWidth()
            >= bar.filterButton()->fontMetrics().horizontalAdvance(
                   bar.filterButton()->text()));
}

void NotebookHeaderBarTest::everyFilterItemIsExclusive()
{
    NotebookHeaderBar bar;
    QMenu *menu = bar.filterButton()->menu();
    QVERIFY(menu);
    QAction *passed = findAction(menu, QStringLiteral("Только успешные"));
    QVERIFY(passed);
    passed->trigger();
    int checked = 0;
    for (QAction *a : menu->actions())
        checked += a->isChecked() ? 1 : 0;
    QCOMPARE(checked, 1);
}


// «Код ▾» — единственный переключатель режима, и он действует на ВЕСЬ
// блокнот (заказчик: «первая работает со всеми ячейками сразу, остальные —
// каждая со своей ячейкой»). Проверяем ровно контракт: выбор пункта рождает
// один запрос с нужным режимом, а приход режима из блокнота НЕ рождает
// запроса обратно (иначе получилось бы кольцо «блокнот → заголовок →
// блокнот» и повторные переключения).
void NotebookHeaderBarTest::viewModeMenuIsTheOnlySwitch()
{
    NotebookHeaderBar bar;
    QToolButton *mode = chipById(&bar, QStringLiteral("HeaderViewMode"));
    QVERIFY(mode);
    QVERIFY(mode->menu());

    const QList<QAction *> items = mode->menu()->actions();
    QCOMPARE(items.size(), 2);
    QCOMPARE(items.at(0)->text(), QStringLiteral("Код"));
    QCOMPARE(items.at(1)->text(), QStringLiteral("Json"));
    QVERIFY(items.at(0)->isChecked());   // по умолчанию — код

    QSignalSpy spy(&bar, &NotebookHeaderBar::viewModeRequested);
    items.at(1)->trigger();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toInt(), int(NotebookHeaderBar::ViewMode::Json));

    // Подпись кнопки показывает действующий режим.
    bar.setNotebookViewMode(int(NotebookHeaderBar::ViewMode::Json));
    QVERIFY(mode->text().contains(QStringLiteral("Json")));
    QVERIFY(items.at(1)->isChecked());
    // И обратного сигнала не было: кольца нет.
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(NotebookHeaderBarTest)
#include "notebookheaderbar_test.moc"
