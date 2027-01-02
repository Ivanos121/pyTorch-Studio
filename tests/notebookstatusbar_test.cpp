// notebookstatusbar_test.cpp
// Третья строка заголовка: «Python X · CPU: активен» / «… · GPU: активен (марка)».
//
// Главное, что фиксирует тест:
//   1. без видеокарты строка честно говорит «CPU: активен» — так просил
//      заказчик («делай код универсальным, если только CPU — так и пиши»);
//   2. при активной CUDA показывается марка адаптера;
//   3. незапускаемый интерпретатор не роняет виджет и не оставляет пустую строку;
//   4. кэш не заставляет повторно грузить torch (переключение вкладок).

#include "notebookstatusbar.h"

#include "uimetrics.h"

#include <QFile>
#include <QFrame>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class NotebookStatusBarTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void summaryJoinsVersionAndDevice();
    void summaryOfEmptyIsEmpty();
    void realPythonReportsCpuOrGpu();
    void missingPythonStillReportsSomething();
    void emptyPathFallsBackToPython3();
    void gpuNamingFollowsTorch();
    void rowHeightMatchesHeaderRows();
    void bottomLineSpansTheRow();

private:
    QString pythonWithTorch();
    QString writeFakePython(const QTemporaryDir &dir, const QByteArray &body);
};

void NotebookStatusBarTest::initTestCase()
{
    if (pythonWithTorch().isEmpty())
        QSKIP("нет python — проверки среды пропущены");
}

QString NotebookStatusBarTest::pythonWithTorch()
{
    for (const QString &candidate : { QStringLiteral("/home/elf/venv/bin/python"),
                                      QStringLiteral("python3") }) {
        if (candidate.contains(QLatin1Char('/'))) {
            if (QFileInfo(candidate).isExecutable())
                return candidate;
        } else if (!QStandardPaths::findExecutable(candidate).isEmpty()) {
            return candidate;
        }
    }
    return QString();
}

