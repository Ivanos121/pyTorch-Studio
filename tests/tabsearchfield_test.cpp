// tests/tabsearchfield_test.cpp
//
// Тест поля «Поиск по проекту» из строки меню.
//
// Что проверяем:
//   1. Габарит остаётся 240x20 при любых попытках его растянуть — именно на
//      этом ломались предыдущие итерации: глобальный QSS родителя и метрики
//      шрифта QLineEdit раздували поле до 23–32px.
//   2. Enter и клик по лупе испускают submitRequested ровно один раз и
//      доносят обрезанный текст; пустой запрос ТОЖЕ испускается (нужно
//      открыть панель поиска).
//   3. Кнопка 💬 испускает chatRequested.
//   4. Кнопка 🎲 испускает docsRequested с текущим текстом.
//   5. Все три кнопки живут внутри поля и имеют нарисованные иконки.
//   6. Порядок кнопок визуально: лупа, чат, кубик (слева направо).

#include <QAction>
#include <QApplication>
#include <QLineEdit>
#include <QStyleFactory>
#include <QVBoxLayout>
#include <QWidget>
#include <QtTest>

#include "tabsearchfield.h"

class TabSearchFieldTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void geometryIsFixed();
    void geometrySurvivesParentStyling();
    void enterEmitsTrimmedText();
    void emptyEnterStillEmits();
    void buttonClickBehavesLikeEnter();
    void chatButtonEmits();
    void luckyButtonCarriesText();
    void threeActionsWithIcons();
    void actionOrderIsSearchChatLucky();
};

void TabSearchFieldTest::initTestCase()
{
    // Тот же стиль, что и в приложении (Fusion выставляется в main.cpp).
    if (QStyleFactory::keys().contains(QStringLiteral("Fusion"), Qt::CaseInsensitive))
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    // Глобальный моношрифт приложения: именно он когда-то раздувал поле.
    QFont mono;
    mono.setFamily(QStringLiteral("Liberation Mono"));
    mono.setStyleHint(QFont::TypeWriter);
    mono.setPointSize(10);
    QApplication::setFont(mono);
}

void TabSearchFieldTest::geometryIsFixed()
{
    TabSearchField field;
    field.show();
    QApplication::processEvents();

    QCOMPARE(field.width(), 240);
    QCOMPARE(field.height(), 20);
}

void TabSearchFieldTest::geometrySurvivesParentStyling()
{
    // Воспроизводим окружение IDE: родитель накатывает глобальный QSS
    // `QWidget { border: none !important; }` и держит поле в лейауте.
    QWidget host;
    host.setStyleSheet(QStringLiteral(
        "QWidget { background-color: #eff0f1 !important; border: none !important; }"));
    host.setAttribute(Qt::WA_StyledBackground, true);

    auto *layout = new QVBoxLayout(&host);
    layout->setContentsMargins(0, 0, 9, 0);
    auto *field = new TabSearchField(&host);
    layout->addWidget(field, 0, Qt::AlignVCenter);

    host.show();
    QApplication::processEvents();

    QCOMPARE(field->size(), QSize(240, 20));
    QCOMPARE(field->minimumSize(), QSize(240, 20));
    QCOMPARE(field->maximumSize(), QSize(240, 20));

    // Растягивание лейаутом не должно менять габарит.
    host.resize(600, 60);
    QApplication::processEvents();
    QCOMPARE(field->size(), QSize(240, 20));
}

void TabSearchFieldTest::enterEmitsTrimmedText()
{
    TabSearchField field;
    QSignalSpy spy(&field, &TabSearchField::submitRequested);

    field.setText(QStringLiteral("  dma_buffer_size  "));
    QTest::keyClick(&field, Qt::Key_Return);

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("dma_buffer_size"));
}

void TabSearchFieldTest::emptyEnterStillEmits()
{
    // Пустой Enter обязан открыть док поиска — иначе набрать запрос негде.
    TabSearchField field;
    QSignalSpy spy(&field, &TabSearchField::submitRequested);

    field.setText(QStringLiteral("   "));
    QTest::keyClick(&field, Qt::Key_Return);

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QString());
}

void TabSearchFieldTest::buttonClickBehavesLikeEnter()
{
    TabSearchField field;
    QSignalSpy spy(&field, &TabSearchField::submitRequested);

    field.setText(QStringLiteral("dma_buffer_size"));
    QAction *search = field.searchAction();
    QVERIFY(search);
    search->trigger();

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("dma_buffer_size"));
}

void TabSearchFieldTest::chatButtonEmits()
{
    TabSearchField field;
    QSignalSpy spy(&field, &TabSearchField::chatRequested);

    QAction *chat = field.chatAction();
    QVERIFY(chat);
    chat->trigger();
    QCOMPARE(spy.count(), 1);

    // Чат не зависит от текста: второй клик — второй сигнал.
    field.setText(QStringLiteral("что-нибудь"));
    chat->trigger();
    QCOMPARE(spy.count(), 2);
}

void TabSearchFieldTest::luckyButtonCarriesText()
{
    TabSearchField field;
    QSignalSpy spy(&field, &TabSearchField::docsRequested);

    field.setText(QStringLiteral("  torch.nn.Linear "));
    QAction *lucky = field.luckyAction();
    QVERIFY(lucky);
    lucky->trigger();

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("torch.nn.Linear"));

    // Пустое поле — сигнал всё равно уходит (пустая строка), чтобы
    // вызывающая сторона могла взять слово под курсором.
    field.clear();
    lucky->trigger();
    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(0).toString(), QString());
}

void TabSearchFieldTest::threeActionsWithIcons()
{
    TabSearchField field;
    field.show();
    QApplication::processEvents();

    for (QAction *a : {field.searchAction(), field.chatAction(), field.luckyAction()}) {
        QVERIFY(a);
        QVERIFY2(!a->icon().isNull(), "у кнопки поля должна быть нарисованная иконка");
    }
    // Внутри поля именно три действия (addAction), а не отдельные виджеты.
    QCOMPARE(field.actions().size(), 3);
}

void TabSearchFieldTest::actionOrderIsSearchChatLucky()
{
    // TrailingPosition вставляет новые действия ЛЕВЕЕ предыдущих, поэтому
    // добавляли в обратном порядке. Проверяем итоговый визуальный порядок
    // слева направо: лупа, чат, кубик.
    TabSearchField field;
    field.show();
    QApplication::processEvents();

    // Порядок в actions() — порядок добавления (кубик, чат, лупа).
    // Визуальный порядок слева направо — обратный.
    const QList<QAction*> acts = field.actions();
    QCOMPARE(acts.size(), 3);
    QCOMPARE(acts.at(0), field.luckyAction());
    QCOMPARE(acts.at(1), field.chatAction());
    QCOMPARE(acts.at(2), field.searchAction());
}

QTEST_MAIN(TabSearchFieldTest)
#include "tabsearchfield_test.moc"
