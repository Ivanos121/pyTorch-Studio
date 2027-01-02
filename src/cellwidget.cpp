// cellwidget.cpp
#include "cellwidget.h"
#include "problemlines.h"
#include "embeddedheight.h"
#include <QStandardItemModel>

#include "codeeditor.h"
#include "outputwidget.h"
#include "celljsonview.h"

#include <QComboBox>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBrowser>
#include <QScrollBar>
#include "lspdiagnosticselections.h"
#include "uimetrics.h"
#include <QToolButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {

// Цвет уровня в виде "#rrggbb" (единый источник — LspDiagnostics::waveColor).
QString severityColorName(int severity, const QString &fallback)
{
    Q_UNUSED(fallback);
    return LspDiagnostics::waveColor(severity).name();
}

// Стиль пилюли под указанный уровень: та же геометрия, цвет — по severity.
QString pillStyleForSeverity(int severity)
{
    QString bg = QString::fromLatin1(UiMetrics::Palette::kErrorBg);
    QString border = QString::fromLatin1(UiMetrics::Palette::kErrorBorder);
    QString fg = QString::fromLatin1(UiMetrics::Palette::kErrorFg);
    if (severity == 2) {
        bg = QString::fromLatin1(UiMetrics::Palette::kWarnBg);
        border = QString::fromLatin1(UiMetrics::Palette::kWarnBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kWarnFg);
    } else if (severity == 3) {
        bg = QString::fromLatin1(UiMetrics::Palette::kInfoBg);
        border = QString::fromLatin1(UiMetrics::Palette::kInfoBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kInfoFg);
    } else if (severity >= 4) {
        bg = QString::fromLatin1(UiMetrics::Palette::kTipBg);
        border = QString::fromLatin1(UiMetrics::Palette::kTipBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kTipFg);
    }
    return QStringLiteral(
        "QLabel { color:%1; border:1px solid %2; border-radius:13px;"
        " padding:0px 10px; font-size:11px; font-weight:600;"
        " background:%3; }").arg(fg, border, bg);
}


// Высота пилюли. Радиус скругления — её половина: только так получается
// капсула, а не «прямоугольник с чуть загнутыми углами».
constexpr int kPillHeight = 22;

// Пилюля ОДНОЙ строки списка проблем. Каждая проблема — своя капсула
// своего цвета; стопка таких пилюль под карточкой и есть «стопка пилюль»
// из заказа. Раньше строки красились заливкой во всю ширину и при пяти
// проблемах сливались в светофор, где текст ошибки тонул в цвете.
QString problemPillStyle(int severity)
{
    QString bg = QString::fromLatin1(UiMetrics::Palette::kErrorBg);
    QString border = QString::fromLatin1(UiMetrics::Palette::kErrorBorder);
    QString fg = QString::fromLatin1(UiMetrics::Palette::kErrorFg);
    if (severity == 2) {
        bg = QString::fromLatin1(UiMetrics::Palette::kWarnBg);
        border = QString::fromLatin1(UiMetrics::Palette::kWarnBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kWarnFg);
    } else if (severity == 3) {
        bg = QString::fromLatin1(UiMetrics::Palette::kInfoBg);
        border = QString::fromLatin1(UiMetrics::Palette::kInfoBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kInfoFg);
    } else if (severity >= 4) {
        bg = QString::fromLatin1(UiMetrics::Palette::kTipBg);
        border = QString::fromLatin1(UiMetrics::Palette::kTipBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kTipFg);
    }
    // Пилюля — QLabel, а не QWidget: у QLabel фон со скруглением рисуется
    // надёжно (QWidget требует WA_StyledBackground и всё равно теряет
    // скругление при высоком DPR). Высота фиксированная, поэтому радиус —
    // половина высоты, и капсула получается настоящей.
    return QStringLiteral(
        "QLabel#ProblemPill { background:%1; border:1px solid %2;"
        " border-radius:%3px; color:%4; }")
        .arg(bg, border,
             QString::number(kPillHeight / 2.0, 'f', 0), fg);
}

// Пилюля тестов. Стоит ПЕРЕД пилюлями ошибок и предупреждений (заказ:
// «обязательно перед пилюлями ошибок и варнингов»). Смысл — «было
// тестирование или нет»: значок + слово, без гонки за цифрами.
struct TestPillState
{
    bool applicable = false;   // в ячейке вообще есть тесты
    bool ran = false;          // тесты уже запускали
    bool allPassed = false;    // и все прошли
    int  failed = 0;
};

QString testPillStyle(const TestPillState &st, const QString &runText,
                       const QString &runColor)
{
    Q_UNUSED(runText);
    if (!st.ran) {
        // «Не тестировалось» — жёлтый: это не ошибка (красный) и не успех
        // (зелёный), а незакрытый вопрос. Тот же жёлтый, что у предупреждений,
        // поэтому цвет в блокноте означает ровно одну вещь: «надо посмотреть».
        return QStringLiteral(
            "QLabel#TestPill { background:%1; border:1px solid %2;"
            " border-radius:%3px; color:%4; }")
            .arg(QString::fromLatin1(UiMetrics::Palette::kWarnBg),
                 QString::fromLatin1(UiMetrics::Palette::kWarnBorder),
                 QString::number(kPillHeight / 2.0, 'f', 0),
                 QString::fromLatin1(UiMetrics::Palette::kWarnFg));
    }
    // Цвет выполнения приходит из одного места (NotebookRunRouter) —
    // он и решает: зелёный при успехе, красный при ошибке.
    const bool ok = st.allPassed || runColor == QStringLiteral("#188038");
    if (runColor == QStringLiteral("#1a73e8")) {
        // «Выполняется…» — синий, как индикация работы; не успех и не ошибка.
        return QStringLiteral(
            "QLabel#TestPill { background:%1; border:1px solid %2;"
            " border-radius:%3px; color:%4; }")
            .arg(QString::fromLatin1(UiMetrics::Palette::kInfoBg),
                 QString::fromLatin1(UiMetrics::Palette::kInfoBorder),
                 QString::number(kPillHeight / 2.0, 'f', 0),
                 QString::fromLatin1(UiMetrics::Palette::kInfoFg));
    }
    if (!runColor.isEmpty() && runColor != QStringLiteral("#188038")
        && runColor != QStringLiteral("#d92525")) {
        // Незнакомый статус — не выдумываем цвет, показываем нейтральный.
        return QStringLiteral(
            "QLabel#TestPill { background:%1; border:1px solid %2;"
            " border-radius:%3px; color:%4; }")
            .arg(QString::fromLatin1(UiMetrics::Palette::kZeroBg),
                 QString::fromLatin1(UiMetrics::Palette::kZeroBorder),
                 QString::number(kPillHeight / 2.0, 'f', 0),
                 QString::fromLatin1(UiMetrics::Palette::kZeroFg));
    }
    return QStringLiteral(
        "QLabel#TestPill { background:%1; border:1px solid %2;"
        " border-radius:%3px; color:%4; }")
        .arg(ok ? QString::fromLatin1(UiMetrics::Palette::kOkBg)
                : QString::fromLatin1(UiMetrics::Palette::kErrorBg),
             ok ? QString::fromLatin1(UiMetrics::Palette::kOkBorder)
                : QString::fromLatin1(UiMetrics::Palette::kErrorBorder),
             QString::number(kPillHeight / 2.0, 'f', 0),
             ok ? QString::fromLatin1(UiMetrics::Palette::kOkFg)
                : QString::fromLatin1(UiMetrics::Palette::kErrorFg));
}

// Единый стиль шапки карточки: светлая тема, мягкие границы.
// Рамка карточки повторяет уровень её худшей проблемы. Раньше карточка
// заливалась цветом — и при пяти строках под ней блокнот превращался в
// светофор. Заказчик: «лучше не заливать цветом, а делать цветовую
// окантовку». Фон остаётся белым, цвет живёт в контуре.
// Уровень тревоги карточки: 1 — красный, 2 — жёлтый, 0 — зелёный.
// Отдельный тип нужен, потому что обводка теперь говорит о ТЕСТИРОВАНИИ,
// а не только об уровне LSP-проблемы.
enum class CardLevel { Neutral = -1, Ok = 0, Pending = 1, Bad = 2 };

QString cardStyleForLevel(CardLevel level)
{
    QString border;
    switch (level) {
    case CardLevel::Bad:     border = QStringLiteral("#d93025"); break;  // красный
    case CardLevel::Pending: border = QStringLiteral("#f9ab00"); break;  // жёлтый
    case CardLevel::Ok:      border = QStringLiteral("#34a853"); break;  // зелёный
    case CardLevel::Neutral: border = QStringLiteral("#dadce0"); break;  // серая
    }
    return QStringLiteral("CellWidget {"
                          "  background: #ffffff;"
                          "  border: 1px solid %1;"
                          "  border-radius: 10px;"
                          "}").arg(border);
}

QString cardStyleForSeverity(int severity)
{
    // 0 — проблем нет (или ещё не проверяли): обычная серая рамка карточки.
    const QString border = severity < 0 ? QStringLiteral("#dadce0")
                                        : severityColorName(severity, QStringLiteral("#dadce0"));
    return QStringLiteral("CellWidget {"
                          "  background: #ffffff;"
                          "  border: 1px solid %1;"
                          "  border-radius: 10px;"
                          "}").arg(border);
}

constexpr const char *kHeaderStyle =
    "QWidget#CellHeader {"
    "  background: #f8f9fa;"
    "  border-bottom: 1px solid #eceff1;"
    "  border-top-left-radius: 10px;"
    "  border-top-right-radius: 10px;"
    "}";

constexpr const char *kBadgeBase =
    "QLabel { border-radius: 9px; padding: 1px 8px; font-size: 11px; }";

QString typeDisplayName(CellType type)
{
    switch (type) {
    case CellType::Code:     return QStringLiteral("Код");
    case CellType::Markdown: return QStringLiteral("Текст");

    }
    return QStringLiteral("Код");
}

