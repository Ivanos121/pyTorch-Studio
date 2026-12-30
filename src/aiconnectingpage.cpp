#include "aiconnectingpage.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QPlainTextEdit>
#include <QPainter>
#include <QTimerEvent>
#include <QScrollBar>
#include <QDateTime>

namespace {
const char *kBorder = "#d8dee4";
const char *kText   = "#334155";
const char *kMuted  = "#64748b";
const char *kPaneBg = "#ffffff";
} // namespace

// ---------------------------------------------------------------------------
//  AiSpinnerWidget: 12 штрихов по кругу, угол меняется таймером страницы.
// ---------------------------------------------------------------------------
AiSpinnerWidget::AiSpinnerWidget(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(48, 48);
    setObjectName(QStringLiteral("aiConnectingSpinner"));
}

void AiSpinnerWidget::setAngle(int angle)
{
    m_angle = angle % 360;
    update();
}

void AiSpinnerWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(width() / 2.0, height() / 2.0);

    constexpr int spokes = 12;
    for (int i = 0; i < spokes; ++i) {
        // Яркость «бежит» по кругу: голова ярче хвоста.
        const int phase = (i * 360 / spokes + m_angle) % 360;
        const int alpha = 40 + (215 * (360 - phase)) / 360;
        QColor c(QStringLiteral("#94a3b8"));
        c.setAlpha(alpha);
        p.setPen(QPen(c, 3, Qt::SolidLine, Qt::RoundCap));
        p.save();
        p.rotate(i * 360.0 / spokes);
        p.drawLine(QPointF(0, -19), QPointF(0, -11));
        p.restore();
    }
}

// ---------------------------------------------------------------------------
//  AiConnectingPage
// ---------------------------------------------------------------------------
AiConnectingPage::AiConnectingPage(QWidget *parent)
    : QWidget(parent)
{
    this->buildUi();
}

