// tools/projectsearch_snapshot.cpp
//
// Живой прогон панели «Поиск по проекту» без показа окна: собираем панель,
// запускаем настоящий обход каталога и печатаем, что нашли.
//
// Зачем отдельный бинарь: панель зависит от проекта целиком (нейронка
// редактора тянет KDE/MCP), а здесь проверяется РЕАЛЬНЫЙ путь «ввод запроса →
// фоновый воркер → модель → дерево», а не только чистые функции.
//
//   ./projectsearch-snapshot <каталог> <запрос> [--dark] [--png файл]

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLineEdit>
#include <QThread>
#include <QTimer>
#include <QTreeView>
#include <QDebug>
#include <QImage>
#include <QLabel>
#include <cstdio>
#include <QPixmap>

#include "projectsearchpanel.h"
#include "projectsearchworker.h"
#include "searchresultmodel.h"

namespace {

// Найти поле ввода внутри панели (панель — композиция, а не наследник от
// чего-то с известным интерфейсом).
QLineEdit *findInput(QWidget *panel)
{
    return panel->findChild<QLineEdit*>(QStringLiteral("projectSearchInput"));
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);

    QStringList args = app.arguments();
    if (args.size() < 3) {
        qInfo() << "usage: projectsearch-snapshot <dir> <query> [--dark] [--png file]";
        return 2;
    }

    const QString root = args.at(1);
    const QString query = args.at(2);
    const bool dark = args.contains(QStringLiteral("--dark"));
    QString pngPath;
    const int pngIdx = args.indexOf(QStringLiteral("--png"));
    if (pngIdx > 0 && pngIdx + 1 < args.size())
        pngPath = args.at(pngIdx + 1);

    ProjectSearchPanel panel;
    panel.resize(356, 600);
    panel.setDarkTheme(dark);
    panel.setProjectRoot(root);

    QLineEdit *input = findInput(&panel);
    if (!input) {
        qCritical() << "поле ввода не найдено — вёрстка панели сломана";
        return 3;
    }

    QElapsedTimer timer;
    timer.start();

    // Ждём завершения обхода: панель сама запускает его на textChanged.
    QEventLoop loop;
    QTimer guard;
    guard.setSingleShot(true);
    guard.setInterval(60000);
    QObject::connect(&guard, &QTimer::timeout, &loop, &QEventLoop::quit);

    // Следим за строкой сводки: она меняется, когда прогон завершён.
    panel.show();
    input->setText(query);

    QTimer::singleShot(150, [&]() {
        // Панель уже запустила поиск дебаунсом; ждём, пока воркер отпустит.
        QTimer::singleShot(0, [&]() {});
    });

    guard.start();
    // Простой поллинг состояния: ждём, пока панель отработает.
    while (timer.elapsed() < 60000) {
        app.processEvents();
        const auto *model = panel.findChild<QTreeView*>(QStringLiteral("projectSearchTree"));
        if (model && model->model() && model->model()->rowCount() > 0) {
            // Дать воркеру добить пачку и завершиться.
            QElapsedTimer settle;
            settle.start();
            while (settle.elapsed() < 1500) {
                app.processEvents();
                QThread::msleep(5);
            }
            break;
        }
        QThread::msleep(10);
    }

    // Диагностика идёт в stderr, а не через qInfo: у главного приложения
    // установлен свой message handler, и qInfo уходил бы в Logs/*.txt,
    // лишая стенд отчёта в терминале — без него «0 совпадений» неотличим
    // от несостоявшегося запуска.
    if (auto *summary = panel.findChild<QLabel*>(QStringLiteral("projectSearchSummary")))
        fprintf(stderr, "[summary] %s\n", qPrintable(summary->text()));
    if (auto *worker = panel.findChild<ProjectSearchWorker*>())
        fprintf(stderr, "[worker] running=%d generation=%llu\n",
                int(worker->isRunning()), (unsigned long long)worker->generation());

    QTreeView *tree = panel.findChild<QTreeView*>(QStringLiteral("projectSearchTree"));
    const int files = tree && tree->model() ? tree->model()->rowCount() : 0;
    int matches = 0;
    if (tree && tree->model()) {
        for (int f = 0; f < files; ++f)
            matches += tree->model()->rowCount(tree->model()->index(f, 0));
    }

    qInfo().noquote() << QStringLiteral("%1 совпадений · %2 файлов за %3 мс (корень: %4, запрос: \"%5\")")
                             .arg(matches).arg(files).arg(timer.elapsed()).arg(root, query);

    if (tree && tree->model()) {
        for (int f = 0; f < qMin(files, 10); ++f) {
            const QModelIndex fileIdx = tree->model()->index(f, 0);
            qInfo().noquote() << "  " << fileIdx.data(Qt::DisplayRole).toString()
                              << "→" << fileIdx.data(SearchResultModel::MatchesCountRole).toInt();
            for (int m = 0; m < qMin(tree->model()->rowCount(fileIdx), 3); ++m) {
                const QModelIndex mi = tree->model()->index(m, 0, fileIdx);
                qInfo().noquote() << QStringLiteral("      %1: %2")
                                         .arg(mi.data(SearchResultModel::LineRole).toInt())
                                         .arg(mi.data(SearchResultModel::PreviewRole).toString());
            }
        }
    }

    if (!pngPath.isEmpty()) {
        panel.grab().save(pngPath);
        qInfo() << "снимок сохранён:" << pngPath;
    }

    return 0;
}
