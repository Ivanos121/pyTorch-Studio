// testguttermarks.h
#ifndef TESTGUTTERMARKS_H
#define TESTGUTTERMARKS_H

// =========================================================================
// Логика иконок тестов в гуттере — БЕЗ Qt-виджетов.
//
// Зачем отдельный файл: правило «какой значок показать у строки» содержит
// нетривиальные решения, из-за которых был баг в первой версии:
//   * вердикт привязан к ТЕКСТУ объявления, а не к номеру строки — иначе
//     вставка кода выше перекрашивала бы чужую строку;
//   * правка кода делает вердикт УСТАРЕВШИМ (Stale), но не стирает его —
//     и правка соседней строки не должна гасить половину блокнота.
//
// Файл намеренно header-only и без зависимостей: его можно включить в
// тестовый бинарь, не тяня CellWidget → CodeEditor → Neuro_programm.
// CellWidget вызывает эти функции и раскладывает результат по документу.
// =========================================================================

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

namespace TestGutter {

// Значок гуттера. Дублирует CodeEditor::GutterMark по значению, но не зависит
// от него — CodeEditor конвертирует через static_cast (порядок фиксирован).
enum class Mark { None, Runnable, TestPassed, TestFailed, Stale };

// Тест по объявлению: `def test_...` или `class Test...` (как pytest).
inline bool isTestDecl(const QString &trimmedLine)
{
    return trimmedLine.startsWith(QStringLiteral("def test_"))
           || trimmedLine.startsWith(QStringLiteral("class Test"));
}

// «Запускаемая» строка, не являющаяся тестом: `def forward(` (nn.Module).
inline bool isRunnableDecl(const QString &trimmedLine)
{
    return trimmedLine.startsWith(QStringLiteral("def forward("));
}

// Ключ вердикта — текст объявления без отступов.
inline QString declKey(const QString &lineText)
{
    return lineText.trimmed();
}

struct Verdicts
{
    QHash<QString, bool> passed;   // declKey → прошёл ли тест
    QSet<QString> stale;           // declKey → результат устарел после правки

    bool isEmpty() const { return passed.isEmpty(); }

    void clear()
    {
        passed.clear();
        stale.clear();
    }

    // Записать результат прогона: вердикт снова актуален.
    void record(const QString &key, bool ok)
    {
        passed.insert(key, ok);
        stale.remove(key);
    }

    // Отметить устаревшими вердикты, чей текст объявления больше не встречается
    // в ячейке. Возвращает true, если что-то изменилось (нужна перерисовка).
    bool markStale(const QStringList &lines)
    {
        if (passed.isEmpty())
            return false;

        QSet<QString> present;
        for (const QString &line : lines) {
            if (isTestDecl(line.trimmed()))
                present.insert(declKey(line));
        }

        bool changed = false;
        for (auto it = passed.constBegin(); it != passed.constEnd(); ++it) {
            if (!present.contains(it.key()) && !stale.contains(it.key())) {
                stale.insert(it.key());
                changed = true;
            }
        }
        return changed;
    }

    // Значок для строки. Правка текста объявления оставляет закрытый значок,
    // но приглушённого вида (Stale) — «было, но уже не про этот код».
    Mark markFor(const QString &lineText) const
    {
        const QString trimmed = lineText.trimmed();
        if (!isTestDecl(trimmed)) {
            return isRunnableDecl(trimmed) ? Mark::Runnable : Mark::None;
        }
        const QString key = declKey(lineText);
        const auto it = passed.constFind(key);
        if (it == passed.constEnd())
            return Mark::Runnable;              // тест есть, прогона не было
        if (stale.contains(key))
            return Mark::Stale;
        return it.value() ? Mark::TestPassed : Mark::TestFailed;
    }
};

} // namespace TestGutter

#endif // TESTGUTTERMARKS_H
