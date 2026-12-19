#include "overviewscrollbar.h"

#include <QPainter>
#include <QMouseEvent>
#include <QStyleOptionSlider>
#include <QToolTip>
#include <algorithm>

OverviewScrollBar::OverviewScrollBar(Qt::Orientation orientation, QWidget *parent)
    : QScrollBar(orientation, parent)
{
    // Фиксированная комфортная ширина в стиле современных IDE
    if (orientation == Qt::Vertical) {
        setFixedWidth(14);
    }
    setMouseTracking(true);
}

void OverviewScrollBar::setTotalLines(int totalLines)
{
    m_totalLines = qMax(1, totalLines);
    update();
}

void OverviewScrollBar::setMarkers(const QVector<ScrollMarker> &markers)
{
    m_markers = markers;
    // Сортируем по приоритету, чтобы критичные маркеры (ошибки) рисовались поверх остальных
    std::sort(m_markers.begin(), m_markers.end(), [](const ScrollMarker &a, const ScrollMarker &b) {
        return a.priority < b.priority;
    });
    update();
}

void OverviewScrollBar::clearMarkers()
{
    m_markers.clear();
    update();
}

void OverviewScrollBar::setCursorLine(int line)
{
    if (m_cursorLine != line) {
        m_cursorLine = line;
        update();
    }
}

int OverviewScrollBar::lineToY(int line) const
{
    if (m_totalLines <= 1) {
        return 0;
    }
    const double ratio = static_cast<double>(qBound(0, line, m_totalLines - 1)) / (m_totalLines - 1);
    // Оставляем отступы сверху и снизу по 2 пикселя
    const int usableHeight = qMax(1, height() - 4);
    return 2 + static_cast<int>(ratio * usableHeight);
}

int OverviewScrollBar::yToScrollValue(int y) const
{
    const QRect sRect = sliderRect();
    const int usableHeight = qMax(1, height() - sRect.height());
    // Центрируем ползунок относительно точки клика
    const int targetTop = qBound(0, y - sRect.height() / 2, usableHeight);
    const double ratio = static_cast<double>(targetTop) / usableHeight;
    return minimum() + static_cast<int>(ratio * (maximum() - minimum()));
}

QRect OverviewScrollBar::sliderRect() const
{
    QStyleOptionSlider opt;
    initStyleOption(&opt);
    return style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarSlider, this);
}

void OverviewScrollBar::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);

    // 1. Фон трека скроллбара (светлая тема, гармонирующая с вашим редактором)
    painter.fillRect(rect(), QColor(246, 248, 250));
    painter.setPen(QColor(225, 228, 232));
    painter.drawLine(0, 0, 0, height()); // Тонкая левая граница

    // 2. Отрисовка маркеров (ошибки, предупреждения, выделенные слова)
    const int markerX = 2;
    const int markerW = width() - 4;
    const int markerH = 3;

    for (const ScrollMarker &marker : m_markers) {
        const int y = lineToY(marker.line);
        painter.fillRect(markerX, y - markerH / 2, markerW, markerH, marker.color);
    }

    // 3. Отрисовка линии текущей позиции текстового курсора
    if (m_cursorLine >= 0) {
        const int cy = lineToY(m_cursorLine);
        painter.fillRect(1, cy, width() - 2, 1, QColor(80, 90, 105, 180));
    }

    // 4. Полупрозрачный ползунок видимой области поверх маркеров
    if (maximum() > minimum()) {
        QRect sRect = sliderRect();
        // Делаем минимальную высоту ползунка удобной для захвата мышью
        if (sRect.height() < 20) {
            sRect.setHeight(20);
            if (sRect.bottom() > height()) {
                sRect.moveBottom(height());
            }
        }
        sRect.adjust(1, 0, -1, 0);

        // Полупрозрачная заливка позволяет видеть цветные маркеры сквозь ползунок
        painter.fillRect(sRect, QColor(110, 120, 135, 65));
        painter.setPen(QColor(110, 120, 135, 110));
        painter.drawRect(sRect.adjusted(0, 0, -1, -1));
    }
}

void OverviewScrollBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && maximum() > minimum()) {
        const QRect sRect = sliderRect();
        // Если клик был вне ползунка — мгновенно перемещаем ползунок в точку клика
        if (!sRect.contains(event->pos())) {
            setValue(yToScrollValue(event->pos().y()));
            // Передаём событие дальше, чтобы сразу можно было тянуть ползунок, не отпуская кнопку
            QMouseEvent syntheticEvent(
                QEvent::MouseButtonPress,
                sliderRect().center(),
                event->globalPosition(),
                Qt::LeftButton,
                Qt::LeftButton,
                event->modifiers()
                );
            QScrollBar::mousePressEvent(&syntheticEvent);
            return;
        }
    }
    QScrollBar::mousePressEvent(event);
}

void OverviewScrollBar::mouseMoveEvent(QMouseEvent *event)
{
    QScrollBar::mouseMoveEvent(event);
    update();
}

bool OverviewScrollBar::event(QEvent *event)
{
    // Показ подсказки (tooltip) при наведении на маркер
    if (event->type() == QEvent::ToolTip) {
        auto *helpEvent = static_cast<QHelpEvent *>(event);
        const int mouseY = helpEvent->pos().y();

        for (auto it = m_markers.crbegin(); it != m_markers.crend(); ++it) {
            if (!it->tooltip.isEmpty() && qAbs(lineToY(it->line) - mouseY) <= 3) {
                QToolTip::showText(helpEvent->globalPos(),
                                   QString("Стр. %1: %2").arg(it->line + 1).arg(it->tooltip),
                                   this);
                return true;
            }
        }
        QToolTip::hideText();
        event->ignore();
        return true;
    }
    return QScrollBar::event(event);
}