QToolButton *makeHeaderButton(const QString &text, const QString &tip,
                              QWidget *parent)
{
    auto *btn = new QToolButton(parent);
    btn->setText(text);
    btn->setToolTip(tip);
    btn->setAutoRaise(true);
    btn->setCursor(Qt::PointingHandCursor);
    // Одна высота со всеми остальными органами управления (uimetrics.h):
    // иконка, комбобокс и кнопки стоят в ряду по одной линии.
    btn->setFixedHeight(UiMetrics::kControlHeight);
    btn->setMinimumWidth(UiMetrics::kControlHeight);
    btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    btn->setStyleSheet(QStringLiteral(
        "QToolButton { border:none; border-radius:6px; padding:0px 5px;"
        " font-size:13px; color:#3c4043; }"
        "QToolButton:hover { background:#e8eaed; }"
        "QToolButton:disabled { color:#c5c9cd; }"));
    return btn;
}

} // namespace

// ---------------------------------------------------------------------------
// Конструктор
// ---------------------------------------------------------------------------
CellWidget::CellWidget(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("CellWidget"));
    setStyleSheet(cardStyleForSeverity(-1));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    buildUi();

    // Замок закрыт по умолчанию — значит и редактор должен быть только для
    // чтения СРАЗУ, а не после первого setViewMode(). Раньше блокировка
    // ставилась только там, и карточка, созданная без смены вида, молча
    // оставалась редактируемой: заказчик видел «замок закрыт, а текст
    // правится».
    m_editor->setReadOnly(true);
    if (m_markdownView)
        m_markdownView->setTextInteractionFlags(Qt::NoTextInteraction);
}

CellWidget::~CellWidget() = default;

// ---------------------------------------------------------------------------
// Построение UI
// ---------------------------------------------------------------------------
void CellWidget::buildUi()
{
    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(1, 1, 1, 6);
    m_rootLayout->setSpacing(0);

    buildHeader();
    m_rootLayout->addWidget(m_header);

    // --- Область редактора ---------------------------------------------
    m_editorArea = new QWidget(this);
    auto *editorLayout = new QVBoxLayout(m_editorArea);
    editorLayout->setContentsMargins(10, 8, 10, 4);
    editorLayout->setSpacing(6);

    // CodeEditor в embedded-режиме. Миникарта не создаётся: в ячейке она лишняя,
    // а setEmbeddedMode её всё равно прячет (см. Этап 3).
    m_editor = new CodeEditor(m_editorArea);
    m_editor->setEmbeddedMode(true);
    m_editor->setObjectName(QStringLiteral("CellCodeEditor"));
    m_editor->setFrameShape(QFrame::NoFrame);  // рамка карточки уже есть
    // Подсказка делает прокрутку ячейки обнаружимой: иначе про Ctrl+колесо
    // никто не догадается. Текст короткий — висит только над кодом ячейки.
    m_editor->setToolTip(tr("Ctrl+колесо — пролистать ячейку, "
                            "Ctrl+Shift+колесо — масштаб шрифта. "
                            "Обычное колесо — листает весь блокнот."));
    editorLayout->addWidget(m_editor);

    connect(m_editor, &CodeEditor::textChanged, this, &CellWidget::onEditorTextChanged);
    connect(m_editor, &QPlainTextEdit::textChanged, this, &CellWidget::onEditorTextEdited);
    connect(m_editor, &CodeEditor::gutterRunRequested, this,
            [this](const QString &cellId, int) { emit runRequested(cellId); });

    // Markdown-просмотр: по умолчанию скрыт, включается для Text-ячеек.
    m_markdownView = new QTextBrowser(m_editorArea);
    m_markdownView->setObjectName(QStringLiteral("CellMarkdownView"));
    m_markdownView->setOpenExternalLinks(true);
    m_markdownView->setFrameShape(QFrame::NoFrame);
    m_markdownView->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_markdownView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_markdownView->setStyleSheet(QStringLiteral(
        "QTextBrowser { background: transparent; padding: 4px 2px;"
        " color:#202124; }"));
    m_markdownView->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_markdownView->viewport()->installEventFilter(this);
    editorLayout->addWidget(m_markdownView);
    m_markdownView->setVisible(false);

    m_rootLayout->addWidget(m_editorArea);

    // --- Плашка диагностики (ПОД ячейкой, как в макете) ------------------
    // Раньше она стояла над редактором. По макету описание ошибки идёт
    // сразу под кодом: глаз не прыгает вверх-вниз, читается по порядку.
    m_diagBanner = new QWidget(this);
    m_diagBanner->setObjectName(QStringLiteral("CellDiagBanner"));
    auto *bannerLayout = new QHBoxLayout(m_diagBanner);
    bannerLayout->setContentsMargins(10, 4, 8, 4);
    bannerLayout->setSpacing(8);

    m_diagIcon = new QLabel(m_diagBanner);
    m_diagText = new QLabel(m_diagBanner);
    m_diagText->setWordWrap(true);
    m_diagText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_diagClose = makeHeaderButton(QStringLiteral("✕"), tr("Скрыть плашку"),
                                   m_diagBanner);
    connect(m_diagClose, &QToolButton::clicked, this, &CellWidget::hideDiagnosticBanner);

    // «Исправить» — ссылка справа (макет): обработчик подключается позже,
    // сигнал уже эмитится, чтобы вызывающая сторона могла его повесить.
    m_diagFixBtn = new QToolButton(m_diagBanner);
    m_diagFixBtn->setObjectName(QStringLiteral("CellDiagFix"));
    m_diagFixBtn->setText(tr("Исправить"));
    m_diagFixBtn->setCursor(Qt::PointingHandCursor);
    m_diagFixBtn->setAutoRaise(true);
    m_diagFixBtn->setFixedHeight(UiMetrics::kControlHeight);
    m_diagFixBtn->setStyleSheet(QStringLiteral(
        "QToolButton { border:none; background:transparent;"
        " color:#1a73e8; font-size:12px; padding:0px 6px; }"
        "QToolButton:hover { text-decoration:underline; }"));
    m_diagFixBtn->setVisible(false);
    connect(m_diagFixBtn, &QToolButton::clicked, this, [this]() {
        emit fixRequested(m_cellId, m_diagLine, m_diagCode);
    });

    bannerLayout->addWidget(m_diagIcon);
    bannerLayout->addWidget(m_diagText, 1);
    bannerLayout->addWidget(m_diagFixBtn);
    bannerLayout->addWidget(m_diagClose);

    m_diagBanner->setVisible(false);

    // --- Блок вывода ------------------------------------------------------
    m_output = new OutputWidget(this);
    m_rootLayout->addWidget(m_output);
    // Плашка — после вывода, то есть сразу под содержимым ячейки.
    m_rootLayout->addWidget(m_diagBanner);
}

