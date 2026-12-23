#pragma once

#include <QScrollBar>
#include <QColor>
#include <QVector>
#include <QString>

struct ScrollMarker {
    int line = 0;           // Номер строки (0-based)
    QColor color;           // Цвет риски (красный, жёлтый, синий и т.д.)
    int priority = 0;       // Приоритет отрисовки (ошибки выше выделений)
    QString tooltip;        // Текст подсказки при наведении (опционально)
};

class OverviewScrollBar : public QScrollBar
{
    Q_OBJECT

public:
    explicit OverviewScrollBar(Qt::Orientation orientation = Qt::Vertical, QWidget *parent = nullptr);

    // Установка общего количества строк в документе (для точного расчёта позиций)
    void setTotalLines(int totalLines);

    // Обновление списка маркеров (ошибки, предупреждения, найденные слова)
    void setMarkers(const QVector<ScrollMarker> &markers);
    void clearMarkers();

    // Позиция текущего текстового курсора (рисуется тонкой линией)
    void setCursorLine(int line);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool event(QEvent *event) override;

private:
    int lineToY(int line) const;
    int yToScrollValue(int y) const;
    QRect sliderRect() const;
    void invalidateSliderRect();

    int m_totalLines = 1;
    int m_cursorLine = -1;
    QVector<ScrollMarker> m_markers;

    // Кэш положения ползунка: не пересчитываем на каждый paintEvent (важно для больших файлов)
    mutable QRect m_sliderRect;
    mutable bool m_sliderRectValid = false;
};
