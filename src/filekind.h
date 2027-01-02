// filekind.h
#ifndef FILEKIND_H
#define FILEKIND_H

// =========================================================================
// «Чем открывать файл» — одна таблица на всю IDE.
//
// Зачем: раньше решение о типе файла принималось в КАЖДОЙ точке входа
// отдельно (двойной клик в дереве, меню «Открыть», список документов,
// автодополнение, CLI-хук). Точки разошлись, и двойной клик по .ipynb
// открывал JSON текстом. Здесь тип определяется ОДИН раз, а все обработчики
// спрашивают у этой функции.
//
// Правила намеренно простые и без файловой системы: функция чистая, поэтому
// её поведение фиксируется тестом, а не «так исторически сложилось».
// =========================================================================

#include <QString>

namespace FileKind {

enum class Kind {
    Text,          // обычный код/текст -> CodeEditor
    Notebook,      // .ipynb -> NotebookWidget
    Requirements,  // requirements.txt -> PipManagerPage
};

} // namespace FileKind

// Расширение сравнивается без учёта регистра: на Linux `.IPYNB` тоже
// встречается (файлы из чужих архивов), и открывать его текстом — ошибка.
inline FileKind::Kind kindOfFile(const QString &path)
{
    if (path.endsWith(QStringLiteral(".ipynb"), Qt::CaseInsensitive))
        return FileKind::Kind::Notebook;

    // Только имя файла, без каталогов: путь .../data/requirements.txt
    // ведёт себя как requirements.txt.
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    const QString name = slash >= 0 ? path.mid(slash + 1) : path;
    if (name.compare(QStringLiteral("requirements.txt"), Qt::CaseInsensitive) == 0)
        return FileKind::Kind::Requirements;

    return FileKind::Kind::Text;
}

#endif // FILEKIND_H
