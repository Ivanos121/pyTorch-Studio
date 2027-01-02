// nbformatcheck.cpp
#include "nbformatcheck.h"

#include <QProcess>

namespace NbFormatCheck {

QString helperScript()
{
    // Читает путь из argv[1]. Печатает построчно:
    //   LOAD  <текст>   файл не читается как JSON          -> код 2
    //   ERROR <текст>   нарушение схемы                    -> код 1
    //   WARN  <текст>   замечание, схема не нарушена        -> код 1
    //   OK              чисто                              -> код 0
    //
    // warnings.catch_warnings обязателен: MissingIDFieldWarning приходит
    // именно так, а не исключением.
    return QStringLiteral(R"PY(
import json, sys, warnings

path = sys.argv[1]
try:
    with open(path, encoding="utf-8") as handle:
        nb = json.load(handle)
except Exception as error:
    print("LOAD\t%s: %s" % (type(error).__name__, error))
    sys.exit(2)

try:
    import nbformat
except Exception as error:
    print("NOIMPORT\t%s: %s" % (type(error).__name__, error))
    sys.exit(3)

problems, warns = [], []
with warnings.catch_warnings(record=True) as caught:
    warnings.simplefilter("always")
    try:
        nbformat.validate(nb)
    except nbformat.ValidationError as error:
        problems = error.message.splitlines()[:4]
    except Exception as error:
        problems = ["%s: %s" % (type(error).__name__, error)]

for line in problems:
    if line.strip():
        print("ERROR\t%s" % line.strip())
for item in caught:
    warns.append("%s: %s" % (type(item.message).__name__,
                             str(item.message).replace("\n", " ")))

for line in warns:
    print("WARN\t%s" % line)

if not problems and not warns:
    print("OK")
sys.exit(1 if (problems or warns) else 0)
)PY");
}

QString Result::summary() const
{
    switch (verdict) {
    case Verdict::Ok:
        return QStringLiteral("схема nbformat: в порядке");
    case Verdict::Warnings:
        return QStringLiteral("схема nbformat: %1 замечание(й)").arg(warnings.size());
    case Verdict::Invalid:
        return QStringLiteral("не по схеме nbformat: %1 ошибка(и)")
            .arg(errors.size() > 0 ? errors.size() : 1);
    case Verdict::Unavailable:
        return QStringLiteral("проверка nbformat недоступна: %1").arg(unavailableReason);
    }
    return QString();
}

Result check(const QString &filePath, const QString &pythonPath, int timeoutMs)
{
    Result result;

    QString program = pythonPath.trimmed();
    if (program.isEmpty())
        program = QStringLiteral("python3");

    QProcess process;
    process.setProgram(program);
    // -I: изолированный режим — не подхватывать пользовательский sitecustomize,
    // который мог бы печатать в stdout и сломать разбор.
    process.setArguments({ QStringLiteral("-I"), QStringLiteral("-c"), helperScript(),
                           filePath });
    process.start();

    if (!process.waitForStarted(timeoutMs)) {
        result.verdict = Verdict::Unavailable;
        result.unavailableReason =
            QStringLiteral("не удалось запустить %1: %2").arg(program, process.errorString());
        return result;
    }

    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(200);
        result.verdict = Verdict::Unavailable;
        result.unavailableReason =
            QStringLiteral("%1 не ответил за %2 мс").arg(program).arg(timeoutMs);
        return result;
    }

    const QString out = QString::fromUtf8(process.readAllStandardOutput());
    const QString err = QString::fromUtf8(process.readAllStandardError());

    for (const QString &line : out.split(QLatin1Char('\n'))) {
        if (line.trimmed().isEmpty())
            continue;
        const int tab = line.indexOf(QLatin1Char('\t'));
        const QString tag = (tab < 0) ? line : line.left(tab);
        const QString text = (tab < 0) ? QString() : line.mid(tab + 1);

        if (tag == QLatin1String("OK")) {
            continue;
        } else if (tag == QLatin1String("ERROR")) {
            result.errors << text;
        } else if (tag == QLatin1String("WARN")) {
            result.warnings << text;
        } else if (tag == QLatin1String("LOAD")) {
            // Не JSON вовсе — это ошибка файла, а не схемы, но для
            // пользователя разница невелика: прочитать нельзя.
            result.errors << QStringLiteral("файл не читается: %1").arg(text);
        } else if (tag == QLatin1String("NOIMPORT")) {
            result.verdict = Verdict::Unavailable;
            result.unavailableReason =
                QStringLiteral("в %1 нет nbformat: %2").arg(program, text);
            return result;
        }
    }

    if (!result.errors.isEmpty()) {
        result.verdict = Verdict::Invalid;
    } else if (!result.warnings.isEmpty()) {
        result.verdict = Verdict::Warnings;
    } else if (process.exitCode() != 0) {
        // Скрипт упал, но ничего внятного не сказал — считаем, что проверить
        // не смогли, и НЕ блокируем работу.
        result.verdict = Verdict::Unavailable;
        result.unavailableReason =
            err.trimmed().isEmpty()
                ? QStringLiteral("%1 завершился с кодом %2").arg(program).arg(process.exitCode())
                : err.trimmed().left(400);
    }

    return result;
}

} // namespace NbFormatCheck
