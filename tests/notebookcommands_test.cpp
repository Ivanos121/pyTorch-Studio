// notebookcommands_test.cpp
// Тесты структурных undo-команд блокнота на фейковом target.
// GUI не нужен: проверяется только логика Insert/Remove/Move/SetType
// и порядок вызовов redo()/undo().
//
// Запуск:  QT_QPA_PLATFORM=offscreen ./build/local-debug/notebookcommands-tests

#include "notebookcommands.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>
#include <QUndoStack>

// Фейковая модель: строка на ячейку, чтобы проверять порядок.
class FakeTarget : public NotebookCommandTarget
{
public:
    struct Cell {
        QString     id;
        CellType    type = CellType::Code;
        QString     source;
        QJsonArray  outputs;
    };

    QVector<Cell> cells;
    int rebuildCount = 0;
    int modifiedCount = 0;
    int syncCount = 0;
    int lastSyncAnchor = -999;
    int nextId = 0;

    int insertCellAt(int index, CellType type, const QString &source,
                     const QJsonArray &outputs) override
    {
        if (index < 0)
            index = 0;
        if (index > cells.size())
            index = cells.size();
        Cell c;
        c.id = QStringLiteral("id%1").arg(nextId++);
        c.type = type;
        c.source = source;
        c.outputs = outputs;
        cells.insert(index, c);
        return index;
    }

    bool removeCellAt(int index, CellType *type, QString *source,
                      QJsonArray *outputs) override
    {
        if (index < 0 || index >= cells.size())
            return false;
        const Cell &c = cells.at(index);
        if (type) *type = c.type;
        if (source) *source = c.source;
        if (outputs) *outputs = c.outputs;
        cells.remove(index);
        return true;
    }

    int moveCellFromTo(int from, int to) override
    {
        if (from < 0 || from >= cells.size() || to < 0 || to >= cells.size())
            return -1;
        cells.move(from, to);
        return to;
    }

    bool changeCellTypeAt(int index, CellType type) override
    {
        if (index < 0 || index >= cells.size())
            return false;
        cells[index].type = type;
        return true;
    }

    void rebuildAfterStructuralChange() override { ++rebuildCount; }
    void syncWidgetsToModel(int anchorIndex = -1) override
    {
        ++syncCount;
        lastSyncAnchor = anchorIndex;
    }
    void markModified() override { ++modifiedCount; }
    int  cellCount() const override { return cells.size(); }

    // Сокращения для тестов.
    QStringList sources() const
    {
        QStringList out;
        for (const Cell &c : cells)
            out << c.source;
        return out;
    }
};

class NotebookCommandsTest : public QObject
{
    Q_OBJECT

private slots:
    void insertRedoUndo();
    void insertKeepsSourceAndOutputs();
    void removeRedoUndoRestoresData();
    void removeUndoRightAfterPush();
    void moveRedoUndo();
    void setTypeRedoUndo();
    void setTypeAnchorsScrollOnChangedCell();
    void commandTextIsHumanReadable();
    void undoStackOrder();
};

void NotebookCommandsTest::insertRedoUndo()
{
    FakeTarget t;
    t.cells = {{QStringLiteral("a"), CellType::Code, QStringLiteral("a")}};

    QUndoStack stack;
    stack.push(new InsertCellCommand(&t, 1, CellType::Code, QStringLiteral("b")));

    QCOMPARE(t.cells.size(), 2);
    QCOMPARE(t.sources(), QStringList({QStringLiteral("a"), QStringLiteral("b")}));
    QVERIFY(t.modifiedCount >= 1);
    QVERIFY(t.rebuildCount >= 1);

    stack.undo();
    QCOMPARE(t.cells.size(), 1);
    QCOMPARE(t.sources(), QStringList({QStringLiteral("a")}));

    stack.redo();
    QCOMPARE(t.cells.size(), 2);
    QCOMPARE(t.sources(), QStringList({QStringLiteral("a"), QStringLiteral("b")}));
}

void NotebookCommandsTest::insertKeepsSourceAndOutputs()
{
    FakeTarget t;
    QJsonObject out;
    out.insert(QStringLiteral("output_type"), QStringLiteral("stream"));
    QJsonArray outputs{out};

    QUndoStack stack;
    stack.push(new InsertCellCommand(&t, 0, CellType::Markdown,
                                     QStringLiteral("{\"lr\": 0.001}"), outputs));
    QCOMPARE(t.cells.size(), 1);
    QCOMPARE(t.cells.at(0).type, CellType::Markdown);
    QCOMPARE(t.cells.at(0).source, QStringLiteral("{\"lr\": 0.001}"));
    QCOMPARE(t.cells.at(0).outputs.size(), 1);
}

void NotebookCommandsTest::removeRedoUndoRestoresData()
{
    FakeTarget t;
    t.cells = {
        {QStringLiteral("a"), CellType::Code, QStringLiteral("A")},
        {QStringLiteral("b"), CellType::Markdown, QStringLiteral("# B")},
    };
    QJsonObject out;
    out.insert(QStringLiteral("output_type"), QStringLiteral("error"));
    t.cells[1].outputs = QJsonArray{out};

    QUndoStack stack;
    stack.push(new RemoveCellCommand(&t, 1));

    QCOMPARE(t.cells.size(), 1);
    QCOMPARE(t.sources(), QStringList{QStringLiteral("A")});

    // Undo обязан вернуть и тип, и текст, и outputs.
    stack.undo();
    QCOMPARE(t.cells.size(), 2);
    QCOMPARE(t.cells.at(1).type, CellType::Markdown);
    QCOMPARE(t.cells.at(1).source, QStringLiteral("# B"));
    QCOMPARE(t.cells.at(1).outputs.size(), 1);

    // Повторное удаление (redo) — та же ячейка уходит снова.
    stack.redo();
    QCOMPARE(t.cells.size(), 1);
}

