#include "diagnosticcardwidget.h"
#include "codeeditor.h"

#include <QApplication>
#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <QHideEvent>
#include <QVBoxLayout>

namespace {
constexpr int kCardMaxWidth = 560;

QString severityTitle(int severity)
{
    switch (severity) {
    case 1: return QStringLiteral("Ошибка");
    case 2: return QStringLiteral("Предупреждение");
    case 3: return QStringLiteral("Информация");
    default: return QStringLiteral("Подсказка");
    }
}

QString severityColor(int severity)
{
    switch (severity) {
    case 1: return QStringLiteral("#e03e3e");
    case 2: return QStringLiteral("#eb910f");
    case 3: return QStringLiteral("#3282dc");
    default: return QStringLiteral("#7a8288");
    }
}
} // namespace

DiagnosticCardWidget::DiagnosticCardWidget(QWidget *parent)
    : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    this->setObjectName("diagnosticCard");
    this->setAttribute(Qt::WA_ShowWithoutActivating, true);
    this->setAttribute(Qt::WA_DeleteOnClose, false); // удалением управляет CodeEditor
    this->setAttribute(Qt::WA_StyledBackground, true);
    this->setFocusPolicy(Qt::NoFocus);

    buildLayout();
    applyStyles();
}

DiagnosticCardWidget::~DiagnosticCardWidget() = default;

void DiagnosticCardWidget::hideEvent(QHideEvent *event)
{
    emit dismissed();
    QWidget::hideEvent(event);
}

void DiagnosticCardWidget::buildLayout()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    auto *frame = new QFrame(this);
    frame->setObjectName("diagnosticCardFrame");
    root->addWidget(frame);

    auto *card = new QVBoxLayout(frame);
    card->setContentsMargins(12, 10, 12, 10);
    card->setSpacing(6);

    // --- Заголовок: бейдж вида + код ---
    auto *header = new QHBoxLayout();
    header->setSpacing(8);

    m_badge = new QLabel(frame);
    m_badge->setObjectName("diagnosticBadge");
    m_code = new QLabel(frame);
    m_code->setObjectName("diagnosticCode");

    header->addWidget(m_badge);
    header->addWidget(m_code);
    header->addStretch(1);
    card->addLayout(header);

    // --- Текст сообщения ---
    m_message = new QLabel(frame);
    m_message->setObjectName("diagnosticMessage");
    m_message->setTextFormat(Qt::PlainText);
    m_message->setWordWrap(true);
    m_message->setMaximumWidth(kCardMaxWidth);
    m_message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    card->addWidget(m_message);

    // --- Позиция в файле ---
    m_location = new QLabel(frame);
    m_location->setObjectName("diagnosticLocation");
    card->addWidget(m_location);

    // --- Быстрые исправления ---
    m_fixesBox = new QWidget(frame);
    m_fixesLayout = new QVBoxLayout(m_fixesBox);
    m_fixesLayout->setContentsMargins(0, 4, 0, 0);
    m_fixesLayout->setSpacing(3);
    card->addWidget(m_fixesBox);

    m_noFixes = new QLabel(tr("Автоматических исправлений нет"), frame);
    m_noFixes->setObjectName("diagnosticNoFixes");
    card->addWidget(m_noFixes);
}

void DiagnosticCardWidget::applyStyles()
{
    const QPalette pal = this->palette();
    const bool darkTheme = pal.color(QPalette::Window).lightness() < 128;

    const QString bg      = darkTheme ? "#2b3035" : "#ffffff";
    const QString border  = darkTheme ? "#4b5157" : "#d0d7de";
    const QString text    = darkTheme ? "#eff0f1" : "#24292f";
    const QString muted   = darkTheme ? "#9aa0a6" : "#656d76";
    const QString chipBg  = darkTheme ? "#3a4046" : "#f6f8fa";
    const QString btnHov  = darkTheme ? "rgba(61,174,233,0.28)" : "rgba(61,174,233,0.18)";

    this->setStyleSheet(QString(
        "QFrame#diagnosticCardFrame {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: 6px;"
        "}"
        "QLabel { background: transparent; border: none; color: %3; }"
        "QLabel#diagnosticBadge {"
        "  font-size: 10px;"
        "  font-weight: 700;"
        "  padding: 1px 7px;"
        "  border-radius: 3px;"
        "}"
        "QLabel#diagnosticCode {"
        "  font-family: monospace;"
        "  font-size: 11px;"
        "  color: %4;"
        "}"
        "QLabel#diagnosticMessage {"
        "  font-size: 12px;"
        "  color: %3;"
        "}"
        "QLabel#diagnosticLocation {"
        "  font-size: 11px;"
        "  color: %4;"
        "}"
        "QLabel#diagnosticNoFixes {"
        "  font-size: 11px;"
        "  font-style: italic;"
        "  color: %4;"
        "}"
        "QPushButton {"
        "  text-align: left;"
        "  background-color: %5;"
        "  color: %3;"
        "  border: 1px solid %2;"
        "  border-radius: 4px;"
        "  padding: 4px 8px;"
        "  font-size: 12px;"
        "}"
        "QPushButton:hover { background-color: %6; border-color: #3daee9; }"
        "QPushButton:pressed { background-color: rgba(61,174,233,0.45); }"
    ).arg(bg, border, text, muted, chipBg, btnHov));
}

