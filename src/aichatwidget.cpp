#include "aichatwidget.h"
#include "aiconnectingpage.h"
#include "aisessionspage.h"

#include <algorithm>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QComboBox>
#include <QToolButton>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollBar>
#include <QFrame>
#include <QTextCursor>
#include <QTextTable>
#include <QTextTableCell>
#include <QTextTableFormat>
#include <QVector>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QKeyEvent>
#include <QSignalBlocker>
#include <QBoxLayout>
#include <QSplitter>
#include <QStyle>
#include <QMenu>
#include <QAction>
#include <QFileDialog>
#include <QInputDialog>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTextStream>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QDialog>
#include <QVariant>
#include <QStackedWidget>
#include <QGridLayout>
#include <QClipboard>
#include <QGuiApplication>
#include <QToolTip>
#include <QCursor>
#include <QUrl>
#include <QPainter>
#include <QSettings>
#include <QApplication>
#include <QPainterPath>
#include <QPixmap>

// ---------------------------------------------------------------------------
//  Палитра/вспомогательные стили (согласованы с общей светлой темой IDE)
// ---------------------------------------------------------------------------
namespace {
const char *kBorder     = "#d8dee4";
const char *kText       = "#334155";
const char *kMuted      = "#64748b";
const char *kAccent     = "#10b981";   // зелёный Send / аватар ассистента
const char *kAccentDark = "#059669";
const char *kUserBlue   = "#0d6efd";
const char *kPaneBg     = "#ffffff";
const char *kFrameBg    = "#f6f8fa";   // подложка вокруг карточки чата

// Единая геометрия управляющих элементов шапки и панели ввода: все кнопки
// и комбобоксы одной высоты и с одинаковыми скруглениями, иначе ряд
// «Build | Plan | модель | токены | 📎 / ⚙ | Send» рассыпается.
constexpr int kCtlHeight = 30;
constexpr int kCtlRadius = 6;

// Шрифт чата = шрифт программы. Источник тот же, что у applyGlobalFonts()
// в neuro_programm.cpp: QSettings("PyTorchStudio","EditorSettings") →
// Editor/FontFamily (у пользователя, например, «Adwaita Sans»). Раньше чат
// вшивал 'JetBrains Mono' и выбивался из интерфейса IDE.
QString appFontFamily()
{
    static const QString family = []() -> QString {
        QSettings st(QStringLiteral("PyTorchStudio"), QStringLiteral("EditorSettings"));
        QString f = st.value(QStringLiteral("Editor/FontFamily")).toString().trimmed();
        if (f.isEmpty()) f = QApplication::font().family();
        return f;
    }();
    return family;
}

// CSS-значение font-family для QSS/HTML: имя в кавычках + запасное семейство.
QString appFontFamilyCss()
{
    QString f = appFontFamily();
    f.replace(QLatin1Char('\''), QString());
    f.replace(QLatin1Char('"'), QString());
    return QStringLiteral("'%1',sans-serif").arg(f);
}

QString pillStyle(const char *extra = "")
{
    return QStringLiteral(
        "QToolButton, QPushButton {"
        "  border: 1px solid %1; border-radius: %4px;"
        "  background: #ffffff; color: %2;"
        "  padding: 3px 10px;"
        "  font-size: 12px;"
        "  font-family: %5;"
        "}"
        "QToolButton:hover, QPushButton:hover { background:#f1f5f9; }"
        "QToolButton:pressed, QPushButton:pressed { background:#e2e8f0; }"
        "QToolButton:disabled, QPushButton:disabled { color:#94a3b8; background:#f8fafc; }"
        "%3").arg(QString::fromLatin1(kBorder), QString::fromLatin1(kText),
                  QString::fromLatin1(extra), appFontFamilyCss());
}

// Стиль комбобоксов шапки/панели ввода — Breeze.
//   Внешний вид повторяет breezeComboStyleSheet() из neuro_programm.cpp
//   (те же цвета рамки/фона, подсветка #3daee9 и системный SVG-шеврон),
//   но высота берётся из kCtlHeight: в ряду шапки и панели ввода все
//   контролы должны быть одной высоты. Своя стрелка-бордер убрана — стрелку
//   рисует QStyleSheetStyle по иконке, как и во всём остальном IDE.
QString comboStyle()
{
    return QStringLiteral(
        "QComboBox {"
        "  background-color:#fcfcfc;"
        "  border:1px solid #bdc3c7; border-radius:3px;"
        "  color:#232629;"
        "  padding:0 22px 0 8px;"
        // min-height в QSS задаёт высоту СОДЕРЖИМОГО: рамки сверху и снизу
        // (+2px) пришлось бы прибавить, иначе комбо выше соседних кнопок.
        "  min-height:%1px; max-height:%1px;"
        "  font-size:12px;"
        "}"
        "QComboBox:hover, QComboBox:on { border-color:#3daee9; }"
        "QComboBox:focus { border-color:#3daee9; }"
        "QComboBox::drop-down {"
        "  subcontrol-origin:padding; subcontrol-position:center right;"
        "  width:20px; border:none; background:transparent;"
        "}"
        "QComboBox QAbstractItemView {"
        "  border:1px solid #bdc3c7; border-radius:3px;"
        "  background-color:#ffffff; color:#232629;"
        "  selection-background-color:#3daee9; selection-color:#ffffff;"
        "  outline:0; font-size:12px;"
        "}")
        .arg(kCtlHeight - 2);
}


// Рисует иконку кнопки-транспорта вектором. Emoji-глифы (📎/⚙) в
// моноширинном шрифте панели рендерятся цветными и «ломают» ряд, поэтому
// иконки рисуем сами — тогда они одного веса и цвета, что и текст.
QPixmap transportIcon(QChar glyph, const QColor &color, int size, qreal dpr)
{
    QPixmap pm(int(size * dpr), int(size * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    QPen pen(color, qMax<qreal>(1.3, s / 11.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (glyph.unicode()) {
    case u'←': {   // 📎 — скрепка (отправить с контекстом)
        QPainterPath path;
        path.moveTo(s * 0.70, s * 0.18);
        path.lineTo(s * 0.32, s * 0.56);
        path.arcTo(QRectF(s * 0.20, s * 0.44, s * 0.26, s * 0.26), 180, -180);
        path.lineTo(s * 0.62, s * 0.30);
        path.arcTo(QRectF(s * 0.55, s * 0.23, s * 0.16, s * 0.16), 270, 180);
        path.lineTo(s * 0.42, s * 0.60);
        p.drawPath(path);
        break;
    }
    case u'/': {   // «/» — быстрые команды
        p.drawLine(QPointF(s * 0.58, s * 0.18), QPointF(s * 0.42, s * 0.82));
        if (s >= 16) {
            p.drawPoint(QPointF(s * 0.28, s * 0.82));
            p.drawPoint(QPointF(s * 0.72, s * 0.18));
        }
        break;
    }
    case u'✕': {   // ✕ — закрыть (иконка-«мусорный» крест)
        p.drawLine(QPointF(s * 0.28, s * 0.28), QPointF(s * 0.72, s * 0.72));
        p.drawLine(QPointF(s * 0.72, s * 0.28), QPointF(s * 0.28, s * 0.72));
        break;
    }
    case u'▤': {   // ⧉ — все сессии (список)
        p.drawRoundedRect(QRectF(s * 0.20, s * 0.26, s * 0.60, s * 0.48), 2, 2);
        p.drawLine(QPointF(s * 0.32, s * 0.40), QPointF(s * 0.68, s * 0.40));
        p.drawLine(QPointF(s * 0.32, s * 0.54), QPointF(s * 0.68, s * 0.54));
        break;
    }
    case u'⟲': {   // ↻ — перегенерация
        p.drawArc(QRectF(s * 0.22, s * 0.22, s * 0.56, s * 0.56), 30 * 16, 300 * 16);
        p.drawLine(QPointF(s * 0.70, s * 0.16), QPointF(s * 0.72, s * 0.34));
        p.drawLine(QPointF(s * 0.72, s * 0.34), QPointF(s * 0.55, s * 0.30));
        break;
    }
    case u'↻': {   // ↻ — повторить последний запрос
        // Круг почти замкнут, чтобы в разрыве читалась стрелка-наконечник.
        p.drawArc(QRectF(s * 0.20, s * 0.20, s * 0.60, s * 0.60), 60 * 16, 290 * 16);
        QPainterPath head;
        head.moveTo(s * 0.52, s * 0.10);
        head.lineTo(s * 0.74, s * 0.20);
        head.lineTo(s * 0.55, s * 0.34);
        head.closeSubpath();
        p.setBrush(color);
        p.drawPath(head);
        break;
    }
    default: {     // ⚙ — настройки (шестерёнка из точек и спиц)
        p.drawEllipse(QPointF(s / 2, s / 2), s * 0.17, s * 0.17);
        for (int k = 0; k < 6; ++k) {
            const qreal a = k * M_PI / 3.0;
            p.drawLine(QPointF(s / 2 + std::cos(a) * s * 0.22, s / 2 + std::sin(a) * s * 0.22),
                       QPointF(s / 2 + std::cos(a) * s * 0.33, s / 2 + std::sin(a) * s * 0.33));
        }
        break;
    }
    }
    p.end();
    return pm;
}

// Иконка для кнопки-транспорта панели ввода (📎 / / / ⚙).
void setTransportIcon(QToolButton *btn, QChar glyph, int size = 14)
{
    if (!btn) return;
    const qreal dpr = btn->devicePixelRatioF() > 0 ? btn->devicePixelRatioF() : 1.0;
    btn->setText(QString());
    btn->setIcon(QIcon(transportIcon(glyph, QColor(QString::fromLatin1(kText)), size, dpr)));
    btn->setIconSize(QSize(size, size));
    btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
}
} // namespace

AiChatWidget::AiChatWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("aiChatWidget"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    this->buildHeader();
    this->buildHistory();
    this->buildInputBar();
    // Приветствие нового чата создаётся ДО стека: страница чата вставляет его
    // над историей (приветствие и панель ввода вместо пустой истории).
    this->m_welcomePage = this->buildWelcomePage(this);
    this->m_welcomePage->hide();
    this->buildStageStack();

    root->addWidget(this->m_stages, 1);

    // Шрифт программы (Editor/FontFamily) — для всех контролов чата, включая
    // кнопки-иконки: у них текста нет, но метрики/подсказки должны совпадать
    // с остальным интерфейсом IDE.
    QFont appFont(appFontFamily());
    appFont.setPointSize(QSettings(QStringLiteral("PyTorchStudio"),
                                   QStringLiteral("EditorSettings"))
                             .value(QStringLiteral("Editor/FontSize"), 12).toInt());
    for (QWidget *w : this->findChildren<QWidget *>())
        w->setFont(appFont);
    this->setFont(appFont);
    this->m_history->setFont(appFont);
    this->m_history->document()->setDefaultFont(appFont);

    this->refreshAttachmentsVisibility();
    this->refreshHeaderChrome();
}

// ---------------------------------------------------------------------------
//  Этапы старта: [0] выбор агента → [1] подключение → [2] сессии → [3] чат
// ---------------------------------------------------------------------------
void AiChatWidget::buildStageStack()
{
    this->m_stages = new QStackedWidget(this);
    this->m_stages->setObjectName(QStringLiteral("aiChatStages"));

    // --- 0: «Choose AI Agent» ---
    this->m_stages->addWidget(this->buildAgentPickerPage());

    // --- 1: подключение (реальный экран «Connecting to …») ---
    this->m_connectingPage = new AiConnectingPage(this->m_stages);
    this->m_stages->addWidget(this->m_connectingPage);
    connect(this->m_connectingPage, &AiConnectingPage::cancelRequested,
            this, &AiChatWidget::cancelRequested);

    // --- 2: сессии (список по каталогам) ---
    this->m_sessionsPage = new AiSessionsPage(this->m_stages);
    this->m_stages->addWidget(this->m_sessionsPage);
    connect(this->m_sessionsPage, &AiSessionsPage::sessionActivated,
            this, &AiChatWidget::sessionActivated);
    connect(this->m_sessionsPage, &AiSessionsPage::sessionDeleteRequested,
            this, &AiChatWidget::sessionDeleteRequested);
    connect(this->m_sessionsPage, &AiSessionsPage::newSessionRequested,
            this, &AiChatWidget::newSessionRequested);
    connect(this->m_sessionsPage, &AiSessionsPage::chooseDirectoryRequested,
            this, &AiChatWidget::newSessionInDirectoryRequested);

    // --- 3: чат (шапка + история + ввод) ---
    this->buildChatCard();
    this->m_stages->addWidget(this->m_chatHost);

    // Шапка над стеком.
    auto *rootBox = qobject_cast<QVBoxLayout *>(this->layout());
    if (rootBox) rootBox->insertWidget(0, this->m_headerContainer, 0);

    this->m_stages->setCurrentIndex(int(Stage::AgentPicker));
    this->m_stage = Stage::AgentPicker;
}

// ---------------------------------------------------------------------------
//  Карточка ввода: история + вложения + поле ввода читаются как один блок
//  (как в эталоне), а не три разных прямоугольника.
// ---------------------------------------------------------------------------
void AiChatWidget::buildChatCard()
{
    this->m_chatCard = new QWidget(this->m_stages);
    this->m_chatCard->setObjectName(QStringLiteral("aiChatCard"));
    // Фон карточки = фон истории: рамка рисуется ВНУТРИ (стиль без заливки),
    // поэтому history-виджет её не перекрывает.
    this->m_chatCard->setStyleSheet(QStringLiteral(
        "QWidget#aiChatCard { background:%1; border:1px solid %2; border-radius:8px;"
        " border-top-left-radius:0; border-top-right-radius:0; }")
        .arg(QString::fromLatin1(kPaneBg), QString::fromLatin1(kBorder)));

    auto *cardLay = new QVBoxLayout(this->m_chatCard);
    cardLay->setContentsMargins(1, 8, 1, 1);
    cardLay->setSpacing(0);

    cardLay->addWidget(this->m_history, 1);
    cardLay->addWidget(this->m_attachmentsWidget, 0);
    cardLay->addWidget(this->m_inputBottomBar, 0);

    // Приветствие живёт в карточке над историей: при пустом чате видна
    // только она и панель ввода.
    cardLay->insertWidget(0, this->m_welcomePage, 1);

    auto *wrapper = new QWidget(this->m_stages);
    wrapper->setObjectName(QStringLiteral("aiChatCardHost"));
    wrapper->setStyleSheet(QStringLiteral(
        "QWidget#aiChatCardHost { background:%1; }")
        .arg(QString::fromLatin1(kFrameBg)));
    auto *wrapLay = new QVBoxLayout(wrapper);
    wrapLay->setContentsMargins(10, 8, 10, 10);
    wrapLay->setSpacing(0);
    wrapLay->addWidget(this->m_chatCard, 1);
    this->m_chatHost = wrapper;
}

// ---------------------------------------------------------------------------
//  Экран 0: «Choose AI Agent» (карточка по центру, как в макете)
// ---------------------------------------------------------------------------
QWidget *AiChatWidget::buildAgentPickerPage()
{
    auto *page = new QWidget(this->m_stages);
    page->setObjectName(QStringLiteral("aiChatAgentPickerPage"));
    page->setStyleSheet(QStringLiteral(
        "QWidget#aiChatAgentPickerPage { background:%1; }").arg(QString::fromLatin1(kPaneBg)));

    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addStretch(1);

    auto *card = new QWidget(page);
    card->setObjectName(QStringLiteral("aiChatAgentCard"));
    card->setMaximumWidth(420);
    auto *cardLay = new QVBoxLayout(card);
    cardLay->setContentsMargins(24, 18, 24, 18);
    cardLay->setSpacing(0);

    auto *title = new QLabel(QStringLiteral("Choose AI Agent"), card);
    title->setObjectName(QStringLiteral("aiChatAgentTitle"));
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; font-family:%3;"
        " font-size:15px; padding-bottom:14px; border-bottom:1px solid %2; }")
        .arg(QString::fromLatin1(kText), QString::fromLatin1(kBorder),
             appFontFamilyCss()));
    cardLay->addWidget(title);

    // Список агентов (перестраивается через rebuildAgentList()).
    auto *listHost = new QWidget(card);
    this->m_agentListLayout = new QVBoxLayout(listHost);
    this->m_agentListLayout->setContentsMargins(0, 10, 0, 0);
    this->m_agentListLayout->setSpacing(6);
    cardLay->addWidget(listHost);

    // Заглушка «агентов пока нет».
    this->m_agentEmptyLabel = new QLabel(
        QStringLiteral("Агенты не настроены.\nНажмите «Add Agent»."), card);
    this->m_agentEmptyLabel->setAlignment(Qt::AlignCenter);
    this->m_agentEmptyLabel->setWordWrap(true);
    this->m_agentEmptyLabel->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; font-family:%2; font-size:11px;"
        " padding:12px 0; }").arg(QString::fromLatin1(kMuted), appFontFamilyCss()));
    this->m_agentEmptyLabel->hide();
    cardLay->addWidget(this->m_agentEmptyLabel);