void NotebookCommandsTest::removeUndoRightAfterPush()
{
    // Регрессия: первое undo() сразу после push() должно вернуть ячейку
    // с данными. Раньше команда запоминала текст ПОСЛЕ удаления и undo
    // восстанавливал пустую ячейку.
    FakeTarget t;
    t.cells = {{QStringLiteral("a"), CellType::Code, QStringLiteral("original")}};

    QUndoStack stack;
    stack.push(new RemoveCellCommand(&t, 0));
    QCOMPARE(t.cells.size(), 0);

    stack.undo();
    QCOMPARE(t.cells.size(), 1);
    QCOMPARE(t.cells.at(0).source, QStringLiteral("original"));
}

void NotebookCommandsTest::moveRedoUndo()
{
    FakeTarget t;
    t.cells = {
        {QStringLiteral("a"), CellType::Code, QStringLiteral("A")},
        {QStringLiteral("b"), CellType::Code, QStringLiteral("B")},
        {QStringLiteral("c"), CellType::Code, QStringLiteral("C")},
    };

    QUndoStack stack;
    stack.push(new MoveCellCommand(&t, 0, 2));
    QCOMPARE(t.sources(), QStringList({QStringLiteral("B"),
                                       QStringLiteral("C"),
                                       QStringLiteral("A")}));

    stack.undo();
    QCOMPARE(t.sources(), QStringList({QStringLiteral("A"),
                                       QStringLiteral("B"),
                                       QStringLiteral("C")}));
}

void NotebookCommandsTest::setTypeRedoUndo()
{
    FakeTarget t;
    t.cells = {{QStringLiteral("a"), CellType::Code, QStringLiteral("x = 1")}};

    QUndoStack stack;
    stack.push(new SetCellTypeCommand(&t, 0, CellType::Code, CellType::Markdown));
    QCOMPARE(t.cells.at(0).type, CellType::Markdown);

    stack.undo();
    QCOMPARE(t.cells.at(0).type, CellType::Code);
}

void NotebookCommandsTest::commandTextIsHumanReadable()
{
    FakeTarget t;
    QUndoStack stack {
    };
    InsertCellCommand ins(&t, 2, CellType::Code);
    QVERIFY(ins.text().contains(QStringLiteral("Вставить")));

    RemoveCellCommand rem(&t, 4);
    QVERIFY(rem.text().contains(QStringLiteral("Удалить")));

    MoveCellCommand mv(&t, 0, 1);
    QVERIFY(mv.text().contains(QStringLiteral("Переместить")));

    SetCellTypeCommand st(&t, 0, CellType::Code, CellType::Markdown);
    QVERIFY(st.text().contains(QStringLiteral("Тип")));
}

void NotebookCommandsTest::undoStackOrder()
{
    FakeTarget t;
    t.cells = {{QStringLiteral("a"), CellType::Code, QStringLiteral("A")}};

    QUndoStack stack;
    stack.push(new InsertCellCommand(&t, 1, CellType::Code, QStringLiteral("B")));
    stack.push(new InsertCellCommand(&t, 2, CellType::Code, QStringLiteral("C")));
    QCOMPARE(t.sources(), QStringList({QStringLiteral("A"),
                                       QStringLiteral("B"),
                                       QStringLiteral("C")}));

    stack.undo();
    QCOMPARE(t.sources(), QStringList({QStringLiteral("A"), QStringLiteral("B")}));
    stack.undo();
    QCOMPARE(t.sources(), QStringList{QStringLiteral("A")});

    stack.redo();
    stack.redo();
    QCOMPARE(t.sources(), QStringList({QStringLiteral("A"),
                                       QStringLiteral("B"),
                                       QStringLiteral("C")}));
    QVERIFY(!stack.canRedo());
}

void NotebookCommandsTest::setTypeAnchorsScrollOnChangedCell()
{
    // РЕГРЕССИЯ: при смене типа в любой ячейке перебрасывало на одну и ту же
    // (на «№2»). Прокрутку требовалось сохранять у ИЗМЕНЁННОЙ ячейки, а не
    // у той, что случайно видна в центре. Команда обязана передать её индекс.
    FakeTarget t;
    t.cells = {{QStringLiteral("0"), CellType::Code, QStringLiteral("a")},
               {QStringLiteral("1"), CellType::Code, QStringLiteral("b")},
               {QStringLiteral("2"), CellType::Code, QStringLiteral("c")},
               {QStringLiteral("3"), CellType::Markdown, QStringLiteral("d")}};

    QUndoStack stack;
    stack.push(new SetCellTypeCommand(&t, 2, CellType::Code, CellType::Markdown));
    QCOMPARE(t.cells[2].type, CellType::Markdown);
    QCOMPARE(t.lastSyncAnchor, 2);   // именно изменённая, не «видимая»

    // Отмена возвращает прежний тип и тоже якорится на той же ячейке.
    stack.undo();
    QCOMPARE(t.cells[2].type, CellType::Code);
    QCOMPARE(t.lastSyncAnchor, 2);
}

QTEST_MAIN(NotebookCommandsTest)
#include "notebookcommands_test.moc"