// projectsearch.h
#ifndef PROJECTSEARCH_H
#define PROJECTSEARCH_H

// =========================================================================
// ProjectSearch — «глобальный поиск» по проекту: чистое ядро без виджетов.
//
// Зачем отдельный модуль: панель поиска по проекту обязана показывать
// результат ЖИВЬЁМ (пока идёт обход), уметь отменяться и не вешать UI.
// Всё, что можно проверить тестом без GUI — разбор запроса, маска файлов,
// правила обхода, матчинг строк и .ipynb — живёт здесь.
//
// Модуль ничего не знает про Qt Widgets и про Neuro_programm: только
// QString/QRegularExpression/QFile. Поэтому у него своя лёгкая тест-цель.
//
// Правила матчинга СОЗНАТЕЛЬНО повторяют то, что уже есть в
// Neuro_programm::updateCodeSearch() (поиск внутри файла):
//   * не-regex запрос экранируется, а не уходит в QRegularExpression как есть;
//   * «слово целиком» — через \b, чтобы не подсвечивать середину слова;
//   * совпадение нулевой длины (например "^" или ".*") не даёт зацикливания:
//     после такого совпадения курсор сдвигается на символ вперёд.
// Иначе «поиск по файлу» и «поиск по проекту» расходились бы в поведении.
// =========================================================================

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

class QTextDocument;

namespace ProjectSearch {

// -------------------------------------------------------------------------
// Запрос
// -------------------------------------------------------------------------
struct Query {
    QString text;
    bool matchCase = false;
    bool wholeWord = false;
    bool regex     = false;

    bool isEmpty() const { return text.isEmpty(); }
};

// Скомпилировать запрос в регулярку с учётом флагов.
// Пустой запрос или битая регулярка → невалидный QRegularExpression
// (isValid() == false), вызывающий это проверяет.
QRegularExpression compilePattern(const Query &query);

// -------------------------------------------------------------------------
// Маска файлов и правила обхода
// -------------------------------------------------------------------------

// Каталоги, которые не обходим. Список совпадает с тем, что использует
// навигатор левой панели (findTestFiles), чтобы тесты и поиск не расходились.
QStringList skippedDirectoryNames();

// Расширения, которые индексируются и ищутся:
//   .py  — скрипты проекта;
//   .ipynb — блокноты (ищутся нативно через NotebookDocument);
//   .c/.h — прошивки STM32;
//   .md  — документация;
//   requirements.txt — манифест окружения.
bool isSearchableFile(const QString &filePath);

// Нужно ли пропустить каталог (имя последнего сегмента пути).
bool isSkippedDirectory(const QString &dirName);

// Бинарник ли это (в первых 4 КБ есть NUL). Кодировка не угадывается:
// файл без NUL считается текстом, как это делает grep.
bool looksBinary(const QByteArray &head);

// -------------------------------------------------------------------------
// Результат
// -------------------------------------------------------------------------
struct Match {
    int     line = 0;          // номер строки, 0-based
    int     startCol = 0;      // смещение начала в строке (в символах QString)
    int     endCol = 0;        // смещение конца (исключающая граница)
    QString preview;           // строка целиком, обрезанная до kPreviewLimit
    QString cellId;            // непустой только у .ipynb
};

struct FileResult {
    QString path;              // абсолютный путь
    bool    isNotebook = false;
    bool    truncated = false; // совпадений больше, чем maxMatchesPerFile
    QVector<Match> matches;
};

struct Stats {
    int filesScanned  = 0;
    int filesMatched  = 0;
    int matchesFound  = 0;
    bool truncated    = false; // упёрлись в maxMatches по проекту
};

// Лимиты, при которых поиск остаётся предсказуемым на больших папках.
struct Limits {
    int maxFileBytes       = 2 * 1024 * 1024; // не читаем файлы больше 2 МБ
    int maxMatchesPerFile  = 200;             // строка на 3000 совпадений бесполезна
    int maxMatches         = 5000;            // общий потолок по проекту
    int previewLimit       = 200;             // символов в строке превью
};

// -------------------------------------------------------------------------
// Матчинг одного текста
// -------------------------------------------------------------------------

// Все совпадения в готовом тексте. matchLineOffset — с какого локального
// номера строки начинать нумерацию (для markdown-ячеек и подобного).
// Выход ограничен limits.maxMatchesPerFile; truncated выставляется, если
// совпадений больше лимита.
QVector<Match> findInText(const QString &text,
                          const QRegularExpression &pattern,
                          const Limits &limits = Limits(),
                          int startLineOffset = 0,
                          bool *truncated = nullptr);

// Те же совпадения, но по готовому QTextDocument (открытый редактор).
// Нужны панели предпросмотра: она переиспользует текст редактора, а не
// читает файл заново.
QVector<Match> findInDocument(const QTextDocument *document,
                              const QRegularExpression &pattern,
                              const Limits &limits = Limits());

// Строки [line - context, line + context] для мини-предпросмотра.
// Возвращает пары «номер строки (1-based), текст»; за границами файла
// строки не выдумываются.
struct PreviewLine {
    int     line1 = 0;
    QString text;
};
QVector<PreviewLine> previewAround(const QStringList &lines, int line0, int context = 1);

} // namespace ProjectSearch

#endif // PROJECTSEARCH_H
