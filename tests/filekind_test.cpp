// tests/filekind_test.cpp
//
// «Чем открывать файл» (src/filekind.h) — чистая таблица типов.
//
// РЕГРЕССИЯ, ради которой этот тест существует: двойной клик по .ipynb
// открывал JSON-исходник в текстовом редакторе. Причина была не в проверке
// расширения, а в том, что проверка спрашивалась НЕ везде. Тест фиксирует
// саму таблицу; единый вызывающий (openNewFileInEditor) делает её
// единственным источником истины.

#include <QtTest>

#include "filekind.h"

class FileKindTest : public QObject
{
    Q_OBJECT

private slots:
    void ipynbIsNotebook();
    void ipynbIsCaseInsensitive();
    void pythonFileIsText();
    void requirementsIsRequirements();
    void requirementsOnlyByName();
    void emptyPathIsText();
    void similarNamesAreNotSpecial();
};

void FileKindTest::ipynbIsNotebook()
{
    QCOMPARE(kindOfFile(QStringLiteral("/home/elf/zcc/z1/nout_tests/analytics_q1_q4.ipynb")),
             FileKind::Kind::Notebook);
}

void FileKindTest::ipynbIsCaseInsensitive()
{
    // Файлы из чужих архивов бывают в верхнем регистре; открывать их
    // текстом — та же ошибка.
    QCOMPARE(kindOfFile(QStringLiteral("/tmp/NOTEBOOK.IPYNB")),
             FileKind::Kind::Notebook);
    QCOMPARE(kindOfFile(QStringLiteral("/tmp/a.Ipynb")),
             FileKind::Kind::Notebook);
}

void FileKindTest::pythonFileIsText()
{
    QCOMPARE(kindOfFile(QStringLiteral("/home/elf/project/app.py")),
             FileKind::Kind::Text);
    QCOMPARE(kindOfFile(QStringLiteral("/home/elf/project/README.md")),
             FileKind::Kind::Text);
}

void FileKindTest::requirementsIsRequirements()
{
    QCOMPARE(kindOfFile(QStringLiteral("/project/requirements.txt")),
             FileKind::Kind::Requirements);
    // Регистр в имени тоже не важен.
    QCOMPARE(kindOfFile(QStringLiteral("/project/Requirements.TXT")),
             FileKind::Kind::Requirements);
}

void FileKindTest::requirementsOnlyByName()
{
    // Вложенный путь: важно ИМЯ файла, а не каталоги.
    QCOMPARE(kindOfFile(QStringLiteral("/project/data/fixtures/requirements.txt")),
             FileKind::Kind::Requirements);
    // А вот шаблон с другим расширением — обычный текст.
    QCOMPARE(kindOfFile(QStringLiteral("/project/requirements.txt.bak")),
             FileKind::Kind::Text);
    QCOMPARE(kindOfFile(QStringLiteral("/project/requirements-dev.txt")),
             FileKind::Kind::Text);
}

void FileKindTest::emptyPathIsText()
{
    QCOMPARE(kindOfFile(QString()), FileKind::Kind::Text);
}

void FileKindTest::similarNamesAreNotSpecial()
{
    // Каталог, в имени которого есть «.ipynb», не должен открываться как
    // блокнот, если сам файл — .py.
    QCOMPARE(kindOfFile(QStringLiteral("/tmp/x.ipynb_data/script.py")),
             FileKind::Kind::Text);
}

QTEST_MAIN(FileKindTest)
#include "filekind_test.moc"
