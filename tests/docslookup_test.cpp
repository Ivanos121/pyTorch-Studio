// tests/docslookup_test.cpp
//
// Тест «Мне повезёт»: куда угадывается документация по символу под курсором
// и что встроенный браузер не выпустят на произвольный сайт.
//
// Проверяем третий путь (эвристику) как основной, потому что паспорт от jedi
// (qualname + url) приходит извне и его подстановку легко проверить
// синтетически — квалифицированным именем в параметре qualname.

#include <QtTest>

#include "docslookup.h"

class DocsLookupTest : public QObject
{
    Q_OBJECT

private slots:
    // --- Прямые страницы по полному имени от jedi --------------------------
    void stdlibModuleFromQualname();
    void osPathHasItsOwnPage();
    void builtinFunctionAnchor();
    void torchPageOnNewHost();
    void numpyGeneratedPage();
    void pandasApiPage();

    // --- Эвристика без jedi (старые сценарии остаются рабочими) ------------
    void torchWinsInPythonFile();
    void numpyRecognised();
    void pandasRecognised();
    void fastapiRecognised();
    void stm32HalRecognised();
    void onnxruntimeRecognised();
    void pythonModuleFromWord();
    void dottedAliasResolvedFromImports();
    // Регрессия: шаблон импорта строился как static с ПЕРВЫМ алиасом («np»),
    // поэтому любой другой алиас (np, pd, ort…) не находился никогда.
    void everyAliasResolvesItsOwnImport();

    // --- Честный отказ вместо чужой страницы --------------------------------
    void emptyContextIsHonestRefusal();
    void emptyNotebookGoesToJupyter();

    // --- Белый список -------------------------------------------------------
    void allowedHostsWhitelist();
    void rejectsHttpAndUnknown();
    void rejectsLookalikeDomains();
};

// ---------------------------------------------------------------------------
// Прямые страницы
// ---------------------------------------------------------------------------

