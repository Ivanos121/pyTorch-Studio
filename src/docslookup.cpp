// docslookup.cpp
#include "docslookup.h"

#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace DocsLookup {

namespace {

// -------------------------------------------------------------------------
// Вспомогательные
// -------------------------------------------------------------------------

// Экранирование слова для подстановки в query-параметры ?q=...
QString encoded(const QString &word)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(word));
}

// Поиск по слову на конкретном сайте (крайний рубеж, когда прямой
// страницы не знаем).
QString searchUrl(const QString &base, const QString &word)
{
    return base + encoded(word);
}

// Приводит контекст к «слову»: убирает обрамляющие пробелы, скобки, кавычки.
// «torch.nn.Linear(» -> «torch.nn.Linear», «'HAL_GPIO_Init'» -> «HAL_GPIO_Init».
QString normalizeWord(const QString &context)
{
    QString w = context.trimmed();
    static const QString kTrim = QStringLiteral("()[]{},;:'\"`<>=");
    int from = 0;
    int to = w.size() - 1;
    while (from <= to && kTrim.contains(w.at(from)))
        ++from;
    while (to >= from && kTrim.contains(w.at(to)))
        --to;
    return w.mid(from, to - from + 1);
}

// Имя последнего сегмента: «numpy.random.randn» -> «randn».
QString lastName(const QString &qualname)
{
    const int dot = qualname.lastIndexOf(QLatin1Char('.'));
    return dot < 0 ? qualname : qualname.mid(dot + 1);
}

// Имя верхнеуровневого модуля: «numpy.random.randn» -> «numpy».
QString rootModule(const QString &qualname)
{
    const int dot = qualname.indexOf(QLatin1Char('.'));
    return dot < 0 ? qualname : qualname.left(dot);
}

// -------------------------------------------------------------------------
// Стандартная библиотека Python
// -------------------------------------------------------------------------