void CellWidget::buildHeader()
{
    m_header = new QWidget(this);
    m_header->setObjectName(QStringLiteral("CellHeader"));
    m_header->setStyleSheet(QString::fromUtf8(kHeaderStyle));

    // Шапка — ДВА ряда (макет заказчика):
    //   ряд 1: ● Ячейка N   [Ошибка E0602] ............ [статус запуска]
    //   ряд 2: [Код ▾] [🔒] [✎] [↑] [↓] [🗑]
    // Раньше всё висело в одну строку: при появлении бейджа ошибки он
    // втискивался между номером и типом, и шапка «дышала» по ширине.
    auto *headerLayout = new QVBoxLayout(m_header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(0);

    // --- Ряд 1: номер ячейки + бейдж ошибки ------------------------------
    auto *topRow = new QWidget(m_header);
    // Ряд 1 по высоте РАВЕН ряду 2: раньше у него были свои вертикальные
    // отступы (6/2) и шапка «дышала» при появлении бейджа. Теперь оба ряда
    // одной высоты и с одинаковыми полями сверху/снизу.
    // Запас по вертикали — 4px сверху и снизу от пилюли: при 6/6 её верхний
    // край упирался в скруглённую кромку карточки и перекрывал цветную рамку.
    topRow->setFixedHeight(UiMetrics::kControlHeight + 12);
    auto *tl = new QHBoxLayout(topRow);
    tl->setContentsMargins(10, 7, 8, 5);
    tl->setSpacing(8);

    // Отдельной «точки» больше нет: роль индикатора играет сам бейдж
    // («Ошибка · E101»), он и цвет показывает, и код называет.
    m_blockLabel = new QLabel(topRow);
    m_blockLabel->setStyleSheet(
        QStringLiteral("font-weight:600; color:#3c4043; font-size:12px;"));

    // Бейдж диагностики («Ошибка E0602») — сразу после номера ячейки.
    // Пустой и скрытый, пока LSP/прогон не сообщит о проблеме.
    m_diagBadge = new QLabel(topRow);
    m_diagBadge->setObjectName(QStringLiteral("CellDiagBadge"));
    m_diagBadge->setVisible(false);
    m_diagBadge->setCursor(Qt::PointingHandCursor);
    m_diagBadge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_diagBadge->setFixedHeight(UiMetrics::kControlHeight);
    m_diagBadge->setAlignment(Qt::AlignCenter);
    m_diagBadge->setToolTip(tr("Перейти к описанию ошибки"));

    tl->addWidget(m_blockLabel);
    tl->addWidget(m_diagBadge);
    tl->addStretch(1);

    // --- Ряд 2: комбобокс режима и кнопки --------------------------------
    auto *toolsRow = new QWidget(m_header);
    toolsRow->setFixedHeight(UiMetrics::kControlHeight + 12);
    auto *hl = new QHBoxLayout(toolsRow);
    hl->setContentsMargins(10, 6, 8, 6);
    hl->setSpacing(8);

    // Комбобокс типа.
    m_typeCombo = new QComboBox(toolsRow);
    m_typeCombo->setObjectName(QStringLiteral("CellViewModeCombo"));
    m_typeCombo->setCursor(Qt::PointingHandCursor);
    m_typeCombo->setFixedHeight(UiMetrics::kControlHeight);
    m_typeCombo->setStyleSheet(QStringLiteral(
        "QComboBox { border:1px solid #dadce0; border-radius:6px;"
        " padding:0px 6px; background:#ffffff; color:#3c4043;"
        " min-width:96px; }"
        "QComboBox::drop-down { border:none; width:16px; }"
        // Пока защёлка отжата, комбобокс неактивен — это должно быть ВИДНО,
        // а не только ощущаться по отсутствию выпадашки.
        "QComboBox:disabled { background:#f1f3f4; color:#9aa0a6;"
        " border-color:#e4e7eb; }"
        "QComboBox::down-arrow:disabled { image:none; }"));
    // Комбобокс — РЕЖИМ ПРОСМОТРА ячейки, а не тип в файле:
    //   «Код»  — Python (у markdown-ячейки — её исходный текст);
    //   «Json» — объект ячейки ровно так, как он лежит в .ipynb.
    // Пока защёлка отжата, список заблокирован (см. setEditUnlocked).
    m_typeCombo->addItem(QStringLiteral("Код"), QVariant::fromValue(int(ViewMode::Code)));
    m_typeCombo->addItem(QStringLiteral("Json"), QVariant::fromValue(int(ViewMode::Json)));
    m_typeCombo->setToolTip(tr("Режим задаётся кнопкой «Код ▾» в заголовке "
                               "блокнота — она переключает все ячейки сразу"));
    // Всегда неактивен: это индикатор, а не переключатель (см. setEditUnlocked).
    m_typeCombo->setEnabled(false);
    connect(m_typeCombo, QOverload<int>::of(&QComboBox::activated),
            this, &CellWidget::onTypeComboActivated);

    // Защёлка правки — СРАЗУ после комбобокса (позиция согласована).
    // Отжата (по умолчанию): ячейка только для чтения, режим — «Код».
    // Нажата: текст правится, в комбобоксе становится доступен «Json».
    m_editLockBtn = makeHeaderButton(QStringLiteral("🔒"),
                                     tr("Разрешить правку этой ячейки"),
                                     toolsRow);
    m_editLockBtn->setObjectName(QStringLiteral("CellEditLock"));
    m_editLockBtn->setCheckable(true);
    // Утопленное состояние защёлки видно: она подсвечена синим.
    m_editLockBtn->setStyleSheet(QStringLiteral(
        "QToolButton { border:none; border-radius:6px; padding:2px 5px;"
        " font-size:13px; color:#3c4043; }"
        "QToolButton:hover { background:#e8eaed; }"
        "QToolButton:checked { background:#d2e3fc; color:#1a56b8; }"));
    connect(m_editLockBtn, &QToolButton::toggled,
            this, &CellWidget::onEditLockToggled);

    // Счётчик выполнения «Вход [N]» из .ipynb. Статуса прогона здесь больше
    // нет: он живёт в пилюле под карточкой — одна пилюля на все сведения.
    m_runStatusBadge = new QLabel(toolsRow);
    m_runStatusBadge->setVisible(false);

    // Кнопки справа.
    m_editToggle = makeHeaderButton(QStringLiteral("✎"),
                                    tr("Редактировать текст / показать рендер"),
                                    toolsRow);
    m_upBtn = makeHeaderButton(QStringLiteral("↑"), tr("Переместить вверх"), toolsRow);
    m_downBtn = makeHeaderButton(QStringLiteral("↓"), tr("Переместить вниз"), toolsRow);
    m_deleteBtn = makeHeaderButton(QStringLiteral("🗑"), tr("Удалить ячейку"), toolsRow);
    // Блокнот открывается только для чтения (защёлка 🔒 отжата): пока её не
    // нажали, удаление и перемещение недоступны (они меняют структуру файла).
    m_deleteBtn->setEnabled(false);
    m_upBtn->setEnabled(false);
    m_downBtn->setEnabled(false);

    connect(m_editToggle, &QToolButton::clicked, this, [this]() {
        setMarkdownEditing(!m_mdEditing);
    });
    connect(m_upBtn, &QToolButton::clicked, this, [this]() {
        emit moveUpRequested(m_cellId);
    });
    connect(m_downBtn, &QToolButton::clicked, this, [this]() {
        emit moveDownRequested(m_cellId);
    });
    connect(m_deleteBtn, &QToolButton::clicked, this, [this]() {
        emit deleteRequested(m_cellId);
    });

    hl->addWidget(m_typeCombo);
    hl->addWidget(m_editLockBtn);
    hl->addWidget(m_editToggle);
    hl->addWidget(m_upBtn);
    hl->addWidget(m_downBtn);
    hl->addWidget(m_deleteBtn);
    hl->addStretch(1);
    hl->addWidget(m_runStatusBadge);

    headerLayout->addWidget(topRow);
    headerLayout->addWidget(toolsRow);

    // Фокус в шапке не перехватываем — клики по кнопкам работают сами.
}

// ---------------------------------------------------------------------------
// Инициализация данными
// ---------------------------------------------------------------------------
void CellWidget::initFromData(const QString &cellId, CellType type,
                              const QString &source,
                              const QJsonValue &executionCount,
                              const QJsonArray &outputs)
{
    m_cellId = cellId;
    m_type = type;
    m_lastSource = source;
    m_editor->setCellId(cellId);

    setCellType(type);                 // тип в файле → бейдж/раскладка
    setSourceSilently(source);
    setExecutionCount(executionCount);
    m_output->setOutputs(outputs);

    refreshHeader();
}

void CellWidget::setSourceSilently(const QString &text)
{
    m_lastSource = text;

    // В Json-режиме в редакторе лежит разметка объекта, а не текст ячейки:
    // затирать её внешним source нельзя, иначе вид рассыпется.
    if (m_viewMode == ViewMode::Json) {
        m_codeText = text;
        m_editor->updateEmbeddedHeight();
        return;
    }

    m_suppressTextSignals = true;

    if (m_type == CellType::Markdown) {
        // Markdown живёт в двух местах: в редакторе (исходник) и в рендере.
        m_editor->setPlainText(text);
        renderMarkdown();
    } else {
        m_editor->setPlainText(text);
        updateTestGutterIcons();
    }
    m_editor->updateEmbeddedHeight();

    m_suppressTextSignals = false;
}

QString CellWidget::source() const
{
    // В режиме «Json» в редакторе лежит разметка объекта, а не текст ячейки,
    // поэтому отдаём последний известный исходник (m_codeText обновляется
    // при уходе из режима Json через applyJsonEdits).
    if (m_viewMode == ViewMode::Json)
        return m_codeText.isEmpty() ? m_lastSource : m_codeText;
    // Сериализуем из редактора: даже в режиме просмотра markdown там лежит
    // исходный текст (рендер только отображает его).
    return m_editor->toPlainText();
}

void CellWidget::setExecutionCount(const QJsonValue &count)
{
    m_executionCount = count;
    if (count.isNull() || !count.isDouble()) {
        m_runStatusBadge->setVisible(false);
    } else {
        m_runStatusBadge->setVisible(true);
        m_runStatusBadge->setText(tr("Вход [%1]").arg(count.toInt()));
        m_runStatusBadge->setStyleSheet(QString::fromUtf8(kBadgeBase)
            + QStringLiteral("background:#e8eaed; color:#3c4043;"));
    }
    refreshHeader();
}

void CellWidget::setDisplayIndex(int oneBased)
{
    m_displayIndex = oneBased;
    m_blockLabel->setText(tr("Ячейка %1").arg(oneBased));
    refreshHeader();
}

// Собирает подпись шапки из текущего состояния: индекс, тип, In[n]/статус.
void CellWidget::refreshHeader()
{
    if (!m_blockLabel)
        return;
    m_blockLabel->setText(tr("Ячейка %1").arg(m_displayIndex));
}

// ---------------------------------------------------------------------------
// Комбобокс режима и бейдж диагностики
// ---------------------------------------------------------------------------
void CellWidget::updateViewModeComboLabels()
{
    if (!m_typeCombo)
        return;
    // Подпись комбобокса показывает, ЧТО именно сейчас видно (макет):
    //   «Код · expand_more» — имя функции/класса из первого объявления;
    //   «Текст · заметки»   — первая строка markdown;
    //   «Json»              — разметка объекта, уточнять нечего.
    // Сам пункт списка остаётся коротким, чтобы выпадашка не разъезжалась.
    const QString hint = viewContentLabel();
    const QSignalBlocker blocker(m_typeCombo);
    const QString codeItem = hint.isEmpty()
                                 ? QStringLiteral("Код")
                                 : QStringLiteral("Код · %1").arg(hint);
    m_typeCombo->setItemText(0, codeItem);
    m_typeCombo->setItemText(1, QStringLiteral("Json"));
}

// Имя содержимого для подписи комбобокса.
QString CellWidget::viewContentLabel() const
{
    if (m_type == CellType::Markdown) {
        // Первая непустая строка markdown, без решёток и маркеров списка.
        const QStringList lines = m_lastSource.split(QLatin1Char('\n'));
        for (const QString &raw : lines) {
            QString line = raw.trimmed();
            while (!line.isEmpty()
                   && (line.startsWith(QLatin1Char('#'))
                       || line.startsWith(QLatin1Char('-'))
                       || line.startsWith(QLatin1Char('*'))))
                line.remove(0, 1);
            line = line.trimmed();
            if (!line.isEmpty())
                return line.left(24);
        }
        return QString();
    }

    // Код: первое объявление верхнего уровня — def/class/имя переменной.
    const QStringList lines = m_lastSource.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QStringLiteral("def "))) {
            const QString name = line.mid(4).section(QLatin1Char('('), 0, 0).trimmed();
            return name.left(24);
        }
        if (line.startsWith(QStringLiteral("class "))) {
            const QString name = line.mid(6).section(QLatin1Char('('), 0, 0)
                                     .section(QLatin1Char(':'), 0, 0).trimmed();
            return name.left(24);
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0 && !line.startsWith(QLatin1Char('#'))
            && line.left(eq).trimmed().at(0).isLetter()) {
            return line.left(eq).trimmed().left(24);
        }
        return line.left(24);
    }
    return QString();
}

