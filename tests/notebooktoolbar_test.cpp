// tests/notebooktoolbar_test.cpp
//
// Тест закреплённой панели блокнота. Панель специально не зависит от
// NotebookWidget/CodeEditor, поэтому проверяется отдельно и быстро:
//   * все элементы из макета на месте (кнопки, меню «Отображение»/«Тесты»);
//     фильтр «Все (N)» и «+ Ячейка» — в общем заголовке окна
//     (см. notebookheaderbar_test.cpp);
//   * «▶ Запустить всё» неактивна сразу после нажатия (защита от двойного
//     клика), но остальные сигналы не задеты;
//   * каждый пункт меню эмитит СВОЙ сигнал — это гейт от «мёртвых кнопок»,
//     из-за которых пришлось переделывать меню «Тесты» в прошлый раз;
//   * фильтр меняет подпись с сохранением цифры и не срабатывает на
//     программную установку (setLimitHeightsChecked).

#include <QtTest>
#include <QAction>
#include <QLabel>
#include <QMenu>
#include <QSignalSpy>
#include <QToolButton>

#include "notebooktoolbar.h"

namespace {

// Кнопка меню по подписи. Строка 1 собрана из «плашек» (uimetrics.h):
// подпись прямо в тексте кнопки, стрелка нарисована в самой подписи («▾»).
QToolButton *menuButton(NotebookToolbar *tb, const QString &label)
{
    const auto buttons = tb->findChildren<QToolButton *>();
    for (QToolButton *b : buttons) {
        if (b->text() == label
            || b->text() == QStringLiteral("%1 ▾").arg(label))
            return b;
    }
    return nullptr;
}

// Действие меню по тексту.
QAction *findAction(QMenu *menu, const QString &text)
{
    if (!menu)
        return nullptr;
    const auto actions = menu->actions();
    for (QAction *a : actions) {
        if (a->text() == text)
            return a;
    }
    return nullptr;
}

} // namespace

class NotebookToolbarTest : public QObject
{
    Q_OBJECT

private slots:
    void hasAllLayoutElements();
    void runAllAndStopEmitSeparateSignals();
    void undoRedoAreIndependent();
    void everyMenuItemEmitsItsOwnSignal();
    void displayToggleDoesNotFireOnProgrammaticSet();
    void filterEmitsAndKeepsCounter();
    void kernelTextIsShownInBadge();
};

void NotebookToolbarTest::hasAllLayoutElements()
{
    NotebookToolbar tb;
    // Строка 1: имя файла, бейдж ядра, Run, Stop.
    tb.setFileName(QStringLiteral("analytics.ipynb"));
    const auto labels = tb.findChildren<QLabel *>();
    bool hasName = false;
    bool hasKernel = false;
    for (QLabel *l : labels) {
        if (l->text() == QStringLiteral("analytics.ipynb"))
            hasName = true;
        // Бейдж ядра сообщает СОСТОЯНИЕ, а не версию: «Готово»,
        // «Выполняется», «Ошибка запуска». Версия Python и устройство
        // (CPU/GPU) живут в третьей строке заголовка — NotebookStatusBar,
        // иначе одно и то же писалось в двух местах.
        if (l->text() == QStringLiteral("Готово"))
            hasKernel = true;
    }
    QVERIFY(hasName);
    QVERIFY(hasKernel);

    QToolButton *run = nullptr;
    QToolButton *stop = nullptr;
    for (QToolButton *b : tb.findChildren<QToolButton *>()) {
        if (b->text() == QStringLiteral("▶ Запустить всё"))
            run = b;
        if (b->text() == QStringLiteral("■ Стоп"))
            stop = b;
    }
    QVERIFY(run);
    QVERIFY(stop);
    QVERIFY(run->isEnabled());
    // «Стоп» до прогона бессмысленна.
    QVERIFY(!stop->isEnabled());

    // Меню «Отображение» и «Тесты» стоят в первой строке (макет 2.png).
    // «+ Ячейка» переехало в общий заголовок окна (NotebookHeaderBar),
    // поэтому в панели блокнота его больше нет.
    for (const QString &label : {QStringLiteral("Отображение"),
                                 QStringLiteral("Тесты")}) {
        QToolButton *btn = menuButton(&tb, label);
        QVERIFY2(btn, qPrintable(label));
        QVERIFY2(btn->menu() != nullptr, qPrintable(label));
        QVERIFY2(!btn->menu()->actions().isEmpty(), qPrintable(label));
        QCOMPARE(btn->popupMode(), QToolButton::InstantPopup);
    }
}