void DocsLookupTest::stdlibModuleFromQualname()
{
    // Ровно жалоба из отчёта: слово «os» вело на страницу поиска Python.
    // С паспортом от jedi («os») должна открываться страница модуля.
    const auto t = DocsLookup::resolve(QStringLiteral("os"), QStringLiteral("os"),
                                       QStringLiteral("https://docs.python.org/3/library/os.html"),
                                       QStringLiteral("/tmp/app.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.source, QStringLiteral("Python: os"));
    QCOMPARE(t.url, QStringLiteral("https://docs.python.org/3/library/os.html"));
}

void DocsLookupTest::osPathHasItsOwnPage()
{
    const auto t = DocsLookup::resolve(QStringLiteral("dirname"), QStringLiteral("os.path.dirname"),
                                       QString(), QStringLiteral("/tmp/app.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.url, QStringLiteral("https://docs.python.org/3/library/os.path.html"));
}

void DocsLookupTest::builtinFunctionAnchor()
{
    const auto t = DocsLookup::resolve(QStringLiteral("print"), QStringLiteral("builtins.print"),
                                       QString(), QStringLiteral("/tmp/app.py"));
    QVERIFY(t.ok);
    QVERIFY(t.url.contains(QStringLiteral("library/functions.html#print")));
}

void DocsLookupTest::torchPageOnNewHost()
{
    // pytorch.org отдаёт 301 на docs.pytorch.org — старый хост в белом
    // списке вёл на редирект, который браузер отбивал.
    const auto t = DocsLookup::resolve(QStringLiteral("Linear"),
                                       QStringLiteral("torch.nn.Linear"),
                                       QString(), QStringLiteral("/tmp/app.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.source, QStringLiteral("PyTorch"));
    QCOMPARE(t.url,
             QStringLiteral("https://docs.pytorch.org/docs/stable/generated/"
                            "torch.nn.Linear.html"));
}

void DocsLookupTest::numpyGeneratedPage()
{
    const auto t = DocsLookup::resolve(QStringLiteral("zeros"), QStringLiteral("numpy.zeros"),
                                       QString(), QStringLiteral("/tmp/a.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.source, QStringLiteral("NumPy"));
    QCOMPARE(t.url,
             QStringLiteral("https://numpy.org/doc/stable/reference/generated/numpy.zeros.html"));
}

void DocsLookupTest::pandasApiPage()
{
    const auto t = DocsLookup::resolve(QStringLiteral("DataFrame"),
                                       QStringLiteral("pandas.core.frame.DataFrame"),
                                       QString(), QStringLiteral("/tmp/a.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.url,
             QStringLiteral("https://pandas.pydata.org/docs/reference/api/pandas.DataFrame.html"));
}

// ---------------------------------------------------------------------------
// Эвристика
// ---------------------------------------------------------------------------

void DocsLookupTest::torchWinsInPythonFile()
{
    // Маркер в слове важнее расширения: .py + torch -> PyTorch.
    const auto t = DocsLookup::resolve(QStringLiteral("torch.nn.Linear"),
                                       QStringLiteral("/tmp/app.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.source, QStringLiteral("PyTorch"));
    QVERIFY(t.url.contains(QStringLiteral("docs.pytorch.org")));
    QVERIFY(t.url.contains(QStringLiteral("torch.nn.Linear")));
}

void DocsLookupTest::numpyRecognised()
{
    const auto t = DocsLookup::resolve(QStringLiteral("numpy.zeros"),
                                       QStringLiteral("/tmp/a.py"));
    QCOMPARE(t.source, QStringLiteral("NumPy"));
    QVERIFY(t.url.contains(QStringLiteral("numpy.org")));
}

void DocsLookupTest::pandasRecognised()
{
    const auto t = DocsLookup::resolve(QStringLiteral("pd.DataFrame"),
                                       QStringLiteral("/tmp/a.py"));
    QCOMPARE(t.source, QStringLiteral("pandas"));
    QVERIFY(t.url.contains(QStringLiteral("pandas.pydata.org")));
}

void DocsLookupTest::fastapiRecognised()
{
    const auto t = DocsLookup::resolve(QStringLiteral("FastAPI"),
                                       QStringLiteral("/tmp/a.py"));
    QCOMPARE(t.source, QStringLiteral("FastAPI"));
    QVERIFY(t.url.contains(QStringLiteral("fastapi.tiangolo.com")));
}

void DocsLookupTest::stm32HalRecognised()
{
    const auto t = DocsLookup::resolve(QStringLiteral("HAL_GPIO_Init"),
                                       QStringLiteral("/src/main.c"));
    QCOMPARE(t.source, QStringLiteral("STM32"));
    // Внутри белого списка: developer.arm.com редиректит на support.arm.com,
    // иначе переход уходил бы во внешний браузер.
    QVERIFY(DocsLookup::isAllowedUrl(t.url));
    QVERIFY(t.url.contains(QStringLiteral("arm.com")));
}

void DocsLookupTest::onnxruntimeRecognised()
{
    // onnxruntime.ai добавлен в белый список: паспорт от jedi даёт
    // «onnxruntime.capi.onnxruntime_inference_collection.InferenceSession».
    const auto t = DocsLookup::resolve(
        QStringLiteral("InferenceSession"),
        QStringLiteral("onnxruntime.capi.onnxruntime_inference_collection.InferenceSession"),
        QString(), QStringLiteral("/tmp/app.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.source, QStringLiteral("ONNX Runtime"));
    QVERIFY(DocsLookup::isAllowedUrl(t.url));
    QVERIFY(t.url.contains(QStringLiteral("onnxruntime.ai")));
}

void DocsLookupTest::pythonModuleFromWord()
{
    // Без jedi: имя модуля stdlib узнаётся по списку и ведёт на страницу
    // модуля, а не на общий поиск.
    const auto t = DocsLookup::resolve(QStringLiteral("json"), QStringLiteral("/tmp/a.py"));
    QVERIFY(t.ok);
    QCOMPARE(t.url, QStringLiteral("https://docs.python.org/3/library/json.html"));
}

void DocsLookupTest::dottedAliasResolvedFromImports()
{
    // Слово пришло в виде «zeros» (как отдавал старый textUnderCursor),
    // но в файле есть `import numpy as np` и использование `np.zeros` —
    // модуль доопределяется по импорту.
    const QString fileText = QStringLiteral("import numpy as np\n"
                                            "a = np.zeros(3)\n");
    const auto t = DocsLookup::resolve(QStringLiteral("zeros"), QString(), QString(),
                                       QStringLiteral("/tmp/a.py"), fileText);
    QVERIFY(t.ok);
    QCOMPARE(t.source, QStringLiteral("NumPy"));
    QVERIFY(t.url.contains(QStringLiteral("numpy.zeros")));
}

void DocsLookupTest::everyAliasResolvesItsOwnImport()
{
    // Алиас объявлен в начале файла, а используется — в теле. Все три
    // импорта лежат в ОДНОМ файле: если шаблон закэширован на первом
    // алиасе, остальные два не найдутся.
    const QString fileText = QStringLiteral("import numpy as np\n"
                                            "import pandas as pd\n"
                                            "import onnxruntime as ort\n"
                                            "a = np.zeros(3)\n"
                                            "b = pd.DataFrame()\n"
                                            "c = ort.InferenceSession('m.onnx')\n");
    const auto np = DocsLookup::resolve(QStringLiteral("zeros"), QString(), QString(),
                                        QStringLiteral("/tmp/a.py"), fileText);
    QCOMPARE(np.source, QStringLiteral("NumPy"));
    QVERIFY(np.url.endsWith(QStringLiteral("numpy.zeros.html")));

    const auto pd = DocsLookup::resolve(QStringLiteral("DataFrame"), QString(), QString(),
                                        QStringLiteral("/tmp/a.py"), fileText);
    QCOMPARE(pd.source, QStringLiteral("pandas"));
    QVERIFY(pd.url.contains(QStringLiteral("pandas.DataFrame.html")));

    const auto ort = DocsLookup::resolve(QStringLiteral("InferenceSession"), QString(), QString(),
                                         QStringLiteral("/tmp/a.py"), fileText);
    QCOMPARE(ort.source, QStringLiteral("ONNX Runtime"));
    QVERIFY(DocsLookup::isAllowedUrl(ort.url));
}

// ---------------------------------------------------------------------------
// Честный отказ
// ---------------------------------------------------------------------------
void DocsLookupTest::emptyContextIsHonestRefusal()
{
    // Раньше открывалась главная docs.python.org и было непонятно, почему.
    // Теперь — ok == false, пустой url и пояснение для панели.
    const auto t = DocsLookup::resolve(QString(), QString());
    QVERIFY(!t.ok);
    QVERIFY(t.url.isEmpty());
    QVERIFY(!t.note.isEmpty());
}

void DocsLookupTest::emptyNotebookGoesToJupyter()
{
    const auto t = DocsLookup::resolve(QString(), QStringLiteral("/tmp/a.ipynb"));
    QCOMPARE(t.source, QStringLiteral("Jupyter"));
    QVERIFY(t.url.contains(QStringLiteral("jupyter")));
}

// ---------------------------------------------------------------------------
// Белый список
// ---------------------------------------------------------------------------

void DocsLookupTest::allowedHostsWhitelist()
{
    const QStringList hosts = DocsLookup::allowedHosts();
    QVERIFY(hosts.contains(QStringLiteral("docs.python.org")));
    QVERIFY(hosts.contains(QStringLiteral("docs.pytorch.org")));
    QVERIFY(!hosts.contains(QStringLiteral("example.com")));
}

void DocsLookupTest::rejectsHttpAndUnknown()
{
    QVERIFY(DocsLookup::isAllowedUrl(QStringLiteral("https://docs.python.org/3/")));
    // Только https: http не пускаем (иначе контент можно подменить).
    QVERIFY(!DocsLookup::isAllowedUrl(QStringLiteral("http://docs.python.org/3/")));
    QVERIFY(!DocsLookup::isAllowedUrl(QStringLiteral("https://evil.example.com/")));
    QVERIFY(!DocsLookup::isAllowedUrl(QString()));
}

void DocsLookupTest::rejectsLookalikeDomains()
{
    // Классический обход «суффиксом»: docs.python.org.evil.com не должен
    // проходить как поддомен docs.python.org.
    QVERIFY(!DocsLookup::isAllowedUrl(QStringLiteral("https://docs.python.org.evil.com/")));
    QVERIFY(!DocsLookup::isAllowedUrl(QStringLiteral("https://pytorch.org.attacker.io/")));
    // А настоящий поддомен — можно.
    QVERIFY(DocsLookup::isAllowedUrl(QStringLiteral("https://www.pytorch.org/")));
}

QTEST_MAIN(DocsLookupTest)
#include "docslookup_test.moc"
