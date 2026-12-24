#include "breezeflatstyle.h"

#include <QApplication>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QStyleFactory>

using namespace Qt::Literals;

// =============================================================================
// BreezeFlatStyle
// =============================================================================
BreezeFlatStyle::BreezeFlatStyle(QStyle *baseStyle)
    : QProxyStyle(baseStyle)
{
    // Храним «настоящую» базу (Fusion/Breeze). QProxyStyle::baseStyle() после
    // повторной установки стиля может указывать на сам себя, поэтому держим
    // собственный указатель — он нужен, если стиль придётся восстанавливать.
    m_baseStyle = baseStyle;
}

// =============================================================================
// ЕДИНАЯ ТЕМА СКРОЛЛБАРОВ
// =============================================================================
ScrollBarTheme ScrollBarTheme::light()
{
    ScrollBarTheme t;
    t.track         = QColor(0xef, 0xf0, 0xf1); // Breeze Light: фон окна
    t.trackBorder   = QColor(0xcb, 0xcf, 0xd2);
    t.handle        = QColor(0xb9, 0xbd, 0xc1);
    t.handleHover   = QColor(0x9a, 0x9f, 0xa4);
    t.handlePressed = QColor(0x3d, 0xae, 0xe9); // синий акцент Breeze
    return t;
}

ScrollBarTheme ScrollBarTheme::dark()
{
    ScrollBarTheme t;
    t.track         = QColor(0x23, 0x26, 0x29); // Breeze Dark: фон окна
    t.trackBorder   = QColor(0x31, 0x36, 0x3b);
    t.handle        = QColor(0x4d, 0x50, 0x53);
    t.handleHover   = QColor(0x6b, 0x70, 0x76);
    t.handlePressed = QColor(0x3d, 0xae, 0xe9);
    return t;
}

QString editorScrollBarStyleSheet(const ScrollBarTheme &theme)
{
    const QString thickness = QString::number(theme.thickness);
    const QString minLen    = QString::number(theme.minLength);

    const QString track         = theme.track.name(QColor::HexRgb);
    const QString trackBorder   = theme.trackBorder.name(QColor::HexRgb);
    const QString handle        = theme.handle.name(QColor::HexRgb);
    const QString handleHover   = theme.handleHover.name(QColor::HexRgb);
    const QString handlePressed = theme.handlePressed.name(QColor::HexRgb);

    QString qss;

    // --- ВЕРТИКАЛЬНЫЙ ---
    qss += QStringLiteral(
               "QScrollBar:vertical {"
               "  background: %1;"
               "  width: %2px;"
               "  margin: 0px;"
               "  padding: 0px;"
               "  border: none;"
               "  border-left: 1px solid %3;"
               "}"
               "QScrollBar::handle:vertical {"
               "  background: %4;"
               "  min-height: %5px;"
               "  border-radius: 4px;"
               "  margin: 0px 1px 0px 1px;"
               "}"
               "QScrollBar::handle:vertical:hover {"
               "  background: %6;"
               "}"
               "QScrollBar::handle:vertical:pressed {"
               "  background: %7;"
               "}"
               "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
               "  height: 0px;"
               "  width: 0px;"
               "  background: none;"
               "  border: none;"
               "}"
               "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
               "  background: none;"
               "}")
        .arg(track, thickness, trackBorder, handle, minLen, handleHover, handlePressed);

    // --- ГОРИЗОНТАЛЬНЫЙ (строго те же параметры, что и у вертикального) ---
    qss += QStringLiteral(
               "QScrollBar:horizontal {"
               "  background: %1;"
               "  height: %2px;"
               "  margin: 0px;"
               "  padding: 0px;"
               "  border: none;"
               "  border-top: 1px solid %3;"
               "}"
               "QScrollBar::handle:horizontal {"
               "  background: %4;"
               "  min-width: %5px;"
               "  border-radius: 4px;"
               "  margin: 1px 0px 1px 0px;"
               "}"
               "QScrollBar::handle:horizontal:hover {"
               "  background: %6;"
               "}"
               "QScrollBar::handle:horizontal:pressed {"
               "  background: %7;"
               "}"
               "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {"
               "  height: 0px;"
               "  width: 0px;"
               "  background: none;"
               "  border: none;"
               "}"
               "QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {"
               "  background: none;"
               "}")
        .arg(track, thickness, trackBorder, handle, minLen, handleHover, handlePressed);

    return qss;
}

