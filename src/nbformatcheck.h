// nbformatcheck.h
#ifndef NBFORMATCHECK_H
#define NBFORMATCHECK_H

// =========================================================================
// Проверка .ipynb по официальной схеме Jupyter (nbformat.validate).
//
// Что проверяет и чего НЕ проверяет:
//   * проверяет ФОРМУ файла — примет ли его JupyterLab/VS Code:
//     «source» массивом, «outputs» только у code, лишние поля в ячейке,
//     диапазон nbformat_minor;
//   * НЕ проверяет, запустится ли код. Синтаксис Python — это astcheck.
//
// Почему свой скрипт, а не `python -m nbformat.validator`:
// проверено на битом файле — CLI-модуль печатает только RuntimeWarning и
// возвращает код 0. Код возврата у него непригоден, а вывод бесполезен.
//
// Почему не на каждый Ctrl+S:
// холодный импорт nbformat (+jsonschema) — около 2 секунд на процесс.
// Поэтому: при открытии (в фоне), перед запуском и по требованию из меню.
//
// Известная тонкость: файл nbformat 4.5 без «id» у ячеек ВАЛИДЕН, но
// nbformat выдаёт MissingIDFieldWarning. Такое считаем предупреждением,
// а не ошибкой, иначе мы ругались бы на корректные блокноты.
// =========================================================================

#include <QString>
#include <QStringList>

namespace NbFormatCheck {

enum class Verdict {
    Ok,          // по схеме, замечаний нет
    Warnings,    // по схеме, но есть замечания (например, нет id)
    Invalid,     // не по схеме — JupyterLab может отказаться
    Unavailable, // проверить не смогли: нет Python, нет nbformat, таймаут
};

struct Result {
    Verdict verdict = Verdict::Ok;
    QStringList errors;    // готовые строки для пользователя
    QStringList warnings;
    QString unavailableReason;

    // Можно ли пускать файл дальше. Unavailable — да: это наша поломка,
    // а не ошибка пользователя (nbformat может быть не установлен).
    bool acceptable() const
    {
        return verdict == Verdict::Ok || verdict == Verdict::Warnings
               || verdict == Verdict::Unavailable;
    }
    // Есть ли что сообщать пользователю (для ручной проверки — всегда да).
    bool hasFindings() const { return !errors.isEmpty() || !warnings.isEmpty(); }
    // Краткая сводка одной строкой — для бейджа и D-Bus.
    QString summary() const;
};

// Проверить файл. Синхронно; в фоне вызывать через QtConcurrent/QProcess
// не нужно — процесс уже свой, просто не вызывать из UI-потока на горячем
// пути (см. комментарий выше про 2 секунды).
Result check(const QString &filePath, const QString &pythonPath,
             int timeoutMs = 15000);

// Встроенный Python-скрипт (для тестов и отладки).
QString helperScript();

} // namespace NbFormatCheck

#endif // NBFORMATCHECK_H