    // Нижняя секция: «+ Add Agent» / «⚙ Manage Agents…»
    auto *actions = new QWidget(card);
    actions->setObjectName(QStringLiteral("aiChatAgentActions"));
    actions->setStyleSheet(QStringLiteral(
        "QWidget#aiChatAgentActions { border-top:1px solid %1; }")
        .arg(QString::fromLatin1(kBorder)));
    auto *aGrid = new QGridLayout(actions);
    aGrid->setContentsMargins(0, 12, 0, 0);
    aGrid->setHorizontalSpacing(14);
    aGrid->setVerticalSpacing(10);
    aGrid->setColumnStretch(1, 1);

    const QString actionIconStyle = QStringLiteral(
        "QToolButton { border:none; background:transparent; color:%1; font-size:13px; }"
        "QToolButton:hover { color:%2; }")
        .arg(QString::fromLatin1(kMuted), QString::fromLatin1(kText));
    const QString actionTextStyle = QStringLiteral(
        "QToolButton { border:none; background:transparent; color:%1; font-size:12px;"
        " font-family:%3; text-align:left; }"
        "QToolButton:hover { color:%2; }")
        .arg(QString::fromLatin1(kText), QString::fromLatin1(kUserBlue),
             appFontFamilyCss());

    auto *btnAdd = new QToolButton(actions);
    btnAdd->setObjectName(QStringLiteral("aiChatAddAgentBtn"));
    btnAdd->setText(QStringLiteral("+"));
    btnAdd->setToolTip(QStringLiteral("Добавить агента"));
    btnAdd->setCursor(Qt::PointingHandCursor);
    btnAdd->setStyleSheet(actionIconStyle);
    auto *lblAdd = new QToolButton(actions);
    lblAdd->setText(QStringLiteral("Add Agent"));
    lblAdd->setCursor(Qt::PointingHandCursor);
    lblAdd->setStyleSheet(actionTextStyle);
    connect(btnAdd, &QToolButton::clicked, this, &AiChatWidget::addAgentRequested);
    connect(lblAdd, &QToolButton::clicked, this, &AiChatWidget::addAgentRequested);
    aGrid->addWidget(btnAdd,  0, 0);
    aGrid->addWidget(lblAdd,  0, 1);

    auto *btnManage = new QToolButton(actions);
    btnManage->setObjectName(QStringLiteral("aiChatManageAgentsBtn"));
    btnManage->setText(QStringLiteral("⚙"));
    btnManage->setToolTip(QStringLiteral("Настройки агентов"));
    btnManage->setCursor(Qt::PointingHandCursor);
    btnManage->setStyleSheet(actionIconStyle);
    auto *lblManage = new QToolButton(actions);
    lblManage->setText(QStringLiteral("Manage Agents…"));
    lblManage->setCursor(Qt::PointingHandCursor);
    lblManage->setStyleSheet(actionTextStyle);
    connect(btnManage, &QToolButton::clicked, this, &AiChatWidget::manageAgentsRequested);
    connect(lblManage, &QToolButton::clicked, this, &AiChatWidget::manageAgentsRequested);
    aGrid->addWidget(btnManage, 1, 0);
    aGrid->addWidget(lblManage, 1, 1);

    cardLay->addWidget(actions);

    auto *centerRow = new QHBoxLayout;
    centerRow->addStretch(1);
    centerRow->addWidget(card, 0);
    centerRow->addStretch(1);
    outer->addLayout(centerRow);
    outer->addStretch(1);

    return page;
}

// Перерисовать список агентов в карточке.
void AiChatWidget::rebuildAgentList()
{
    if (!this->m_agentListLayout) return;

    // Убираем старые кнопки (не трогая stretch/layout).
    while (QLayoutItem *item = this->m_agentListLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) w->deleteLater();
        delete item;
    }

    int visible = 0;
    for (const AiProviderEntry &a : std::as_const(this->m_agents)) {
        if (!a.enabled) continue;
        ++visible;

        auto *btn = new QPushButton(a.label, nullptr);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setMinimumHeight(30);
        const bool active = (a.id == this->m_activeAgentId);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background:%1; border:1px solid %2; border-radius:4px;"
            " text-align:center; padding:6px 10px; font-size:12px; color:%3;"
            " font-family:%5; }"
            "QPushButton:hover { background:%4; }")
            .arg(active ? QStringLiteral("#e2e8f0") : QStringLiteral("#ffffff"),
                 QString::fromLatin1(kBorder), QString::fromLatin1(kText),
                 QStringLiteral("#f1f5f9"), appFontFamilyCss()));
        const QString id = a.id;
        connect(btn, &QPushButton::clicked, this, [this, id]() {
            this->m_activeAgentId = id;
            emit this->agentSelected(id);
        });
        this->m_agentListLayout->addWidget(btn);
    }

    if (this->m_agentEmptyLabel) this->m_agentEmptyLabel->setVisible(visible == 0);
}

void AiChatWidget::setAgents(const QList<AiProviderEntry> &agents, const QString &activeId)
{
    this->m_agents = agents;
    this->m_activeAgentId = activeId;

    // Шапка: «провайдер ∨» = список включённых агентов.
    if (this->m_providerCombo) {
        const QSignalBlocker block(this->m_providerCombo);
        this->m_providerCombo->clear();
        for (const AiProviderEntry &a : std::as_const(agents)) {
            if (!a.enabled) continue;
            this->m_providerCombo->addItem(a.label, a.id);
            this->m_providerCombo->setItemData(
                this->m_providerCombo->count() - 1, a.label, Qt::ToolTipRole);
        }
        const int idx = this->m_providerCombo->findData(activeId);
        if (idx >= 0) this->m_providerCombo->setCurrentIndex(idx);
        this->m_providerCombo->setToolTip(
            QStringLiteral("Агент: %1").arg(this->m_providerCombo->currentText()));
        // Без включённых агентов комбобокс пуст — не показываем пустую рамку.
        this->m_providerCombo->setVisible(this->m_providerCombo->count() > 0
                                          && this->m_stage != Stage::AgentPicker);
    }
    if (this->m_modelCombo) {
        const QSignalBlocker block(this->m_modelCombo);
        this->m_modelCombo->clear();
        const auto it = std::find_if(agents.cbegin(), agents.cend(),
            [&activeId](const AiProviderEntry &a) { return a.id == activeId; });
        if (it != agents.cend()) {
            for (const QString &m : it->models) addModelItem(m);
            const int mi = this->m_modelCombo->findData(it->effectiveModel(), Qt::UserRole);
            if (mi >= 0) this->m_modelCombo->setCurrentIndex(mi);
        }
        // Локальная модель: выбор модели не нужен — показываем надпись.
        this->m_modelIsLocal = (it != agents.cend()
                                && it->kind == QLatin1String("ollama"));
        this->refreshModelControl();
        this->applyModelTooltip();
    }

    this->rebuildAgentList();
}

void AiChatWidget::setAgentLabel(const QString &label)
{
    this->setProviderLabel(label);
}

// ---------------------------------------------------------------------------
//  Экран подключения
// ---------------------------------------------------------------------------
void AiChatWidget::beginConnecting(const QString &agentLabel)
{
    if (this->m_connectingPage) {
        this->m_connectingPage->clearLog();
        this->m_connectingPage->setAgentLabel(agentLabel);
        this->m_connectingPage->setConnecting(true, agentLabel);
    }
    this->setStage(Stage::Connecting);
}

void AiChatWidget::appendConnectingLog(const QString &line)
{
    if (this->m_connectingPage) this->m_connectingPage->appendLog(line);
}

void AiChatWidget::endConnecting(const QString &statusText)
{
    if (this->m_connectingPage) {
        this->m_connectingPage->setConnecting(false, statusText);
    }
}

// ---------------------------------------------------------------------------
//  Сессии
// ---------------------------------------------------------------------------
void AiChatWidget::setSessions(const QList<AiSessionInfo> &sessions)
{
    if (this->m_sessionsPage) this->m_sessionsPage->setSessions(sessions);
}

void AiChatWidget::setSessionsProjectRoot(const QString &root)
{
    if (this->m_sessionsPage) this->m_sessionsPage->setProjectRoot(root);
}

void AiChatWidget::setStage(Stage stage)
{
    if (!this->m_stages) return;
    this->m_stage = stage;
    // Приветствие живёт внутри страницы чата, поэтому оба этапа показывают
    // её (история или приветствие переключаются внутри).
    const int page = (stage == Stage::Welcome) ? int(Stage::Chat) : int(stage);
    this->m_stages->setCurrentIndex(page);
    // Рамка/фон карточки нужны только вокруг диалога; на экранах выбора
    // агента, подключения и сессий лишний контур выглядит инородно.
    const bool cardStage = (stage == Stage::Chat || stage == Stage::Welcome);
    if (this->m_chatCard) this->m_chatCard->setVisible(cardStage);
    this->refreshHeaderChrome();
}

// Шапка и панель ввода нужны не на всех этапах: на выборе агента шапка
// минимальна, на подключении — показываем имя агента, поле ввода только в чате.
void AiChatWidget::refreshHeaderChrome()
{
    const bool chatStage = (this->m_stage == Stage::Chat);
    const bool pickerStage = (this->m_stage == Stage::AgentPicker);
    // «+ Add Chat» и «✕» видны всегда: из любого этапа можно начать
    // новый чат или закрыть режим. Провайдер/проект/сессии — только вне
    // экрана выбора агента (там нет активного агента).
    // M5: видимость «недавних сессий» решает ОДНА функция — по числу пунктов
    // (заглушка «Недавние сессии…» — это count==1) и текущему этапу.
    if (this->m_sessionCombo) {
        const bool hasSessions = this->m_sessionCombo->count() > 1;
        this->m_sessionCombo->setVisible(hasSessions && !pickerStage);
    }
    if (this->m_providerCombo)
        this->m_providerCombo->setVisible(!pickerStage
                                          && this->m_providerCombo->count() > 0);
    if (this->m_btnOpen)       this->m_btnOpen->setVisible(!pickerStage);
    // Панель ввода нужна и на приветствии нового чата — с неё начинается
    // первый запрос. На экранах выбора агента/подключения/сессий — скрыта.
    const bool inputStage = (this->m_stage == Stage::Chat
                             || this->m_stage == Stage::Welcome);
    if (this->m_inputBottomBar) this->m_inputBottomBar->setVisible(inputStage);
}