QString NotebookStatusBarTest::writeFakePython(const QTemporaryDir &dir, const QByteArray &body)
{
    const QString path = dir.filePath(QStringLiteral("fake-python"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QString();
    file.write("#!/bin/sh\n");
    file.write(body);
    file.close();
    QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner);
    return path;
}

// Формат строки — единый, чтобы UI и тесты не расходились.
void NotebookStatusBarTest::summaryJoinsVersionAndDevice()
{
    EnvironmentInfo info;
    info.pythonVersion = QStringLiteral("3.14.10");
    info.deviceText = QStringLiteral("CPU: активен");
    QCOMPARE(info.summary(), QStringLiteral("Python 3.14.10  ·  CPU: активен"));

    EnvironmentInfo gpu;
    gpu.pythonVersion = QStringLiteral("3.13.2");
    gpu.deviceText = QStringLiteral("GPU: активен (NVIDIA RTX A4000)");
    gpu.gpuActive = true;
    QCOMPARE(gpu.summary(),
             QStringLiteral("Python 3.13.2  ·  GPU: активен (NVIDIA RTX A4000)"));
}

void NotebookStatusBarTest::summaryOfEmptyIsEmpty()
{
    // Нечего сказать — не рисуем «Python  ·  » с дыркой.
    QCOMPARE(EnvironmentInfo().summary(), QString());
    QVERIFY(!EnvironmentInfo().isValid());
}

// Настоящий интерпретатор проекта: версия настоящая, устройство — по torch.
void NotebookStatusBarTest::realPythonReportsCpuOrGpu()
{
    NotebookStatusBar bar;
    const EnvironmentInfo info = bar.detect(pythonWithTorch());

    QVERIFY2(!info.pythonVersion.isEmpty(), "версия Python не определена");
    QVERIFY2(info.pythonVersion.contains(QLatin1Char('.')),
             qPrintable(info.pythonVersion));
    // Формат строго один из двух — заказчик не хочет третьего варианта.
    QVERIFY2(info.deviceText == QStringLiteral("CPU: активен")
                 || info.deviceText.startsWith(QStringLiteral("GPU: активен (")),
             qPrintable(info.deviceText));

    // Согласованность: GPU тогда и только тогда, когда строка про GPU.
    const bool saysGpu = info.deviceText.startsWith(QStringLiteral("GPU"));
    QCOMPARE(info.gpuActive, saysGpu);
    // Строка собирается без пустых разделителей.
    QVERIFY(!info.summary().contains(QStringLiteral("  ·    ")));
    QVERIFY(!info.summary().startsWith(QStringLiteral(" ")));
}

// Наша поломка (нет интерпретатора) не должна оставлять пустую строку:
// пользователь видит хотя бы устройство.
void NotebookStatusBarTest::missingPythonStillReportsSomething()
{
    NotebookStatusBar bar;
    const EnvironmentInfo info = bar.detect(QStringLiteral("/nonexistent/python-for-test"));
    QCOMPARE(info.deviceText, QStringLiteral("CPU: активен"));
    QVERIFY(!info.gpuActive);
}

void NotebookStatusBarTest::emptyPathFallsBackToPython3()
{
    NotebookStatusBar bar;
    const EnvironmentInfo info = bar.detect(QString());
    // python3 в PATH есть почти всегда; если его нет — тоже допустимо,
    // главное не пустая строка и не падение.
    QVERIFY(!info.deviceText.isEmpty());
}

// Марка видеокарты берётся ровно из torch.cuda.get_device_name(0):
// подставной интерпретатор доказывает, что мы не парсим nvidia-smi и
// не угадываем по наличию железа.
void NotebookStatusBarTest::gpuNamingFollowsTorch()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fake = writeFakePython(dir,
        "printf 'VERSION\\t3.13.2\\n'\n"
        "printf 'DEVICE\\tGPU: активен (NVIDIA RTX A4000)\\n'\n"
        "printf 'GPU\\t1\\n'\n");
    QVERIFY(!fake.isEmpty());

    NotebookStatusBar bar;
    const EnvironmentInfo info = bar.detect(fake);
    QCOMPARE(info.pythonVersion, QStringLiteral("3.13.2"));
    QCOMPARE(info.deviceText, QStringLiteral("GPU: активен (NVIDIA RTX A4000)"));
    QVERIFY(info.gpuActive);
    QCOMPARE(info.summary(),
             QStringLiteral("Python 3.13.2  ·  GPU: активен (NVIDIA RTX A4000)"));

    // CPU-ветка того же формата.
    const QString fakeCpu = writeFakePython(dir,
        "printf 'VERSION\\t3.12.1\\n'\n"
        "printf 'DEVICE\\tCPU: активен\\n'\n"
        "printf 'GPU\\t0\\n'\n");
    const EnvironmentInfo cpu = bar.detect(fakeCpu);
    QCOMPARE(cpu.deviceText, QStringLiteral("CPU: активен"));
    QVERIFY(!cpu.gpuActive);
}


// Заказчик: «третья строка с питоном — выровнять её по высоте с остальными
// двумя». Высота строки не должна зависеть от шрифта и содержимого: она
// задана той же константой, что у рядов шапки карточки.
void NotebookStatusBarTest::rowHeightMatchesHeaderRows()
{
    NotebookStatusBar bar;
    QCOMPARE(bar.height(), int(UiMetrics::kControlHeight));
    // Даже с длинным текстом строка не «раздувается» на второй ряд.
    EnvironmentInfo info;
    info.pythonVersion = QStringLiteral("3.14.10");
    info.deviceText = QStringLiteral(
        "GPU: активен (NVIDIA RTX A4000, очень длинное имя адаптера)");
    bar.applyForTest(info);
    QCOMPARE(bar.height(), int(UiMetrics::kControlHeight));
}

// Линия по нижнему краю: отделяет заголовок блокнота от полотна с ячейками.
// Проверяем не цвет (это оформление), а наличие и геометрию.
void NotebookStatusBarTest::bottomLineSpansTheRow()
{
    NotebookStatusBar bar;
    bar.resize(600, UiMetrics::kControlHeight);
    // Раскладка считается при показе: без него дети ещё в нулевой геометрии.
    bar.show();
    QCoreApplication::processEvents();
    QFrame *line = bar.findChild<QFrame *>(QStringLiteral("NotebookStatusBarLine"));
    QVERIFY(line);
    QVERIFY(!line->isHidden());
    // Линия тонкая и идёт от края до края строки.
    QCOMPARE(line->height(), 1);
    QCOMPARE(line->width(), bar.width());
    // И лежит в самом низу, а не в середине.
    QVERIFY(line->y() + line->height() >= bar.height() - 1);
}

QTEST_MAIN(NotebookStatusBarTest)
#include "notebookstatusbar_test.moc"