void AiConnectingPage::buildUi()
{
    setObjectName(QStringLiteral("aiConnectingPage"));
    setStyleSheet(QStringLiteral("QWidget#aiConnectingPage { background:%1; }")
                      .arg(QString::fromLatin1(kPaneBg)));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 10);
    root->setSpacing(0);

    // --- Центральный блок: спиннер + «Connecting to …» + Cancel ---
    auto *center = new QWidget(this);
    auto *cLay = new QVBoxLayout(center);
    cLay->setContentsMargins(0, 22, 0, 22);
    cLay->setSpacing(12);
    cLay->setAlignment(Qt::AlignHCenter);

    this->m_spinner = new AiSpinnerWidget(center);
    cLay->addWidget(this->m_spinner, 0, Qt::AlignHCenter);

    this->m_title = new QLabel(QStringLiteral("Connecting…"), center);
    this->m_title->setAlignment(Qt::AlignCenter);
    this->m_title->setWordWrap(true);
    this->m_title->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; font-family:'JetBrains Mono',monospace; font-size:12px; }")
        .arg(QString::fromLatin1(kText)));
    cLay->addWidget(this->m_title);

    this->m_btnCancel = new QPushButton(QStringLiteral("Cancel"), center);
    this->m_btnCancel->setCursor(Qt::PointingHandCursor);
    this->m_btnCancel->setStyleSheet(QStringLiteral(
        "QPushButton { background:#ffffff; border:1px solid %1; border-radius:4px;"
        " padding:5px 16px; font-size:12px; color:%2;"
        " font-family:'JetBrains Mono',monospace; }"
        "QPushButton:hover { background:#f1f5f9; }"
        "QPushButton:disabled { color:#cbd5e1; border-color:#e2e8f0; }")
        .arg(QString::fromLatin1(kBorder), QString::fromLatin1(kText)));
    connect(this->m_btnCancel, &QPushButton::clicked,
            this, &AiConnectingPage::cancelRequested);
    cLay->addWidget(this->m_btnCancel, 0, Qt::AlignHCenter);

    root->addWidget(center, 0);

    // --- Заголовок «Server Output» + «Hide Input» ---
    auto *headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 6, 0, 4);
    headerRow->setSpacing(8);

    this->m_btnToggle = new QToolButton(this);
    this->m_btnToggle->setText(QStringLiteral("⌄  Server Output"));
    this->m_btnToggle->setCursor(Qt::PointingHandCursor);
    this->m_btnToggle->setCheckable(true);
    this->m_btnToggle->setChecked(true);
    this->m_btnToggle->setStyleSheet(QStringLiteral(
        "QToolButton { border:none; background:transparent; color:%1;"
        " font-size:12px; font-family:'JetBrains Mono',monospace; }"
        "QToolButton:hover { color:%2; }")
        .arg(QString::fromLatin1(kText), QString::fromLatin1(kMuted)));
    headerRow->addWidget(this->m_btnToggle, 0);
    headerRow->addStretch(1);

    this->m_chkHideInput = new QPushButton(QStringLiteral("Hide Input"), this);
    this->m_chkHideInput->setCheckable(true);
    this->m_chkHideInput->setCursor(Qt::PointingHandCursor);
    this->m_chkHideInput->setToolTip(QStringLiteral("Скрыть лог сервера"));
    this->m_chkHideInput->setStyleSheet(QStringLiteral(
        "QPushButton { border:1px solid %1; border-radius:3px; background:#f8fafc;"
        " color:%2; font-size:11px; padding:2px 8px; }"
        "QPushButton:checked { background:#e2e8f0; }")
        .arg(QString::fromLatin1(kBorder), QString::fromLatin1(kMuted)));
    headerRow->addWidget(this->m_chkHideInput, 0);

    root->addLayout(headerRow);

    // --- Лог ---
    this->m_outputHost = new QWidget(this);
    auto *oHostLay = new QVBoxLayout(this->m_outputHost);
    oHostLay->setContentsMargins(0, 0, 0, 0);
    oHostLay->setSpacing(0);

    this->m_output = new QPlainTextEdit(this->m_outputHost);
    this->m_output->setObjectName(QStringLiteral("aiConnectingOutput"));
    this->m_output->setReadOnly(true);
    this->m_output->setFrameShape(QFrame::NoFrame);
    this->m_output->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { background:%1; color:%2; border:none;"
        " font-family:'JetBrains Mono',monospace; font-size:11px; }")
        .arg(QString::fromLatin1(kPaneBg), QString::fromLatin1(kText)));
    oHostLay->addWidget(this->m_output, 1);
    root->addWidget(this->m_outputHost, 1);

    // Свернуть/развернуть лог: и по клику на заголовок, и по «Hide Input».
    connect(this->m_btnToggle, &QToolButton::toggled, this, [this](bool on) {
        this->m_outputHost->setVisible(on);
        this->m_btnToggle->setText(on ? QStringLiteral("⌄  Server Output")
                                      : QStringLiteral("›  Server Output"));
        if (this->m_chkHideInput->isChecked() == on)
            this->m_chkHideInput->setChecked(!on);
    });
    connect(this->m_chkHideInput, &QPushButton::toggled, this, [this](bool hidden) {
        const bool show = !hidden;
        if (this->m_btnToggle->isChecked() != show)
            this->m_btnToggle->setChecked(show);
    });

    this->m_spinTimer = startTimer(80);
}

void AiConnectingPage::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != this->m_spinTimer) { QWidget::timerEvent(event); return; }
    if (!this->m_connecting || !this->m_spinner) return;
    this->m_spinAngle = (this->m_spinAngle + 24) % 360;
    this->m_spinner->setAngle(this->m_spinAngle);
}

void AiConnectingPage::setAgentLabel(const QString &label)
{
    this->m_agentLabel = label;
    if (this->m_title && this->m_connecting)
        this->m_title->setText(QStringLiteral("Connecting to %1").arg(label));
}

void AiConnectingPage::appendLog(const QString &line)
{
    if (!this->m_output) return;
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    this->m_output->appendPlainText(QStringLiteral("[%1] %2").arg(stamp, line));
    if (auto *sb = this->m_output->verticalScrollBar())
        sb->setValue(sb->maximum());
}

void AiConnectingPage::clearLog()
{
    if (this->m_output) this->m_output->clear();
}

void AiConnectingPage::setConnecting(bool connecting, const QString &agentLabel)
{
    this->m_connecting = connecting;
    if (!agentLabel.isEmpty()) this->m_agentLabel = agentLabel;

    if (this->m_title) {
        if (connecting) {
            const QString name = this->m_agentLabel.isEmpty()
                                     ? QStringLiteral("агент")
                                     : this->m_agentLabel;
            this->m_title->setText(QStringLiteral("Connecting to %1").arg(name));
        } else {
            this->m_title->setText(this->m_agentLabel.isEmpty()
                                       ? QStringLiteral("Отключено")
                                       : QStringLiteral("%1").arg(this->m_agentLabel));
        }
    }
    if (this->m_btnCancel) this->m_btnCancel->setVisible(connecting);
}
