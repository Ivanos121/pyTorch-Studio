#include "erroroverlaywidget.h"
#include "codeeditor.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QPainter>
#include <QStyle>
#include <QStyleOption>
#include <algorithm>

namespace {
constexpr int kIconSize    = 13;
constexpr int kArrowSize   = 15;
constexpr int kBarHeight   = 22;
constexpr int kMarginLeft  = 6;
constexpr int kMarginRight = 4;
constexpr int kSpacing     = 5;

const QColor kErrorColor(0xef, 0x44, 0x44);
const QColor kWarnColor (0xf5, 0x9e, 0x0b);
} // namespace

ErrorOverlayWidget::ErrorOverlayWidget(QWidget *parentEditor)
    : QWidget(parentEditor)
{
    buildLayout();
    applyStyles();
    updateVisuals();
}

void ErrorOverlayWidget::buildLayout()
{
    this->setObjectName("errorOverlayWidget");
    this->setAttribute(Qt::WA_StyledBackground, true);
    this->setCursor(Qt::ArrowCursor);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(kMarginLeft, 0, kMarginRight, 0);
    layout->setSpacing(kSpacing);
    layout->setSizeConstraint(QLayout::SetFixedSize);

    m_errorIcon  = new QLabel(this);
    m_errorCount = new QLabel(this);
    m_warnIcon   = new QLabel(this);
    m_warnCount  = new QLabel(this);
    m_separator  = new QLabel(this);
    m_btnPrev    = new QToolButton(this);
    m_btnNext    = new QToolButton(this);

    m_errorIcon->setObjectName("overlayErrorIcon");
    m_errorCount->setObjectName("overlayErrorCount");
    m_warnIcon->setObjectName("overlayWarnIcon");
    m_warnCount->setObjectName("overlayWarnCount");
    m_separator->setObjectName("overlaySeparator");
    m_btnPrev->setObjectName("overlayArrowPrev");
    m_btnNext->setObjectName("overlayArrowNext");

    m_errorIcon->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxCritical)
                               .pixmap(kIconSize, kIconSize));
    m_warnIcon->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxWarning)
                              .pixmap(kIconSize, kIconSize));

    for (QLabel *lbl : {m_errorIcon, m_warnIcon}) {
        lbl->setFixedSize(kIconSize, kIconSize);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setFixedWidth(kIconSize);
    }

    for (QLabel *lbl : {m_errorCount, m_warnCount}) {
        lbl->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        lbl->setMinimumWidth(10);
        lbl->setFixedHeight(kBarHeight);
        lbl->setFocusPolicy(Qt::NoFocus);
    }

    for (QLabel *lbl : {m_errorIcon, m_warnIcon, m_separator}) {
        lbl->setFocusPolicy(Qt::NoFocus);
    }

    m_separator->setFixedSize(1, 12);

    // Стрелки всегда видимы и занимают своё место — блок не "прыгает" при наведении
    for (QToolButton *btn : {m_btnPrev, m_btnNext}) {
        btn->setAutoRaise(false);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        btn->setFixedSize(kArrowSize + 8, kBarHeight - 4);
        btn->setCheckable(true);   // визуальный отклик на щелчок
        btn->setAutoExclusive(false);
    }
    m_btnPrev->setToolTip(tr("Предыдущая проблема"));
    m_btnNext->setToolTip(tr("Следующая проблема"));

    layout->addWidget(m_errorIcon);
    layout->addWidget(m_errorCount);
    layout->addWidget(m_warnIcon);
    layout->addWidget(m_warnCount);
    layout->addWidget(m_separator);
    layout->addWidget(m_btnPrev);
    layout->addWidget(m_btnNext);

    this->setFixedHeight(kBarHeight);

    connect(m_btnNext, &QToolButton::clicked, this, [this]() {
        m_cardRequested = true;
        navigateNext();
    });
    connect(m_btnPrev, &QToolButton::clicked, this, [this]() {
        m_cardRequested = true;
        navigatePrev();
    });
}