// Модули, для которых есть своя страница docs.python.org/3/library/<mod>.html.
// Список намеренно ограничен популярными в этой IDE: наугад строить адрес
// (library/<любое>.html) нельзя — для «app_hybrid» получили бы 404.
const QHash<QString, QString> &pythonModules()
{
    static const QHash<QString, QString> table = {
        {QStringLiteral("abc"),          QStringLiteral("abc")},
        {QStringLiteral("argparse"),     QStringLiteral("argparse")},
        {QStringLiteral("array"),        QStringLiteral("array")},
        {QStringLiteral("asyncio"),      QStringLiteral("asyncio")},
        {QStringLiteral("base64"),       QStringLiteral("base64")},
        {QStringLiteral("binascii"),     QStringLiteral("binascii")},
        {QStringLiteral("bisect"),       QStringLiteral("bisect")},
        {QStringLiteral("calendar"),     QStringLiteral("calendar")},
        {QStringLiteral("collections"),  QStringLiteral("collections")},
        {QStringLiteral("concurrent"),   QStringLiteral("concurrency")},
        {QStringLiteral("configparser"), QStringLiteral("configparser")},
        {QStringLiteral("contextlib"),   QStringLiteral("contextlib")},
        {QStringLiteral("copy"),         QStringLiteral("copy")},
        {QStringLiteral("csv"),          QStringLiteral("csv")},
        {QStringLiteral("ctypes"),       QStringLiteral("ctypes")},
        {QStringLiteral("dataclasses"),  QStringLiteral("dataclasses")},
        {QStringLiteral("datetime"),     QStringLiteral("datetime")},
        {QStringLiteral("decimal"),      QStringLiteral("decimal")},
        {QStringLiteral("enum"),         QStringLiteral("enum")},
        {QStringLiteral("functools"),    QStringLiteral("functools")},
        {QStringLiteral("gc"),           QStringLiteral("gc")},
        {QStringLiteral("glob"),         QStringLiteral("glob")},
        {QStringLiteral("hashlib"),      QStringLiteral("hashlib")},
        {QStringLiteral("heapq"),        QStringLiteral("heapq")},
        {QStringLiteral("hmac"),         QStringLiteral("hmac")},
        {QStringLiteral("html"),         QStringLiteral("html")},
        {QStringLiteral("http"),         QStringLiteral("http")},
        {QStringLiteral("importlib"),    QStringLiteral("importlib")},
        {QStringLiteral("inspect"),      QStringLiteral("inspect")},
        {QStringLiteral("io"),           QStringLiteral("io")},
        {QStringLiteral("itertools"),    QStringLiteral("itertools")},
        {QStringLiteral("json"),         QStringLiteral("json")},
        {QStringLiteral("logging"),      QStringLiteral("logging")},
        {QStringLiteral("math"),         QStringLiteral("math")},
        {QStringLiteral("multiprocessing"), QStringLiteral("multiprocessing")},
        {QStringLiteral("operator"),     QStringLiteral("operator")},
        {QStringLiteral("os"),           QStringLiteral("os")},
        {QStringLiteral("pathlib"),      QStringLiteral("pathlib")},
        {QStringLiteral("pickle"),       QStringLiteral("pickle")},
        {QStringLiteral("platform"),     QStringLiteral("platform")},
        {QStringLiteral("pprint"),       QStringLiteral("pprint")},
        {QStringLiteral("queue"),        QStringLiteral("queue")},
        {QStringLiteral("random"),       QStringLiteral("random")},
        {QStringLiteral("re"),           QStringLiteral("re")},
        {QStringLiteral("secrets"),      QStringLiteral("secrets")},
        {QStringLiteral("shutil"),       QStringLiteral("shutil")},
        {QStringLiteral("signal"),       QStringLiteral("signal")},
        {QStringLiteral("socket"),       QStringLiteral("socket")},
        {QStringLiteral("sqlite3"),      QStringLiteral("sqlite3")},
        {QStringLiteral("ssl"),          QStringLiteral("ssl")},
        {QStringLiteral("statistics"),   QStringLiteral("statistics")},
        {QStringLiteral("string"),       QStringLiteral("string")},
        {QStringLiteral("struct"),       QStringLiteral("struct")},
        {QStringLiteral("subprocess"),   QStringLiteral("subprocess")},
        {QStringLiteral("sys"),          QStringLiteral("sys")},
        {QStringLiteral("tempfile"),     QStringLiteral("tempfile")},
        {QStringLiteral("textwrap"),     QStringLiteral("textwrap")},
        {QStringLiteral("threading"),    QStringLiteral("threading")},
        {QStringLiteral("time"),         QStringLiteral("time")},
        {QStringLiteral("traceback"),    QStringLiteral("traceback")},
        {QStringLiteral("types"),        QStringLiteral("types")},
        {QStringLiteral("typing"),       QStringLiteral("typing")},
        {QStringLiteral("unittest"),     QStringLiteral("unittest")},
        {QStringLiteral("urllib"),       QStringLiteral("urllib")},
        {QStringLiteral("uuid"),         QStringLiteral("uuid")},
        {QStringLiteral("warnings"),     QStringLiteral("warnings")},
        {QStringLiteral("weakref"),      QStringLiteral("weakref")},
        {QStringLiteral("xml"),          QStringLiteral("xml")},
        {QStringLiteral("zipfile"),      QStringLiteral("zipfile")},
    };
    return table;
}

