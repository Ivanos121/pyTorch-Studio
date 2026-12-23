#ifndef BREEZEFLATSTYLE_H
#define BREEZEFLATSTYLE_H

#include <QProxyStyle>
#include <QStyleOptionComboBox>
#include <QStyleOptionSpinBox>
#include <QPainter>
#include <QColor>
#include <QString>

class BreezeFlatStyle : public QProxyStyle {
    Q_OBJECT

public:
    explicit BreezeFlatStyle(QStyle *baseStyle = nullptr) : QProxyStyle(baseStyle) {}

    // Метод перехвата отрисовки сложных элементов управления (стрелок и кнопок)
    void drawComplexControl(ComplexControl control,
                            const QStyleOptionComplex *option,
                            QPainter *painter,
                            const QWidget *widget = nullptr) const override;
};

// =============================================================================
// Единая тема скроллбаров редактора.
// Вертикальный и горизонтальный скроллбары ВСЕХ панелей (левой и правой)
// обязаны выглядеть одинаково, поэтому стиль строится из одной структуры.
// =============================================================================
struct ScrollBarTheme {
    QColor track;         // фон трека
    QColor trackBorder;   // тонкая граница / разделитель
    QColor handle;        // цвет ползунка
    QColor handleHover;   // цвет ползунка при наведении
    QColor handlePressed; // цвет ползунка при удержании
    int thickness = 11;   // ЕДИНАЯ толщина (px) для vertical и horizontal
    int minLength = 28;   // минимальная длина ползунка

    static ScrollBarTheme light();
    static ScrollBarTheme dark();
};

// Возвращает QSS для QScrollBar:vertical И QScrollBar:horizontal.
// Обе ориентации описываются идентично: одна ширина, один фон, одно скругление,
// отключённые add-line/sub-line, чтобы Breeze не рисовал разные стрелки.
QString editorScrollBarStyleSheet(const ScrollBarTheme &theme);

#endif // BREEZEFLATSTYLE_H