void ErrorOverlayWidget::applyStyles()
{
    const QPalette pal = this->palette();
    const bool darkTheme = pal.color(QPalette::Window).lightness() < 128;

    const QString bg      = darkTheme ? "rgba(42, 46, 50, 0.96)"  : "rgba(252, 252, 252, 0.97)";
    const QString bgHover = darkTheme ? "rgba(58, 64, 70, 0.98)"  : "rgba(240, 242, 245, 0.98)";
    const QString border  = darkTheme ? "#4b5157"                 : "#c8c9cb";
    const QString text    = darkTheme ? "#eff0f1"                 : "#232629";
    const QString muted   = darkTheme ? "#7f878e"                 : "#9aa0a6";
    const QString accent  = darkTheme ? "rgba(61, 174, 233, 0.30)" : "rgba(61, 174, 233, 0.22)";
    const QString accentP = darkTheme ? "rgba(61, 174, 233, 0.55)" : "rgba(61, 174, 233, 0.45)";

    this->setStyleSheet(QString(
        "QWidget#errorOverlayWidget {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: 4px;"
        "}"
        "QWidget#errorOverlayWidget:hover {"
        "  background-color: %3;"
        "}"
        "QLabel { background: transparent; border: none; }"
        "QLabel#overlayErrorCount {"
        "  color: %4;"
        "  font-size: 11px;"
        "  font-weight: 600;"
        "}"
        "QLabel#overlayWarnCount {"
        "  color: %4;"
        "  font-size: 11px;"
        "  font-weight: 600;"
        "}"
        "QLabel#overlaySeparator {"
        "  background-color: %5;"
        "}"
        "QToolButton {"
        "  background: transparent;"
        "  border: 1px solid transparent;"
        "  border-radius: 3px;"
        "}"
        "QToolButton:hover {"
        "  background-color: %6;"
        "  border-color: #3daee9;"
        "}"
        "QToolButton:pressed, QToolButton:checked {"
        "  background-color: %7;"
        "  border-color: #3daee9;"
        "}"
    ).arg(bg, border, bgHover, text, muted, accent, accentP));

    // Стрелки рисуем сами (без иконочного ресурса темы), цвет зависит от темы
    const QColor arrowColor = darkTheme ? QColor(0xdf, 0xe2, 0xe5) : QColor(0x49, 0x4c, 0x4e);

    auto makeArrow = [this, arrowColor](QToolButton *btn, bool up) {
        QPixmap pm(kArrowSize, kArrowSize);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(arrowColor);

        const qreal w = kArrowSize;
        const qreal h = kArrowSize;
        QPolygonF tri;
        if (up) {
            tri << QPointF(w * 0.18, h * 0.66)
                << QPointF(w * 0.82, h * 0.66)
                << QPointF(w * 0.50, h * 0.30);
        } else {
            tri << QPointF(w * 0.18, h * 0.34)
                << QPointF(w * 0.82, h * 0.34)
                << QPointF(w * 0.50, h * 0.70);
        }
        p.drawPolygon(tri);
        p.end();
        btn->setIcon(QIcon(pm));
        btn->setIconSize(QSize(kArrowSize, kArrowSize));
    };

    makeArrow(m_btnPrev, true);
    makeArrow(m_btnNext, false);
}

void ErrorOverlayWidget::updateData(const std::vector<DiagnosticIssue> &issues)
{
    // Запоминаем текущую проблему, чтобы навигация не сбивалась при обновлении
    DiagnosticIssue previous;
    const bool hadCurrent = (m_currentIndex >= 0
                             && m_currentIndex < static_cast<int>(m_issues.size()));
    if (hadCurrent) {
        previous = m_issues[m_currentIndex];
    }

    m_issues = issues;

    if (m_issues.empty()) {
        m_currentIndex = -1;
        m_order.clear();
        this->hide();
        updateVisuals();
        emit geometryDirty();
        return;
    }

    rebuildOrder();

    // Восстанавливаем позицию по содержимому проблемы
    m_currentIndex = -1;
    if (hadCurrent) {
        for (int i = 0; i < static_cast<int>(m_issues.size()); ++i) {
            const DiagnosticIssue &candidate = m_issues[i];
            if (candidate.line == previous.line
                && candidate.column == previous.column
                && candidate.message == previous.message) {
                m_currentIndex = i;
                break;
            }
        }
    }
    if (m_currentIndex < 0) {
        m_currentIndex = m_order.isEmpty() ? 0 : m_order.first();
    }

    this->show();
    updateVisuals();
    emit geometryDirty();
}