// Встроенные функции и типы Python: docs.python.org/3/library/functions.html#<имя>.
// Проверяем по списку, а не «любое слово»: иначе `model` или `session`
// из пользовательского кода получали бы якорь, которого на странице нет.
const QSet<QString> &pythonBuiltins()
{
    static const QSet<QString> table = {
        QStringLiteral("abs"), QStringLiteral("aiter"), QStringLiteral("all"),
        QStringLiteral("anext"), QStringLiteral("any"), QStringLiteral("ascii"),
        QStringLiteral("bin"), QStringLiteral("bool"), QStringLiteral("breakpoint"),
        QStringLiteral("bytearray"), QStringLiteral("bytes"), QStringLiteral("callable"),
        QStringLiteral("chr"), QStringLiteral("classmethod"), QStringLiteral("compile"),
        QStringLiteral("complex"), QStringLiteral("delattr"), QStringLiteral("dict"),
        QStringLiteral("dir"), QStringLiteral("divmod"), QStringLiteral("enumerate"),
        QStringLiteral("eval"), QStringLiteral("exec"), QStringLiteral("filter"),
        QStringLiteral("float"), QStringLiteral("format"), QStringLiteral("frozenset"),
        QStringLiteral("getattr"), QStringLiteral("globals"), QStringLiteral("hasattr"),
        QStringLiteral("hash"), QStringLiteral("help"), QStringLiteral("hex"),
        QStringLiteral("id"), QStringLiteral("input"), QStringLiteral("int"),
        QStringLiteral("isinstance"), QStringLiteral("issubclass"), QStringLiteral("iter"),
        QStringLiteral("len"), QStringLiteral("list"), QStringLiteral("locals"),
        QStringLiteral("map"), QStringLiteral("max"), QStringLiteral("memoryview"),
        QStringLiteral("min"), QStringLiteral("next"), QStringLiteral("object"),
        QStringLiteral("oct"), QStringLiteral("open"), QStringLiteral("ord"),
        QStringLiteral("pow"), QStringLiteral("print"), QStringLiteral("property"),
        QStringLiteral("range"), QStringLiteral("repr"), QStringLiteral("reversed"),
        QStringLiteral("round"), QStringLiteral("set"), QStringLiteral("setattr"),
        QStringLiteral("slice"), QStringLiteral("sorted"), QStringLiteral("staticmethod"),
        QStringLiteral("str"), QStringLiteral("sum"), QStringLiteral("super"),
        QStringLiteral("tuple"), QStringLiteral("type"), QStringLiteral("vars"),
        QStringLiteral("zip"),
        // Исключения — на отдельной странице builtins.
        QStringLiteral("Exception"), QStringLiteral("ValueError"), QStringLiteral("TypeError"),
        QStringLiteral("KeyError"), QStringLiteral("IndexError"), QStringLiteral("RuntimeError"),
        QStringLiteral("FileNotFoundError"), QStringLiteral("NotImplementedError"),
    };
    return table;
}

// Ссылка на страницу модуля stdlib; пусто, если модуль нестандартный.
QString pythonModuleUrl(const QString &module)
{
    const auto it = pythonModules().constFind(module);
    if (it == pythonModules().constEnd())
        return QString();
    return QStringLiteral("https://docs.python.org/3/library/%1.html").arg(it.value());
}

// -------------------------------------------------------------------------
// Сторонние библиотеки: прямая страница по полному имени
// -------------------------------------------------------------------------

// PyTorch. ВАЖНО: pytorch.org отдаёт 301 на docs.pytorch.org — старые
// адреса вели на редирект, который встроенный браузер отбивал как
// «домен вне списка».
QString pytorchUrl(const QString &qualname)
{
    // torch.nn.Linear -> generated/torch.nn.Linear.html
    // torch.zeros     -> generated/torch.zeros.html
    if (qualname.isEmpty())
        return QString();
    return QStringLiteral("https://docs.pytorch.org/docs/stable/generated/%1.html")
        .arg(qualname);
}

QString numpyUrl(const QString &qualname)
{
    if (qualname.isEmpty())
        return QString();
    return QStringLiteral("https://numpy.org/doc/stable/reference/generated/%1.html")
        .arg(qualname);
}