void CellWidget::setDiagnosticBadge(bool visible, const QString &code,
                                    int severity)
{
    if (!m_diagBadge)
        return;
    if (!visible || code.isEmpty()) {
        // Плашку убрали — но если в ячейке ЕСТЬ проблемы (столбик под
        // карточкой), лейбл остаётся: он живёт по данным, а не по баннеру.
        if (m_problems.isEmpty()) {
            m_diagBadge->setVisible(false);
            m_diagBadge->clear();
        }
        return;
    }
    // «Ошибка E0602» / «Предупреждение W0611» / «Подсказка I0204» — как в
    // макете (2.png): пилюля в заголовке, текст рядом под ячейкой.
    // Палитра пилюль одна на всё приложение (uimetrics.h): бейдж в шапке,
    // счётчики в заголовке окна и пилюля в плашке красятся одинаково.
    // Четыре уровня — четыре цвета пилюли. Раньше «информация» и «подсказка»
    // были одним голубым бейджем.
    QString prefix = LspDiagnostics::severityLabel(severity);
    QString bg = QString::fromLatin1(UiMetrics::Palette::kErrorBg);
    QString border = QString::fromLatin1(UiMetrics::Palette::kErrorBorder);
    QString fg = QString::fromLatin1(UiMetrics::Palette::kErrorFg);
    if (severity == 2) {
        bg = QString::fromLatin1(UiMetrics::Palette::kWarnBg);
        border = QString::fromLatin1(UiMetrics::Palette::kWarnBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kWarnFg);
    } else if (severity == 3) {
        bg = QString::fromLatin1(UiMetrics::Palette::kInfoBg);
        border = QString::fromLatin1(UiMetrics::Palette::kInfoBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kInfoFg);
    } else if (severity >= 4) {
        bg = QString::fromLatin1(UiMetrics::Palette::kTipBg);
        border = QString::fromLatin1(UiMetrics::Palette::kTipBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kTipFg);
    }
    m_diagBadge->setText(tr("%1 · %2").arg(prefix, code));
    UiMetrics::restylePill(m_diagBadge, bg, border, fg);
    m_diagBadge->setVisible(true);
    // Клик по бейджу — к описанию ошибки: карточка сама просит блокнот
    // прокрутить её так, чтобы плашка была видна (она под ячейкой).
    if (!m_diagBadgeWired) {
        m_diagBadgeWired = true;
        m_diagBadge->installEventFilter(this);
    }
}

// ---------------------------------------------------------------------------
// Тип ячейки
// ---------------------------------------------------------------------------
void CellWidget::setCellType(CellType type)
{
    m_type = type;

    // Комбобокс шапки — РЕЖИМ ПРОСМОТРА, а не тип в файле: пункты «Код»/«Json»
    // есть у любого типа, поэтому индекс комбобокса здесь не трогаем.
    // Тип виден в подписи комбобокса («Код · expand_more» у кодовой,
    // «Текст · заметки» у markdown) — отдельный бейдж в шапке убран, на его
    // место встал бейдж диагностики.
    updateViewModeComboLabels();

    // Свежий JSON-объект: типом ячейка могла смениться (undo/redo, загрузка).
    // Перерисовать вид — при следующем выводе изделия (updateEditorVisibility
    // в режиме Json читает m_cellJson).

    // Markdown-переключение: стал не-Markdown — уходим из просмотра в исходник.
    if (type != CellType::Markdown)
        m_mdEditing = false;

    updateEditorVisibility();
    refreshHeader();
}

void CellWidget::updateEditorVisibility()
{
    const bool isMd = (m_type == CellType::Markdown);
    const bool jsonView = (m_viewMode == ViewMode::Json);

    m_editorArea->setVisible(true);
    m_editToggle->setVisible(isMd && !jsonView);

    if (jsonView) {
        // Режим «Json»: объект ячейки ровно так, как он лежит в .ipynb —
        // с подсветкой разметки и БЕЗ переформатирования (скриншот заказчика).
        // Текст подставляется отдельно (applyViewMode), здесь только вид.
        m_editor->setLanguage(CodeEditor::Language::Json);
        // Показать пробелы/табы и убрать перенос строк: без этого отступ
        // кода внутри "source" неотличим от структурного (view-режим, в
        // .py-вкладки не протекает).
        m_editor->setJsonViewMode(true);
        m_editor->setShowSpacesAndTabs(m_showSpaces);
        m_editor->setVisible(true);
        m_markdownView->setVisible(false);
        m_editor->updateEmbeddedHeight();
        return;
    }

    // Вышли из Json — возвращаем обычный вид (перенос и невидимые пробелы).
    m_editor->setJsonViewMode(false);

    if (isMd) {
        m_editor->setLanguage(CodeEditor::Language::Python);
        m_editor->setVisible(m_mdEditing);
        m_markdownView->setVisible(!m_mdEditing);
        m_editToggle->setText(m_mdEditing ? QStringLiteral("👁") : QStringLiteral("✎"));
        m_editToggle->setToolTip(m_mdEditing
                                     ? tr("Показать отрендеренный текст")
                                     : tr("Редактировать исходный текст"));
        if (!m_mdEditing)
            renderMarkdown();
        else
            m_editor->updateEmbeddedHeight();
    } else {
        m_editor->setLanguage(CodeEditor::Language::Python);
        m_editor->setVisible(true);
        m_markdownView->setVisible(false);
        m_editor->updateEmbeddedHeight();
    }
}

void CellWidget::setMarkdownEditing(bool editing)
{
    if (m_type != CellType::Markdown)
        return;
    if (m_mdEditing == editing)
        return;
    m_mdEditing = editing;
    if (!editing) {
        // Уходим в просмотр — перерисовываем из текущего исходника.
        m_lastSource = m_editor->toPlainText();
        renderMarkdown();
    }
    updateEditorVisibility();
}

void CellWidget::renderMarkdown()
{
    const QString md = m_editor->toPlainText();

    // Мини-Markdown без внешних зависимостей: заголовки, списки, bold/italic,
    // inline-code, блоки ``` и ссылки. Этого хватает для описательных ячеек.
    QString html;
    html.reserve(md.size() * 2);
    html += QStringLiteral(
        "<style>"
        "body{font-family:sans-serif;font-size:13px;color:#202124;}"
        "h1{font-size:20px;} h2{font-size:17px;} h3{font-size:15px;}"
        "code{background:#f1f3f4;border-radius:3px;padding:0 3px;"
        "font-family:monospace;font-size:12px;}"
        "pre{background:#f8f9fa;border:1px solid #eceff1;border-radius:6px;"
        "padding:8px;font-family:monospace;font-size:12px;}"
        "ul{margin-left:18px;} li{margin:2px 0;}"
        "</style>");

    bool inCode = false;
    const QStringList lines = md.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("```"))) {
            html += inCode ? QStringLiteral("</pre>") : QStringLiteral("<pre>");
            inCode = !inCode;
            continue;
        }
        if (inCode) {
            html += line.toHtmlEscaped() + QLatin1Char('\n');
            continue;
        }

        QString text = line.toHtmlEscaped();

        // Inline-код `...`
        text.replace(QRegularExpression(QStringLiteral("`([^`]+)`")),
                     QStringLiteral("<code>\\1</code>"));
        // Bold **...**
        text.replace(QRegularExpression(QStringLiteral("\\*\\*([^*]+)\\*\\*")),
                     QStringLiteral("<b>\\1</b>"));
        // Italic *...*
        text.replace(QRegularExpression(QStringLiteral("\\*([^*]+)\\*")),
                     QStringLiteral("<i>\\1</i>"));

        if (text.startsWith(QLatin1String("### ")))
            html += QStringLiteral("<h3>") + text.mid(4) + QStringLiteral("</h3>");
        else if (text.startsWith(QLatin1String("## ")))
            html += QStringLiteral("<h2>") + text.mid(3) + QStringLiteral("</h2>");
        else if (text.startsWith(QLatin1String("# ")))
            html += QStringLiteral("<h1>") + text.mid(2) + QStringLiteral("</h1>");
        else if (text.startsWith(QLatin1String("- ")) || text.startsWith(QLatin1String("* ")))
            html += QStringLiteral("<ul><li>") + text.mid(2) + QStringLiteral("</li></ul>");
        else if (text.isEmpty())
            html += QStringLiteral("<p></p>");
        else
            html += QStringLiteral("<p>") + text + QStringLiteral("</p>");
    }

    m_markdownView->setHtml(html);

    // Высота — по той же формуле, что у редактора кода (embeddedheight.h):
    // тоже видно не меньше kVisibleLines строк, тоже всегда полоса прокрутки.
    // Раньше здесь стоял document()->size().height(), и пока markdown ни разу
    // не показали, это давало 1–2 строки — текст карточки обрезался сверху.
    const int lineH = m_markdownView->fontMetrics().height();
    const int threshold = m_editorExpanded ? 4000 : m_editor->embeddedMaxHeight();
    const int chrome = 12;   // отступы документа QTextBrowser
    const int contentPx =
        EmbeddedHeight::documentHeightPx(m_markdownView->document(), lineH);
    const EmbeddedHeight::Result r =
        EmbeddedHeight::compute(contentPx, lineH, threshold, chrome);

    m_markdownView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    m_markdownView->setFixedHeight(
        r.height + m_markdownView->verticalScrollBar()->sizeHint().width());
}

