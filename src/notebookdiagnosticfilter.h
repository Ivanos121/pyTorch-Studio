// notebookdiagnosticfilter.h
#ifndef NOTEBOOKDIAGNOSTICFILTER_H
#define NOTEBOOKDIAGNOSTICFILTER_H

// =========================================================================
// Что из ответа pylsp считать правдой для БЛОКНОТА.
//
// Проблема, которую решает файл (замер на train_model.ipynb, 9 кодовых
// ячеек, pylsp 1.14): ~1230 диагностик, из них ~19 — реальные ошибки кода,
// остальное — стиль PEP8. Причины три, и все три общие для любого ноутбука:
//
//  1. pycodestyle включён, но maxLineLength не передан → лимит 79 знаков,
//     а рабочие строки проекта 85–120. E501 даёт до 46% всех волн.
//  2. Overlay-файл ячейки — это «код всех ячеек выше + эта ячейка».
//     Для pylsp это один модуль, поэтому импорт ниже класса/`if` помечается
//     как E402 «module level import not at top of file». В блокноте это
//     нормальное исполнение, а не ошибка.
//  3. W291/W293 приходят дважды (pyflakes + pycodestyle одним текстом),
//     а publishDiagnostics разбирался дважды в главном окне.
//
// Правило: блокнот показывает ЛОГИКУ (pyflakes), а стиль — отдельным слоем,
// выключенным по умолчанию. Тест: tests/notebookdiagnosticfilter_test.cpp.
// =========================================================================

#include <QString>
#include <QStringList>

namespace NotebookDiagnosticFilter {

// Коды PEP8/pycodestyle, которые для блокнота — «стиль», а не ошибка.
// Серый слой, включается пользователем в меню «Отображение».
inline bool isStyleCode(const QString &code)
{
    static const QStringList kStyleCodes = {
        QStringLiteral("E101"),   // отступы табами/пробелами
        QStringLiteral("E115"),   // отступ у комментария
        QStringLiteral("E116"),   // отступ у комментария
        QStringLiteral("E117"),   // код с лишним отступом
        QStringLiteral("E121"),   // продолжение строки под неверным отступом
        QStringLiteral("E122"),   // продолжение строки
        QStringLiteral("E123"),   // закрывающая скобка
        QStringLiteral("E124"),   // закрывающая скобка
        QStringLiteral("E126"),   // продолжение строки под неверным отступом
        QStringLiteral("E127"),   // продолжение строки с отступом
        QStringLiteral("E128"),   // продолжение строки без отступа
        QStringLiteral("E131"),   // выравнивание продолжения
        QStringLiteral("E201"),   // пробел после открывающей скобки
        QStringLiteral("E202"),   // пробел перед закрывающей скобкой
        QStringLiteral("E203"),   // пробел перед двоеточием
        QStringLiteral("E211"),   // пробел перед скобкой
        QStringLiteral("E221"),   // несколько пробелов до оператора
        QStringLiteral("E222"),   // несколько пробелов после оператора
        QStringLiteral("E225"),   // нет пробела вокруг оператора
        QStringLiteral("E226"),   // нет пробела вокруг арифметического
        QStringLiteral("E231"),   // нет пробела после запятой
        QStringLiteral("E241"),   // несколько пробелов после запятой
        QStringLiteral("E251"),   // лишние пробелы у «=» параметра
        QStringLiteral("E261"),   // один пробел перед inline-комментарием
        QStringLiteral("E262"),   // инлайн-комментарий начинается с «#»
        QStringLiteral("E265"),   // блок комментария начинается с «# »
        QStringLiteral("E271"),   // несколько пробелов после ключевого слова
        QStringLiteral("E272"),   // несколько пробелов до ключевого слова
        QStringLiteral("E275"),   // нет пробела после ключевого слова
        QStringLiteral("E301"),   // ожидается пустая строка (метод)
        QStringLiteral("E302"),   // ожидается 2 пустые строки (функция/класс)
        QStringLiteral("E303"),   // слишком много пустых строк
        QStringLiteral("E304"),   // пустая строка после декоратора
        QStringLiteral("E305"),   // ожидается 2 пустые строки после определения
        QStringLiteral("E306"),   // ожидается 1 пустая строка (вложенное)
        QStringLiteral("E401"),   // несколько импортов в строке
        QStringLiteral("E501"),   // строка слишком длинная ← главный источник
        QStringLiteral("E502"),   // лишняя обратная косая в скобках
        QStringLiteral("E701"),   // несколько операторов через «:» в строке
        QStringLiteral("E702"),   // несколько операторов через «;»
        QStringLiteral("E703"),   // точка с запятой в конце строки
        QStringLiteral("E711"),   // сравнение с None через «==»
        QStringLiteral("E712"),   // сравнение с True/False через «==»
        QStringLiteral("E713"),   // проверка «not in»
        QStringLiteral("E714"),   // проверка «is not»
        QStringLiteral("E722"),   // голый except
        QStringLiteral("E731"),   // lambda присвоена имени
        QStringLiteral("W191"),   // отступ табом
        QStringLiteral("W291"),   // пробелы в конце строки
        QStringLiteral("W292"),   // нет перевода строки в конце файла
        QStringLiteral("W293"),   // пробелы в пустой строке
        QStringLiteral("W391"),   // пустая строка в конце файла
        QStringLiteral("W503"),   // перенос строки перед бинарным оператором
        QStringLiteral("W504"),   // перенос строки после бинарного оператора
        QStringLiteral("W605"),   // неверная escape-последовательность
    };
    return kStyleCodes.contains(code);
}

// Коды, которые в блокноте не имеет смысла показывать никогда:
//   E402 — следствие склейки ячеек (импорт не в начале «модуля»).
//   E901 — «TokenError» от pylsp: он поднимает его на незакрытой скобке
//     и приписывает соседним ячейкам, потому что они лежат в одном
//     overlay-файле. Настоящую причину находит наш SyntaxCheck (E101) и
//     ast (E201); дубликат только путает и красит здоровые ячейки.
inline bool isNotebookArtifact(const QString &code)
{
    return code == QLatin1String("E402")
        || code == QLatin1String("E901");
}

// Итог разбора одной диагностики для блокнота.
enum class Verdict {
    Keep,     // реальная проблема кода: показываем как ошибку/предупреждение
    Style,    // стиль PEP8: серый слой, выключен по умолчанию
    Drop,     // артефакт блокнота либо мусор: не показываем вовсе
};

// Классифицировать одну диагностику.
// styleEnabled — включён ли слой стиля (меню «Проверять стиль PEP8»).
// Уровень берётся из severity (1..4); pycodestyle присылает всё как 2.
inline Verdict classify(const QString &code, int severity, bool styleEnabled)
{
    // Нет кода — pyflakes: это логика (undefined name и т.п.), оставляем.
    const bool looksStyle = isStyleCode(code);
    if (isNotebookArtifact(code))
        return Verdict::Drop;
    if (looksStyle)
        return styleEnabled ? Verdict::Style : Verdict::Drop;
    // Уровни 3/4 (информация/подсказка) от плагинов — тоже «мягкие»: держим,
    // но только когда включён соответствующий слой (тот же флаг стиля).
    if (severity >= 3 && !styleEnabled)
        return Verdict::Drop;
    return Verdict::Keep;
}

} // namespace NotebookDiagnosticFilter

#endif // NOTEBOOKDIAGNOSTICFILTER_H