QString pandasUrl(const QString &qualname)
{
    if (qualname.isEmpty())
        return QString();
    // pandas: pandas.core.frame.DataFrame -> pandas.DataFrame
    const QString shortName = lastName(qualname);
    return QStringLiteral("https://pandas.pydata.org/docs/reference/api/pandas.%1.html")
        .arg(shortName);
}

QString scipyUrl(const QString &qualname)
{
    if (qualname.isEmpty())
        return QString();
    return QStringLiteral("https://docs.scipy.org/doc/scipy/reference/generated/%1.html")
        .arg(qualname);
}

QString pydanticUrl(const QString &qualname)
{
    // pydantic.BaseModel / pydantic.FastAPI-модели: ведём на API-обзор
    // (у точных страниц адреса вида /api/base_model/#pydantic.BaseModel).
    Q_UNUSED(qualname);
    return QStringLiteral("https://docs.pydantic.dev/latest/api/base_model/");
}

} // namespace

QStringList allowedHosts()
{
    return {
        QStringLiteral("docs.python.org"),
        QStringLiteral("docs.pytorch.org"),
        QStringLiteral("pytorch.org"),
        QStringLiteral("numpy.org"),
        QStringLiteral("pandas.pydata.org"),
        QStringLiteral("docs.scipy.org"),
        QStringLiteral("docs.opencv.org"),
        QStringLiteral("fastapi.tiangolo.com"),
        QStringLiteral("docs.pydantic.dev"),
        QStringLiteral("onnxruntime.ai"),
        QStringLiteral("support.arm.com"),
        QStringLiteral("documentation-service.arm.com"),
        QStringLiteral("jupyter-notebook.readthedocs.io"),
        QStringLiteral("docs.jupyter.org"),
        QStringLiteral("doc.qt.io"),
        QStringLiteral("developer.mozilla.org"),
        QStringLiteral("learn.microsoft.com"),
    };
}

bool isAllowedUrl(const QString &url)
{
    const QUrl u(url);
    if (!u.isValid() || u.scheme() != QStringLiteral("https"))
        return false;

    const QString host = u.host().toLower();
    if (host.isEmpty())
        return false;

    for (const QString &allowed : allowedHosts()) {
        if (host == allowed)
            return true;
        // Разрешаем поддомены (docs.opencv.org уже полный, но на будущее:
        // например www.pytorch.org).
        if (host.endsWith(QLatin1Char('.') + allowed))
            return true;
    }
    return false;
}