// ---------------------------------------------------------------------------
//  ① Шапка: [ + Add Chat ][ провайдер+модель ∨ ] … [ ⧉ ][ ✕ ]
// ---------------------------------------------------------------------------
void AiChatWidget::buildHeader()
{
    this->m_headerContainer = new QWidget(this);
    this->m_headerContainer->setObjectName(QStringLiteral("aiChatHeader"));
    this->m_headerContainer->setStyleSheet(QStringLiteral(
        "QWidget#aiChatHeader { background:%1; border-bottom:1px solid %2; }")
        .arg(QString::fromLatin1(kPaneBg), QString::fromLatin1(kBorder)));

    auto *lay = new QHBoxLayout(this->m_headerContainer);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setContentsMargins(8, 6, 8, 6);
    lay->setSpacing(6);

    // 0) Комбобокс недавних сессий агента — над «+ Add Chat».
    // Показывается только когда у агента есть сессии (заполняется через
    // setRecentSessions() из контроллера по session/list).
    this->m_sessionCombo = new QComboBox(this->m_headerContainer);
    this->m_sessionCombo->setObjectName(QStringLiteral("aiChatSessionCombo"));
    this->m_sessionCombo->setStyleSheet(comboStyle());
    this->m_sessionCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    this->m_sessionCombo->setMinimumContentsLength(14);
    this->m_sessionCombo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    this->m_sessionCombo->setMinimumWidth(150);
    // Длинные заголовки сессий не должны растягивать шапку.
    this->m_sessionCombo->setMaximumWidth(240);
    this->m_sessionCombo->setToolTip(QStringLiteral("Недавние сессии агента"));
    this->m_sessionCombo->addItem(QStringLiteral("Недавние сессии…"), QString());
    connect(this->m_sessionCombo, &QComboBox::activated, this, [this](int index) {
        if (!this->m_sessionCombo || index <= 0) return;
        const QString id = this->m_sessionCombo->itemData(index).toString();
        if (id.isEmpty()) return;
        this->m_sessionId = id;
        emit this->recentSessionSelected(id);
    });
    this->m_sessionCombo->hide();

    // 1) «+ Add Chat» — всегда видна, включая экран выбора агента.
    this->m_btnAddChat = new QToolButton(this->m_headerContainer);
    this->m_btnAddChat->setObjectName(QStringLiteral("aiChatAddChatBtn"));
    this->m_btnAddChat->setText(QStringLiteral("+ Add Chat"));
    this->m_btnAddChat->setToolTip(QStringLiteral("Начать новый чат"));
    this->m_btnAddChat->setStyleSheet(pillStyle());
    connect(this->m_btnAddChat, &QToolButton::clicked, this, &AiChatWidget::startNewChat);

    // 2) Комбобокс активного агента (провайдера). Подпись вида
    // «OpenCode (RouterAI)» длинная — место в шапке ограничено, полный
    // текст всегда в подсказке.
    this->m_providerCombo = new QComboBox(this->m_headerContainer);
    this->m_providerCombo->setObjectName(QStringLiteral("aiChatProviderCombo"));
    this->m_providerCombo->setStyleSheet(comboStyle());
    this->m_providerCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    this->m_providerCombo->setMinimumContentsLength(10);
    this->m_providerCombo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    this->m_providerCombo->setMinimumWidth(120);
    this->m_providerCombo->setMaximumWidth(220);
    connect(this->m_providerCombo, QOverload<int>::of(&QComboBox::activated),
            this, [this](int index) {
        if (!this->m_providerCombo || index < 0) return;
        const QString id = this->m_providerCombo->itemData(index).toString();
        if (id.isEmpty() || id == this->m_activeAgentId) return;
        emit this->providerSelected(id);
    });

    // 3) «⧉» — список всех сессий (служебная, без подписи).
    this->m_btnOpen = new QToolButton(this->m_headerContainer);
    this->m_btnOpen->setObjectName(QStringLiteral("aiChatOpenBtn"));
    this->m_btnOpen->setText(QString());
    this->m_btnOpen->setToolTip(QStringLiteral("Все сессии"));
    this->m_btnOpen->setStyleSheet(pillStyle());
    setTransportIcon(this->m_btnOpen, QChar(u'▤'), 14);
    connect(this->m_btnOpen, &QToolButton::clicked, this, [this]() {
        this->setStage(Stage::Sessions);
        emit this->sessionsRequested();
    });

    // 4) «✕» — закрыть режим «3. ИИ-Ассистент».
    this->m_btnClose = new QToolButton(this->m_headerContainer);
    this->m_btnClose->setObjectName(QStringLiteral("aiChatCloseBtn"));
    this->m_btnClose->setText(QString());
    this->m_btnClose->setToolTip(QStringLiteral("Закрыть чат"));
    this->m_btnClose->setStyleSheet(pillStyle(
        "QToolButton:hover { background:#fee2e2; color:#b91c1c; border-color:#fca5a5; }"));
    setTransportIcon(this->m_btnClose, QChar(u'✕'), 14);
    connect(this->m_btnClose, &QToolButton::clicked, this, &AiChatWidget::closeRequested);


    // Порядок: [+Add Chat] [провайдер ∨] [недавние сессии ∨] … [⧉] [✕].
    // Текстовой метки «Чат ИИ-ассистента» здесь нет: она дублировала название
    // режима и занимала место, которое нужно основным контролам.
    // Все элементы выровнены по одной высоте kCtlHeight (см. applyHeaderGeometry).
    for (QWidget *w : {static_cast<QWidget *>(this->m_btnAddChat),
                       static_cast<QWidget *>(this->m_providerCombo),
                       static_cast<QWidget *>(this->m_sessionCombo),
                       static_cast<QWidget *>(this->m_btnOpen),
                       static_cast<QWidget *>(this->m_btnClose)}) {
        if (w) w->setFixedHeight(kCtlHeight);
    }
    this->m_btnOpen->setFixedWidth(kCtlHeight);
    this->m_btnClose->setFixedWidth(kCtlHeight);

    lay->addWidget(this->m_btnAddChat, 0);
    lay->addWidget(this->m_providerCombo, 0);
    lay->addWidget(this->m_sessionCombo, 0);
    lay->addStretch(1);
    lay->addWidget(this->m_btnOpen, 0);
    lay->addWidget(this->m_btnClose, 0);
}

// «+ Add Chat»: новый чат = чистый экран выбора агента.
// Сбрасываем историю и вложения; транспорт не трогаем — иначе убитый
// процесс `opencode acp` пришлось бы поднимать заново.
void AiChatWidget::startNewChat()
{
    // M6: сначала сообщаем контроллеру о новом чате — отмена активной
    // генерации вставляет статус в ТЕКУЩУЮ историю. Только после этого
    // очищаем виджет, иначе «Прервано пользователем» попадал бы в пустой чат.
    emit this->newChatRequested();

    if (this->m_history) this->m_history->clear();
    this->m_historyTokensUsed = 0;
    this->m_transportUsedTokens = -1;
    // Тексты для кнопки «Копировать» относятся к прежнему диалогу — чистим,
    // иначе карта растёт в пределах всей сессии приложения.
    this->m_copyTexts.clear();
    this->m_copySeq = 0;
    // Таблицы-пузыри прежней истории удалены из документа вместе с ним.
    this->m_lastBubble = nullptr;
    this->m_replayTable = nullptr;
    this->m_streamTable = nullptr;
    this->m_streamCursor = QTextCursor();
    this->clearAttachments();
    this->setBusy(false);
    this->refreshTokenMeter();
    // Как в эталонном OpenCode: новый чат = экран сессий, а не повторный
    // «Choose AI Agent» (раньше это вело к повторному initialize и вечному
    // спиннеру «Connecting…» при уже поднятом агенте). Сессия создаётся
    // кнопкой «+ New Session» или первым сообщением.
    this->dismissWelcomeIfShown();
    this->setStage(Stage::Sessions);
}

// ---------------------------------------------------------------------------
//  ② История сообщений (markdown-HTML, скроллится)
// ---------------------------------------------------------------------------
void AiChatWidget::buildHistory()
{
    this->m_history = new QTextBrowser(this);
    this->m_history->setObjectName(QStringLiteral("aiChatHistory"));
    this->m_history->setOpenLinks(false);
    this->m_history->setReadOnly(true);
    // Ссылки в истории: кнопки «Копировать» (href="copy:<id>").
    connect(this->m_history, &QTextBrowser::anchorClicked,
            this, &AiChatWidget::onHistoryAnchorClicked);
    this->m_history->setFrameShape(QFrame::NoFrame);
    this->m_history->setStyleSheet(QStringLiteral(
        "QTextBrowser#aiChatHistory { background:transparent; border:none; padding:12px; }"));
    this->m_history->document()->setDefaultStyleSheet(
        QStringLiteral(
            "body { color:%1; font-size:13px; font-family:%2; }"
            "pre { background:#0d1117; color:#c9d1d9; border-radius:6px; padding:8px;"
            " font-family:'JetBrains Mono','Consolas',monospace; }"
            "code { font-family:'JetBrains Mono','Consolas',monospace; }")
            .arg(QString::fromLatin1(kText), appFontFamilyCss()));
}

