// searchresultmodel.h
#ifndef SEARCHRESULTMODEL_H
#define SEARCHRESULTMODEL_H

// =========================================================================
// SearchResultModel — дерево результатов «файл → совпадения».
//
// Два уровня, как в VS Code: корень — файл (относительный путь + счётчик),
// листья — совпадения (номер строки + строка кода с подсветкой вхождения).
//
// Модель хранит ТОЛЬКО данные. Подсветка вхождения не хранится готовым HTML:
// строка кода и колонки совпадений живут рядом, а HTML собирается в делегате
// (searchresultdelegate.cpp). Иначе при смене темы пришлось бы пересобирать
// всю модель.
//
// Добавление результатов пачками (addResults) — специально для воркера:
// дерево наполняется по мере обхода, а не в конце.
// =========================================================================

#include <QAbstractItemModel>
#include <QVector>

#include "projectsearch.h"

class SearchResultModel : public QAbstractItemModel
{
    Q_OBJECT
public:
    enum Role {
        PathRole = Qt::UserRole + 1, // абсолютный путь файла (у файла и у строки)
        LineRole,                    // номер строки, 1-based (у строки)
        Line0Role,                   // номер строки, 0-based (для перехода)
        StartColRole,
        EndColRole,
        PreviewRole,                 // строка кода целиком
        CellIdRole,                  // id ячейки .ipynb (пусто для .py/.c)
        IsFileRole,
        MatchesCountRole,
        TruncatedRole
    };

    explicit SearchResultModel(QObject *parent = nullptr);

    // --- Наполнение -------------------------------------------------------
    void clear();
    // Добавить пачку результатов воркера. Уже известный файл дополняется.
    void addResults(const QVector<ProjectSearch::FileResult> &results);
    // Запомнить сводку прогона (для строки «N совпадений · M файлов»).
    void setStats(const ProjectSearch::Stats &stats);
    ProjectSearch::Stats stats() const { return m_stats; }

    // Свернуть/развернуть файл. Свёрнутый по умолчанию не сворачивается
    // автоматически: пользователь сам решает, что ему мешает.
    void setFileExpanded(const QModelIndex &fileIndex, bool expanded);

    // --- QAbstractItemModel ----------------------------------------------
    QModelIndex index(int row, int column,
                      const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    // Индекс файла по абсолютному пути (для «перейти к следующему совпадению»).
    QModelIndex indexForPath(const QString &path) const;

    // Плоский список всех совпадений в порядке отображения — для F3/Shift+F3.
    QVector<QModelIndex> allMatchIndexes() const;

private:
    struct Node;

    Node *nodeFromIndex(const QModelIndex &index) const;

    Node *m_root = nullptr;
    ProjectSearch::Stats m_stats;
};

#endif // SEARCHRESULTMODEL_H