namespace {

// Строит прямой адрес страницы символа по данных jedi.
// Возвращает пустой Target, если семейство не знакомо.
Target directPage(const QString &qualname, const QString &hintUrl)
{
    if (qualname.isEmpty())
        return {};

    const QString root = rootModule(qualname);
    const QString name = lastName(qualname);

    if (root == QStringLiteral("torch")) {
        return {pytorchUrl(qualname), QStringLiteral("PyTorch"), QString(), true};
    }
    if (root == QStringLiteral("numpy")) {
        return {numpyUrl(qualname), QStringLiteral("NumPy"), QString(), true};
    }
    if (root == QStringLiteral("pandas")) {
        return {pandasUrl(qualname), QStringLiteral("pandas"), QString(), true};
    }
    if (root == QStringLiteral("scipy")) {
        return {scipyUrl(qualname), QStringLiteral("SciPy"), QString(), true};
    }
    if (root == QStringLiteral("pydantic")) {
        return {pydanticUrl(qualname), QStringLiteral("pydantic"), QString(), true};
    }
    if (root == QStringLiteral("cv2")) {
        // Поиск docs.opencv.org отбивается Cloudflare (403), поэтому для
        // имени класса/функции — обзор модуля `cv2` в справочнике Python.
        return {QStringLiteral("https://docs.opencv.org/4.x/"),
                QStringLiteral("OpenCV"), QString(), true};
    }
    if (root == QStringLiteral("fastapi")) {
        return {QStringLiteral("https://fastapi.tiangolo.com/reference/"),
                QStringLiteral("FastAPI"), QString(), true};
    }
    if (root == QStringLiteral("onnxruntime")) {
        // Явного поиска с якорем у onnxruntime.ai нет; для InferenceSession
        // и прочих верхних имён есть сводный API-раздел.
        if (qualname.startsWith(QStringLiteral("onnxruntime.capi"))
            || lastName(qualname) == QStringLiteral("InferenceSession")) {
            return {QStringLiteral("https://onnxruntime.ai/docs/api/python/api_summary.html"),
                    QStringLiteral("ONNX Runtime"), QString(), true};
        }
        return {QStringLiteral("https://onnxruntime.ai/docs/api/python/"),
                QStringLiteral("ONNX Runtime"), QString(), true};
    }
    if (root == QStringLiteral("onnxruntime_extensions")) {
        return {QStringLiteral("https://onnxruntime.ai/docs/api/python/"),
                QStringLiteral("ONNX Runtime"), QString(), true};
    }

    // Стандартная библиотека: os.path.join -> os.path, json.loads -> json.
    if (root == QStringLiteral("os")) {
        const QString second = qualname.section(QLatin1Char('.'), 1, 1);
        if (second == QStringLiteral("path"))
            return {QStringLiteral("https://docs.python.org/3/library/os.path.html"),
                    QStringLiteral("Python: os.path"), QString(), true};
        return {QStringLiteral("https://docs.python.org/3/library/os.html"),
                QStringLiteral("Python: os"), QString(), true};
    }
    if (const QString modUrl = pythonModuleUrl(root); !modUrl.isEmpty()) {
        return {modUrl, QStringLiteral("Python: %1").arg(root), QString(), true};
    }

    // Встроенные функции: jedi отдаёт qualname вида «builtins.print»
    // (но не только — поэтому проверяем и само имя).
    if (root == QStringLiteral("builtins") || pythonBuiltins().contains(name)) {
        return {QStringLiteral("https://docs.python.org/3/library/functions.html#%1").arg(name),
                QStringLiteral("Python: %1").arg(name), QString(), true};
    }

    // Источник из паспорта (если домен разрешён) — последний предохранитель,
    // прежде чем heuristic. Важно: такой url ведёт на КОРЕНЬ раздела, а не на
    // символ, поэтому он идёт после прямых адресов.
    if (!hintUrl.isEmpty() && isAllowedUrl(hintUrl))
        return {hintUrl, QString(), QString(), true};

    return {};
}

// Находит «фактический алиас» модуля в тексте файла: `import numpy as np`
// -> ключ «np» -> значение «numpy». Нужен, чтобы `np.zeros` определялся как
// NumPy, даже если jedi не справился.
QString resolveAlias(const QString &alias, const QString &fileText)
{
    if (alias.isEmpty() || fileText.isEmpty())
        return QString();

    // import numpy as np
    // ВНИМАНИЕ: без static — шаблон зависит от alias, поэтому static
    // закэшировал бы первый вызов («np») и для всех остальных алиасов
    // искал бы не то. Сборка регэкспа дешевле одного прохода по файлу.
    const QRegularExpression reImport(
        QStringLiteral("^\\s*import\\s+([\\w.]+)\\s+as\\s+%1\\b")
            .arg(QRegularExpression::escape(alias)),
        QRegularExpression::MultilineOption);
    if (const auto m = reImport.match(fileText); m.hasMatch())
        return m.captured(1);

    // from fastapi import FastAPI  (имя совпадает с символом)
    const QString simple = alias.section(QLatin1Char('.'), 0, 0);
    const QRegularExpression reFrom(
        QStringLiteral("^\\s*from\\s+([\\w.]+)\\s+import\\b[^\\n]*\\b%1\\b")
            .arg(QRegularExpression::escape(simple)),
        QRegularExpression::MultilineOption);
    if (const auto m = reFrom.match(fileText); m.hasMatch())
        return m.captured(1) + QLatin1Char('.') + simple;

    return QString();
}

// Разбор «слова с точками»: «np.zeros» -> алиас «np», имя «zeros».
// Возвращает true, если слово составное (содержит точку).
bool splitDotted(const QString &word, QString *alias, QString *name)
{
    if (!word.contains(QLatin1Char('.')))
        return false;
    *alias = word.section(QLatin1Char('.'), 0, 0);
    *name = word;
    return true;
}

} // namespace

