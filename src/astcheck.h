// astcheck.h
#ifndef ASTCHECK_H
#define ASTCHECK_H

// =========================================================================
// Точная проверка Python-кода через ast.parse — ТОЛЬКО перед запуском.
//
// Разделение труда (согласовано с заказчиком):
//   * SyntaxCheck (C++) — при каждом Ctrl+S, микросекунды, без процессов;
//   * AstCheck (этот файл) — перед «▶ Запустить всё», где задержка в 100 мс
//     не важна, зато нужен НАСТОЯЩИЙ парсер Python.
//
// Зачем нужен второй: C++-чекер ловит опечатки в отступах и скобках, но не
// знает грамматики — «return» вне функции, «await» вне async, «*x = 1» он
// пропустит. Перед обучением лучше узнать об этом сразу, чем после падения
// ячейки номер семь.
//
// Реализация: один QProcess на весь блокнот (не на ячейку), исходники
// передаются через stdin как JSON, таймаут по умолчанию 2 секунды.
// =========================================================================

#include <QString>
#include <QVector>

namespace AstCheck {

struct Problem {
    int cellIndex = -1;      // индекс ячейки в документе
    int line = 0;            // строка внутри ячейки, 1-based
    QString message;         // текст от CPython
};

struct Result {
    QVector<Problem> problems;
    // Проверку не удалось выполнить (нет python, таймаут, кривой ответ) —
    // НЕ блокируем запуск: это наша поломка, а не ошибка пользователя.
    bool unavailable = false;
    QString unavailableReason;

    bool ok() const { return problems.isEmpty(); }
    QString summary() const;
};

struct Request {
    QString pythonPath;          // пустой — берём python3 из PATH
    QVector<QString> cellSources; // только code-ячейки, по порядку
    int timeoutMs = 2000;
};

// Выполнить проверку (синхронно). Блокирующий вызов — вызывать перед
// запуском, где задержка допустима.
Result check(const Request &request);

// Тот же скрипт, но без запуска процесса — для тестов и отладки:
// возвращает исходник python-проверяльщика.
QString helperScript();

} // namespace AstCheck

#endif // ASTCHECK_H