// ---------------------------------------------------------------------------
//  ③ + ④ строка вложений и поле ввода с кнопками
// ---------------------------------------------------------------------------
void AiChatWidget::buildInputBar()
{
    // --- ③ Строка вложений (чипы) ---
    this->m_attachmentsWidget = new QWidget(this);
    this->m_attachmentsWidget->setObjectName(QStringLiteral("aiChatAttachments"));
    this->m_attachmentsWidget->setStyleSheet(QStringLiteral(
        "QWidget#aiChatAttachments { background:transparent; }"));
    this->m_attachmentsLayout = new QHBoxLayout(this->m_attachmentsWidget);
    this->m_attachmentsLayout->setContentsMargins(8, 6, 8, 0);
    this->m_attachmentsLayout->setSpacing(6);
    this->m_attachmentsLayout->addStretch(1);

    // --- ④ Поле ввода + нижняя панель кнопок ---
    this->m_inputBottomBar = new QWidget(this);
    this->m_inputBottomBar->setObjectName(QStringLiteral("aiChatInputBar"));
    this->m_inputBottomBar->setStyleSheet(QStringLiteral(
        "QWidget#aiChatInputBar { background:transparent; border:none; }"));

    auto *bar = new QVBoxLayout(this->m_inputBottomBar);
    bar->setContentsMargins(8, 6, 8, 8);
    bar->setSpacing(6);

    // Ввод на всю ширину, растёт по высоте. Рамка принадлежит обёртке
    // m_inputFrame, чтобы поле и кнопки читались как единый блок ввода.
    this->m_input = new QPlainTextEdit(this->m_inputBottomBar);
    this->m_input->setObjectName(QStringLiteral("aiChatInput"));
    this->m_input->setPlaceholderText(QStringLiteral("Type your message..."));
    this->m_input->setFrameShape(QFrame::NoFrame);
    this->m_input->setFixedHeight(44);
    this->m_input->setStyleSheet(QStringLiteral(
        "QPlainTextEdit#aiChatInput { background:transparent; color:%1; border:none;"
        " font-family:%2; font-size:13px; }")
        .arg(QString::fromLatin1(kText), appFontFamilyCss()));

    auto *inputFrame = new QFrame(this->m_inputBottomBar);
    inputFrame->setObjectName(QStringLiteral("aiChatInputFrame"));
    inputFrame->setStyleSheet(QStringLiteral(
        "QFrame#aiChatInputFrame { background:#ffffff; border:1px solid %1;"
        " border-radius:%2px; }"
        "QFrame#aiChatInputFrame:focus-within { border-color:%3; }")
        .arg(QString::fromLatin1(kBorder), QString::number(kCtlRadius),
             QString::fromLatin1(kAccent)));
    auto *inputFrameLay = new QVBoxLayout(inputFrame);
    inputFrameLay->setContentsMargins(8, 6, 8, 6);
    inputFrameLay->setSpacing(6);
    inputFrameLay->addWidget(this->m_input);
    bar->addWidget(inputFrame);

    // Нижний ряд кнопок.
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);

    // Кнопки Build/Plan — вторичные действия (один размер, одна пилюля).
    // «Build» и переключатель режима Plan/Build — разные действия: первый
    // повторяет последний запрос, второй меняет права агента. Совпадающие
    // подписи в одном ряду путали их, поэтому у перегенерации — иконка.
    this->m_btnBuild = new QToolButton(this->m_inputBottomBar);
    this->m_btnBuild->setObjectName(QStringLiteral("aiChatBuildBtn"));
    this->m_btnBuild->setToolTip(QStringLiteral("Повторить последний запрос (перегенерация)"));
    this->m_btnBuild->setCursor(Qt::PointingHandCursor);
    this->m_btnBuild->setStyleSheet(pillStyle());
    setTransportIcon(this->m_btnBuild, QChar(u'↻'), 14);

    // Режим агента: у внешнего агента — комбобокс Plan/Build, у локальной
    // модели — фиксированная надпись «Plan» (правок файлов там нет). Раньше
    // режим был склеен в одну кнопку с текстом «Plan ● Build» и соседствовал
    // со второй кнопкой «Build» — в ряду это читалось как каша.
    this->m_modeCombo = new QComboBox(this->m_inputBottomBar);
    this->m_modeCombo->setObjectName(QStringLiteral("aiChatModeCombo"));
    this->m_modeCombo->setStyleSheet(comboStyle());
    this->m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    this->m_modeCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    this->m_modeCombo->addItem(QStringLiteral("Plan"),
                               AiAgentMode::key(AiAgentMode::Plan));
    this->m_modeCombo->addItem(QStringLiteral("Build"),
                               AiAgentMode::key(AiAgentMode::Build));
    this->m_modeCombo->setToolTip(QStringLiteral(
        "Режим агента: Plan — только анализ и план, Build — правки файлов"));
    connect(this->m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        if (!this->m_modeCombo || index < 0) return;
        const QString key = this->m_modeCombo->itemData(index).toString();
        this->setAgentMode(AiAgentMode::fromKey(key, this->m_agentMode));
        emit this->agentModeChanged(AiAgentMode::key(this->m_agentMode));
    });

    // Локальная модель: то же место занимает надпись «Plan».
    this->m_modeLabel = new QLabel(QStringLiteral("Plan"), this->m_inputBottomBar);
    this->m_modeLabel->setObjectName(QStringLiteral("aiChatModeLabel"));
    this->m_modeLabel->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; background:#fcfcfc; border:1px solid #bdc3c7;"
        " border-radius:3px; padding:0 10px; font-size:12px; }")
        .arg(QString::fromLatin1(kMuted)));
    this->m_modeLabel->setToolTip(QStringLiteral(
        "Локальная модель: доступен только режим Plan (правки файлов недоступны)"));
    this->m_modeLabel->hide();
    this->refreshAgentModeControl();

    this->m_modelCombo = new QComboBox(this->m_inputBottomBar);
    this->m_modelCombo->setObjectName(QStringLiteral("aiChatModelCombo"));
    this->m_modelCombo->setStyleSheet(comboStyle());
    // Модели приходят из настроек агента через setModelList(); до этого —
    // видимая заглушка, а не фейковые названия.
    this->m_modelCombo->setPlaceholderText(QStringLiteral("Модель…"));
    // Подпись модели (`provider/model`) длинная: место в ряду ограничено,
    // elide делает сам QComboBox, полный текст — в подсказке.
    this->m_modelCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    this->m_modelCombo->setMinimumContentsLength(16);
    this->m_modelCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    this->m_modelCombo->setMinimumWidth(140);
    // Ширина подобрана так, чтобы ряд [↻][Plan ∨][модель] … [📎][/][⚙][Send]
    // вставал в одну строку без переносов и без «съедания» кнопок.
    this->m_modelCombo->setMaximumWidth(210);

    // Локальная модель: выпадающий список не нужен — показываем надпись.
    this->m_modelLabel = new QLabel(this->m_inputBottomBar);
    this->m_modelLabel->setObjectName(QStringLiteral("aiChatModelLabel"));
    this->m_modelLabel->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; background:#fcfcfc; border:1px solid #bdc3c7;"
        " border-radius:3px; padding:0 10px; font-size:12px; }")
        .arg(QString::fromLatin1(kText)));
    this->m_modelLabel->hide();

    // Индикатор токенов: полоска + подпись used/total.
    this->m_tokensBar = new QProgressBar(this->m_inputBottomBar);
    this->m_tokensBar->setObjectName(QStringLiteral("aiChatTokensBar"));
    this->m_tokensBar->setTextVisible(false);
    this->m_tokensBar->setFixedHeight(6);
    this->m_tokensBar->setMinimumWidth(90);
    this->m_tokensBar->setMaximumWidth(150);
    this->m_tokensBar->setRange(0, 1000);   // промилле для плавности
    this->m_tokensBar->setValue(0);
    this->m_tokensBar->setToolTip(QStringLiteral("Заполнение контекста"));
    this->m_tokensBar->hide();
    this->m_tokensBar->setStyleSheet(QStringLiteral(
        "QProgressBar { border:none; border-radius:3px; background:#e2e8f0; }"
        "QProgressBar::chunk { border-radius:3px; background:%1; }")
        .arg(QString::fromLatin1(kAccent)));

    this->m_tokensLabel = new QLabel(QStringLiteral("0/0"), this->m_inputBottomBar);
    this->m_tokensLabel->setObjectName(QStringLiteral("aiChatTokensLabel"));
    this->m_tokensLabel->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; font-size:11px; font-family:%2;"
        " padding:0 2px; }")
        .arg(QString::fromLatin1(kMuted), appFontFamilyCss()));
    this->m_tokensLabel->hide();

    this->m_btnAttach = new QToolButton(this->m_inputBottomBar);
    this->m_btnAttach->setObjectName(QStringLiteral("aiChatAttachBtn"));
    this->m_btnAttach->setText(QString());
    this->m_btnAttach->setToolTip(QStringLiteral("Добавить контекст"));
    this->m_btnAttach->setStyleSheet(pillStyle());
    setTransportIcon(this->m_btnAttach, QChar(u'←'), 14);

    // Кнопка быстрых команд («/»), между 📎 и ⚙.
    this->m_btnCommands = new QToolButton(this->m_inputBottomBar);
    this->m_btnCommands->setObjectName(QStringLiteral("aiChatCommandsBtn"));
    this->m_btnCommands->setText(QStringLiteral("/"));
    this->m_btnCommands->setToolTip(QStringLiteral("Быстрые команды"));
    this->m_btnCommands->setStyleSheet(pillStyle());

    this->m_btnSettings = new QToolButton(this->m_inputBottomBar);
    this->m_btnSettings->setObjectName(QStringLiteral("aiChatSettingsBtn"));
    this->m_btnSettings->setToolTip(QStringLiteral("Настройки ИИ"));
    this->m_btnSettings->setStyleSheet(pillStyle());
    setTransportIcon(this->m_btnSettings, QChar(u'⚙'), 14);

    this->m_btnSend = new QPushButton(QStringLiteral("Send"), this->m_inputBottomBar);
    this->m_btnSend->setObjectName(QStringLiteral("aiChatSendBtn"));
    this->m_btnSend->setCursor(Qt::PointingHandCursor);
    // Главное действие: та же высота, что у соседей, шире по горизонтали.
    this->m_btnSend->setMinimumWidth(84);
    this->m_btnSend->setStyleSheet(QStringLiteral(
        "QPushButton { background:%1; color:#ffffff; border:none; border-radius:%3px;"
        " padding:3px 16px;"
        " font-size:12px; font-weight:600;"
        " font-family:%4; }"
        "QPushButton:hover { background:%2; }"
        "QPushButton:pressed { background:#047857; }"
        "QPushButton:disabled { background:#94a3b8; }")
        .arg(QString::fromLatin1(kAccent), QString::fromLatin1(kAccentDark),
             QString::number(kCtlRadius), appFontFamilyCss()));

    // Порядок ряда: [↻][режим][модель]  …  [📎][/][⚙][Send].
    // Все элементы одной высоты kCtlHeight — ряд не «рассыпается».
    // Индикатор контекста — слева, рядом с моделью, чтобы Send всегда
    // стоял у правого края и не «прыгал» при изменении счётчика.
    auto pinHeight = [](QWidget *w, int height) {
        if (w) w->setFixedHeight(height);
    };
    // Кнопки-иконки — квадрат, как в шапке: без этого «↻» уже соседей.
    if (this->m_btnBuild) this->m_btnBuild->setFixedSize(kCtlHeight, kCtlHeight);
    pinHeight(this->m_modeCombo, kCtlHeight);
    pinHeight(this->m_modeLabel, kCtlHeight);
    pinHeight(this->m_modelCombo, kCtlHeight);
    pinHeight(this->m_modelLabel, kCtlHeight);
    for (QToolButton *b : {this->m_btnAttach, this->m_btnCommands, this->m_btnSettings}) {
        if (b) b->setFixedSize(kCtlHeight, kCtlHeight);
    }
    pinHeight(this->m_btnSend, kCtlHeight);

    row->addWidget(this->m_btnBuild, 0);
    row->addWidget(this->m_modeCombo, 0);
    row->addWidget(this->m_modeLabel, 0);
    row->addWidget(this->m_modelCombo, 0);
    row->addWidget(this->m_modelLabel, 0);
    row->addSpacing(2);
    row->addWidget(this->m_tokensBar, 0);
    row->addWidget(this->m_tokensLabel, 0);
    row->addStretch(1);
    row->addWidget(this->m_btnAttach, 0);
    row->addWidget(this->m_btnCommands, 0);
    row->addWidget(this->m_btnSettings, 0);
    row->addWidget(this->m_btnSend, 0);

    bar->addLayout(row);

    // --- Сигналы (пока только эмитятся, логика — следующий шаг) ---
    connect(this->m_btnSend, &QPushButton::clicked, this, &AiChatWidget::onSendClicked);
    connect(this->m_btnBuild, &QToolButton::clicked, this, &AiChatWidget::buildRequested);
    // 📎 открывает меню добавления контекста сразу над кнопкой.
    connect(this->m_btnAttach, &QToolButton::clicked, this, &AiChatWidget::showAttachMenu);
    // «/» открывает меню быстрых команд.
    connect(this->m_btnCommands, &QToolButton::clicked, this, &AiChatWidget::showCommandMenu);
    connect(this->m_btnSettings, &QToolButton::clicked, this, &AiChatWidget::settingsRequested);
    // Подпись пункта сокращена («deepseek-v4.1-flash-1017»), поэтому наружу
    // отдаём полный id из данных пункта.
    connect(this->m_modelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        if (!this->m_modelCombo || index < 0) return;
        const QString id = this->m_modelCombo->itemData(index).toString();
        this->applyModelTooltip();
        emit this->modelChanged(id.isEmpty() ? this->m_modelCombo->itemText(index) : id);
    });

    // Живой пересчёт занятости контекста при вводе текста.
    connect(this->m_input, &QPlainTextEdit::textChanged, this, &AiChatWidget::refreshTokenMeter);

    // Enter/Shift+Enter — по настройке sendOnEnter (см. eventFilter).
    this->m_input->installEventFilter(this);
}

// ---------------------------------------------------------------------------
//  Экран 4: приветствие нового чата
//
//  Показывается после создания новой сессии или «+ Add Chat», пока не ушло
//  первое сообщение. Не дублирует экран выбора агента: это именно «пустой
//  чат» с подсказками и панелью ввода.
// ---------------------------------------------------------------------------
QWidget *AiChatWidget::buildWelcomePage(QWidget *parent)
{
    auto *page = new QWidget(parent);
    page->setObjectName(QStringLiteral("aiChatWelcomePage"));
    page->setStyleSheet(QStringLiteral(
        "QWidget#aiChatWelcomePage { background:%1; }").arg(QString::fromLatin1(kPaneBg)));

    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(24, 24, 24, 24);
    outer->setSpacing(10);
    outer->addStretch(1);

    auto *title = new QLabel(QStringLiteral("Чем могу помочь?"), page);
    title->setObjectName(QStringLiteral("aiChatWelcomeTitle"));
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; font-size:20px; font-weight:600;"
        " font-family:%2; }")
        .arg(QString::fromLatin1(kText), appFontFamilyCss()));
    outer->addWidget(title);

    auto *sub = new QLabel(page);
    sub->setObjectName(QStringLiteral("aiChatWelcomeSubtitle"));
    sub->setAlignment(Qt::AlignCenter);
    sub->setWordWrap(true);
    sub->setText(QStringLiteral("Задайте вопрос, опишите задачу или добавьте контекст "
                                "через 📎 — агент прочитает файлы проекта."));
    sub->setStyleSheet(QStringLiteral("QLabel { color:%1; font-size:12px;"
                                      " font-family:%2; }")
                           .arg(QString::fromLatin1(kMuted), appFontFamilyCss()));
    outer->addWidget(sub);
    outer->addSpacing(8);

    // Примеры-подсказки

    // Примеры-подсказки (клик подставляет текст в поле ввода — без отправки).
    const QStringList hints = {
        QStringLiteral("Объясни структуру этого проекта"),
        QStringLiteral("Найди потенциальные баги в открытом файле"),
        QStringLiteral("Как запустить обучение модели?"),
        QStringLiteral("Напиши тест для выбранной функции"),
    };
    auto *hintBox = new QWidget(page);
    auto *hintLay = new QVBoxLayout(hintBox);
    hintLay->setContentsMargins(0, 0, 0, 0);
    hintLay->setSpacing(6);
    for (const QString &hint : hints) {
        auto *btn = new QPushButton(hint, hintBox);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background:#ffffff; border:1px solid %1; border-radius:6px;"
            " padding:7px 12px; text-align:left; font-size:12px; color:%2;"
            " font-family:%4; }"
            "QPushButton:hover { background:#f8fafc; border-color:%3; }")
            .arg(QString::fromLatin1(kBorder), QString::fromLatin1(kText),
                 QString::fromLatin1(kAccent), appFontFamilyCss()));
        connect(btn, &QPushButton::clicked, this, [this, hint]() {
            if (!this->m_input) return;
            this->m_input->setPlainText(hint);
            this->m_input->setFocus();
            QTextCursor cur = this->m_input->textCursor();
            cur.movePosition(QTextCursor::End);
            this->m_input->setTextCursor(cur);
        });
        hintLay->addWidget(btn);
    }
    auto *hintWrap = new QHBoxLayout;
    hintWrap->addStretch(1);
    hintBox->setMaximumWidth(420);
    hintWrap->addWidget(hintBox, 0);
    hintWrap->addStretch(1);
    outer->addLayout(hintWrap);

    outer->addStretch(2);
    return page;
}

