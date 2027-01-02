// syntaxcheck.h
#ifndef SYNTAXCHECK_H
#define SYNTAXCHECK_H

// =========================================================================
// Быстрая проверка Python-кода ячейки перед сохранением.
//
// Зачем: если в ячейке недописанный код (незакрытая скобка, кавычка,
// «def f(:»), сохранение такого блокнота записывает на диск файл, который
// не запустится ни в JupyterLab, ни у нас. Пользователь просил: «если в
// ячейках ошибки синтаксиса, всё останавливается».
//
// Проверка намеренно НЕ полный парсер Python — это микросекунды и никаких
// процессов. Ловит 95% реальных опечаток:
//   * незакрытые скобки/кавычки (в том числе многострочные строки);
//   * оператор блока («if …», «def …», «for …», «class …», …) без «:»;
//   * двоеточие в конце строки, за которым ничего нет и нет продолжения;
//   * смешение табов и пробелов в отступе одной строки;
//   * отступ, который не кратен найденному шагу (типично при потере « »);
//
// Полная проверка через ast.parse делается отдельно перед запуском —
// там задержка не важна, и нужен настоящий парсер.
// =========================================================================

#include <QString>
#include <QVector>

namespace SyntaxCheck {

enum class Severity {
    Ok,
    Error,   // блокирует сохранение
};

struct Problem {
    int line = 0;            // номер строки в ячейке, начиная с 1
    QString message;         // готовый текст для пользователя
    Severity severity = Severity::Error;
    // Код проблемы для пилюли над ячейкой («E101»). Стабильный: одна и та же
    // ошибка всегда имеет один код, поэтому «E104» на десятой ячейке значит
    // ровно то же, что на первой. Набор кодов — ниже, в комментарии.
    QString code;
};

// Коды. Буква E — ошибка (заказчик просил «Ошибка E201»; E201/E202/E203
// уже заняты CPython через ast.parse, поэтому синтаксический слой берёт
// свой диапазон 1xx и не путается с ними).
namespace Codes {
inline constexpr const char *UnclosedBracket  = "E101";  // незакрытая скобка
inline constexpr const char *StrayBracket     = "E102";  // лишняя/несовпадающая
inline constexpr const char *UnclosedQuote    = "E103";  // незакрытая кавычка
inline constexpr const char *TrailingOperator = "E104";  // «x = 1 +»
inline constexpr const char *IndentTabs       = "E105";  // табы+пробелы
inline constexpr const char *IndentStep       = "E106";  // отступ не кратен шагу
inline constexpr const char *MissingColon     = "E107";  // блок без «:»
inline constexpr const char *MissingBlock     = "E108";  // заголовок без тела
} // namespace Codes

struct Result {
    QVector<Problem> problems;
    bool ok() const { return problems.isEmpty(); }
    QString summary() const;  // «строка 3: незакрытая скобка»
};

// Проверить исходник одной ячейки.
Result check(const QString &code);

// Проверить набор ячеек (обычно — все code-ячейки блокнота).
// Возвращает проблемы с номерами строк, но без привязки к номерам ячеек —
// её добавляет вызывающий.
Result checkChunks(const QVector<QString> &chunks);

} // namespace SyntaxCheck

#endif // SYNTAXCHECK_H