// ---------------------------------------------------------------------------
// Сигналы текста
// ---------------------------------------------------------------------------
void CellWidget::onEditorTextChanged()
{
    // Вызывается после textChanged (уже обработан Qt), никакой рекурсии.
    if (m_suppressTextSignals)
        return;

    // Пометка «Код изменён» — если был какой-то вердикт, он устарел.
    if (m_diagKind == DiagKind::Ok || m_diagKind == DiagKind::Error)
        showDiagnosticBanner(DiagKind::Stale,
                             tr("Код изменён — требуется повторная проверка"));

    // Тесты бывают только в кодовых ячейках: в Json/тексте гуттер не трогаем.
    if (m_type == CellType::Code) {
        markTestVerdictsStale();
        updateTestGutterIcons();
    }
}

void CellWidget::setSyntaxProblem(const QString &message)
{
    // Текст храним для тултипа; саму метку в шапке рисует showProblems(),
    // которая знает и код, и уровень. Здесь только снимаем/ставим
    // синтаксический слой — LSP-проблемы он не трогает.
    m_syntaxProblem = message;
    if (message.isEmpty()) {
        // Синтаксис исправлен: снимаем только свой слой, LSP оставляем.
        m_syntaxProblems.clear();
        rebuildProblemView();
        return;
    }
    showProblems({ { QStringLiteral("E201"), message, 0, 1 } });
}

void CellWidget::onEditorTextEdited()
{
    if (m_suppressTextSignals)
        return;
    // Ячейку начали править — метка «ошибка синтаксиса» больше не актуальна.
    if (!m_syntaxProblem.isEmpty())
        setSyntaxProblem(QString());
    emit cellSourceEdited(m_cellId, m_editor->toPlainText());
}

// ---------------------------------------------------------------------------
// Режим просмотра и защёлка правки
// ---------------------------------------------------------------------------
void CellWidget::setCellJsonObject(const QJsonObject &obj)
{
    m_cellJson = obj;
    if (m_viewMode == ViewMode::Json)
        setViewMode(ViewMode::Json);      // перерисовать вид свежими данными
}

void CellWidget::setCellJsonText(const QString &rawText)
{
    m_cellJsonRaw = rawText;
    if (m_viewMode == ViewMode::Json)
        setViewMode(ViewMode::Json);      // перерисовать вид дословным срезом
}

void CellWidget::refreshJsonView()
{
    // Срез уже обновлён вызывающим (NotebookWidget::saveDocumentTo); здесь
    // только перерисовка, если карточка сейчас показывает Json.
    if (m_viewMode == ViewMode::Json)
        setViewMode(ViewMode::Json);
}

void CellWidget::setViewMode(ViewMode mode)
{
    if (m_viewMode == mode && mode == ViewMode::Code)
        return;

    const ViewMode previous = m_viewMode;

    // Уходим из Json — забираем правку (если она была ).
    if (previous == ViewMode::Json && mode != ViewMode::Json)
        applyJsonEdits();

    if (previous == ViewMode::Code && mode == ViewMode::Json)
        m_codeText = m_lastSource;

    // Переключение приходит из блокнота (кнопка «Код ▾») и обязано
    // срабатывать независимо от локального замка: замок про правку, а не
    // про вид. Поэтому setViewMode не проверяет m_editUnlocked — только
    // редактор остаётся (или становится) только для чтения.

    m_viewMode = mode;

    const QSignalBlocker blocker(m_typeCombo);
    for (int i = 0; i < m_typeCombo->count(); ++i) {
        if (m_typeCombo->itemData(i).toInt() == int(mode)) {
            m_typeCombo->setCurrentIndex(i);
            break;
        }
    }

    // Подставляем текст в редактор под новый режим. Сигналы редактирования
    // подавлены: смена вида не должна помечать блокнот изменённым.
    m_loadingJson = (mode == ViewMode::Json);
    m_suppressTextSignals = true;
    if (mode == ViewMode::Json) {
        // Дословный срез из .ipynb — приоритет: заказчик требует «точь-в-точь
        // как в файле», а печать объекта порядок ключей не сохраняет.
        // Среза нет (ячейка добавлена в сессии) — печатаем объект модели.
        m_editor->setPlainText(m_cellJsonRaw.isEmpty()
                                   ? CellJsonView::render(m_cellJson)
                                   : m_cellJsonRaw);
    } else {
        m_editor->setPlainText(m_codeText.isEmpty() ? m_lastSource : m_codeText);
    }
    m_suppressTextSignals = false;
    m_loadingJson = false;

    // В Json-режиме правка выключена: это просмотр разметки. В «Код» —
    // правится, если открыта защёлка.
    m_editor->setReadOnly(mode == ViewMode::Json || !m_editUnlocked);

    // В Json-виде подчёркивания LSP неуместны: это разметка файла, а не
    // Python (pylsp размечает overlay-файл ячейки и «подсвечивает» null как
    // undefined name). Убрали — вернул их хост (диагностики живут в мосте).
    if (mode == ViewMode::Json)
        m_editor->setLspDiagnostics({});
    m_editor->updateEmbeddedHeight();

    updateEditorVisibility();
    refreshHeader();
}

void CellWidget::setShowSpaces(bool on)
{
    if (m_showSpaces == on)
        return;
    m_showSpaces = on;
    if (m_viewMode == ViewMode::Json)
        m_editor->setShowSpacesAndTabs(on);
}

void CellWidget::setEditUnlocked(bool unlocked)
{
    if (m_editUnlocked == unlocked)
        return;
    m_editUnlocked = unlocked;

    const QSignalBlocker blocker(m_editLockBtn);
    m_editLockBtn->setChecked(unlocked);
    m_editLockBtn->setText(unlocked ? QStringLiteral("🔓") : QStringLiteral("🔒"));
    m_editLockBtn->setToolTip(unlocked
                                  ? tr("Зафиксировать: ячейка снова только для чтения")
                                  : tr("Разрешить правку этой ячейки"));

    // Комбобокс карточки — ИНДИКАТОР режима, а не переключатель: режим
    // задаётся один раз на весь блокнот кнопкой «Код ▾» в общем заголовке.
    // Заказчик: «первая работает со всеми ячейками сразу, остальные —
    // каждая со своей ячейкой», и «при этом все комбобоксы в заголовках
    // ячеек заблокированы». Поэтому он неактивен всегда — и при открытом
    // замке тоже, — но продолжает показывать, что сейчас видно.
    m_typeCombo->setEnabled(false);
    m_typeCombo->setToolTip(tr("Режим задаётся кнопкой «Код ▾» в заголовке "
                               "блокнота — она переключает все ячейки сразу"));

    // Структурные операции (удалить/переместить) меняют файл так же, как
    // правка текста, поэтому подчиняются той же защёлке.
    if (m_deleteBtn)
        m_deleteBtn->setEnabled(unlocked);
    if (m_upBtn)
        m_upBtn->setEnabled(m_moveUpAllowed && unlocked);
    if (m_downBtn)
        m_downBtn->setEnabled(m_moveDownAllowed && unlocked);

    if (!unlocked) {
        // Защёлку сняли — возвращаемся к коду и в только-чтение.
        if (m_viewMode != ViewMode::Code)
            setViewMode(ViewMode::Code);
        m_editor->setReadOnly(true);
    } else {
        m_editor->setReadOnly(m_viewMode == ViewMode::Json);
    }

    // Рендер markdown — такой же текст ячейки, и он тоже подчиняется замку:
    // иначе в markdown-ячейке при закрытом замке правился бы видимый текст.
    if (m_markdownView) {
        m_markdownView->setTextInteractionFlags(
            unlocked ? (Qt::TextBrowserInteraction | Qt::TextEditable)
                     : Qt::NoTextInteraction);
    }
}

void CellWidget::onEditLockToggled(bool unlocked)
{
    setEditUnlocked(unlocked);
}

void CellWidget::onTypeComboActivated(int index)
{
    if (index < 0)
        return;
    if (!m_editUnlocked)
        return;      // комбобокс заблокирован — защита на случай программного вызова
    const ViewMode mode = static_cast<ViewMode>(m_typeCombo->itemData(index).toInt());
    if (mode == m_viewMode)
        return;

    // Высота карточки сейчас изменится — снимаем якорь прокрутки ДО.
    emit cellTypeAboutToChange(m_cellId);
    setViewMode(mode);
}

// ---------------------------------------------------------------------------
// Применение правки JSON-вида к тексту ячейки
// ---------------------------------------------------------------------------
void CellWidget::applyJsonEdits()
{
    if (m_viewMode != ViewMode::Json)
        return;
    const QString text = m_editor->toPlainText();
    if (m_loadingJson || text.isEmpty())
        return;

    const QString expected = cellTypeToString(m_type);
    const CellJsonView::ParsedEdit parsed =
        CellJsonView::parseEdited(text, expected);
    if (!parsed.ok) {
        // Не блокируем пользователя: показываем ошибку и оставляем Json-текст
        // как есть, чтобы он мог исправить опечатку.
        showDiagnosticBanner(DiagKind::Error, parsed.error);
        m_jsonLastError = true;
        return;
    }
    if (m_jsonLastError) {
        hideDiagnosticBanner();
        m_jsonLastError = false;
    }

    // Тип не менялся — parseEdited это уже проверил. Забираем только то,
    // что реально правили: source всегда, остальное — при наличии.
    m_codeText = parsed.source;
    m_lastSource = parsed.source;
    if (parsed.hasMetadata)
        m_pendingMetadata = parsed.metadata;
    if (parsed.hasOutputs)
        m_pendingOutputs = parsed.outputs;
    if (parsed.hasExecutionCount && !parsed.executionCount.isUndefined()) {
        m_executionCount = parsed.executionCount;
        setExecutionCount(parsed.executionCount);
    }
    if (parsed.hasMetadata || parsed.hasOutputs)
        emit cellJsonEdited(m_cellId);
}

void CellWidget::onMarkdownViewDoubleClicked()
{
    // Двойной клик по рендеру — перейти в редактирование.
    setMarkdownEditing(true);
}

// ---------------------------------------------------------------------------
// Плашка диагностики
// ---------------------------------------------------------------------------
void CellWidget::showDiagnosticBanner(DiagKind kind, const QString &message)
{
    showDiagnostic(kind, QString(), message, 0);
}

