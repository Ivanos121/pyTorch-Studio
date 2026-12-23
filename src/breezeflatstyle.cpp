#include "breezeflatstyle.h"

using namespace Qt::Literals;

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

void BreezeFlatStyle::drawComplexControl(ComplexControl control,
                                         const QStyleOptionComplex *option,
                                         QPainter *painter,
                                         const QWidget *widget) const
{
    // 1. ПЕРЕХВАТЫВАЕМ QCOMBOBOX
    if (control == CC_ComboBox) {
        if (const QStyleOptionComboBox *cmbOpt = qstyleoption_cast<const QStyleOptionComboBox *>(option)) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);

            // Получаем область кнопки выпадающего списка (drop-down)
            QRect dropDownRect = proxy()->subControlRect(CC_ComboBox, cmbOpt, SC_ComboBoxArrow, widget);

            // Определяем цвет подложки стрелки (в цвет поля, либо серый при ховере)
            QColor btnColor = cmbOpt->palette.color(QPalette::Base);
            if (cmbOpt->state & QStyle::State_MouseOver && dropDownRect.contains(widget->mapFromGlobal(QCursor::pos()))) {
                // Если мышка наведена конкретно на стрелочку — делаем аккуратный плоский блик
                btnColor = (cmbOpt->state & QStyle::State_Enabled) ? QColor(224, 224, 224) : btnColor;
            }

            // Рисуем абсолютно плоский фон для кнопки
            painter->fillRect(dropDownRect, btnColor);

            // Вручную рисуем ровный плоский треугольник Breeze (Стрелка вниз)
            QPolygonF triangle;
            qreal cx = dropDownRect.center().x();
            qreal cy = dropDownRect.center().y();
            triangle << QPointF(cx - 4, cy - 2) << QPointF(cx + 4, cy - 2) << QPointF(cx, cy + 3);

            painter->setPen(Qt::NoPen);
            painter->setBrush(cmbOpt->palette.color(QPalette::Text)); // Цвет стрелки под цвет текста
            painter->drawPolygon(triangle);

            painter->restore();
            return; // Прерываем дефолтный Fusion рендеринг стрелки
        }
    }

    // 2. ПЕРЕХВАТЫВАЕМ QSPINBOX / QDOUBLESPINBOX
    if (control == CC_SpinBox) {
        if (const QStyleOptionSpinBox *spnOpt = qstyleoption_cast<const QStyleOptionSpinBox *>(option)) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);

            // Рисуем базовое текстовое поле ввода
            QProxyStyle::drawComplexControl(CC_SpinBox, spnOpt, painter, widget);

            QRect upRect = proxy()->subControlRect(CC_SpinBox, spnOpt, SC_SpinBoxUp, widget);
            QRect downRect = proxy()->subControlRect(CC_SpinBox, spnOpt, SC_SpinBoxDown, widget);
            QPoint mousePos = widget->mapFromGlobal(QCursor::pos());

            // Закрашиваем области кнопок плоским цветом поля, стирая градиенты Fusion
            painter->fillRect(upRect, spnOpt->palette.color(QPalette::Base));
            painter->fillRect(downRect, spnOpt->palette.color(QPalette::Base));

            // Подсветка кнопок при наведении мыши
            if (spnOpt->state & QStyle::State_MouseOver) {
                if (upRect.contains(mousePos)) painter->fillRect(upRect, QColor(224, 224, 224));
                if (downRect.contains(mousePos)) painter->fillRect(downRect, QColor(224, 224, 224));
            }

            painter->setPen(Qt::NoPen);
            painter->setBrush(spnOpt->palette.color(QPalette::Text));

            // Рисуем плоскую стрелочку ВВЕРХ▲
            QPolygonF upTriangle;
            qreal ux = upRect.center().x(); qreal uy = upRect.center().y();
            upTriangle << QPointF(ux - 3.5, uy + 2) << QPointF(ux + 3.5, uy + 2) << QPointF(ux, uy - 2.5);
            painter->drawPolygon(upTriangle);

            // Рисуем плоскую стрелочку ВНИЗ▼
            QPolygonF downTriangle;
            qreal dx = downRect.center().x(); qreal dy = downRect.center().y();
            downTriangle << QPointF(dx - 3.5, dy - 2) << QPointF(dx + 3.5, dy - 2) << QPointF(dx, dy + 2.5);
            painter->drawPolygon(downTriangle);

            painter->restore();
            return; // Прерываем дефолтный Fusion
        }
    }

    // Для остальных элементов вызываем базу
    QProxyStyle::drawComplexControl(control, option, painter, widget);
}