void ErrorOverlayWidget::rebuildOrder()
{
    m_order.clear();
    m_order.reserve(static_cast<int>(m_issues.size()));
    for (int i = 0; i < static_cast<int>(m_issues.size()); ++i) {
        m_order.append(i);
    }
    std::stable_sort(m_order.begin(), m_order.end(), [this](int a, int b) {
        const DiagnosticIssue &lhs = m_issues[a];
        const DiagnosticIssue &rhs = m_issues[b];
        if (lhs.line != rhs.line) return lhs.line < rhs.line;
        if (lhs.column != rhs.column) return lhs.column < rhs.column;
        return lhs.severity < rhs.severity;
    });
}

int ErrorOverlayWidget::orderPositionOf(int issueIndex) const
{
    for (int pos = 0; pos < m_order.size(); ++pos) {
        if (m_order[pos] == issueIndex) return pos;
    }
    return -1;
}

void ErrorOverlayWidget::updateVisuals()
{
    int errors = 0;
    int warnings = 0;
    for (const auto &issue : m_issues) {
        if (issue.isError) errors++;
        else warnings++;
    }

    m_errorCount->setText(QString::number(errors));
    m_warnCount->setText(QString::number(warnings));

    // Ноль показываем приглушённым, но место не ужимаем
    m_errorIcon->setEnabled(errors > 0);
    m_errorCount->setStyleSheet(errors > 0 ? QString()
                                          : QStringLiteral("color: rgba(128,128,128,0.65);"));
    m_warnIcon->setEnabled(warnings > 0);
    m_warnCount->setStyleSheet(warnings > 0 ? QString()
                                           : QStringLiteral("color: rgba(128,128,128,0.65);"));

    const bool hasIssues = !m_issues.empty();
    m_btnPrev->setEnabled(hasIssues);
    m_btnNext->setEnabled(hasIssues);

    QString tip;
    if (!hasIssues) {
        tip = tr("Ошибок и предупреждений нет");
    } else {
        int currentPos = orderPositionOf(m_currentIndex);
        if (currentPos < 0) currentPos = 0;
        tip = tr("Ошибок: %1, предупреждений: %2\nТекущая проблема %3 из %4\n"
                 "Стрелки — переход между проблемами, клик по плашке — описание и исправление")
                  .arg(errors).arg(warnings)
                  .arg(currentPos + 1).arg(m_order.size());
    }
    this->setToolTip(tip);

    // Пересчёт геометрии без изменения позиции — её держит CodeEditor::updateOverlayPosition
    this->adjustSize();
    this->update();
}

void ErrorOverlayWidget::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    this->update();
}

void ErrorOverlayWidget::leaveEvent(QEvent *event)
{
    m_btnPrev->setChecked(false);
    m_btnNext->setChecked(false);
    QWidget::leaveEvent(event);
    this->update();
}

void ErrorOverlayWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !m_issues.empty()) {
        // Клик по самой плашке (не по стрелкам) — показать карточку текущей проблемы
        showCardForCurrent();
    }
    QWidget::mouseReleaseEvent(event);
}

void ErrorOverlayWidget::step(int delta)
{
    if (m_issues.empty() || m_order.isEmpty()) return;

    int pos = orderPositionOf(m_currentIndex);
    if (pos < 0) pos = 0;

    const int count = m_order.size();
    pos = ((pos + delta) % count + count) % count;
    m_currentIndex = m_order[pos];

    emitCurrent();
}

void ErrorOverlayWidget::navigateNext()
{
    step(+1);
}

void ErrorOverlayWidget::navigatePrev()
{
    step(-1);
}

void ErrorOverlayWidget::emitCurrent()
{
    if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_issues.size())) return;

    const DiagnosticIssue issue = m_issues[m_currentIndex];
    updateVisuals();
    emit jumpToRequested(issue.line, issue.column);

    if (m_cardRequested) {
        emit diagnosticActivated(issue);
    }
}

void ErrorOverlayWidget::showCardForCurrent()
{
    if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_issues.size())) return;

    m_cardRequested = true;
    emit jumpToRequested(m_issues[m_currentIndex].line, m_issues[m_currentIndex].column);
    emit diagnosticActivated(m_issues[m_currentIndex]);
}

void ErrorOverlayWidget::refreshCard()
{
    if (!m_cardRequested) return;
    showCardForCurrent();
}

void ErrorOverlayWidget::closeCard()
{
    m_cardRequested = false;
}