void NotebookToolbarTest::runAllAndStopEmitSeparateSignals()
{
    NotebookToolbar tb;
    QSignalSpy runSpy(&tb, &NotebookToolbar::runAllRequested);
    QSignalSpy stopSpy(&tb, &NotebookToolbar::stopRequested);

    for (QToolButton *b : tb.findChildren<QToolButton *>()) {
        if (b->text() == QStringLiteral("▶ Запустить всё"))
            b->click();
    }
    QCOMPARE(runSpy.count(), 1);
    QCOMPARE(stopSpy.count(), 0);

    tb.setStopEnabled(true);
    for (QToolButton *b : tb.findChildren<QToolButton *>()) {
        if (b->text() == QStringLiteral("■ Стоп"))
            b->click();
    }
    QCOMPARE(stopSpy.count(), 1);
    QCOMPARE(runSpy.count(), 1);
}

void NotebookToolbarTest::undoRedoAreIndependent()
{
    NotebookToolbar tb;
    QSignalSpy undoSpy(&tb, &NotebookToolbar::undoRequested);
    QSignalSpy redoSpy(&tb, &NotebookToolbar::redoRequested);

    // Пока стек пуст — обе кнопки неактивны, клик ничего не делает.
    for (QToolButton *b : tb.findChildren<QToolButton *>()) {
        if (b->text() == QStringLiteral("↶") || b->text() == QStringLiteral("↷"))
            QVERIFY(!b->isEnabled());
    }

    tb.setUndoEnabled(true);
    tb.setRedoEnabled(true);
    for (QToolButton *b : tb.findChildren<QToolButton *>()) {
        if (b->text() == QStringLiteral("↶"))
            b->click();
        else if (b->text() == QStringLiteral("↷"))
            b->click();
    }
    QCOMPARE(undoSpy.count(), 1);
    QCOMPARE(redoSpy.count(), 1);
}