// Приветствие: появляется после создания новой сессии или «+ Add Chat».
// Панель ввода остаётся доступной (живёт внутри страницы чата).
void AiChatWidget::showWelcome()
{
    if (!this->m_history) return;
    // Экран «Connecting…» (← «+ Add Chat») больше не «переживает» сессию:
    // страница приветствия снимает его со стека, иначе поверх чата остаётся
    // спиннер, хотя агент уже готов.
    if (this->m_connectingPage) this->m_connectingPage->setConnecting(false, QString());
    this->setStage(Stage::Welcome);
    if (this->m_welcomePage) this->m_welcomePage->show();
    this->m_history->hide();
    if (this->m_input) {
        this->m_input->clear();
        this->m_input->setFocus();
    }
    this->refreshTokenMeter();
}

void AiChatWidget::dismissWelcomeIfShown()
{
    if (this->m_welcomePage) this->m_welcomePage->hide();
    if (this->m_history) this->m_history->show();
    if (this->m_stage == Stage::Welcome)
        this->setStage(Stage::Chat);
}

// Стартовый сброс при каждом открытии режима ИИ.
// Панель чата создаётся заново при каждом входе, но история/document,
// счётчик токенов и выбор в шапке копятся по ходу работы — при повторном
// открытии это выглядело бы как «продолжение» прошлой сессии. Чистим всё и
// показываем экран выбора агента: дальше пользователь проходит обычный путь
// «агент → подключение → сессии → чат».
void AiChatWidget::resetForNewOpen()
{
    if (this->m_history) {
        this->m_history->clear();
        this->m_history->show();
    }
    if (this->m_input) {
        this->m_input->clear();
        this->m_input->setFocus();
    }
    this->clearAttachments();
    this->m_copySeq = 0;
    this->m_replay = false;
    this->setBusy(false);
    this->setTokenUsage(0, this->m_contextTokenLimit);
    if (this->m_sessionCombo) {
        const QSignalBlocker block(this->m_sessionCombo);
        this->m_sessionCombo->setCurrentIndex(0);
    }
    this->m_sessionId.clear();
    if (this->m_welcomePage) this->m_welcomePage->hide();

    // До выбора агента шапка/панель ввода не нужны (см. refreshHeaderChrome).
    this->setStage(Stage::AgentPicker);
}

// ---------------------------------------------------------------------------
//  Публичный API
// ---------------------------------------------------------------------------
void AiChatWidget::setProjectTitle(const QString &title)
{
    // Текстовой метки в шапке нет: название проекта/чата — в подсказке
    // «Все сессии», чтобы не занимать строку контролов.
    if (this->m_btnOpen && !title.isEmpty())
        this->m_btnOpen->setToolTip(title);
}

void AiChatWidget::setProviderLabel(const QString &provider)
{
    if (!this->m_providerCombo) return;
    for (int i = 0; i < this->m_providerCombo->count(); ++i) {
        const QString data = this->m_providerCombo->itemData(i).toString();
        const QString label = this->m_providerCombo->itemText(i);
        if (label == provider || data == provider) {
            this->m_providerCombo->setCurrentIndex(i);
            break;
        }
    }
}

void AiChatWidget::setModelLabel(const QString &model)
{
    if (!this->m_modelCombo) return;
    int idx = this->m_modelCombo->findData(model, Qt::UserRole);
    if (idx < 0) {
        addModelItem(model);
        idx = this->m_modelCombo->count() - 1;
    }
    // Блокируем сигнал: setModelLabel() — это синхронизация из контроллера
    // (например, агент вернул фактическую модель сессии), а не выбор
    // пользователя. Иначе modelChanged() ушёл бы обратно в контроллер.
    const QSignalBlocker block(this->m_modelCombo);
    this->m_modelCombo->setCurrentIndex(idx);
    this->refreshModelControl();
    this->applyModelTooltip();
}

void AiChatWidget::setModelList(const QStringList &models, const QString &current)
{
    if (!this->m_modelCombo) return;
    const QSignalBlocker block(this->m_modelCombo);

    this->m_modelCombo->clear();
    for (const QString &m : models) addModelItem(m);
    // Текущая модель может отсутствовать в списке агента (например, выбрана
    // в сессии вручную) — добавляем её, чтобы подпись не потерялась.
    if (!current.isEmpty() && this->m_modelCombo->findData(current, Qt::UserRole) < 0)
        addModelItem(current);

    const int idx = this->m_modelCombo->findData(current, Qt::UserRole);
    if (idx >= 0) this->m_modelCombo->setCurrentIndex(idx);
    this->refreshModelControl();
    this->applyModelTooltip();
}

// Модель в ряду ввода: у внешнего агента — комбобокс (модель выбирается),
// у локальной — надпись с текущей моделью (список не нужен). Оба варианта
// занимают одно место, поэтому ряд не перестраивается при смене агента.
void AiChatWidget::refreshModelControl()
{
    const bool hasModels = this->m_modelCombo && this->m_modelCombo->count() > 0;
    if (this->m_modelCombo)
        this->m_modelCombo->setVisible(!this->m_modelIsLocal && hasModels);
    if (this->m_modelLabel) {
        QString text = this->m_modelCombo ? this->m_modelCombo->currentText() : QString();
        if (text.isEmpty() && this->m_modelCombo && this->m_modelCombo->count() > 0)
            text = this->m_modelCombo->itemText(0);
        this->m_modelLabel->setText(text.isEmpty() ? QStringLiteral("Модель…") : text);
        this->m_modelLabel->setToolTip(this->m_modelCombo
                                       ? this->m_modelCombo->toolTip() : QString());
        this->m_modelLabel->setVisible(this->m_modelIsLocal && hasModels);
    }
}

// Режим агента: у внешнего агента — комбобокс Plan/Build, у локальной
// модели — надпись «Plan» (правок файлов там нет). Оба контрола живут в
// одном месте ряда, поэтому при смене агента ряд не «прыгает».
void AiChatWidget::refreshAgentModeControl()
{
    const bool plan = (this->m_agentMode == AiAgentMode::Plan);

    if (this->m_modeCombo) {
        const QSignalBlocker block(this->m_modeCombo);
        const QString key = AiAgentMode::key(this->m_agentMode);
        const int idx = this->m_modeCombo->findData(key);
        if (idx >= 0) this->m_modeCombo->setCurrentIndex(idx);
        this->m_modeCombo->setEnabled(this->m_modeAvailable);
        this->m_modeCombo->setVisible(this->m_modeAvailable);
    }
    if (this->m_modeLabel) {
        this->m_modeLabel->setText(plan ? QStringLiteral("Plan")
                                        : QStringLiteral("Build"));
        this->m_modeLabel->setVisible(!this->m_modeAvailable);
    }
}

void AiChatWidget::setAgentMode(AiAgentMode::Mode mode)
{
    this->m_agentMode = mode;
    this->refreshAgentModeControl();
}

// Ollama: режим только Plan, переключить нельзя. Контрол не исчезает —
// комбобокс заменяется надписью «Plan», чтобы ряд оставался ровным.
void AiChatWidget::setModeAvailable(bool available)
{
    this->m_modeAvailable = available;
    if (!available) this->m_agentMode = AiAgentMode::Plan;
    this->refreshAgentModeControl();
}

void AiChatWidget::setCopyRepliesEnabled(bool enabled)
{
    this->m_copyReplies = enabled;
}

// Ссылка-кнопка «⧉ Копировать» под ответом агента. В QTextBrowser кнопки
// в HTML не работают, поэтому используем якорь copy:<id> и anchorClicked.
void AiChatWidget::appendCopyLink()
{
    if (!this->m_copyReplies || !this->m_history) return;
    if (this->m_streamText.trimmed().isEmpty()) return;

    const int id = ++this->m_copySeq;
    this->m_copyTexts.insert(id, this->m_streamText);

    QTextCursor cur(this->m_history->document());
    cur.movePosition(QTextCursor::End);
    // Ссылка идёт отдельным абзацем, но БЕЗ insertBlock() после неё и с явной
    // прозрачной заливкой — иначе унаследованный фон сообщения растянется
    // на остаток документа.
    cur.insertBlock();
    cur.insertHtml(QStringLiteral(
        "<div style='margin:2px 0 10px 0; background-color:transparent;'>"
        "<a href='copy:%1' style='color:#64748b; font-size:11px;"
        " text-decoration:none; font-family:%2;'>"
        "⧉ Копировать</a></div>").arg(QString::number(id), appFontFamilyCss()));
    this->scrollHistoryToBottom();
}

void AiChatWidget::onHistoryAnchorClicked(const QUrl &url)
{
    if (url.scheme() != QLatin1String("copy")) return;
    bool ok = false;
    const int id = url.path().toInt(&ok);
    if (!ok) return;

    const QString text = this->m_copyTexts.value(id);
    if (text.isEmpty()) return;

    QGuiApplication::clipboard()->setText(text);
    if (this->m_streaming == false && this->m_copyReplies) {
        // Небольшая отметка в статусе — без модальных окон.
        QToolTip::showText(QCursor::pos(), QStringLiteral("Скопировано"));
    }
}

void AiChatWidget::setRecentSessions(const QList<AiSessionInfo> &sessions,
                                     const QString &currentId)
{
    if (!this->m_sessionCombo) return;
    const QSignalBlocker block(this->m_sessionCombo);

    this->m_sessionCombo->clear();
    this->m_sessionCombo->addItem(QStringLiteral("Недавние сессии…"), QString());

    // Ограничиваем список: комбобокс — быстрый доступ, а не замена странице
    // «Сессии» (там полный список с группировкой по каталогам).
    constexpr int kMaxItems = 10;
    int shown = 0;
    for (const AiSessionInfo &s : sessions) {
        if (shown >= kMaxItems) break;
        QString title = s.title.trimmed();
        if (title.isEmpty()) title = s.id;
        if (title.size() > 48) title = title.left(45) + QStringLiteral("…");
        const QString when = s.updatedAt.isValid()
            ? QStringLiteral(" · ") + s.updatedAt.toLocalTime().toString(QStringLiteral("dd.MM HH:mm"))
            : QString();
        this->m_sessionCombo->addItem(title + when, s.id);
        ++shown;
    }

    const int idx = currentId.isEmpty() ? -1 : this->m_sessionCombo->findData(currentId);
    this->m_sessionCombo->setCurrentIndex(idx >= 0 ? idx : 0);

    // Пункт 0 — заглушка; видимость решает refreshHeaderChrome() по тому же
    // правилу (count > 1 и не экран выбора агента), чтобы не было двух истин.
    this->refreshHeaderChrome();
}

