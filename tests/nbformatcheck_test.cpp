// nbformatcheck_test.cpp
// Проверка .ipynb по официальной схеме Jupyter.
//
// Главное, что фиксирует этот тест:
//   1. рабочие блокноты НЕ дают ложных срабатываний (иначе шумели бы на
//      каждом открытии и «сохранение по схеме» стало бы бессмысленным);
//   2. настоящие нарушения (nbformat 3, лишние поля) ловятся;
//   3. блокнот nbformat 4.5 без «id» — Warnings, а НЕ Invalid: он валиден;
//   4. отсутствие nbformat/питона не роняет проверку и не блокирует работу.

#include "nbformatcheck.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace NbFormatCheck;

namespace {

// Фикстуры из репозитория (те же, что использует остальной набор тестов).
QString fixture(const QString &name)
{
    // Те же фикстуры, что у остальных тестов блокнота.
    return QStringLiteral("/home/elf/zcc/z1/nout_tests/") + name;
}

QString pythonWithNbformat()
{
    // Тот же, что у исполнителя в этом окружении; иначе — системный.
    for (const QString &candidate :
         { QStringLiteral("/home/elf/venv/bin/python"), QStringLiteral("python3") }) {
        if (candidate.contains(QLatin1Char('/'))) {
            if (QFile::exists(candidate))
                return candidate;
        } else if (!QStandardPaths::findExecutable(candidate).isEmpty()) {
            return candidate;
        }
    }
    return QString();
}

QString writeNotebook(const QTemporaryDir &dir, const QString &name, const QByteArray &json)
{
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QString();
    file.write(json);
    file.close();
    return path;
}

} // namespace

class NbFormatCheckTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void validNotebookIsOk();
    void realFixturesAreOkOrUnavailable();
    void notV4IsInvalid();
    void brokenJsonIsInvalid();
    void missingIdIsWarningsNotInvalid();
    void extraFieldIsInvalid();
    void missingFileIsInvalid();
    void badPythonIsUnavailable();
    void checkwithoutPythonDoesNotCrash();

private:
    QString m_python;
    bool m_haveNbformat = false;
};

void NbFormatCheckTest::initTestCase()
{
    m_python = pythonWithNbformat();
    if (m_python.isEmpty())
        QSKIP("не найден python — проверки nbformat пропущены");

    // Пробный запуск: есть ли сам nbformat в этом интерпретаторе.
    const Result probe = check(QStringLiteral("/nonexistent-probe.ipynb"), m_python, 15000);
    m_haveNbformat = probe.verdict != Verdict::Unavailable
                     || !probe.unavailableReason.contains(QStringLiteral("нет nbformat"));
    if (!m_haveNbformat)
        QSKIP("в python нет nbformat — проверки пропущены");
}

void NbFormatCheckTest::validNotebookIsOk()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeNotebook(dir, QStringLiteral("ok.ipynb"), QByteArrayLiteral(
        "{\"cells\": [{\"cell_type\": \"code\", \"id\": \"c1\", \"metadata\": {},"
        " \"execution_count\": null, \"outputs\": [], \"source\": [\"x = 1\\n\"]}],"
        " \"metadata\": {\"kernelspec\": {\"name\": \"python3\","
        " \"display_name\": \"Python 3\", \"language\": \"python\"}},"
        " \"nbformat\": 4, \"nbformat_minor\": 5}"));
    QVERIFY(!path.isEmpty());

    const Result r = check(path, m_python);
    QVERIFY2(r.verdict == Verdict::Ok, qPrintable(r.summary()));
    QVERIFY(r.acceptable());
    QVERIFY(!r.hasFindings());
}

// Не шуметь на нормальных файлах — требование к поведению при открытии.
void NbFormatCheckTest::realFixturesAreOkOrUnavailable()
{
    const QStringList good = {
        QStringLiteral("analytics_q1_q4.ipynb"),
        QStringLiteral("edge_cases.ipynb"),
        QStringLiteral("empty_cells.ipynb"),
        QStringLiteral("minimal.ipynb"),
        QStringLiteral("outputs_variety.ipynb"),
        QStringLiteral("unicode_cells.ipynb"),
    };
    for (const QString &name : good) {
        const Result r = check(fixture(name), m_python);
        if (r.verdict == Verdict::Unavailable)
            continue;                       // пакета нет — не наш случай
        QVERIFY2(r.verdict == Verdict::Ok,
                 qPrintable(name + QStringLiteral(": ") + r.summary()));
    }
}