void CellWidget::showDiagnostic(DiagKind kind, const QString &code,
                                const QString &message, int line1Based,
                                int severity)
{
    m_diagKind = kind;
    m_diagSeverity = severity;

    // Успешное выполнение плашкой не отмечаем: это третья копия одного
    // статуса. Плашка остаётся местом для проблем и ошибок.
    if (kind == DiagKind::Ok) {
        m_diagBanner->hide();
        return;
    }

    QString bg, border, fg;
    Q_UNUSED(fg);
    switch (kind) {
    case DiagKind::Ok:
        bg = QStringLiteral("#e6f4ea"); border = QStringLiteral("#c4e7cf");
        fg = QStringLiteral("#137333");
        break;
    case DiagKind::Error:
    case DiagKind::Problem:
        // Плашка и её пилюля красятся по УРОВНЮ проблемы: ошибка красная,
        // предупреждение янтарное, информация синяя, подсказка серая.
        bg = QStringLiteral("#ffffff");
        border = severityColorName(severity, QStringLiteral("#f0c0bc"));
        fg = severityColorName(severity, QStringLiteral("#a50e0e"));
        break;
    case DiagKind::Stale:
        bg = QStringLiteral("#f1f3f4"); border = QStringLiteral("#e0e0e0");
        fg = QStringLiteral("#5f6368");
        break;
    case DiagKind::Hidden:
    default:
        hideDiagnosticBanner();
        return;
    }

    m_diagBanner->setStyleSheet(QStringLiteral(
        "QWidget#CellDiagBanner { background:%1; border:1px solid %2;"
        " border-radius:8px; } ")
        .arg(bg, border));

    // Плашка под ячейкой повторяет макет: слева «E0602 · Стр. 10»,
    // посередине — текст сообщения. Код ошибки (если он есть) выводим
    // в отдельной пилюле, текст — как есть, без дублирования кода.
    const QString codeText = (code.isEmpty() || code == QLatin1String("0"))
                                 ? QString()
                                 : code;
    const bool withLine = line1Based > 0;
    if (!codeText.isEmpty() || withLine) {
        QString left = codeText.isEmpty() ? tr("Стр. %1").arg(line1Based)
                                          : tr("%1 · Стр. %2").arg(codeText).arg(line1Based);
        m_diagIcon->setText(left);
        m_diagIcon->setStyleSheet(pillStyleForSeverity(severity));
    } else {
        m_diagIcon->clear();
        m_diagIcon->setStyleSheet(QString());
    }
    // Бейдж «Ошибка E0602» / «Предупреждение W0611» в первом ряду шапки.
    const bool isProblem = kind == DiagKind::Error || kind == DiagKind::Problem;
    setDiagnosticBadge(isProblem && !codeText.isEmpty(), codeText, severity);

    // «Исправить» имеет смысл, когда известно место (строка) или код.
    m_diagCode = codeText;
    m_diagLine = line1Based;
    if (m_diagFixBtn)
        m_diagFixBtn->setVisible(isProblem
                                 && (!codeText.isEmpty() || line1Based > 0));

    m_diagText->setText(message);
    m_diagText->setStyleSheet(QStringLiteral("color:#3c4043; font-size:12px;"));
    m_diagClose->setVisible(kind != DiagKind::Stale);
    m_diagBanner->setVisible(true);
}

// ---------------------------------------------------------------------------
// Проблемы ячейки: лейбл в шапке + столбик под карточкой
// ---------------------------------------------------------------------------

void CellWidget::rebuildProblemView()
{
    // Слияние двух слоёв — чистая функция (problemlines.h), покрыта тестом.
    m_problems = ProblemLines::merge(m_syntaxProblems, m_otherProblems);
}

void CellWidget::showProblems(const QVector<ProblemLine> &problems)
{
    // showProblems вызывается из ast-проверки и значит именно синтаксис.
    // Пустой список — «синтаксис в порядке», и только этот источник
    // вправе снимать свой слой. LSP идёт через setLspProblems().
    QVector<ProblemLine> syntax;
    syntax.reserve(problems.size());
    for (const ProblemLine &p : problems) {
        if (ProblemLines::isSyntaxCode(p.code)) {
            syntax.append(p);
        } else {
            // Чужой код сюда попасть не должен, но если попал — это LSP.
            m_otherProblems.append(p);
        }
    }
    m_syntaxProblems = syntax;
    applyProblemView();
}

// Слой LSP. Синтаксический слой не трогаем: он пришёл из ast и важнее —
// без него код вообще не запустится. Пустой список здесь законен и
// значит «сервер пока ничего не нашёл», а не «ошибок больше нет».
void CellWidget::setLspProblems(const QVector<ProblemLine> &problems)
{
    m_otherProblems = problems;
    applyProblemView();
}

// Обводка карточки — по ИТОГУ ТЕСТИРОВАНИЯ, тем же цветом, что пилюля:
// красный (упало / ошибка прогона), жёлтый (не тестировалось), зелёный
// (прошло). Проблемы кода не маскируем: ошибка LSP важнее любого статуса
// тестов, иначе карточка с «красной» ошибкой светилась бы зелёным.
void CellWidget::updateCardBorder()
{
    const TestPillInfo info = testPillInfo();

    CardLevel level = CardLevel::Ok;
    if (!info.ran) {
        level = CardLevel::Pending;                    // ещё не запускали
    } else if (info.failed > 0 || info.runText == tr("Ошибка")) {
        level = CardLevel::Bad;                        // упало / прогон с ошибкой
    } else if (info.runText == tr("Выполняется…")) {
        level = CardLevel::Pending;                    // в процессе — жёлтый
    } else if (!info.runText.isEmpty() && info.runText != tr("Выполнено")) {
        level = CardLevel::Bad;
    }

    // Худшая проблема в списке поднимает уровень, но не опускает его.
    int worst = -1;
    for (const ProblemLine &p : m_problems)
        if (worst < 0 || p.severity < worst)
            worst = p.severity;
    if (worst == 1)
        level = CardLevel::Bad;
    else if (worst == 2 && level == CardLevel::Ok)
        level = CardLevel::Pending;

    // Не-кодовые ячейки (markdown, заголовки) не тестируются вовсе —
    // цветная обводка у них была бы ложью.
    if (m_type != CellType::Code)
        level = CardLevel::Neutral;

    setStyleSheet(cardStyleForLevel(level));
}

// Пилюля тестов. Отдельная функция, потому что вызывается из двух мест:
// над списком проблем и в чистой ячейке, где проблем нет вовсе.
void CellWidget::addTestPill(QVBoxLayout *layout)
{
    const TestPillInfo info = testPillInfo();
    if (!layout)
        return;
    // Пилюля строится и у ячейки БЕЗ тестов: «не тестировалось» — верное
    // утверждение и для неё. Отдельная ветка «тестов нет» только меняет
    // подсказку, а не сам факт пилюли.
    const bool hasTests = info.applicable;

    TestPillState st;
    st.applicable = true;
    st.ran = info.ran;
    st.allPassed = info.allPassed;
    st.failed = info.failed;

    // Пилюля — один QLabel: у него скругление фона рисуется надёжно, и
    // капсула получается настоящей (см. комментарий у пилюли проблемы).
    auto *pill = new QLabel(m_problemBox);
    pill->setObjectName(QStringLiteral("TestPill"));
    // Зелёный/красный — по итогу выполнения ячейки, жёлтый — когда итога
    // ещё нет. Один цвет на всю пилюлю: она отвечает за весь прогон.
    pill->setStyleSheet(testPillStyle(st, info.runText, info.runColor));
    pill->setFixedHeight(kPillHeight);
    pill->setWordWrap(false);
    pill->setTextFormat(Qt::RichText);
    pill->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // Ширина — по столбику, как у остальных пилюль: стопка должна быть
    // ровной с одного края, а не «капсула-огурец и под ней длинные полосы».
    pill->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    pill->setIndent(11);

    QString icon;
    QString word;
    QString tip;
    // ОДНА пилюля на всё: «не тестировалось» → результат выполнения →
    // вердикт тестов. Порядок именно такой: сначала «запускали ли вообще»,
    // потом «чем кончилось», и только при наличии тестов — их счёт.
    if (!info.ran) {
        // Заказ: при открытии блокнота все ячейки — «Не тестировалось».
        icon = QStringLiteral("○");
        word = tr("Не тестировалось");
        tip = hasTests ? tr("Тесты этой ячейки ещё не запускались")
                       : tr("Ячейку ещё не запускали — тестирования не было");
    } else if (info.runText == tr("Выполняется…")) {
        icon = QStringLiteral("▶");
        word = tr("Выполняется…");
        tip = tr("Ячейка выполняется прямо сейчас");
    } else if (!info.runText.isEmpty() && info.failed == 0) {
        // Выполнение известно, упавших тестов нет — показываем его итог.
        icon = info.runText == tr("Выполнено") ? QStringLiteral("✓")
                                               : QStringLiteral("■");
        word = info.runText;
        tip = tr("Ячейка выполнена без упавших тестов");
    } else if (st.allPassed) {
        icon = QStringLiteral("✓");
        word = tr("Тесты пройдены");
        tip = tr("Все тесты этой ячейки прошли");
    } else {
        icon = QStringLiteral("✗");
        word = st.failed > 0 ? tr("Тесты: упало %1").arg(st.failed)
                             : tr("Тесты не пройдены");
        // Упавшие строки — в подсказку: подробности ждут в гуттере.
        const QList<int> failed = failedTestLines();
        if (!failed.isEmpty()) {
            QStringList lines;
            for (int line : failed)
                lines.append(QString::number(line));
            tip = tr("Упавшие тесты в строках: %1").arg(lines.join(", "));
        } else {
            tip = tr("Тесты не прошли");
        }
    }
    pill->setText(QStringLiteral("&#160;&#160;%1&#160;&#160;%2&#160;&#160;")
                      .arg(icon.toHtmlEscaped(), word.toHtmlEscaped()));
    pill->setToolTip(tip);

    layout->addWidget(pill);
    // Явный show(): если пилюля создавалась при скрытом контейнере, Qt
    // оставил бы её невидимой и после показа контейнера.
    pill->show();
    m_problemRows.append(pill);
}

