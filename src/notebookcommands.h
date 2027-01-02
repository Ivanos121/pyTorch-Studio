// notebookcommands.h
#ifndef NOTEBOOKCOMMANDS_H
#define NOTEBOOKCOMMANDS_H

// =========================================================================
// QUndoCommand-классы для структурных изменений блокнота.
//
// Требование ТЗ: единый QUndoStack для структурных изменений ячеек
// (вставка/удаление/перемещение/смена типа), а правки ТЕКСТА отдаются
// CodeEditor'у (у него собственный undo в QTextDocument). Поэтому в стек
// попадают только:
//   InsertCellCommand  — вставка заготовки новой ячейки;
//   RemoveCellCommand  — удаление ячейки (с сохранением текста/output для redo);
//   MoveCellCommand    — перестановка;
//   SetCellTypeCommand — изменение типа.
//
// Классы НЕ владеют виджетами: они работают с модели через интерфейс
// NotebookCommandTarget (реализует NotebookWidget). Так undo-логика
// тестируется без GUI: в тестах подставляется фейковый target.
// =========================================================================

#include <QUndoCommand>
#include <QString>
#include <QJsonArray>
#include <QJsonValue>

#include "notebookdocument.h"

// Интерфейс, которому NotebookWidget реализует необходимые операции.
// Все методы возвращают true при успехе (для корректного merge/unmerge).
class NotebookCommandTarget
{
public:
    virtual ~NotebookCommandTarget() = default;

    // Вставка ячейки с данным source/outputs в позицию index.
    // Возвращает фактический индекс вставки или -1.
    virtual int insertCellAt(int index, CellType type, const QString &source,
                             const QJsonArray &outputs) = 0;

    // Удаление ячейки по индексу (возвращает данные в out-параметрах).
    virtual bool removeCellAt(int index, CellType *type, QString *source,
                              QJsonArray *outputs) = 0;

    // Перемещение.
    virtual int moveCellFromTo(int from, int to) = 0;

    // Смена типа.
    virtual bool changeCellTypeAt(int index, CellType type) = 0;

    // Перестроение виджетов и SourceMap после модельной операции.
    virtual void rebuildAfterStructuralChange() = 0;
    // Синхронизация виджетов с моделью.
    // anchorIndex — ячейка, к которой после перестройки нужно сохранить
    // прокрутку (обычно та, которую пользователь изменил). -1 — взять
    // ячейку, видимую в центре вьюпорта.
    virtual void syncWidgetsToModel(int anchorIndex = -1) = 0;
    // Пометка документа «изменён».
    virtual void markModified() = 0;
    // Текущее число ячеек.
    virtual int cellCount() const = 0;
};

// ---------------------------------------------------------------------------
// Вставка
// ---------------------------------------------------------------------------
class InsertCellCommand : public QUndoCommand
{
public:
    InsertCellCommand(NotebookCommandTarget *target, int index, CellType type,
                      const QString &source = QString(),
                      const QJsonArray &outputs = QJsonArray(),
                      const QString &text = QString())
        : m_target(target)
        , m_index(index)
        , m_type(type)
        , m_source(source)
        , m_outputs(outputs)
    {
        setText(text.isEmpty()
                    ? QStringLiteral("Вставить ячейку %1").arg(index + 1)
                    : text);
    }

    void redo() override
    {
        const int at = m_target->insertCellAt(m_index, m_type, m_source, m_outputs);
        if (at >= 0)
            m_actualIndex = at;
        m_target->rebuildAfterStructuralChange();
        m_target->markModified();
    }

    void undo() override
    {
        CellType type = CellType::Code;
        QString source;
        QJsonArray outputs;
        m_target->removeCellAt(m_actualIndex, &type, &source, &outputs);
        m_target->rebuildAfterStructuralChange();
        m_target->markModified();
    }

private:
    NotebookCommandTarget *m_target = nullptr;
    int        m_index = 0;
    int        m_actualIndex = 0;
    CellType   m_type = CellType::Code;
    QString    m_source;
    QJsonArray m_outputs;
};