void AiChatWidget::setCurrentSessionId(const QString &sessionId)
{
    this->m_sessionId = sessionId;
    if (!this->m_sessionCombo) return;
    const QSignalBlocker block(this->m_sessionCombo);
    const int idx = sessionId.isEmpty() ? -1 : this->m_sessionCombo->findData(sessionId);
    this->m_sessionCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

// ---------------------------------------------------------------------------
//  Вложения: чипы + модель
// ---------------------------------------------------------------------------
static QString iconForKind(AiAttachment::Kind k)
{
    switch (k) {
    case AiAttachment::LocalFile:   return QStringLiteral("📄");
    case AiAttachment::RemoteFile:  return QStringLiteral("🌐");
    case AiAttachment::Text:        return QStringLiteral("📝");
    case AiAttachment::Editor:      return QStringLiteral("📑");
    case AiAttachment::Selection:   return QStringLiteral("✂");
    case AiAttachment::ProjectFile: return QStringLiteral("📁");
    }
    return QStringLiteral("📄");
}

bool AiChatWidget::addAttachment(const AiAttachment &a)
{
    if (!this->m_attachmentsLayout) return false;

    // Дубли не добавляем.
    const QString key = a.dedupKey();
    for (const AiAttachment &ex : std::as_const(this->m_attachments))
        if (ex.dedupKey() == key) return false;

    // Лимит числа вложений.
    if (this->m_attachments.size() >= 8) {
        this->m_history->append(QStringLiteral(
            "<div style='color:#b45309; font-size:12px;'>⚠ Достигнут лимит: не более 8 вложений</div>"));
        return false;
    }

    this->m_attachments.append(a);
    const int index = this->m_attachments.size() - 1;

    auto *chip = new QWidget(this->m_attachmentsWidget);
    chip->setObjectName(QStringLiteral("aiChatChip"));
    chip->setToolTip(a.path.isEmpty() ? a.label : a.path);
    chip->setStyleSheet(QStringLiteral(
        "QWidget#aiChatChip { border:1px solid %1; border-radius:6px; background:#f8fafc; }")
        .arg(QString::fromLatin1(kBorder)));

    auto *l = new QHBoxLayout(chip);
    l->setContentsMargins(8, 2, 4, 2);
    l->setSpacing(4);

    auto *lbl = new QLabel(QStringLiteral("%1 %2").arg(iconForKind(a.kind), a.label), chip);
    lbl->setStyleSheet(QStringLiteral("QLabel { border:none; color:%1; font-size:11px; }")
                           .arg(QString::fromLatin1(kText)));

    auto *close = new QToolButton(chip);
    close->setText(QStringLiteral("×"));
    close->setCursor(Qt::PointingHandCursor);
    close->setToolTip(QStringLiteral("Убрать вложение"));
    close->setStyleSheet(QStringLiteral(
        "QToolButton { border:none; background:transparent; color:#94a3b8; font-weight:bold; }"
        "QToolButton:hover { color:#ef4444; }"));
    // Удаление по актуальному ключу (индексы сдвигаются после удаления).
    const QString dedup = a.dedupKey();
    connect(close, &QToolButton::clicked, this, [this, dedup]() {
        for (int i = 0; i < this->m_attachments.size(); ++i) {
            if (this->m_attachments[i].dedupKey() == dedup) {
                this->removeAttachmentAt(i);
                return;
            }
        }
    });

    l->addWidget(lbl, 0);
    l->addWidget(close, 0);
    chip->setProperty("attachmentKey", dedup);
    this->m_attachmentsLayout->insertWidget(this->m_attachmentsLayout->count() - 1, chip);
    this->refreshAttachmentsVisibility();
    this->refreshTokenMeter();
    Q_UNUSED(index);
    return true;
}

void AiChatWidget::removeAttachmentAt(int index)
{
    if (index < 0 || index >= this->m_attachments.size()) return;
    const QString key = this->m_attachments[index].dedupKey();
    this->m_attachments.removeAt(index);

    // Находим и удаляем соответствующий виджет-чип.
    for (int i = 0; i < this->m_attachmentsLayout->count(); ++i) {
        QLayoutItem *item = this->m_attachmentsLayout->itemAt(i);
        if (!item || !item->widget()) continue;
        if (item->widget()->property("attachmentKey").toString() == key) {
            delete this->m_attachmentsLayout->takeAt(i)->widget();
            break;
        }
    }
    this->refreshAttachmentsVisibility();
    this->refreshTokenMeter();
}

void AiChatWidget::clearAttachments()
{
    for (const AiAttachment &a : std::as_const(this->m_attachments)) {
        for (int i = 0; i < this->m_attachmentsLayout->count(); ++i) {
            QLayoutItem *item = this->m_attachmentsLayout->itemAt(i);
            if (item && item->widget()
                && item->widget()->property("attachmentKey").toString() == a.dedupKey()) {
                delete this->m_attachmentsLayout->takeAt(i)->widget();
                break;
            }
        }
    }
    this->m_attachments.clear();
    this->refreshAttachmentsVisibility();
    this->refreshTokenMeter();
}

void AiChatWidget::setEditorSelectionAvailable(bool hasSelection)
{
    this->m_selectionAvailable = hasSelection;
}

void AiChatWidget::setEditorAvailable(bool hasEditor)
{
    this->m_editorAvailable = hasEditor;
}

void AiChatWidget::setProjectRoot(const QString &root)
{
    this->m_projectRoot = root;
    // Корень страницы сессий должен меняться вместе с проектом. Раньше он
    // приходил только из setSessionsProjectRoot() (вызывается при подключении
    // агента), поэтому после открытия другого проекта/файла экран сессий
    // продолжал группировать список по прежнему каталогу — «Startup Project»
    // показывал не тот проект (сценарии «чат до/после открытия файла»).
    if (this->m_sessionsPage) this->m_sessionsPage->setProjectRoot(root);
}

// ---------------------------------------------------------------------------
//  Меню «Добавить контекст» (кнопка 📎)
// ---------------------------------------------------------------------------
void AiChatWidget::showAttachMenu()
{
    if (!this->m_btnAttach) return;

    // IDE обновит доступность пунктов (редактор/выделение/проект) синхронно.
    emit attachMenuAboutToOpen();

    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("aiChatAttachMenu"));
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background:#ffffff; border:1px solid %1; border-radius:8px; padding:6px; }"
        "QMenu::item { padding:6px 18px; border-radius:4px; color:%2; font-size:12px; }"
        "QMenu::item:selected { background:#e0f2fe; color:#0f172a; }"
        "QMenu::item:disabled { color:#9ca3af; }"
        "QMenu::separator { height:1px; background:%1; margin:4px 8px; }")
        .arg(QString::fromLatin1(kBorder), QString::fromLatin1(kText)));

    QAction *aFile    = menu->addAction(QStringLiteral("Add File…"));
    QAction *aRemote  = menu->addAction(QStringLiteral("Add Remote File…"));
    QAction *aText    = menu->addAction(QStringLiteral("Add Text…"));
    menu->addSeparator();
    QAction *aEditor    = menu->addAction(QStringLiteral("Current Editor"));
    QAction *aSelection = menu->addAction(QStringLiteral("Selection in Editor"));
    menu->addSeparator();
    QAction *aProject = menu->addAction(QStringLiteral("Files in Project…"));

    aEditor->setEnabled(this->m_editorAvailable && this->m_attachSelection);
    aSelection->setEnabled(this->m_selectionAvailable && this->m_attachSelection);
    aProject->setEnabled(!this->m_projectRoot.isEmpty());

    connect(aFile,      &QAction::triggered, this, &AiChatWidget::attachLocalFiles);
    connect(aRemote,    &QAction::triggered, this, &AiChatWidget::attachRemoteFile);
    connect(aText,      &QAction::triggered, this, &AiChatWidget::attachText);
    connect(aEditor,    &QAction::triggered, this, &AiChatWidget::attachCurrentEditor);
    connect(aSelection, &QAction::triggered, this, &AiChatWidget::attachSelection);
    connect(aProject,   &QAction::triggered, this, &AiChatWidget::attachProjectFile);

    // Меню всплывает над кнопкой, как на макете.
    const QPoint btnTopLeft = this->m_btnAttach->mapToGlobal(QPoint(0, 0));
    const QSize hint = menu->sizeHint();
    QPoint pos(btnTopLeft.x() - hint.width() + this->m_btnAttach->width(),
               btnTopLeft.y() - hint.height() - 4);
    // Не вылезаем за левую границу экрана.
    if (pos.x() < 0) pos.setX(4);

    menu->exec(pos);
    delete menu;
}

// ---------------------------------------------------------------------------
//  Меню быстрых команд (кнопка «/»)
// ---------------------------------------------------------------------------
void AiChatWidget::setQuickCommands(const QList<AiQuickCommand> &cmds)
{
    this->m_commands = cmds;
}

// ---------------------------------------------------------------------------
//  Настройки ИИ → виджет
// ---------------------------------------------------------------------------
void AiChatWidget::setAutoScroll(bool enabled)
{
    this->m_autoScroll = enabled;
}

void AiChatWidget::setSendOnEnter(bool enabled)
{
    this->m_sendOnEnter = enabled;
    if (this->m_input)
        this->m_input->setToolTip(enabled
            ? QStringLiteral("Enter — отправить, Shift+Enter — перенос строки")
            : QStringLiteral("Enter — перенос строки, Ctrl+Enter — отправить"));
}

void AiChatWidget::setMaxFileLines(int lines)
{
    if (lines > 0) this->m_maxFileLines = lines;
}

void AiChatWidget::setAttachSelectionEnabled(bool enabled)
{
    this->m_attachSelection = enabled;
}

void AiChatWidget::setGenerationHints(double temperature, int timeoutSec)
{
    this->m_temperature = temperature;
    this->m_timeoutSec  = timeoutSec;
    this->applyModelTooltip();
}

void AiChatWidget::setSystemPrompt(const QString &prompt)
{
    this->m_systemPrompt = prompt;
    // Системный промпт не пишем в поле ввода за пользователя — он передаётся
    // агенту как отдельный контекст (см. AiChatController::sendPrompt).
}

// Модель приходит строкой «provider/family/name». В свёрнутом комбобоксе
// места мало, поэтому показываем последний сегмент, а полный id храним в
// Qt::UserRole (поиск/синхронизация) и в подсказке.
void AiChatWidget::addModelItem(const QString &model)
{
    if (!this->m_modelCombo || model.isEmpty()) return;

    QString shortText = model;
    const int slash = model.lastIndexOf(QLatin1Char('/'));
    if (slash >= 0 && slash + 1 < model.size())
        shortText = model.mid(slash + 1);

    this->m_modelCombo->addItem(shortText, model);
    this->m_modelCombo->setItemData(this->m_modelCombo->count() - 1,
                                    model, Qt::ToolTipRole);
}

void AiChatWidget::applyModelTooltip()
{
    if (!this->m_modelCombo) return;
    QStringList hint;
    const int idx = this->m_modelCombo->currentIndex();
    const QString modelId = idx >= 0
        ? this->m_modelCombo->itemData(idx).toString()
        : QString();
    if (!modelId.isEmpty())
        hint << QStringLiteral("Модель: %1").arg(modelId);
    hint << QStringLiteral("temperature %1").arg(this->m_temperature, 0, 'f', 1);
    if (this->m_timeoutSec > 0)
        hint << QStringLiteral("timeout %1 с").arg(this->m_timeoutSec);
    if (!this->m_systemPrompt.trimmed().isEmpty())
        hint << QStringLiteral("системный промпт задан");
    this->m_modelCombo->setToolTip(hint.join(QStringLiteral(" · ")));
}

void AiChatWidget::scrollHistoryToBottom(bool force)
{
    if (!this->m_history) return;
    if (!force && !this->m_autoScroll) return;
    QScrollBar *sb = this->m_history->verticalScrollBar();
    sb->setValue(sb->maximum());
}

bool AiChatWidget::eventFilter(QObject *watched, QEvent *event)
{
    // Enter (без Shift/Ctrl) — отправить, если включено sendOnEnter.
    // Ctrl+Enter отправляет всегда — удобно при отключённом sendOnEnter.
    if (watched == this->m_input && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        const bool isEnter = (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter);
        if (isEnter) {
            const Qt::KeyboardModifiers mods = ke->modifiers();
            const bool hasCtrl  = mods.testFlag(Qt::ControlModifier);
            const bool hasShift = mods.testFlag(Qt::ShiftModifier);
            const bool shouldSend = hasCtrl || (this->m_sendOnEnter && !hasShift);
            if (shouldSend) {
                this->onSendClicked();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AiChatWidget::showCommandMenu()
{
    if (!this->m_btnCommands) return;

    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("aiChatCommandMenu"));
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background:#ffffff; border:1px solid %1; border-radius:8px; padding:6px; }"
        "QMenu::item { padding:6px 18px; border-radius:4px; color:%2; font-size:12px; }"
        "QMenu::item:selected { background:#e0f2fe; color:#0f172a; }"
        "QMenu::item:disabled { color:#9ca3af; }")
        .arg(QString::fromLatin1(kBorder), QString::fromLatin1(kText)));

    // Команды из настроек; если их нет — подсказка.
    QList<AiQuickCommand> cmds = this->m_commands;
    if (cmds.isEmpty()) {
        // Минимальный дефолт, если настройки ещё не загружены.
        cmds = {
            AiQuickCommand{QStringLiteral("init"),
                           QStringLiteral("Проанализируй структуру проекта и опиши ключевые модули.")},
            AiQuickCommand{QStringLiteral("review"),
                           QStringLiteral("Проверь код на баги и предложи исправления.")},
            AiQuickCommand{QStringLiteral("report"),
                           QStringLiteral("Сформируй краткий отчёт о состоянии проекта.")},
        };
    }

    for (const AiQuickCommand &c : std::as_const(cmds)) {
        QAction *act = menu->addAction(c.name);
        connect(act, &QAction::triggered, this, [this, c]() {
            this->insertCommand(c.name, c.prompt);
        });
    }

    // Всплывает над кнопкой (как меню вложений).
    const QPoint btnTopLeft = this->m_btnCommands->mapToGlobal(QPoint(0, 0));
    const QSize hint = menu->sizeHint();
    QPoint pos(btnTopLeft.x() - hint.width() + this->m_btnCommands->width(),
               btnTopLeft.y() - hint.height() - 4);
    if (pos.x() < 0) pos.setX(4);

    menu->exec(pos);
    delete menu;
}

void AiChatWidget::insertCommand(const QString &name, const QString &prompt)
{
    if (!this->m_input) return;

    // Подставляем текст промпта в поле ввода; имя команды — в начало строки.
    QString body = prompt.trimmed();
    if (body.isEmpty()) body = QStringLiteral("/") + name;

    const QString current = this->m_input->toPlainText();
    QString newText = body;
    if (!current.trimmed().isEmpty()) {
        newText = current + QLatin1Char('\n') + body;
    }
    this->m_input->setPlainText(newText);

    // Курсор в конец, фокус в поле.
    QTextCursor cur = this->m_input->textCursor();
    cur.movePosition(QTextCursor::End);
    this->m_input->setTextCursor(cur);
    this->m_input->setFocus();
}

// ---------------------------------------------------------------------------
//  Пункты меню
// ---------------------------------------------------------------------------
bool AiChatWidget::readLocalFile(const QString &path, QString *out, bool *truncated) const
{
    if (truncated) *truncated = false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    const int maxLines = this->m_maxFileLines;
    QString text;
    QTextStream ts(&f);
    int n = 0;
    while (!ts.atEnd() && n < maxLines) {
        text += ts.readLine() + QLatin1Char('\n');
        ++n;
    }
    if (truncated) *truncated = !ts.atEnd();
    f.close();

    if (out) *out = text;
    return true;
}

void AiChatWidget::attachLocalFiles()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Добавить файлы в контекст чата"),
        QDir::homePath(),
        QStringLiteral("Все файлы (*);;Код (*.py *.cpp *.h *.js *.ts *.json);;Текст (*.txt *.md)"));
    for (const QString &path : files) {
        AiAttachment a;
        a.kind = AiAttachment::LocalFile;
        a.path = path;
        a.label = QFileInfo(path).fileName();

        bool truncated = false;
        this->readLocalFile(path, &a.content, &truncated);
        a.bytes = QFileInfo(path).size();
        if (truncated) a.label += QStringLiteral(" (обрезан)");

        this->addAttachment(a);
    }
}