// Высота стенки пилюль. QScrollArea внутри вертикальной раскладки сам не
// «догадывается» о новой высоте: строка, добавленная после первой раскладки,
// оказывалась обрезанной (на снимке видна только первая пилюля). Высоту
// считаем явно — по числу реально поставленных пилюль, с запасом под строку
// прокрутки, если она нужна.
void CellWidget::updateProblemAreaHeight()
{
    if (!m_problemScroll)
        return;

    const int rows = m_problemRows.size();
    if (rows == 0) {
        m_problemScroll->setFixedHeight(0);
        return;
    }
    // Ряды встают вплотную (spacing = 0): высота = число × высота пилюли.
    int height = rows * kPillHeight;
    if (m_problemScroll->verticalScrollBarPolicy() == Qt::ScrollBarAsNeeded) {
        // Настоящая строка прокрутки появляется только когда строк больше,
        // чем влезает, и отнимает ширину; по высоте добавляем её метрику,
        // чтобы последняя строка не оказалась за краем.
        height += m_problemScroll->verticalScrollBar()->sizeHint().width();
    }
    m_problemScroll->setFixedHeight(height);

    // После смены высоты столбика карточка обязана пересчитать раскладку:
    // иначе блок вывода сохраняет геометрию от прежней раскладки и его
    // тело рисуется поверх пилюль.
    if (m_output)
        m_output->updateGeometry();
    if (m_rootLayout)
        m_rootLayout->activate();
}

// Отрисовка объединённого списка: лейбл в шапке + столбик под карточкой.
void CellWidget::applyProblemView()
{
    rebuildProblemView();
    const QVector<ProblemLine> &problems = m_problems;

    // Создаём контейнер один раз, при первом использовании: у большинства
    // ячеек проблем нет вовсе, и держать пустые виджеты незачем.
    if (!m_problemScroll) {
        m_problemScroll = new QScrollArea(this);
        m_problemScroll->setObjectName(QStringLiteral("CellProblemScroll"));
        m_problemScroll->setWidgetResizable(true);
        m_problemScroll->setFrameShape(QFrame::NoFrame);
        m_problemScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // Колесо не «съедает» плавную прокрутку блокнота, пока курсор
        // не наведён на сам список:
        // Qt и так отдаёт колесо дочернему виджету только под курсором.
        m_problemScroll->viewport()->setAutoFillBackground(false);
        m_problemScroll->setStyleSheet(QStringLiteral(
            "QScrollArea#CellProblemScroll { background:transparent; }"
            "QScrollArea#CellProblemScroll > QWidget > QWidget { background:transparent; }"));

        m_problemBox = new QWidget();
        auto *boxLayout = new QVBoxLayout(m_problemBox);
        // Пилюли встают ВПЛОТНУЮ: это стопка капсул, а не список карточек.
        // Любой spacing читается как разрыв стопки (заказчик показал зазор
        // на снимке), поэтому ноль и никаких полей между рядами.
        boxLayout->setContentsMargins(0, 0, 0, 0);
        boxLayout->setSpacing(0);
        m_problemScroll->setWidget(m_problemBox);
        // Порядок в корне карточки: шапка → редактор → вывод → ПИЛЮЛИ →
        // плашка «Исправить». Плашка — последняя, она относится к одной
        // выбранной проблеме и не должна перекрывать стопку.
        const int bannerIndex = m_rootLayout->indexOf(m_diagBanner);
        m_rootLayout->insertWidget(bannerIndex >= 0 ? bannerIndex
                                                    : m_rootLayout->count(),
                                   m_problemScroll);
    }

    // Перерисовываем список целиком: количество строк меняется.
    //
    // hide() ОБЯЗАТЕЛЕН: deleteLater() лишь планирует удаление, а до конца
    // текущего цикла событий старые пилюли остаются детьми m_problemBox и
    // рисуются ПОВЕРХ новых в тех же координатах. Из-за этого пилюля
    // показывала прежний текст («Не тестировалось») при уже обновлённых
    // данных: сверху лежала старая копия.
    if (auto *layout = qobject_cast<QVBoxLayout *>(m_problemBox->layout())) {
        while (QLayoutItem *item = layout->takeAt(0)) {
            if (QWidget *w = item->widget()) {
                w->hide();
                w->deleteLater();
            }
            delete item;
        }
    }
    m_problemRows.clear();

    if (problems.isEmpty()) {
        // Лейбл в шапке гасим — проблемы больше нет.
        setProblemLabel(QString(), 0);
        // Рамку пересчитываем по статусу тестирования (не просто серая).
        updateCardBorder();
        // Проблем нет — но пилюля тестирования остаётся: «Не тестировалось»
        // верно и для чистой ячейки, и это первое, что нужно знать о ней.
        // Поэтому ячейка без проблем НЕ прячет столбик.
        auto *layout = qobject_cast<QVBoxLayout *>(m_problemBox->layout());
        if (layout) {
            addTestPill(layout);
            layout->addStretch(1);
        }
        m_problemScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_problemScroll->setToolTip(QString());
        m_problemScroll->show();
        updateProblemAreaHeight();
        updateCardBorder();
        return;
    }

    // В шапке — САМАЯ ВАЖНАЯ проблема. Список уже отсортирован источником
    // (ошибка > предупреждение), но не полагаемся на это: ищем минимум.
    int worst = 0;
    for (int i = 1; i < problems.size(); ++i)
        if (problems.at(i).severity < problems.at(worst).severity)
            worst = i;

    setProblemLabel(problems.at(worst).code, problems.at(worst).severity);
    // Окантовку считает updateCardBorder(): она объединяет статус
    // тестирования и худшую проблему.

    auto *layout = qobject_cast<QVBoxLayout *>(m_problemBox->layout());

    // ПИЛЮЛЯ ТЕСТОВ — ПЕРВОЙ, до ошибок и предупреждений (заказ: «обязательно
    // перед пилюлями ошибок и варнингов»). Это ответ на вопрос «было
    // тестирование или нет», а не статус конкретной ошибки. Рисуется всегда.
    addTestPill(layout);

    // Показываем 5 строк (заказчик: «пусть 5 видно, остальное скроллится»).
    constexpr int kVisibleRows = 5;
    int shown = 0;
    for (const ProblemLine &p : problems) {
        // Каждая проблема — СВОЯ пилюля-капсула своего цвета.
        //
        // Почему один QLabel, а не QWidget с вложенными подписями: у QLabel
        // фон со скруглением рисуется надёжно, и капсула получается настоящей.
        // У QWidget скругление терялось (проверено на снимке: углы прямые).
        auto *rowWidget = new QLabel(m_problemBox);
        rowWidget->setObjectName(QStringLiteral("ProblemPill"));
        rowWidget->setStyleSheet(problemPillStyle(p.severity));
        rowWidget->setFixedHeight(kPillHeight);
        rowWidget->setTextInteractionFlags(Qt::TextSelectableByMouse);
        // Текст одной строкой: перенос внутри фиксированной по высоте
        // капсулы обрезал бы хвост. Длинные сообщения сокращаются
        // многоточием, полный текст — в подсказке.
        rowWidget->setWordWrap(false);
        rowWidget->setTextFormat(Qt::PlainText);
        rowWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        // Содержимое: «W0611 · текст · Стр. 5». Разделитель — точка-маркер,
        // как в шапке карточки («Ошибка · E101»).
        const QString codeText = p.code.isEmpty() ? QStringLiteral("—") : p.code;
        QString content = QStringLiteral("&#160;&#160;<b>%1</b>&#160;&#160;·&#160;&#160;%2")
                              .arg(codeText.toHtmlEscaped(),
                                   p.message.toHtmlEscaped());
        if (p.line1Based > 0)
            content += QStringLiteral("&#160;&#160;·&#160;&#160;Стр. %1")
                           .arg(p.line1Based);
        rowWidget->setText(content);
        rowWidget->setTextFormat(Qt::RichText);
        rowWidget->setToolTip(p.message);
        // Отступы внутри капсулы: QLabel не знает padding из QSS для
        // содержимого, поэтому поля заданы отступом текста.
        rowWidget->setContentsMargins(0, 0, 0, 0);
        rowWidget->setIndent(11);

        layout->addWidget(rowWidget);
        rowWidget->show();
        m_problemRows.append(rowWidget);
        ++shown;
        if (shown >= kVisibleRows)
            break;
    }
    layout->addStretch(1);

    const bool clipped = problems.size() > kVisibleRows;
    m_problemScroll->setVerticalScrollBarPolicy(clipped ? Qt::ScrollBarAsNeeded
                                                        : Qt::ScrollBarAlwaysOff);
    m_problemScroll->setToolTip(
        clipped ? tr("Всего проблем: %1 — прокрутите список").arg(problems.size())
                : QString());
    m_problemScroll->show();
    // Контейнер мог быть скрыт ранним выходом — показываем его вместе со
    // столбиком, иначе новые пилюли останутся невидимыми.
    m_problemBox->show();
    updateProblemAreaHeight();
    updateCardBorder();
}

