// astcheck.cpp
#include "astcheck.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStringList>

namespace AstCheck {

// Скрипт проверки. Живёт одной строкой в C++, чтобы не тащить отдельный
// .py-файл в установку. Читает JSON {"cells": ["код", ...]} из stdin,
// печатает JSON {"problems": [{"cell": i, "line": n, "message": "..."}]}.
//
// Почему не «python -c ast.parse» на каждую ячейку: один процесс на блокнот
// из десяти ячеек вместо десяти запусков интерпретатора.
QString helperScript()
{
    return QStringLiteral(R"PY(
import ast, json, sys

data = json.load(sys.stdin)
problems = []
for index, source in enumerate(data.get("cells", [])):
    try:
        ast.parse(source)
    except SyntaxError as error:
        problems.append({
            "cell": index,
            "line": int(error.lineno or 0),
            "message": "%s: %s" % (type(error).__name__, error.msg or ""),
        })
    except (ValueError, MemoryError) as error:
        problems.append({
            "cell": index,
            "line": 0,
            "message": "%s: %s" % (type(error).__name__, error),
        })
json.dump({"problems": problems}, sys.stdout)
)PY");
}

QString Result::summary() const
{
    QStringList parts;
    parts.reserve(problems.size());
    for (const Problem &p : problems) {
        if (p.line > 0)
            parts << QStringLiteral("ячейка %1, строка %2: %3")
                         .arg(p.cellIndex + 1)
                         .arg(p.line)
                         .arg(p.message);
        else
            parts << QStringLiteral("ячейка %1: %2")
                         .arg(p.cellIndex + 1)
                         .arg(p.message);
    }
    return parts.join(QStringLiteral("\n"));
}

Result check(const Request &request)
{
    Result result;
    if (request.cellSources.isEmpty())
        return result;

    QString program = request.pythonPath;
    if (program.trimmed().isEmpty())
        program = QStringLiteral("python3");

    QJsonArray cells;
    for (const QString &source : request.cellSources)
        cells.append(source);
    QJsonObject root;
    root.insert(QStringLiteral("cells"), cells);

    QProcess process;
    process.setProgram(program);
    process.setArguments({ QStringLiteral("-I"), QStringLiteral("-c"), helperScript() });
    process.start();

    if (!process.waitForStarted(request.timeoutMs)) {
        result.unavailable = true;
        result.unavailableReason =
            QStringLiteral("не удалось запустить %1: %2").arg(program, process.errorString());
        return result;
    }

    process.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    process.closeWriteChannel();

    if (!process.waitForFinished(request.timeoutMs)) {
        process.kill();
        process.waitForFinished(200);
        result.unavailable = true;
        result.unavailableReason =
            QStringLiteral("%1 не ответил за %2 мс").arg(program).arg(request.timeoutMs);
        return result;
    }

    const QByteArray out = process.readAllStandardOutput();
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(out, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        result.unavailable = true;
        result.unavailableReason =
            QStringLiteral("неожиданный ответ %1: %2")
                .arg(program, QString::fromUtf8(out.left(200)));
        return result;
    }

    const QJsonArray problems =
        doc.object().value(QStringLiteral("problems")).toArray();
    for (const QJsonValue &value : problems) {
        const QJsonObject object = value.toObject();
        Problem problem;
        problem.cellIndex = object.value(QStringLiteral("cell")).toInt(-1);
        problem.line = object.value(QStringLiteral("line")).toInt(0);
        problem.message = object.value(QStringLiteral("message")).toString();
        result.problems.append(problem);
    }
    return result;
}

} // namespace AstCheck
