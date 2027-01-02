// tools/output_snapshot.cpp
//
// Снимок блока ошибки без экрана: видно ли трейсбек целиком.
//
// РЕГРЕССИЯ: при прогоне блокнота трейсбек обрезался по концу первой строки —
// ошибка становилась нечитаемой. Причина в высоте блока (outputblocksize.h),
// и проверить её можно только глазами. Этот снимок — для приёмки.
//
// Запуск: QT_QPA_PLATFORM=offscreen ./build/local-debug/output-snapshot /tmp/opencode/err.png

#include "outputwidget.h"

#include <QApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);

    auto *host = new QWidget;
    host->setStyleSheet(QStringLiteral("background:#ffffff;"));
    host->resize(760, 520);
    auto *layout = new QVBoxLayout(host);
    layout->setContentsMargins(12, 12, 12, 12);

    auto *out = new OutputWidget(host);
    layout->addWidget(out);

    // Трейсбек, подобный живому: длинные пути, кириллица, исключение в конце.
    QJsonObject err;
    err.insert(QStringLiteral("output_type"), QStringLiteral("error"));
    err.insert(QStringLiteral("ename"), QStringLiteral("SystemExit"));
    err.insert(QStringLiteral("evalue"), QStringLiteral("None"));
    err.insert(QStringLiteral("traceback"), QJsonArray{QStringLiteral("Traceback (most recent call last):\n"
                       "  File \"<cell 97d5d63a-c162-4fc3-b2f0-70eb2dealc71>\", "
                       "line 42, in <module>\n"
                       "    model = model.hy.rcsb/control model.TSRK TYPE_ "
                       "arbitrture naname/MNET 0RJ1 widirw Gr7EV trn/dwire,\n"
                       "          ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^\n"
                       "  File \"/home/elf/venv/lib/python3.12/site-packages/"
                       "torch/nn/modules/module.py\", line 1739, in __getattr__\n"
                       "    raise AttributeError(\n"
                       "AttributeError: 'Sequential' object has no attribute "
                       "'rcsb/control'\n\n"
                       "During handling of the above exception, another exception "
                       "occurred:\n\n"
                       "Traceback (most recent call last):\n"
                       "  File \"<cell 97d5d63a-c162-4fc3-b2f0-70eb2dealc71>\", "
                       "line 58, in <module>\n"
                       "    sys.exit(1)\n"
                       "SystemExit: 1")});
    out->appendOutput(err);

    QTimer::singleShot(300, host, [host, argc, argv]() {
        const QString path = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                      : QStringLiteral("/tmp/opencode/output_error.png");
        host->grab().save(path);
        qInfo() << "[OUTPUT-SNAPSHOT]" << QFileInfo(path).absoluteFilePath();
        QCoreApplication::quit();
    });

    host->show();
    return app.exec();
}