Target resolve(const QString &word,
               const QString &qualname,
               const QString &hintUrl,
               const QString &filePath,
               const QString &fileText)
{
    const QString cleanWord = normalizeWord(word);
    const QString cleanQual = qualname.trimmed();
    const QString suffix = QFileInfo(filePath).suffix().toLower();

    // 1. Паспорт от jedi — самый точный путь.
    if (const Target direct = directPage(cleanQual, hintUrl); direct.ok)
        return direct;

    // 2. Маркеры в самом слове (с точкой!): пользователь нашёл «np» без
    //    точки — достраиваем по импортам файла.
    if (!cleanWord.isEmpty()) {
        // Модуль стандартной библиотеки (os, json, re …) узнаётся сразу:
        // раньше без jedi такие слова уходили в общий поиск Python.
        // Проверяем и сам модуль, и его корень («os.path.sep» -> os.path).
        if (const Target stdlib = directPage(cleanWord, QString()); stdlib.ok)
            return stdlib;

        QString alias;
        QString dotted;
        if (splitDotted(cleanWord.toLower(), &alias, &dotted)) {
            // «np.zeros» -> алиас «np» и полное имя «numpy.zeros»
            const QString targetModule = resolveAlias(alias, fileText);
            if (!targetModule.isEmpty()) {
                const Target t = directPage(targetModule + QLatin1Char('.')
                                           + lastName(cleanWord), QString());
                if (t.ok)
                    return t;
            }
        }

        // «zeros» рядом с «np.» — модуль известен только по файлу.
        // Условие — НЕТ точки в слове: у «np.zeros» алиас уже разобран выше.
        if (!cleanWord.contains(QLatin1Char('.'))) {
            // Популярные алиасы сторонних библиотек. Без них слово
            // «InferenceSession» из `import onnxruntime as ort` уходило в
            // общий поиск Python: имя само по себе ничего не говорит.
            struct AliasRule { const char *alias; const char *module; };
            static const AliasRule kAliases[] = {
                {"np",    "numpy"},
                {"pd",    "pandas"},
                {"cv2",   "cv2"},
                {"torch", "torch"},
                {"nn",    "torch.nn"},
                {"ort",   "onnxruntime"},
                {"tf",    "tensorflow"},
                {"plt",   "matplotlib.pyplot"},
            };
            for (const AliasRule &rule : kAliases) {
                const QString aliasName = QString::fromLatin1(rule.alias);
                const QString mod = resolveAlias(aliasName, fileText);
                if (mod.isEmpty())
                    continue;
                // Имя принадлежит этому модулю, если оно уже встречается
                // в тексте файла как <alias>.<name>.
                const QRegularExpression usage(
                    QStringLiteral("\\b%1\\.%2\\b")
                        .arg(aliasName, QRegularExpression::escape(cleanWord)));
                if (!usage.match(fileText).hasMatch())
                    continue;
                // mod — реальный модуль из импорта: для «import numpy as np»
                // это numpy, для «import cv2» — cv2.
                const Target t = directPage(mod + QLatin1Char('.') + cleanWord, QString());
                if (t.ok)
                    return t;
            }
            // Прямое имя класса библиотеки без алиаса в тексте:
            // InferenceSession уже в области видимости.
            const Target known = directPage(cleanWord, QString());
            if (known.ok)
                return known;
        }

        // Прямые маркеры — как раньше, но точнее (по полному слову).
        const QString lower = cleanWord.toLower();

        if (lower.startsWith(QStringLiteral("torch.")))
            return directPage(cleanWord, QString());
        if (lower.startsWith(QStringLiteral("numpy.")))
            return directPage(cleanWord, QString());
        if (lower.startsWith(QStringLiteral("pandas.")) || lower.startsWith(QStringLiteral("pd.")))
            return directPage(QStringLiteral("pandas.") + lastName(cleanWord), QString());
        if (lower.startsWith(QStringLiteral("scipy.")))
            return directPage(cleanWord, QString());
        if (lower.startsWith(QStringLiteral("cv2.")) || lower.contains(QStringLiteral("opencv")))
            return {QStringLiteral("https://docs.opencv.org/4.x/"),
                    QStringLiteral("OpenCV"), QString(), true};
        if (lower.contains(QStringLiteral("fastapi"))
            || lower.contains(QStringLiteral("pydantic"))
            || lower.contains(QStringLiteral("uploadfile")))
            return {searchUrl(QStringLiteral("https://fastapi.tiangolo.com/search/?q="), cleanWord),
                    QStringLiteral("FastAPI"), QString(), true};

        // STM32 HAL/LL: имена начинаются с HAL_ или LL_ (STM32Cube).
        // ВАЖНО: developer.arm.com редиректит на support.arm.com, а его
        // страница поиска отдаёт 404. Поэтому ведём на общий раздел
        // документации ARM — это работает и не уводит во внешний браузер.
        if (lower.startsWith(QStringLiteral("hal_"))
            || lower.startsWith(QStringLiteral("ll_"))
            || lower.startsWith(QStringLiteral("__hal"))
            || lower.contains(QStringLiteral("stm32"))) {
            return {QStringLiteral("https://support.arm.com/documentation/"),
                    QStringLiteral("STM32"), QString(), true};
        }
    }

    // 3. Расширение файла.
    if (suffix == QStringLiteral("ipynb")) {
        if (!cleanWord.isEmpty()) {
            return {searchUrl(QStringLiteral("https://docs.python.org/3/search.html?q="), cleanWord),
                    QStringLiteral("Python"), QString(), true};
        }
        return {QStringLiteral("https://docs.jupyter.org/en/latest/"),
                QStringLiteral("Jupyter"), QString(), true};
    }

    if (suffix == QStringLiteral("py")) {
        // Слово под курсором есть, но это не библиотека — поиск по
        // документации Python разумен (локальные имена туда не попадут,
        // но пользователь хотя бы увидит, что мы сделали).
        if (!cleanWord.isEmpty()) {
            return {searchUrl(QStringLiteral("https://docs.python.org/3/search.html?q="), cleanWord),
                    QStringLiteral("Python"), QString(), true};
        }
        // Слова нет вовсе (пробел, комментарий) — честный отказ ниже:
        // общая главная документации Python ничем не помогает.
    }

    // .c/.h без HAL_ — cppreference не в белом списке, поэтому честно
    // сообщаем, что не определили, а не открываем Python.
    if (!cleanWord.isEmpty() && suffix != QStringLiteral("c")
        && suffix != QStringLiteral("h")) {
        return {searchUrl(QStringLiteral("https://docs.python.org/3/search.html?q="), cleanWord),
                QStringLiteral("Python"), QString(), true};
    }

    // 4. Честный отказ: вместо чужой страницы — пояснение в доке.
    return {QString(), QString(),
            QStringLiteral("Под курсором не найден символ из известной "
                           "библиотеки (Python, PyTorch, NumPy, pandas, "
                           "FastAPI, OpenCV, STM32).\n\n"
                           "Щёлкните по имени функции или класса в коде — "
                           "либо введите запрос в поле поиска и нажмите 🎲."),
            false};
}

Target resolve(const QString &context, const QString &filePath)
{
    return resolve(context, QString(), QString(), filePath, QString());
}

} // namespace DocsLookup