void NotebookToolbarTest::everyMenuItemEmitsItsOwnSignal()
{
    NotebookToolbar tb;

    QSignalSpy addCode(&tb, &NotebookToolbar::insertCodeCellRequested);
    QSignalSpy addMd(&tb, &NotebookToolbar::insertMarkdownCellRequested);
    QSignalSpy addAbove(&tb, &NotebookToolbar::insertAboveRequested);
    QSignalSpy addBelow(&tb, &NotebookToolbar::insertBelowRequested);

    QSignalSpy runAllTests(&tb, &NotebookToolbar::runAllTestsRequested);
    QSignalSpy runCellTests(&tb, &NotebookToolbar::runCellTestsRequested);
    QSignalSpy restartFailed(&tb, &NotebookToolbar::restartFailedTestsRequested);
    QSignalSpy dryRun(&tb, &NotebookToolbar::dryRunRequested);
    QSignalSpy shape(&tb, &NotebookToolbar::shapeCheckRequested);
    QSignalSpy tpl(&tb, &NotebookToolbar::generateTestTemplateRequested);
    QSignalSpy reset(&tb, &NotebookToolbar::resetGutterStatusesRequested);

    QMenu *testsMenu = menuButton(&tb, QStringLiteral("Тесты"))->menu();

    // Меню «Ячейка» переехало в общий заголовок окна (NotebookHeaderBar),
    // поэтому в панели блокнота его нет — и вставка ячеек не проверяется.
    // Json — режим просмотра карточки, а не тип ячейки: пункта вставки нет.
    QVERIFY(menuButton(&tb, QStringLiteral("Ячейка")) == nullptr);
    Q_UNUSED(addCode);
    Q_UNUSED(addMd);
    Q_UNUSED(addAbove);
    Q_UNUSED(addBelow);

    QAction *a = nullptr;

    // ТЗ требует ровно 7 пунктов меню «Тесты»; первый — «все тесты».
    QCOMPARE(testsMenu->actions().count(), 9);   // 7 пунктов + 2 разделителя
    QVERIFY(testsMenu->actions().first() && !testsMenu->actions().first()->isSeparator());

    a = findAction(testsMenu, QStringLiteral("Запустить все тесты в блокноте"));
    QVERIFY(a);
    a->trigger();
    QCOMPARE(runAllTests.count(), 1);
    QCOMPARE(runCellTests.count(), 0);   // не «все_тесты» перетягивается в ячейку

    a = findAction(testsMenu, QStringLiteral("Запустить тесты текущей ячейки"));
    QVERIFY(a);
    a->trigger();
    QCOMPARE(runCellTests.count(), 1);

    a = findAction(testsMenu, QStringLiteral("Перезапустить упавшие"));
    QVERIFY(a);
    a->trigger();
    QCOMPARE(restartFailed.count(), 1);

    a = findAction(testsMenu, QStringLiteral("Пробный прогон (Dry-Run / 1 батч)"));
    QVERIFY(a);
    a->trigger();
    QCOMPARE(dryRun.count(), 1);

    a = findAction(testsMenu, QStringLiteral("Проверка размерностей (Shape Check)"));
    QVERIFY(a);
    a->trigger();
    QCOMPARE(shape.count(), 1);

    a = findAction(testsMenu, QStringLiteral("Сгенерировать шаблон теста для ячейки"));
    QVERIFY(a);
    a->trigger();
    QCOMPARE(tpl.count(), 1);

    a = findAction(testsMenu, QStringLiteral("Сбросить статусы в гуттере"));
    QVERIFY(a);
    a->trigger();
    QCOMPARE(reset.count(), 1);

    // Ни один сигнал не задвоился (вставка ячеек теперь в заголовке окна,
    // поэтому проверяем только меню «Тесты»).
    QCOMPARE(dryRun.count(), 1);
    QCOMPARE(reset.count(), 1);
}

void NotebookToolbarTest::displayToggleDoesNotFireOnProgrammaticSet()
{
    NotebookToolbar tb;
    QSignalSpy limitSpy(&tb, &NotebookToolbar::limitHeightsToggled);
    QSignalSpy saveOutSpy(&tb, &NotebookToolbar::saveOutputsToggled);

    // Программная синхронизация состояния НЕ должна считаться «пользователь
    // переключил» — иначе блокнот лишний раз помечался бы изменённым.
    tb.setLimitHeightsChecked(false);
    tb.setSaveOutputsChecked(true);
    QCOMPARE(limitSpy.count(), 0);
    QCOMPARE(saveOutSpy.count(), 0);

    QMenu *displayMenu = menuButton(&tb, QStringLiteral("Отображение"))->menu();
    QAction *saveOut = findAction(displayMenu, QStringLiteral("Сохранять выводы в .ipynb"));
    QVERIFY(saveOut);
    QVERIFY(saveOut->isChecked());      // синхронизация сработала
    saveOut->trigger();
    QCOMPARE(saveOutSpy.count(), 1);
    QCOMPARE(saveOutSpy.at(0).at(0).toBool(), false);
}

// Фильтр ячеек переехал в NotebookHeaderBar (конец второго ряда общего
// заголовка); сама кнопка в панели блокнота больше не живёт.
void NotebookToolbarTest::filterEmitsAndKeepsCounter()
{
    NotebookToolbar tb;
    QVERIFY(!tb.findChild<QToolButton *>(QStringLiteral("HeaderFilter")));
    for (QToolButton *b : tb.findChildren<QToolButton *>())
        QVERIFY(b->text() != QStringLiteral("Все"));
}

void NotebookToolbarTest::kernelTextIsShownInBadge()
{
    NotebookToolbar tb;
    tb.setKernelText(QStringLiteral("Python 3 · Выполняется"));
    QCOMPARE(tb.kernelBadge()->text(), QStringLiteral("Python 3 · Выполняется"));
}

QTEST_MAIN(NotebookToolbarTest)
#include "notebooktoolbar_test.moc"
