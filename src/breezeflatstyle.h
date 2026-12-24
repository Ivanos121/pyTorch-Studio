#ifndef BREEZEFLATSTYLE_H
#define BREEZEFLATSTYLE_H

#include <QProxyStyle>
#include <QStyleOptionComboBox>
#include <QStyleOptionSpinBox>
#include <QPainter>
#include <QPainterPath>
#include <QColor>
#include <QString>
#include <QWidget>

// QStyle наследует QObject, поэтому указатели на стиль спокойно хранятся
// в QVariant (QMetaType::QObjectStar) без Q_DECLARE_METATYPE.

class BreezeFlatStyle : public QProxyStyle {
    Q_OBJECT

public:
    explicit BreezeFlatStyle(QStyle *baseStyle = nullptr);

    // Метод перехвата отрисовки сложных элементов управления (стрелок и кнопок)
    void drawComplexControl(ComplexControl control,
                            const QStyleOptionComplex *option,
                            QPainter *painter,
                            const QWidget *widget = nullptr) const override;

    // Заливка области "пустой" стрелки под цвет Base, чтобы вместо чёрного
    // прямоугольника оставался чистый фон кнопки (нужно для тем, где
    // QSS закрашивает SC_ComboBoxArrow / SC_SpinBoxUp|Down чёрным).
    void drawPrimitive(PrimitiveElement element,
                       const QStyleOption *option,
                       QPainter *painter,
                       const QWidget *widget = nullptr) const override;

    // Базовый стиль (Fusion/Breeze), поверх которого рисуются плоские стрелки.
    QStyle *baseStylePtr() const { return m_baseStyle; }

private:
    QStyle *m_baseStyle = nullptr;
    // Единая стрелка-шеврон для комбобоксов и спинбоксов.
    // direction: 0 — вниз, 1 — вверх, 2 — влево, 3 — вправо.
    static void drawChevron(QPainter *painter,
                            const QRect &rect,
                            int direction,
                            const QColor &color,
                            bool enabled);
};

// Единая точка установки плоского стиля для комбобоксов/спинбоксов.
// Стиль запоминается в динамических свойствах самого виджета, чтобы его
// можно было восстановить, если глобальный setStyleSheet() заменит его на
// QStyleSheetStyle (иначе вместо стрелки рисуется чёрный прямоугольник).
void applyBreezeFlatStyle(QWidget *widget);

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
