// testtemplate.h
#ifndef TESTTEMPLATE_H
#define TESTTEMPLATE_H

// =========================================================================
// Генератор заготовки теста по исходнику ячейки — БЕЗ Qt-виджетов.
//
// Почему отдельный файл: шаблон рождается чистой трансформацией текста
// («найди объявления верхнего уровня → сделай заготовки тестов»), и это
// единственная часть «Сгенерировать шаблон теста», которую надо проверять
// автотестом. Сам слот NotebookWidget::generateTestTemplate остаётся тонким:
// спросить ячейку, вызвать buildTestTemplate, положить ячейку в undo-стек.
//
// Правила, заложенные в генератор (каждое — следствие реального случая):
//   * берём только объявления БЕЗ отступа — вложенные функции/методы не
//     тестируются напрямую, у них нет публичного имени в модуле;
//   * имена на `_` пропускаем — это служебные (`_helper`, `_cache`);
//   * у функций инициализация не нужна, у классов — создаём экземпляр
//     без аргументов (smoke-тест), это безопасная заготовка;
//   * пустой результат — сигнал «шаблон не из чего строить», решение
//     показать ошибку принимает вызывающий.
// =========================================================================

#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace TestTemplate {

struct Result
{
    QStringList functions;   // имена функций верхнего уровня
    QStringList classes;     // имена классов верхнего уровня
    bool isEmpty() const { return functions.isEmpty() && classes.isEmpty(); }
};

// Разобрать исходник ячейки: что можно протестировать.
inline Result scan(const QString &source)
{
    // Имя после `def`/`class`, только латиница/подчёркивание/цифры.
    static const QRegularExpression defRx(
        QStringLiteral("^def\\s+([A-Za-z_]\\w*)\\s*\\("));
    static const QRegularExpression classRx(
        QStringLiteral("^class\\s+([A-Za-z_]\\w*)"));

    Result r;
    const QStringList lines = source.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.isEmpty())
            continue;
        // Отступ = тело функции/класса, не объявление модуля.
        if (line.at(0).isSpace())
            continue;

        QRegularExpressionMatch m = defRx.match(line);
        if (m.hasMatch()) {
            const QString name = m.captured(1);
            if (!name.startsWith(QLatin1Char('_')) && !r.functions.contains(name))
                r.functions.append(name);
            continue;
        }
        m = classRx.match(line);
        if (m.hasMatch()) {
            const QString name = m.captured(1);
            if (!name.startsWith(QLatin1Char('_')) && !r.classes.contains(name))
                r.classes.append(name);
        }
    }
    return r;
}

// Собрать код заготовки. cellNumber — для комментария-заголовка (1-based).
// Пустая строка в конце нужна, чтобы курсор в новой ячейке встал после
// пустой строки, а не прилип к последнему assert.
inline QString build(const Result &r, int cellNumber)
{
    QStringList code;
    code << QStringLiteral("# Заготовка тестов для ячейки №%1.").arg(cellNumber)
         << QStringLiteral("# Замените `assert ...` на реальные проверки.")
         << QString();

    for (const QString &name : r.functions) {
        code << QStringLiteral("def test_%1():").arg(name)
             << QStringLiteral("    result = %1()").arg(name)
             << QStringLiteral("    assert result is not None")
             << QString();
    }
    for (const QString &name : r.classes) {
        // У класса тестируем хотя бы конструирование: smoke-тест ловит
        // сломанный __init__ дешевле всего.
        code << QStringLiteral("def test_%1_smoke():").arg(name)
             << QStringLiteral("    obj = %1()").arg(name)
             << QStringLiteral("    assert obj is not None")
             << QString();
    }

    while (!code.isEmpty() && code.last().isEmpty())
        code.removeLast();
    code << QString();
    return code.join(QLatin1Char('\n'));
}

} // namespace TestTemplate

#endif // TESTTEMPLATE_H
