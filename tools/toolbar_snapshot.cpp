// tools/toolbar_snapshot.cpp
//
// Снимок тулбара блокнота без живого экрана: печатает подписи всех кнопок
// и сохраняет PNG. Нужен для сверки вёрстки с макетом (шрифты, стрелки ▾,
// наличие кнопок) в средах, где GUI недоступен.
//
//   cmake --build build/local-debug --target toolbar-snapshot
//   QT_QPA_PLATFORM=offscreen ./build/local-debug/toolbar-snapshot [out.png]

#include "notebooktoolbar.h"

#include <QApplication>
#include <QDebug>
#include <QPixmap>
#include <QToolButton>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);

    NotebookToolbar tb;
    tb.setFileName(QStringLiteral("analytics_q1_q4.ipynb"));
    tb.setKernelText(QStringLiteral("Python 3 · Готово"));
    tb.resize(560, 150);
    tb.show();

    const auto buttons = tb.findChildren<QToolButton *>();
    for (QToolButton *b : buttons)
        qInfo().noquote() << "BTN[" << b->text() << "] en=" << b->isEnabled();

    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                 : QStringLiteral("/tmp/opencode/toolbar.png");
    tb.grab().save(out);
    qInfo() << "saved:" << out;
    return 0;
}