// nbformat 3 не соответствует схеме v4: «cells» был строкой.
void NbFormatCheckTest::notV4IsInvalid()
{
    const Result r = check(fixture(QStringLiteral("not_v4.ipynb")), m_python);
    if (r.verdict == Verdict::Unavailable)
        QSKIP("nbformat недоступен");
    QCOMPARE(r.verdict, Verdict::Invalid);
    QVERIFY(!r.acceptable());
    QVERIFY(!r.errors.isEmpty());
}

// Обрезанный JSON: не читается вовсе — для пользователя это тоже «файл плох».
void NbFormatCheckTest::brokenJsonIsInvalid()
{
    const Result r = check(fixture(QStringLiteral("broken_json.ipynb")), m_python);
    if (r.verdict == Verdict::Unavailable)
        QSKIP("nbformat недоступен");
    QCOMPARE(r.verdict, Verdict::Invalid);
    QVERIFY(!r.errors.isEmpty());
}

// Тонкий случай: схема 4.5 требует «id», но отсутствие — только предупреждение
// (станет ошибкой в будущих версиях). Блокировать такие блокноты нельзя.
void NbFormatCheckTest::missingIdIsWarningsNotInvalid()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeNotebook(dir, QStringLiteral("noid.ipynb"), QByteArrayLiteral(
        "{\"cells\": [{\"cell_type\": \"code\", \"metadata\": {},"
        " \"execution_count\": null, \"outputs\": [], \"source\": [\"x = 1\\n\"]}],"
        " \"metadata\": {}, \"nbformat\": 4, \"nbformat_minor\": 5}"));
    QVERIFY(!path.isEmpty());

    const Result r = check(path, m_python);
    if (r.verdict == Verdict::Unavailable)
        QSKIP("nbformat недоступен");
    QCOMPARE(r.verdict, Verdict::Warnings);
    QVERIFY(r.acceptable());               // не блокирует
    QVERIFY(r.hasFindings());
}

void NbFormatCheckTest::extraFieldIsInvalid()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeNotebook(dir, QStringLiteral("extra.ipynb"), QByteArrayLiteral(
        "{\"cells\": [{\"cell_type\": \"code\", \"id\": \"c1\", \"metadata\": {},"
        " \"execution_count\": null, \"outputs\": [], \"source\": [],"
        " \"chto_to\": 1}],"
        " \"metadata\": {}, \"nbformat\": 4, \"nbformat_minor\": 5}"));
    QVERIFY(!path.isEmpty());

    const Result r = check(path, m_python);
    if (r.verdict == Verdict::Unavailable)
        QSKIP("nbformat недоступен");
    QCOMPARE(r.verdict, Verdict::Invalid);
}

// Несуществующий файл: python честно скажет LOAD, а мы не должны упасть.
void NbFormatCheckTest::missingFileIsInvalid()
{
    const Result r = check(QStringLiteral("/nonexistent/nb.ipynb"), m_python);
    if (r.verdict == Verdict::Unavailable)
        QSKIP("nbformat недоступен");
    QCOMPARE(r.verdict, Verdict::Invalid);
}

// Наша поломка (нет интерпретатора) НЕ должна блокировать работу.
void NbFormatCheckTest::badPythonIsUnavailable()
{
    const Result r = check(fixture(QStringLiteral("minimal.ipynb")),
                           QStringLiteral("/nonexistent/python-for-test"));
    QCOMPARE(r.verdict, Verdict::Unavailable);
    QVERIFY(r.acceptable());
    QVERIFY(!r.unavailableReason.isEmpty());
}

void NbFormatCheckTest::checkwithoutPythonDoesNotCrash()
{
    // Пустой путь — берём python3 из PATH: либо результат, либо Unavailable,
    // но никаких падений.
    const Result r = check(fixture(QStringLiteral("minimal.ipynb")), QString());
    QVERIFY(r.verdict != Verdict::Ok || r.acceptable());
}

QTEST_MAIN(NbFormatCheckTest)
#include "nbformatcheck_test.moc"