void DiagnosticCardWidget::clearFixes()
{
    for (QPushButton *btn : m_fixButtons) {
        if (btn) {
            m_fixesLayout->removeWidget(btn);
            btn->deleteLater();
        }
    }
    m_fixButtons.clear();
    m_fixChecked.clear();
}

void DiagnosticCardWidget::setIssue(const DiagnosticIssue &issue)
{
    const QString color = severityColor(issue.severity);

    m_badge->setText(severityTitle(issue.severity));
    m_badge->setStyleSheet(QString("QLabel#diagnosticBadge {"
                                   "  background-color: %1;"
                                   "  color: #ffffff;"
                                   "  font-size: 10px;"
                                   "  font-weight: 700;"
                                   "  padding: 1px 7px;"
                                   "  border-radius: 3px;"
                                   "}").arg(color));

    QString codeText = issue.code;
    if (!issue.source.isEmpty()) {
        codeText = codeText.isEmpty() ? issue.source
                                      : QString("%1 · %2").arg(codeText, issue.source);
    }
    m_code->setText(codeText);

    m_message->setText(issue.message.isEmpty() ? tr("Нет описания") : issue.message);
    m_location->setText(tr("Строка %1, колонка %2")
                            .arg(issue.line + 1)
                            .arg(issue.column + 1));

    m_fixesBox->setVisible(false);
    m_noFixes->setVisible(true);
    clearFixes();

    this->adjustSize();
}

void DiagnosticCardWidget::setFixes(const QStringList &titles)
{
    clearFixes();

    if (titles.isEmpty()) {
        m_fixesBox->setVisible(false);
        m_noFixes->setVisible(true);
        this->adjustSize();
        return;
    }

    m_noFixes->setVisible(false);
    m_fixesBox->setVisible(true);

    for (int i = 0; i < titles.size(); ++i) {
        auto *btn = new QPushButton(QStringLiteral("💡  ") + titles.at(i), m_fixesBox);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setMaximumWidth(kCardMaxWidth);
        m_fixesLayout->addWidget(btn);
        m_fixButtons.append(btn);
        m_fixChecked.append(0);

        connect(btn, &QPushButton::clicked, this, [this, i]() {
            emit fixRequested(i);
        });
    }

    auto *allBtn = new QPushButton(tr("Исправить все проблемы в файле"), m_fixesBox);
    allBtn->setCursor(Qt::PointingHandCursor);
    allBtn->setFocusPolicy(Qt::NoFocus);
    allBtn->setMaximumWidth(kCardMaxWidth);
    m_fixesLayout->addWidget(allBtn);
    m_fixButtons.append(allBtn);
    m_fixChecked.append(1);
    connect(allBtn, &QPushButton::clicked, this, &DiagnosticCardWidget::fixAllRequested);

    this->adjustSize();
}

QVector<int> DiagnosticCardWidget::selectedFixIndexes() const
{
    QVector<int> result;
    for (int i = 0; i < m_fixButtons.size(); ++i) {
        // Последняя кнопка — "Исправить все", в индексы не входит
        if (i < m_fixChecked.size() - 1 && m_fixChecked.at(i)) {
            result.append(i);
        }
    }
    return result;
}

void DiagnosticCardWidget::popupAt(const QPoint &globalPos)
{
    this->adjustSize();
    this->move(globalPos);
    repositionToScreen();

    if (!this->isVisible()) {
        this->show();
    } else {
        this->raise();
    }
}

void DiagnosticCardWidget::repositionToScreen()
{
    QScreen *screen = QApplication::screenAt(this->pos());
    if (!screen) screen = QApplication::primaryScreen();
    if (!screen) return;

    const QRect avail = screen->availableGeometry();
    QRect geo = this->frameGeometry();

    int x = geo.left();
    int y = geo.top();

    if (x + geo.width() > avail.right()) {
        x = avail.right() - geo.width() - 8;
    }
    if (y + geo.height() > avail.bottom()) {
        y = avail.bottom() - geo.height() - 8;
    }
    x = qMax(avail.left() + 4, x);
    y = qMax(avail.top() + 4, y);

    this->move(x, y);
}

void DiagnosticCardWidget::dismiss(QPointer<DiagnosticCardWidget> &card)
{
    if (!card) return;
    card->deleteLater();
    card = nullptr;
}