// Совместимая с QStyleSheetStyle специализация опции комбобокса.
// QStyleSheetStyle передаёт в drawComplexControl свой QStyleSheetStyleSelector:
// для плотной копии QStyleOptionComboBox поле type совпадает, а его расширенные
// поля читаются только у настоящего QStyleOptionComboBox. Поэтому копируем
// опцию в наш объект правильного типа и рисуем его, сохраняя state/subControls.
static QStyleOptionComboBox comboOption(const QStyleOptionComplex *option)
{
    // Копируем общую часть (rect, state, palette, styleObject, subControls...)
    // и помечаем копию правильным типом опции комбобокса.
    QStyleOptionComboBox combo;
    if (option) {
        combo.QStyleOptionComplex::operator=(*option);
    }
    combo.type = QStyleOptionComboBox::Type;
    return combo;
}

void BreezeFlatStyle::drawChevron(QPainter *painter,
                                  const QRect &rect,
                                  int direction,
                                  const QColor &color,
                                  bool enabled)
{
    if (!painter || rect.width() <= 0 || rect.height() <= 0) return;

    // Дискретная геометрия (по целым пикселям), чтобы стрелка не мылилась
    // и была одинаковой во всех панелях и при любом масштабе шрифта.
    const int arm = 4;            // половина длины "крыла" шеврона
    const QPointF c = QPointF(rect.center()) + QPointF(0.5, 0.5);

    QPainterPath path;
    switch (direction) {
    case 1: // вверх
        path.moveTo(c.x() - arm, c.y() + 2);
        path.lineTo(c.x(),      c.y() - 2);
        path.lineTo(c.x() + arm, c.y() + 2);
        break;
    case 2: // влево
        path.moveTo(c.x() + 2, c.y() - arm);
        path.lineTo(c.x() - 2, c.y());
        path.lineTo(c.x() + 2, c.y() + arm);
        break;
    case 3: // вправо
        path.moveTo(c.x() - 2, c.y() - arm);
        path.lineTo(c.x() + 2, c.y());
        path.lineTo(c.x() - 2, c.y() + arm);
        break;
    case 0: // вниз
    default:
        path.moveTo(c.x() - arm, c.y() - 2);
        path.lineTo(c.x(),      c.y() + 2);
        path.lineTo(c.x() + arm, c.y() - 2);
        break;
    }

    QPen pen(enabled ? color : QColor(color.red(), color.green(), color.blue(), 110));
    pen.setWidthF(1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);

    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(path);
}

