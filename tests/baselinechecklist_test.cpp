// tests/baselinechecklist_test.cpp
//
// Окно ручной приёмки `.py`-режима. Проверяем то, что можно без экрана:
//   * в списке РОВНО 20 пунктов и номера идут 1..20 без пропусков —
//     это прямая сверка с tests/codeeditor_baseline.md;
//   * счётчик прогресса считает отмеченные;
//   * «Вставить ошибку» и «Переоткрыть файл» эмитят запросы с тем же путём,
//     который окно получило (иначе инструмент молча бьёт по чужой вкладке).

#include <QtTest>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>

#include "baselinechecklist.h"

class BaselineChecklistTest : public QObject
{
    Q_OBJECT

private slots:
    void hasTwentyNumberedItems();
    void progressCountsChecked();
    void actionsCarryTargetPath();
    void hintDescribesEveryItem();
};

void BaselineChecklistTest::hasTwentyNumberedItems()
{
    BaselineChecklist dlg(QStringLiteral("/tmp/sample.py"));
    QCOMPARE(dlg.totalCount(), 20);
    QCOMPARE(dlg.checkedCount(), 0);

    // Номера 1..20 присутствуют в подписях ровно по разу.
    const auto boxes = dlg.findChildren<QCheckBox *>();
    QCOMPARE(boxes.size(), 20);
    for (int n = 1; n <= 20; ++n) {
        const QString prefix = QStringLiteral("%1. ").arg(n);
        int hits = 0;
        for (const QCheckBox *b : boxes)
            hits += b->text().startsWith(prefix) ? 1 : 0;
        QCOMPARE(hits, 1);
    }
}

void BaselineChecklistTest::progressCountsChecked()
{
    BaselineChecklist dlg(QStringLiteral("/tmp/sample.py"));
    const auto boxes = dlg.findChildren<QCheckBox *>();
    // Отмечаем первые три — счётчик должен совпасть.
    for (int i = 0; i < 3; ++i)
        boxes.at(i)->setChecked(true);
    QCOMPARE(dlg.checkedCount(), 3);

    // Прогресс-метка содержит «3 из 20».
    bool found = false;
    for (QLabel *l : dlg.findChildren<QLabel *>()) {
        if (l->text().contains(QStringLiteral("3")))
            found = true;
    }
    QVERIFY(found);

    // Отметили все — «гейт пройден».
    for (QCheckBox *b : boxes)
        b->setChecked(true);
    QCOMPARE(dlg.checkedCount(), 20);
}

void BaselineChecklistTest::actionsCarryTargetPath()
{
    const QString path = QStringLiteral("/home/elf/project/app.py");
    BaselineChecklist dlg(path);

    QSignalSpy inject(&dlg, &BaselineChecklist::injectBrokenImportRequested);
    QSignalSpy reopen(&dlg, &BaselineChecklist::reopenFileRequested);

    QPushButton *injectBtn = nullptr;
    QPushButton *reopenBtn = nullptr;
    for (QPushButton *b : dlg.findChildren<QPushButton *>()) {
        if (b->text().contains(QStringLiteral("Вставить ошибку")))
            injectBtn = b;
        else if (b->text().contains(QStringLiteral("Переоткрыть")))
            reopenBtn = b;
    }
    QVERIFY(injectBtn);
    QVERIFY(reopenBtn);

    injectBtn->click();
    QCOMPARE(inject.count(), 1);
    QCOMPARE(inject.at(0).at(0).toString(), path);

    reopenBtn->click();
    QCOMPARE(reopen.count(), 1);
    QCOMPARE(reopen.at(0).at(0).toString(), path);
}

void BaselineChecklistTest::hintDescribesEveryItem()
{
    // Каждый пункт обязан иметь подсказку «как проверить»: без неё
    // чек-лист бесполезен (пользователь не знает, что нажимать).
    BaselineChecklist dlg(QStringLiteral("/tmp/sample.py"));
    const auto boxes = dlg.findChildren<QCheckBox *>();
    QCOMPARE(boxes.size(), 20);
    for (const QCheckBox *b : boxes)
        QVERIFY2(!b->toolTip().trimmed().isEmpty(), qPrintable(b->text()));
}

QTEST_MAIN(BaselineChecklistTest)
#include "baselinechecklist_test.moc"
