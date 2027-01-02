// runcopy.cpp
#include "runcopy.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace RunCopy {

QString targetPath(const QString &notebookPath)
{
    if (notebookPath.trimmed().isEmpty())
        return QString();
    const QFileInfo info(notebookPath);
    // Копия лежит рядом с блокнотом, в подпапке out. Так один и тот же
    // алгоритм работает и для /home/elf/zcc/z1/nout_tests, и для любого
    // другого проекта: не надо знать абсолютный путь.
    const QString dir = info.absolutePath() + QStringLiteral("/out");
    // Суффикс ПОСЛЕ расширения: «analytics_q1_q4.ipynb.back». Скрипты,
    // собирающие *.ipynb, копию не подхватят, а человек поймёт, что это она.
    return dir + QLatin1Char('/') + info.fileName() + QStringLiteral(".back");
}

Result make(const QString &notebookPath)
{
    Result result;
    const QFileInfo info(notebookPath);
    if (!info.exists() || !info.isFile()) {
        result.error = QStringLiteral("исходный блокнот не найден: %1").arg(notebookPath);
        return result;
    }

    const QString target = targetPath(notebookPath);
    if (target.isEmpty()) {
        result.error = QStringLiteral("не удалось вычислить путь копии");
        return result;
    }
    result.path = target;

    // Папку создаём сами: заказчик согласился, а папка может быть удалена
    // между запусками.
    const QString dir = QFileInfo(target).absolutePath();
    if (!QDir().mkpath(dir)) {
        result.error = QStringLiteral("не удалось создать папку %1").arg(dir);
        return result;
    }

    QFile source(notebookPath);
    if (!source.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("не удалось прочитать %1: %2")
                           .arg(notebookPath, source.errorString());
        return result;
    }
    const QByteArray data = source.readAll();
    source.close();

    // QSaveFile: если предыдущая копия есть — она атомарно заменится новой,
    // а при сбое записи старая останется целой.
    QSaveFile out(target);
    if (!out.open(QIODevice::WriteOnly)) {
        result.error = QStringLiteral("не удалось открыть %1: %2")
                           .arg(target, out.errorString());
        return result;
    }
    if (out.write(data) != data.size()) {
        out.cancelWriting();
        result.error = QStringLiteral("не удалось записать %1").arg(target);
        return result;
    }
    if (!out.commit()) {
        result.error = QStringLiteral("не удалось заменить %1: %2")
                           .arg(target, out.errorString());
        return result;
    }

    result.ok = true;
    return result;
}

} // namespace RunCopy