void BreezeFlatStyle::drawPrimitive(PrimitiveElement element,
                                    const QStyleOption *option,
                                    QPainter *painter,
                                    const QWidget *widget) const
{
    // QSS не умеет описывать ::down-arrow/::up-arrow без картинки, поэтому
    // в некоторых темах область стрелки заливается чёрным. Гасим это: любой
    // "пустой" субэлемент стрелки рисуем просто фоном поля.
    // ВАЖНО: некоторые значения PrimitiveElement совпадают по номеру, поэтому
    // ограничиваем перехват виджетами со стрелками (комбобокс/спинбокс).
    const bool arrowWidget = widget && (qobject_cast<const QComboBox *>(widget) ||
                                        qobject_cast<const QSpinBox *>(widget) ||
                                        qobject_cast<const QDoubleSpinBox *>(widget));
    if (arrowWidget &&
        (element == PE_IndicatorArrowDown || element == PE_IndicatorArrowUp ||
         element == PE_IndicatorArrowLeft || element == PE_IndicatorArrowRight)) {
        if (option && painter) {
            painter->save();
            painter->fillRect(option->rect, option->palette.color(QPalette::Base));
            painter->restore();
        }
        return;
    }

    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void BreezeFlatStyle::drawComplexControl(ComplexControl control,
                                         const QStyleOptionComplex *option,
                                         QPainter *painter,
                                         const QWidget *widget) const
{
    // 1. ПЕРЕХВАТЫВАЕМ QCOMBOBOX
    // QStyleSheetStyle передаёт свою производную опцию, поэтому
    // qstyleoption_cast<QStyleOptionComboBox*> может не сработать — работаем
    // через нормализованную копию нужного типа.
    if (control == CC_ComboBox && option) {
        const QStyleOptionComboBox cmbOpt = comboOption(option);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);

        // Область кнопки выпадающего списка (drop-down)
        const QRect dropDownRect = proxy()->subControlRect(CC_ComboBox, &cmbOpt, SC_ComboBoxArrow, widget);

        const bool enabled = (cmbOpt.state & QStyle::State_Enabled) != 0;
        const bool hovered = (cmbOpt.state & QStyle::State_MouseOver) &&
                             widget && dropDownRect.contains(widget->mapFromGlobal(QCursor::pos()));

        // Фон области стрелки совпадает с фоном самого поля. У большинства тем
        // это QPalette::Base, но если палитра виджета осталась «светлой» от
        // Breeze, а QSS покрасил поле темнее — берём более тёмный из двух,
        // чтобы под шевроном не было светлого квадрата.
        QColor btnColor = cmbOpt.palette.color(QPalette::Base);
        if (widget) {
            const QPalette pal = widget->palette();
            const QColor windowColor = pal.color(QPalette::Window);
            if (windowColor.lightness() < btnColor.lightness()) btnColor = windowColor;
        }
        if (enabled && hovered) btnColor = btnColor.darker(108);

        // Полностью перекрываем область стрелки — никаких чёрных
        // прямоугольников от базового стиля/темы не остаётся.
        painter->fillRect(dropDownRect, btnColor);

        // Плоский шеврон «вниз» цветом текста (вместо залитого треугольника)
        drawChevron(painter, dropDownRect, 0, cmbOpt.palette.color(QPalette::Text), enabled);

        painter->restore();
        return; // Прерываем дефолтный Fusion/QSS рендеринг стрелки
    }

    // 2. ПЕРЕХВАТЫВАЕМ QSPINBOX / QDOUBLESPINBOX
    if (control == CC_SpinBox) {
        if (const QStyleOptionSpinBox *spnOpt = qstyleoption_cast<const QStyleOptionSpinBox *>(option)) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);

            // Рисуем базовое текстовое поле ввода
            QProxyStyle::drawComplexControl(CC_SpinBox, spnOpt, painter, widget);

            const QRect upRect = proxy()->subControlRect(CC_SpinBox, spnOpt, SC_SpinBoxUp, widget);
            const QRect downRect = proxy()->subControlRect(CC_SpinBox, spnOpt, SC_SpinBoxDown, widget);
            const QPoint mousePos = widget ? widget->mapFromGlobal(QCursor::pos()) : QPoint(-1, -1);

            const bool enabled = (spnOpt->state & QStyle::State_Enabled) != 0;
            const bool hovered = (spnOpt->state & QStyle::State_MouseOver) != 0;

            // Закрашиваем области кнопок плоским цветом поля, стирая градиенты Fusion
            const QColor baseColor = spnOpt->palette.color(QPalette::Base);
            painter->fillRect(upRect, baseColor);
            painter->fillRect(downRect, baseColor);

            // Подсветка кнопок при наведении мыши
            if (hovered && enabled) {
                if (upRect.contains(mousePos)) painter->fillRect(upRect, baseColor.darker(108));
                if (downRect.contains(mousePos)) painter->fillRect(downRect, baseColor.darker(108));
            }

            // Плоские шевроны ▲ и ▼ вместо залитых треугольников
            const QColor arrowColor = spnOpt->palette.color(QPalette::Text);
            if (spnOpt->buttonSymbols != QAbstractSpinBox::NoButtons) {
                drawChevron(painter, upRect, 1, arrowColor, enabled);
                drawChevron(painter, downRect, 0, arrowColor, enabled);
            }

            painter->restore();
            return; // Прерываем дефолтный Fusion
        }
    }

    // Для остальных элементов вызываем базу
    QProxyStyle::drawComplexControl(control, option, painter, widget);
}

// =============================================================================
// Установка плоского стиля поверх заданного базового (Fusion/Breeze).
// =============================================================================
void applyBreezeFlatStyle(QWidget *widget)
{
    if (!widget) return;

    if (auto *existing = qobject_cast<BreezeFlatStyle*>(
            widget->property("breezeFlatStyle").value<QObject*>())) {
        // Стиль уже создан — просто возвращаем его на место, если глобальный
        // setStyleSheet() подменил его на QStyleSheetStyle.
        if (widget->style() != existing) widget->setStyle(existing);
        return;
    }

    // Собственный базовый стиль (Fusion/Breeze), а не текущий стиль виджета.
    // Если базой окажется QStyleSheetStyle, он обернёт наш прокси обратно в
    // _q_stylesheet и перерисует стрелку своим чёрным прямоугольником.
    QStyle *base = qApp->style();
    if (!base || base->metaObject()->className() == QLatin1String("QStyleSheetStyle")) {
        base = QStyleFactory::create(QStringLiteral("Fusion"));
    }

    auto *flat = new BreezeFlatStyle(base);
    // Не делаем стиль дочерним объектом виджета: QStyle не является QObject-иерархией
    // для владения, а уничтожение прокси вместе с виджетом приводит к падению
    // в ~QApplication. Qt удаляет стиль, установленный через setStyle().
    widget->setProperty("breezeFlatStyle", QVariant::fromValue(static_cast<QObject*>(flat)));
    widget->setStyle(flat);
}