// Лейбл-пилюля в первом ряду шапки: «Ошибка · E101» / «Предупреждение · W0611».
// Пустой код — лейбл скрыт. Именно здесь раньше была серая точка: она
// показывала только факт проблемы, но не её вид и код.
void CellWidget::setProblemLabel(const QString &code, int severity)
{
    if (!m_diagBadge)
        return;
    
    if (code.isEmpty()) {
        // Пустой код — не повод гасить лейбл, если проблемы в ячейке ЕСТЬ:
        // так приходит LSP («нет кода» у pyflakes), и раньше это стирало
        // уже показанную синтаксическую ошибку.
        if (!m_problems.isEmpty())
            return;
        m_diagBadge->hide();
        m_diagBadge->clear();
        return;
    }
    // «Ошибка · E101» / «Предупреждение · W0611»: уровень словом, код —
    // значением. Ровно то, что просил заказчик: над ячейкой виден код,
    // по которому видно, что именно сломает прогон.
    const QString level = LspDiagnostics::severityLabel(severity);
    m_diagBadge->setText(tr("%1 · %2").arg(level, code));
    QString bg = QString::fromLatin1(UiMetrics::Palette::kErrorBg);
    QString border = QString::fromLatin1(UiMetrics::Palette::kErrorBorder);
    QString fg = QString::fromLatin1(UiMetrics::Palette::kErrorFg);
    if (severity == 2) {
        bg = QString::fromLatin1(UiMetrics::Palette::kWarnBg);
        border = QString::fromLatin1(UiMetrics::Palette::kWarnBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kWarnFg);
    } else if (severity == 3) {
        bg = QString::fromLatin1(UiMetrics::Palette::kInfoBg);
        border = QString::fromLatin1(UiMetrics::Palette::kInfoBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kInfoFg);
    } else if (severity >= 4) {
        bg = QString::fromLatin1(UiMetrics::Palette::kTipBg);
        border = QString::fromLatin1(UiMetrics::Palette::kTipBorder);
        fg = QString::fromLatin1(UiMetrics::Palette::kTipFg);
    }
    UiMetrics::restylePill(m_diagBadge, bg, border, fg);
    m_diagBadge->show();
}

void CellWidget::hideDiagnosticBanner()
{
    m_diagKind = DiagKind::Hidden;
    if (m_diagBanner)
        m_diagBanner->setVisible(false);
    setDiagnosticBadge(false, QString());
}

void CellWidget::setRunStatus(const QString &statusText, const QString &color)
{
    // Статус прогона живёт ТОЛЬКО в пилюле: отдельный бейдж в шапке дублировал
    // её («Выполнено» и «Не тестировалось» рядом), и казалось, что это два
    // разных факта.
    m_runStatusText = statusText;
    m_runStatusColor = color;
    // Пилюля показывает результат прогона — перерисовываем её сразу.
    applyProblemView();
}

void CellWidget::setMoveEnabled(bool up, bool down)
{
    // Логические флаги позиции (первая/последняя ячейка) храним отдельно:
    // фактическая доступность кнопок = позиция И разрешение правки.
    m_moveUpAllowed = up;
    m_moveDownAllowed = down;
    m_upBtn->setEnabled(up && m_editUnlocked);
    m_downBtn->setEnabled(down && m_editUnlocked);
}

// ---------------------------------------------------------------------------
// Иконки тестов в гуттере
// ---------------------------------------------------------------------------
namespace {

// Мостик между значком гуттера CodeEditor и логикой в testguttermarks.h.
inline CodeEditor::GutterMark toGutterMark(TestGutter::Mark m)
{
    switch (m) {
    case TestGutter::Mark::None:       return CodeEditor::GutterMark::None;
    case TestGutter::Mark::Runnable:   return CodeEditor::GutterMark::Runnable;
    case TestGutter::Mark::TestPassed: return CodeEditor::GutterMark::TestPassed;
    case TestGutter::Mark::TestFailed: return CodeEditor::GutterMark::TestFailed;
    case TestGutter::Mark::Stale:      return CodeEditor::GutterMark::Stale;
    }
    return CodeEditor::GutterMark::None;
}

} // namespace

void CellWidget::updateTestGutterIcons()
{
    // Раскладку значков считает TestGutter (чистая функция), здесь — только
    // перенос номера строки и вызов CodeEditor.
    const QStringList lines = m_editor->toPlainText().split(QLatin1Char('\n'));
    QMap<int, CodeEditor::GutterMark> marks;
    for (int i = 0; i < lines.size(); ++i) {
        const TestGutter::Mark m = m_testVerdicts.markFor(lines.at(i));
        if (m != TestGutter::Mark::None)
            marks.insert(i + 1, toGutterMark(m));
    }
    m_testMarks = marks;
    m_editor->setGutterMarks(marks);
}

void CellWidget::setTestLineStatus(int line1Based, bool passed)
{
    // Номер строки приходит из документа (в исходнике раннера нумерация
    // совпадает с редактором), а вердикт запоминаем по ТЕКСТУ объявления.
    const QTextBlock block = m_editor->document()->findBlockByNumber(line1Based - 1);
    if (!block.isValid())
        return;
    const QString text = block.text();
    if (!TestGutter::isTestDecl(text.trimmed()))
        return;   // строка перестала быть тестом за время прогона
    m_testVerdicts.record(TestGutter::declKey(text), passed);
    updateTestGutterIcons();
    // Вердикт изменился — капсула тестов обязана это показать немедленно,
    // иначе гуттер зелёный, а пилюля всё ещё «Не тестировалось».
    applyProblemView();
}

void CellWidget::resetTestGutterStatuses()
{
    m_testVerdicts.clear();
    updateTestGutterIcons();
    // Сброс возвращает все ячейки к «Не тестировалось» — в том числе пилюлю.
    applyProblemView();
}

// Правка кода делает прежние вердикты неактуальными. Помечаем только те
// тесты, чей текст объявления ИЗМЕНИЛСЯ: правка соседней строки не должна
// гасить результаты половины блокнота.
void CellWidget::markTestVerdictsStale()
{
    const QStringList lines = m_editor->toPlainText().split(QLatin1Char('\n'));
    if (m_testVerdicts.markStale(lines)) {
        updateTestGutterIcons();
        // Код изменился — вердикт устарел, и капсула должна сказать об этом.
        applyProblemView();
    }
}

// «Было тестирование или нет» — ровно два вопроса, и оба решаются по
// вердиктам гуттера, а не по наличию цифр в заголовке:
//   1. есть ли в ячейке тест вообще (пригодится для подсказки: у ячейки без
//      тестов «не тестировалось» — единственно верный статус);
//   2. проставлял ли кто-то вердикт (тесты запускали).
// Пилюля строится в ЛЮБОМ случае: «Не тестировалось» — это тоже ответ.
CellWidget::TestPillInfo CellWidget::testPillInfo() const
{
    TestPillInfo info;

    // Тесты ищем по объявлениям, а не по отметкам: отметка появляется только
    // после прогона, а пилюля «Не тестировалось» нужна и до него.
    if (!m_editor || !m_editor->document())
        return info;
    for (QTextBlock block = m_editor->document()->firstBlock(); block.isValid();
         block = block.next()) {
        // Ищем ЛЮБОЕ объявление: и тест, и обычную функцию (`def forward`,
        // `def train`). Раннер отмечает прогон и у них, и свежая функция
        // без единого `def test_` — тоже пройденное тестирование.
        if (!TestGutter::isTestDecl(block.text().trimmed())
            && !TestGutter::isRunnableDecl(block.text().trimmed()))
            continue;
        info.applicable = true;
        break;
    }

    for (auto it = m_testMarks.constBegin(); it != m_testMarks.constEnd(); ++it) {
        switch (it.value()) {
        case CodeEditor::GutterMark::TestPassed:
            info.ran = true;
            break;
        case CodeEditor::GutterMark::TestFailed:
        case CodeEditor::GutterMark::Stale:
            // Устаревший вердикт считается «не пройден»: код менялся после
            // прогона, и ручаться за результат нельзя.
            info.ran = true;
            ++info.failed;
            break;
        case CodeEditor::GutterMark::Runnable:
            // Объявление есть, вердикта ещё нет — это и есть «не тестировалось».
            info.applicable = true;
            break;
        default:
            break;
        }
    }
    info.allPassed = info.ran && info.failed == 0;

    // Выполнение ячейки — в ту же пилюлю: две капсулы об одном прогоне
    // («Не тестировалось» и «Выполнено») только путали.
    if (m_runStatusText == tr("Готово"))
        info.runText = tr("Выполнено");
    else
        info.runText = m_runStatusText;
    info.runColor = m_runStatusColor;
    if (!info.runText.isEmpty())
        info.ran = true;   // ячейку уже запускали — это тоже «тестирование»
    return info;
}

QStringList CellWidget::testLines() const
{
    QStringList out;
    for (const QPair<int, CodeEditor::GutterMark> &mark : m_testMarks.toStdMap()) {
        const QTextBlock block = m_editor->document()->findBlockByNumber(mark.first - 1);
        if (block.isValid() && TestGutter::isTestDecl(block.text().trimmed()))
            out.append(block.text().trimmed());
    }
    return out;
}

QList<int> CellWidget::failedTestLines() const
{
    QList<int> out;
    for (auto it = m_testMarks.constBegin(); it != m_testMarks.constEnd(); ++it) {
        // Stale тоже «требует перепрогона»: код изменён после вердикта.
        if (it.value() == CodeEditor::GutterMark::TestFailed
            || it.value() == CodeEditor::GutterMark::Stale)
            out.append(it.key());
    }
    return out;
}

bool CellWidget::hasFailedTests() const
{
    for (auto it = m_testMarks.constBegin(); it != m_testMarks.constEnd(); ++it) {
        if (it.value() == CodeEditor::GutterMark::TestFailed
            || it.value() == CodeEditor::GutterMark::Stale)
            return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// События
// ---------------------------------------------------------------------------
bool CellWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_markdownView->viewport()
        && event->type() == QEvent::MouseButtonDblClick) {
        onMarkdownViewDoubleClicked();
        return true;
    }
    // Клик по бейджу «Ошибка E0602» — показать описание (плашку под ячейкой).
    if (watched == m_diagBadge && event->type() == QEvent::MouseButtonRelease) {
        if (m_diagBanner) {
            m_diagBanner->setVisible(true);
            // Блокноту — просьба докрутить карточку до плашки.
            emit diagnosticBannerRevealRequested(m_cellId);
        }
        return true;
    }
    return QFrame::eventFilter(watched, event);
}