// ---------------------------------------------------------------------------
// Удаление
// ---------------------------------------------------------------------------
class RemoveCellCommand : public QUndoCommand
{
public:
    RemoveCellCommand(NotebookCommandTarget *target, int index)
        : m_target(target)
        , m_index(index)
    {
        setText(QStringLiteral("Удалить ячейку %1").arg(index + 1));
        // Данные захватываем СРАЗУ: к моменту первого redo() вызывающий
        // гарантирует, что ячейка на месте (стек только что push'ится).
    }

    void redo() override
    {
        // Данные захватываем именно здесь, до удаления: при первом redo
        // (вызывается push'ем) ячейка ещё в модели, при последующих — её
        // вернул undo. Так undo всегда восстанавливает актуальный текст,
        // даже если ячейку успели отредактировать между операциями.
        m_target->removeCellAt(m_index, &m_storedType, &m_storedSource, &m_storedOutputs);
        m_target->rebuildAfterStructuralChange();
        m_target->markModified();
    }

    void undo() override
    {
        m_target->insertCellAt(m_index, m_storedType, m_storedSource, m_storedOutputs);
        m_target->rebuildAfterStructuralChange();
        m_target->markModified();
    }

private:
    NotebookCommandTarget *m_target = nullptr;
    int        m_index = 0;
    CellType   m_storedType = CellType::Code;
    QString    m_storedSource;
    QJsonArray m_storedOutputs;
};

// ---------------------------------------------------------------------------
// Перемещение
// ---------------------------------------------------------------------------
class MoveCellCommand : public QUndoCommand
{
public:
    MoveCellCommand(NotebookCommandTarget *target, int from, int to)
        : m_target(target)
        , m_from(from)
        , m_to(to)
    {
        setText(QStringLiteral("Переместить ячейку %1 → %2").arg(from + 1).arg(to + 1));
    }

    void redo() override
    {
        m_target->moveCellFromTo(m_from, m_to);
        // Привязка к ПЕРЕМЕЩЁННОЙ ячейке: после перестройки она стоит на
        // новом месте, и вид должен приехать к ней, а не к соседке.
        m_target->syncWidgetsToModel(m_to);
        m_target->markModified();
    }

    void undo() override
    {
        m_target->moveCellFromTo(m_to, m_from);
        m_target->syncWidgetsToModel(m_from);
        m_target->markModified();
    }

private:
    NotebookCommandTarget *m_target = nullptr;
    int m_from = 0;
    int m_to = 0;
};

// ---------------------------------------------------------------------------
// Смена типа
// ---------------------------------------------------------------------------
class SetCellTypeCommand : public QUndoCommand
{
public:
    SetCellTypeCommand(NotebookCommandTarget *target, int index,
                       CellType oldType, CellType newType)
        : m_target(target)
        , m_index(index)
        , m_oldType(oldType)
        , m_newType(newType)
    {
        setText(QStringLiteral("Тип ячейки %1: %2 → %3")
                    .arg(index + 1)
                    .arg(cellTypeToString(oldType), cellTypeToString(newType)));
    }

    void redo() override
    {
        m_target->changeCellTypeAt(m_index, m_newType);
        // Привязка прокрутки — ИМЕННО изменённая ячейка, а не «что видно
        // в центре»: иначе вид уезжал на соседнюю карточку.
        m_target->syncWidgetsToModel(m_index);
        m_target->markModified();
    }

    void undo() override
    {
        m_target->changeCellTypeAt(m_index, m_oldType);
        m_target->syncWidgetsToModel(m_index);
        m_target->markModified();
    }

private:
    NotebookCommandTarget *m_target = nullptr;
    int      m_index = 0;
    CellType m_oldType = CellType::Code;
    CellType m_newType = CellType::Code;
};

#endif // NOTEBOOKCOMMANDS_H