void AiChatWidget::attachRemoteFile()
{
    bool ok = false;
    const QString url = QInputDialog::getText(
        this, QStringLiteral("Файл по ссылке"),
        QStringLiteral("Введите URL (http/https):"),
        QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || url.isEmpty()) return;

    static const QRegularExpression re(QStringLiteral("^https?://\\S+$"),
                                       QRegularExpression::CaseInsensitiveOption);
    if (!re.match(url).hasMatch()) {
        this->m_history->append(QStringLiteral(
            "<div style='color:#ef4444; font-size:12px;'>⚠ Некорректный URL: %1</div>")
            .arg(url.toHtmlEscaped()));
        return;
    }

    // Скачиваем сразу (по решению пользователя).
    auto *nam = new QNetworkAccessManager(this);
    auto *req = new QNetworkRequest(QUrl(url));
    req->setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                      QNetworkRequest::NoLessSafeRedirectPolicy);
    req->setTransferTimeout(15000);

    auto *reply = nam->get(*req);
    const QString host = req->url().host();

    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, url, host]() {
        if (reply->error() != QNetworkReply::NoError) {
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            this->m_history->append(QStringLiteral(
                "<div style='color:#ef4444; font-size:12px;'>⚠ Не удалось скачать %1: %2</div>")
                .arg(url.toHtmlEscaped(),
                     code > 0 ? QStringLiteral("HTTP %1").arg(code) : reply->errorString()));
            reply->deleteLater();
            nam->deleteLater();
            return;
        }

        const QByteArray raw = reply->readAll();
        reply->deleteLater();
        nam->deleteLater();

        AiAttachment a;
        a.kind    = AiAttachment::RemoteFile;
        a.path    = url;
        a.label   = host;
        a.content = QString::fromUtf8(raw.left(200 * 1024));
        a.bytes   = raw.size();
        this->addAttachment(a);
    });
}

void AiChatWidget::attachText()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Добавить текст в контекст"));
    dlg.resize(520, 340);
    dlg.setStyleSheet(QStringLiteral("QDialog { background:#ffffff; }"));

    auto *lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(12, 12, 12, 10);
    auto *lbl = new QLabel(QStringLiteral("Текст, который будет передан модели как контекст:"), &dlg);
    lbl->setStyleSheet(QStringLiteral("QLabel { color:%1; font-size:12px; }")
                           .arg(QString::fromLatin1(kText)));
    auto *edit = new QPlainTextEdit(&dlg);
    edit->setPlaceholderText(QStringLiteral("Вставьте или введите текст…"));
    edit->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { border:1px solid %1; border-radius:6px; padding:4px;"
        " font-family:%3; font-size:12px; color:%2; }")
        .arg(QString::fromLatin1(kBorder), QString::fromLatin1(kText),
             appFontFamilyCss()));

    auto *btns = new QHBoxLayout;
    btns->addStretch(1);
    auto *cancel = new QPushButton(QStringLiteral("Отмена"), &dlg);
    auto *okBtn  = new QPushButton(QStringLiteral("Добавить"), &dlg);
    okBtn->setDefault(true);
    okBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:%1; color:#ffffff; border:none; border-radius:6px;"
        " padding:5px 14px; font-weight:600; }").arg(QString::fromLatin1(kAccent)));
    btns->addWidget(cancel, 0);
    btns->addWidget(okBtn, 0);
    connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(okBtn,  &QPushButton::clicked, &dlg, &QDialog::accept);

    lay->addWidget(lbl, 0);
    lay->addWidget(edit, 1);
    lay->addLayout(btns);

    if (dlg.exec() != QDialog::Accepted) return;
    const QString text = edit->toPlainText();
    if (text.trimmed().isEmpty()) return;

    AiAttachment a;
    a.kind    = AiAttachment::Text;
    a.content = text;
    a.label   = QStringLiteral("Текст (%1 стр.)").arg(text.count(QLatin1Char('\n')) + 1);
    a.bytes   = text.toUtf8().size();
    this->addAttachment(a);
}

void AiChatWidget::attachCurrentEditor()
{
    if (!this->m_attachSelection) return;
    emit editorContextRequested(false);   // IDE ответит deliverEditorContext()
}

void AiChatWidget::attachSelection()
{
    if (!this->m_attachSelection) return;
    emit editorContextRequested(true);
}

void AiChatWidget::attachProjectFile()
{
    const QString dir = this->m_projectRoot.isEmpty() ? QDir::homePath()
                                                      : this->m_projectRoot;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Файл из проекта"), dir,
        QStringLiteral("Код и конфиги (*.py *.cpp *.h *.hpp *.json *.md *.txt *.ui *.toml *.yaml *.yml);;Все файлы (*)"));
    if (path.isEmpty()) return;

    AiAttachment a;
    a.kind = AiAttachment::ProjectFile;
    a.path = path;
    a.label = QFileInfo(path).fileName();

    bool truncated = false;
    this->readLocalFile(path, &a.content, &truncated);
    a.bytes = QFileInfo(path).size();
    if (truncated) a.label += QStringLiteral(" (обрезан)");

    this->addAttachment(a);
}

void AiChatWidget::deliverEditorContext(const QString &path, const QString &fullText,
                                        const QString &selection, bool wantSelection)
{
    if (wantSelection) {
        if (selection.isEmpty()) return;
        AiAttachment a;
        a.kind    = AiAttachment::Selection;
        a.path    = path;
        a.content = selection;
        a.label   = QStringLiteral("%1 — выделение (%2 стр.)")
                        .arg(QFileInfo(path).fileName())
                        .arg(selection.count(QLatin1Char('\n')) + 1);
        a.bytes   = selection.toUtf8().size();
        this->addAttachment(a);
        return;
    }

    // Текущий файл целиком, с обрезкой по лимиту строк.
    QString text = fullText;
    bool truncated = false;
    const int maxLines = this->m_maxFileLines;
    const QStringList lines = text.split(QLatin1Char('\n'));
    if (lines.size() > maxLines) {
        text = lines.mid(0, maxLines).join(QLatin1Char('\n'));
        truncated = true;
    }

    AiAttachment a;
    a.kind    = AiAttachment::Editor;
    a.path    = path;
    a.content = text;
    a.label   = QFileInfo(path).fileName() + (truncated ? QStringLiteral(" (обрезан)") : QString());
    a.bytes   = text.toUtf8().size();
    this->addAttachment(a);
}

// ---------------------------------------------------------------------------
//  Учёт токенов: оценка, пересчёт, цветовая индикация
// ---------------------------------------------------------------------------
int AiChatWidget::estimateTokens(const QString &text)
{
    if (text.isEmpty()) return 0;
    // Грубая, но устойчивая оценка: ≈4 символа на токен (BPE-подобные модели),
    // с минимум 1 токеном на непустой ввод.
    const int t = (text.size() + 3) / 4;
    return qMax(1, t);
}

int AiChatWidget::historyTokens() const
{
    return this->m_historyTokensUsed;
}

int AiChatWidget::attachmentTokens() const
{
    int total = 0;
    for (const AiAttachment &a : this->m_attachments) {
        total += estimateTokens(a.content);
        total += estimateTokens(a.label) + 4;   // обвязка заголовка вложения
    }
    return total;
}

void AiChatWidget::setContextTokenLimit(int tokens)
{
    if (tokens <= 0) return;
    this->m_contextTokenLimit = tokens;
    this->refreshTokenMeter();
}

bool AiChatWidget::isContextOverflow() const
{
    if (this->m_contextTokenLimit <= 0) return false;
    return this->m_usedTokens >= qRound(this->m_contextTokenLimit * 0.95);
}

void AiChatWidget::refreshTokenMeter()
{
    const int inputTokens = this->m_input ? estimateTokens(this->m_input->toPlainText()) : 0;

    // Оценка по истории (текст) — основа.
    const int historyEstimate = this->m_historyTokensUsed;

    this->m_usedTokens = historyEstimate
                       + this->attachmentTokens()
                       + inputTokens;

    // M3: если транспорт дал точный usage — он главнее оценки, но только
    // пока история не «переросла» его (иначе показали бы заниженное число).
    if (this->m_transportUsedTokens >= 0)
        this->m_usedTokens = qMax(this->m_usedTokens, this->m_transportUsedTokens);

    const int total = qMax(1, this->m_contextTokenLimit);

    // Прогрессбар в промилле — плавно, без рывков при малых значениях.
    if (this->m_tokensBar) {
        const double ratio = double(this->m_usedTokens) / double(total);
        this->m_tokensBar->setValue(qBound(0, qRound(ratio * 1000.0), 1000));
        this->m_tokensBar->setToolTip(
            QStringLiteral("Контекст: %1 из %2 токенов (%3%)")
                .arg(this->m_usedTokens).arg(total)
                .arg(qRound(ratio * 100.0)));
    }

    this->updateTokenMeterStyle();

    if (this->m_tokensLabel) {
        // Формат как на макете: «130.1K/200.0K» для больших, иначе точные числа.
        auto fmt = [](int v) -> QString {
            if (v >= 10000) return QStringLiteral("%1K").arg(QString::number(v / 1000.0, 'f', 1));
            return QString::number(v);
        };
        this->m_tokensLabel->setText(
            QStringLiteral("%1/%2").arg(fmt(this->m_usedTokens), fmt(total)));
        // Пока контекст не начали заполнять, место в ряду не тратим.
        this->m_tokensLabel->setVisible(this->m_usedTokens > 0);
    }
    const bool showMeter = (this->m_usedTokens > 0 && this->m_contextTokenLimit > 0);
    if (this->m_tokensBar) this->m_tokensBar->setVisible(showMeter);
}

void AiChatWidget::updateTokenMeterStyle()
{
    if (!this->m_tokensBar) return;

    const int total = qMax(1, this->m_contextTokenLimit);
    const double ratio = double(this->m_usedTokens) / double(total);

    // Цвет: зелёный → жёлтый (75%) → красный (95%).
    QString chunk;
    QString labelColor;
    if (ratio >= 0.95) {
        chunk      = QStringLiteral("#ef4444");   // красный
        labelColor = QStringLiteral("#ef4444");
    } else if (ratio >= 0.75) {
        chunk      = QStringLiteral("#f59e0b");   // жёлтый
        labelColor = QStringLiteral("#b45309");
    } else {
        chunk      = QString::fromLatin1(kAccent); // зелёный
        labelColor = QString::fromLatin1(kMuted);
    }

    this->m_tokensBar->setStyleSheet(QStringLiteral(
        "QProgressBar { border:none; background:#e2e8f0; border-radius:3px;"
        " min-height:6px; max-height:6px; }"
        "QProgressBar::chunk { background:%1; border-radius:3px; }").arg(chunk));

    if (this->m_tokensLabel)
        this->m_tokensLabel->setStyleSheet(QStringLiteral(
            "QLabel { color:%1; font-size:11px; font-family:%3;"
            " padding:0 2px; font-weight:%2; }")
            .arg(labelColor, ratio >= 0.95 ? QStringLiteral("600")
                                           : QStringLiteral("400"),
                 appFontFamilyCss()));
}

void AiChatWidget::appendSystemNotice(const QString &html, const char *accentColor)
{
    if (!this->m_history) return;
    this->m_history->append(QStringLiteral(
        "<div style='margin:8px 0; padding:10px 14px; background:#fffbeb;"
        " border:1px solid %1; border-left:3px solid %1; border-radius:8px;"
        " color:#7c2d12; font-size:12px;'>%2</div>")
        .arg(QString::fromLatin1(accentColor), html));
}

bool AiChatWidget::checkContextBeforeSend()
{
    if (!this->isContextOverflow()) return true;

    const int total = qMax(1, this->m_contextTokenLimit);

    // Предложение действий: обрезать вложения / очистить контекст.
    this->appendSystemNotice(
        QStringLiteral(
            "<b>⚠ Контекст почти заполнен</b><br>"
            "Занято <b>%1</b> из <b>%2</b> токенов (%3%).<br>"
            "Запрос отправлен с усечённым контекстом: вложения сокращены, "
            "старые сообщения истории — обрезаны. Очистите вложения (📎 → ×) "
            "или начните новую сессию для полного окна.")
            .arg(this->m_usedTokens).arg(total)
            .arg(qRound(100.0 * this->m_usedTokens / total)),
        "#f59e0b");

    // Усечение: оставляем только последние вложения, чтобы уложиться в лимит.
    int budget = qRound(total * 0.8);
    // Оставляем историю (приоритет диалога), вычитаем вложения с конца.
    QList<AiAttachment> keep;
    int used = this->m_historyTokensUsed;
    for (const AiAttachment &a : this->m_attachments) {
        const int t = estimateTokens(a.content) + estimateTokens(a.label) + 4;
        if (used + t <= budget) { keep.append(a); used += t; }
    }
    if (keep.size() != this->m_attachments.size()) {
        const int dropped = this->m_attachments.size() - keep.size();
        this->m_attachments = keep;
        // Перерисовываем чипы.
        this->clearAttachments();
        for (const AiAttachment &a : std::as_const(keep)) this->addAttachment(a);
        this->appendSystemNotice(
            QStringLiteral("Убрано вложений для укладки в лимит: <b>%1</b>").arg(dropped),
            "#f59e0b");
    }
    this->refreshTokenMeter();
    return true;   // отправка разрешена, но с усечённым контекстом
}

// Занятость контекста по данным транспорта (usage сессии). НЕ перетирает
// m_historyTokensUsed: это другая величина (текст истории), и следующий же
// refreshTokenMeter() пересчитал бы её обратно — давая «скачок» прогрессбара.
void AiChatWidget::setTokenUsage(int used, int total)
{
    if (total > 0 && total != this->m_contextTokenLimit) {
        this->m_contextTokenLimit = total;
    }
    if (used >= 0) {
        // Показываем usage как «занято», но токены истории сохраняем отдельно:
        // после «Стоп»/реплея история остаётся источником истины.
        this->m_transportUsedTokens = used;
        this->refreshTokenMeter();
    }
}

