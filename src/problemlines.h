// problemlines.h
#ifndef PROBLEMLINES_H
#define PROBLEMLINES_H

// =========================================================================
// Слияние двух источников проблем ячейки.
//
// Синтаксис (ast/SyntaxCheck) и логика (LSP) приходят независимо и в
// произвольном порядке. Раньше они писали в одно поле, и пустой список от
// LSP стирал найденную синтаксическую ошибку — при том, что именно она
// запрещает запуск. Теперь слои хранятся раздельно, а объединение считается
// чистой функцией (здесь), чтобы его можно было проверить тестом без GUI.
//
// Порядок показа: ошибка раньше предупреждения, внутри уровня — по строке.
// =========================================================================

#include <QString>
#include <QVector>

namespace ProblemLines {

struct Line {
    QString code;          // «E101» / «W0611»; пусто — покажем прочерк
    QString message;
    int line1Based = 0;
    int severity = 1;      // 1 ошибка, 2 предупреждение, 3-4 ниже
};

// Синтаксический ли это код: E1xx (SyntaxCheck) или E2xx (парсер CPython).
// Всё остальное — LSP (E0602, W0611, F401, E501…).
bool isSyntaxCode(const QString &code);

// Объединение слоёв в порядке показа. Чистая функция.
QVector<Line> merge(const QVector<Line> &syntax, const QVector<Line> &other);

} // namespace ProblemLines

#endif // PROBLEMLINES_H
