#include "overviewscrollbar.h"
#include "breezeflatstyle.h"

#include <QPainter>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QStyleOptionSlider>
#include <QToolTip>
#include <algorithm>

OverviewScrollBar::OverviewScrollBar(Qt::Orientation orientation, QWidget *parent)
    : QScrollBar(orientation, parent)
{
    // Толщина строго как у горизонтального скроллбара редактора (единая тема).
    if (orientation == Qt::Vertical) {
        setFixedWidth(ScrollBarTheme::light().thickness + 1); // +1px на левую границу из QSS
    }
    setMouseTracking(true);
}

void OverviewScrollBar::setTotalLines(int totalLines)
{
    m_totalLines = qMax(1, totalLines);
    invalidateSliderRect();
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
    if (m_sliderRectValid) {
        return m_sliderRect;
    }
    QStyleOptionSlider opt;
    initStyleOption(&opt);
    m_sliderRect = style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarSlider, this);
    m_sliderRectValid = true;
    return m_sliderRect;
}

void OverviewScrollBar::invalidateSliderRect()
{
    m_sliderRectValid = false;
}

void OverviewScrollBar::resizeEvent(QResizeEvent *event)
{
    QScrollBar::resizeEvent(event);
    // Геометрия изменилась — сбрасываем кэш позиции ползунка
    invalidateSliderRect();
}

void OverviewScrollBar::paintEvent(QPaintEvent *event)
{
    // 1. Трек и ползунок рисует штатный QStyle (Breeze) — ровно так же,
    //    как у горизонтального скроллбара редактора.
    QScrollBar::paintEvent(event);

    // 2. Поверх нативной отрисовки — только маркеры и линия курсора.
    if (m_markers.isEmpty() && m_cursorLine < 0) {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setClipRect(rect());

    // Маркеры (ошибки, предупреждения, результаты поиска, выделения)
    const int markerX = 2;
    const int markerW = qMax(1, width() - 4);
    const int markerH = 3;

    for (const ScrollMarker &marker : std::as_const(m_markers)) {
        const int y = lineToY(marker.line);
        painter.fillRect(markerX, y - markerH / 2, markerW, markerH, marker.color);
    }

    // Линия позиции текстового курсора
    if (m_cursorLine >= 0) {
        const int cy = lineToY(m_cursorLine);
        painter.fillRect(1, cy, qMax(1, width() - 2), 1, QColor(80, 90, 105, 180));
    }
}

void OverviewScrollBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && maximum() > minimum()) {
        const QRect sRect = sliderRect();
        // Если клик был вне ползунка — мгновенно перемещаем ползунок в точку клика
        if (!sRect.contains(event->pos())) {
            setValue(yToScrollValue(event->pos().y()));
            update();
            event->accept();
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

void OverviewScrollBar::mouseReleaseEvent(QMouseEvent *event)
{
    QScrollBar::mouseReleaseEvent(event);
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
