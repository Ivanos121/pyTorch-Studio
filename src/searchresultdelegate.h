// searchresultdelegate.h
#ifndef SEARCHRESULTDELEGATE_H
#define SEARCHRESULTDELEGATE_H

// =========================================================================
// SearchResultDelegate — рисует строку результата поиска.
//
// Зачем делегат, а не готовый HTML в модели: подсветка вхождения зависит от
// темы (светлая/тёмная) и должна пересчитываться при смене палитры. В модели
// лежат чистые данные (строка кода + колонки совпадения), а раскраску здесь
// делает делегат — ровно так же, как уже сделано в gitlogdelegate.cpp.
//
// Формат строки, как в макете:
//   файл   → «kalman_filter.py»  + серый путь «firmware/tools» + счётчик «1»
//   строка → номер «6» + код, где вхождение подсвечено жёлтым
// =========================================================================

#include <QStyledItemDelegate>

class SearchResultDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit SearchResultDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;

    // Тёмная палитра (Breeze Dark). По умолчанию светлая — как макет.
    void setDarkTheme(bool dark);
    bool isDarkTheme() const { return m_dark; }

private:
    void paintFileRow(QPainter *painter, const QStyleOptionViewItem &option,
                      const QModelIndex &index) const;
    void paintMatchRow(QPainter *painter, const QStyleOptionViewItem &option,
                       const QModelIndex &index) const;

    bool m_dark = false;
};

#endif // SEARCHRESULTDELEGATE_H