// ---------------------------------------------------------------------------
//  Вёрстка сообщений на QTextTable
//
//  Почему не div+CSS: QTextDocument не поддерживает margin/border-radius и
//  схлопывает вложенные div в один абзац, а background абзаца наследуется
//  всеми следующими абзацами до конца документа. Таблица 1x1 даёт настоящий
//  пузырь с padding и рамкой, а ширина/выравнивание задаются таблицей-обёрткой.
// ---------------------------------------------------------------------------
QTextTable *AiChatWidget::insertMessageBubble(bool fromUser)
{
    if (!this->m_history) return nullptr;

    QTextCursor cur(this->m_history->document());
    cur.movePosition(QTextCursor::End);
    // Разделитель между сообщениями — до пузыря.
    if (!this->m_history->document()->isEmpty()) cur.insertBlock();

    // Обёртка: две колонки — «пустой спейсер» и «пузырь». Так облачко
    // пользователя занимает ~70% ширины и прижато вправо, ответ агента —
    // до 88% и прижат влево. (QTextTable не умеет margin CSS — проверено.)
    QTextTableFormat wrapFmt;
    wrapFmt.setBorder(0);
    wrapFmt.setCellPadding(0);
    wrapFmt.setCellSpacing(0);
    wrapFmt.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    QTextTable *wrap = cur.insertTable(1, 2, wrapFmt);

    QTextTableFormat colFmt = wrapFmt;
    QVector<QTextLength> widths;
    if (fromUser) {
        widths << QTextLength(QTextLength::PercentageLength, 30)
               << QTextLength(QTextLength::PercentageLength, 70);
    } else {
        widths << QTextLength(QTextLength::PercentageLength, 88)
               << QTextLength(QTextLength::PercentageLength, 12);
    }
    colFmt.setColumnWidthConstraints(widths);
    wrap->setFormat(colFmt);

    const int col = fromUser ? 1 : 0;
    QTextCursor inner(wrap->cellAt(0, col).firstCursorPosition());

    // Сам пузырь: 1x1; у пользователя — серый фон и внутренние отступы.
    QTextTableFormat bubbleFmt;
    bubbleFmt.setBorder(0);
    bubbleFmt.setCellPadding(fromUser ? 8 : 2);
    bubbleFmt.setCellSpacing(0);
    bubbleFmt.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    QTextTable *bubble = inner.insertTable(1, 1, bubbleFmt);
    bubble->setFormat(bubbleFmt);

    QTextTableCell cell = bubble->cellAt(0, 0);
    QTextCharFormat cellFmt = cell.format();
    cellFmt.setBackground(fromUser ? QColor(QStringLiteral("#e2e8f0"))
                                   : QColor(Qt::transparent));
    cell.setFormat(cellFmt);

    return bubble;
}

QTextCursor AiChatWidget::bubbleBodyCursor(QTextTable *bubble)
{
    if (!bubble || bubble->rows() < 1) return QTextCursor();
    return bubble->cellAt(0, 0).firstCursorPosition();
}

void AiChatWidget::appendMessage(const QString &html, bool fromUser)
{
    if (!this->m_history) return;

    QTextTable *bubble = this->insertMessageBubble(fromUser);
    if (!bubble) return;
    this->m_lastBubble = bubble;

    QTextCursor body = this->bubbleBodyCursor(bubble);

    // Заголовок роли: «Вы» (справа) / «● Агент» (слева, зелёная лампочка).
    QTextBlockFormat headFmt;
    headFmt.setAlignment(fromUser ? Qt::AlignRight : Qt::AlignLeft);
    headFmt.setBottomMargin(2);

    QTextCharFormat roleFmt;
    roleFmt.setForeground(QColor(QString::fromLatin1(kMuted)));
    roleFmt.setFontWeight(QFont::DemiBold);
    roleFmt.setFontPointSize(8.5);

    QTextCharFormat lampFmt = roleFmt;
    if (!fromUser) {
        lampFmt.setForeground(QColor(QStringLiteral("#10b981")));
        body.setBlockFormat(headFmt);
        body.insertText(QStringLiteral("● "), lampFmt);
        body.insertText(QStringLiteral("Агент"), roleFmt);
    } else {
        body.setBlockFormat(headFmt);
        body.insertText(QStringLiteral("Вы"), roleFmt);
    }

    // Тело сообщения — отдельным абзацем с выравниванием по роли.
    // Формат сбрасываем: новый абзац иначе наследует цвет роли/лампочки.
    QTextBlockFormat bodyFmt;
    bodyFmt.setAlignment(fromUser ? Qt::AlignRight : Qt::AlignLeft);
    body.insertBlock(bodyFmt, QTextCharFormat());

    if (fromUser) {
        // Пользовательский текст вставляем как plain: HTML от него не ждём,
        // а toHtmlEscaped() уже применён контроллером.
        body.insertText(html);
    } else {
        // Ответ агента — HTML (markdown).
        body.insertHtml(html);
    }

    this->scrollHistoryToBottom();

    // Учитываем текст сообщения в истории контекста.
    const QString plain = fromUser ? html : QTextDocumentFragment::fromHtml(html).toPlainText();
    this->m_historyTokensUsed += estimateTokens(plain) + 4;
    this->refreshTokenMeter();
}

// ---------------------------------------------------------------------------
//  Стриминг ответа агента
//
//  Пузырь агента создаётся сразу при старте генерации, дельты дописываются в
//  конец документа. Чтобы не перестраивать весь HTML на каждый фрагмент,
//  текст хранится как plain (он всё равно показывается как есть), а по
//  завершении пузырь считается в истории токенов.
// ---------------------------------------------------------------------------
void AiChatWidget::beginStreamingMessage()
{
    if (!this->m_history) return;
    this->dismissWelcomeIfShown();

    // Ответ агента — таблица-пузырь; дельты идут в курсор её ячейки.
    QTextTable *bubble = this->insertMessageBubble(false);
    if (!bubble) return;

    QTextCursor body = this->bubbleBodyCursor(bubble);

    QTextBlockFormat headFmt;
    headFmt.setAlignment(Qt::AlignLeft);
    headFmt.setBottomMargin(2);

    QTextCharFormat lampFmt;
    lampFmt.setForeground(QColor(QStringLiteral("#10b981")));
    lampFmt.setFontWeight(QFont::Bold);
    lampFmt.setFontPointSize(8.5);

    QTextCharFormat roleFmt;
    roleFmt.setForeground(QColor(QString::fromLatin1(kMuted)));
    roleFmt.setFontWeight(QFont::DemiBold);
    roleFmt.setFontPointSize(8.5);

    body.setBlockFormat(headFmt);
    body.insertText(QStringLiteral("● "), lampFmt);
    body.insertText(QStringLiteral("Агент"), roleFmt);

    // Новый абзац наследует char-format предыдущего, поэтому цвет лампочки
    // и «Агент» иначе переносится на текст ответа. Сбрасываем формат явно.
    QTextBlockFormat bodyFmt;
    bodyFmt.setAlignment(Qt::AlignLeft);
    body.insertBlock(bodyFmt, QTextCharFormat());

    this->m_streamTable = bubble;
    this->m_streamCursor = body;
    this->m_streaming      = true;
    this->m_streamStarted  = true;
    this->m_streamText.clear();

    this->setBusy(true);
    this->refreshTokenMeter();
    this->scrollHistoryToBottom();
}

void AiChatWidget::appendStreamDelta(const QString &delta)
{
    if (!this->m_history || delta.isEmpty()) return;

    if (!this->m_streaming) this->beginStreamingMessage();

    this->m_streamText.append(delta);
    // Текст идёт в текущий абзац ячейки; переносы строк внутри дельты
    // создают новые абзацы средствами документа, без ручного insertBlock().
    this->m_streamCursor.insertText(delta);

    this->scrollHistoryToBottom();
}

void AiChatWidget::finishStreamingMessage(const QString &errorText)
{
    if (!this->m_streaming) return;
    this->m_streaming     = false;
    this->m_streamStarted = false;

    // Статусы и «Копировать» живут ВНЕ пузыря ответа — новым абзацем после
    // таблицы. Так фон/рамка пузыря не могут на них распространиться.
    if (!errorText.isEmpty()) {
        QTextCursor tail(this->m_history->document());
        tail.movePosition(QTextCursor::End);
        tail.insertBlock();
        tail.insertHtml(QStringLiteral("<p><i>⚠ %1</i></p>").arg(errorText.toHtmlEscaped()));
    } else if (this->m_streamText.trimmed().isEmpty()) {
        QTextCursor tail(this->m_history->document());
        tail.movePosition(QTextCursor::End);
        tail.insertBlock();
        tail.insertHtml(QStringLiteral("<p><i>(пустой ответ)</i></p>"));
    }

    // Учитываем накопленный текст в контексте.
    if (!this->m_streamText.isEmpty())
        this->m_historyTokensUsed += estimateTokens(this->m_streamText) + 4;

    // Кнопка «Копировать» под готовым ответом (настройка чата).
    if (errorText.isEmpty()) this->appendCopyLink();

    this->m_streamText.clear();
    this->m_streamTable = nullptr;
    this->m_streamCursor = QTextCursor();
    this->setBusy(false);
    this->refreshTokenMeter();
}

// ---------------------------------------------------------------------------
//  Воспроизведение истории сессии (session/load)
//
//  Агент отдаёт историю потоком тех же событий, что и живой ответ. Чтобы
//  проигрывание не включало «Стоп», не считало токены заново и не мигало
//  «Агент» для пользовательских реплик, на время воспроизведения включается
//  режим replay: busy не включается, токен-метр не трогается.
// ---------------------------------------------------------------------------
void AiChatWidget::beginReplay()
{
    if (!this->m_history) return;
    // Готовая сессия: приветствие и пустая история не должны мешать.
    if (this->m_welcomePage) this->m_welcomePage->hide();
    if (this->m_welcomePage) this->m_history->show();
    if (this->m_history) this->m_history->clear();
    this->m_historyTokensUsed = 0;
    this->m_transportUsedTokens = -1;
    // Реплей другого диалога: ссылки copy:<id> из прежней истории невалидны.
    this->m_copyTexts.clear();
    this->m_copySeq = 0;
    this->m_replay = true;
    this->m_replayRole.clear();
    this->m_replayTable = nullptr;
    this->m_lastBubble = nullptr;
    this->m_streaming = false;
    this->m_streamStarted = false;
    this->m_streamTable = nullptr;
    this->m_streamCursor = QTextCursor();
    this->m_streamText.clear();
    this->refreshTokenMeter();
}

void AiChatWidget::replayMessage(const QString &text, bool fromUser)
{
    if (!this->m_history || text.isEmpty()) return;
    const QString role = fromUser ? QStringLiteral("user") : QStringLiteral("agent");

    // Непрерывный кусок того же автора дописываем в тот же пузырь.
    if (this->m_replayRole != role || !this->m_replayTable) {
        this->appendMessage(text.toHtmlEscaped(), fromUser);
        // Запоминаем последнюю таблицу-пузырь, чтобы дописать продолжение.
        this->m_replayRole = role;
        this->m_replayTable = this->m_lastBubble;
        return;
    }

    // Продолжение: новый абзац внутри пузыря того же автора.
    QTextCursor body = this->bubbleBodyCursor(this->m_replayTable);
    QTextBlockFormat fmt;
    fmt.setAlignment(fromUser ? Qt::AlignRight : Qt::AlignLeft);
    body.movePosition(QTextCursor::End);
    body.insertBlock(fmt, QTextCharFormat());
    body.insertText(text);
}

void AiChatWidget::endReplay()
{
    if (!this->m_replay) return;
    this->m_replay = false;
    this->m_replayRole.clear();
    this->m_replayTable = nullptr;

    // Историю считаем один раз в конце: дешёвая оценка по готовому тексту.
    // Скрытое приветствие не должно попадать в счёт (оно не часть диалога).
    const QString plain = this->m_history->toPlainText();
    this->m_historyTokensUsed = estimateTokens(plain);
    this->refreshTokenMeter();

    this->scrollHistoryToBottom(true);
}

void AiChatWidget::setBusy(bool busy)
{
    this->m_busy = busy;
    if (this->m_input) this->m_input->setEnabled(!busy);
    if (this->m_btnSend) {
        this->m_btnSend->setText(busy ? QStringLiteral("Стоп") : QStringLiteral("Send"));
        this->m_btnSend->setEnabled(true);
    }
    if (this->m_btnBuild) this->m_btnBuild->setEnabled(!busy);
}

void AiChatWidget::onSendClicked()
{
    if (this->m_busy) { emit cancelRequested(); return; }
    if (!this->m_input) return;
    const QString text = this->m_input->toPlainText().trimmed();
    if (text.isEmpty()) return;

    // Первое сообщение с экрана приветствия — переключаемся в чат.
    this->dismissWelcomeIfShown();

    // Проверка лимита контекста: при превышении — усечение + предупреждение.
    if (!this->checkContextBeforeSend()) return;

    // Токены пользовательского сообщения переходят в историю.
    this->m_historyTokensUsed += estimateTokens(text) + 4;

    emit sendRequested(text);
    this->m_input->clear();
    this->refreshTokenMeter();
}

void AiChatWidget::refreshAttachmentsVisibility()
{
    if (!this->m_attachmentsWidget || !this->m_attachmentsLayout) return;
    // Видно, только если есть хотя бы один чип (не считая финального stretch).
    const bool hasChips = this->m_attachmentsLayout->count() > 1;
    this->m_attachmentsWidget->setVisible(hasChips);
}
