// outputwidget.cpp
#include "outputwidget.h"
#include "outputblocksize.h"

#include <QFontDatabase>
#include <QRegularExpression>
#include <QMouseEvent>
#include <QHBoxLayout>
#include <QJsonValue>
#include <QLabel>
#include <QScrollArea>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// Общий стиль карточки вывода: светлая тема, цвета из системной палитры
// (не жёсткие «Breeze Dark» — см. согласование с заказчиком).
QString boxStyleSheet(const QString &bg, const QString &border, const QString &fg)
{
    return QStringLiteral(
               "QTextBrowser { background: %1; border: 1px solid %2;"
               " border-radius: 6px; color: %3; padding: 6px; }")
        .arg(bg, border, fg);
}

QString monoFontFamily()
{
    const QStringList families = QFontDatabase::families();
    for (const QString &candidate : {QStringLiteral("JetBrains Mono"),
                                     QStringLiteral("Fira Code"),
                                     QStringLiteral("Cascadia Code"),
                                     QStringLiteral("DejaVu Sans Mono"),
                                     QStringLiteral("Consolas"),
                                     QStringLiteral("monospace")}) {
        if (families.contains(candidate, Qt::CaseInsensitive))
            return candidate;
    }
    return QStringLiteral("monospace");
}

// Складывает массив строк Jupyter (или одиночную строку) в один текст.
QString joinJupyterText(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    if (!value.isArray())
        return QString();
    QString result;
    for (const QJsonValue &line : value.toArray())
        result += line.toString();
    return result;
}

} // namespace

// ---------------------------------------------------------------------------
// Конструктор
// ---------------------------------------------------------------------------
OutputWidget::OutputWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("CellOutputWidget"));
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(0, 0, 0, 0);
    m_rootLayout->setSpacing(3);

    // Тело вывода скрыто до первого блока: пустой блок не занимает места.
    m_body = new QWidget(this);
    m_bodyScroll = new QScrollArea(this);
    m_bodyScroll->setWidgetResizable(true);
    m_bodyScroll->setFrameShape(QFrame::NoFrame);
    m_bodyScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_bodyScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    m_bodyLayout = new QVBoxLayout(m_body);
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(4);
    m_bodyLayout->addStretch(1);
    m_bodyScroll->setWidget(m_body);

    m_rootLayout->addWidget(m_bodyScroll);
    m_bodyScroll->hide();

    // Заголовок создаётся лениво — после первого вывода (ensureHeader).
    setStatus(Status::None);
}

OutputWidget::~OutputWidget() = default;

// ---------------------------------------------------------------------------
// Заголовок «● Выполнено   Python 3   Стр 4/19   ⌄ Развернуть»
// ---------------------------------------------------------------------------
void OutputWidget::ensureHeader()
{
    if (m_statusLabel)
        return;

    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("CellOutputHeader"));
    // Шапка фиксированной высоты: от неё считается высота всего блока
    // вывода. Раньше высота «плавала» от содержимого, и когда лейбл статуса
    // стал пустым, тело вывода вылезало за границы блока.
    header->setFixedHeight(26);
    header->setCursor(Qt::PointingHandCursor);

    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(8, 3, 8, 3);
    hl->setSpacing(6);

    m_statusDot = new QLabel(header);
    m_statusDot->setFixedSize(8, 8);
    m_statusDot->setStyleSheet(QStringLiteral(
        "background:#9aa0a6; border-radius:4px;"));

    m_statusLabel = new QLabel(header);
    m_statusLabel->setStyleSheet(QStringLiteral("font-weight:600;"));

    m_captionLabel = new QLabel(header);
    m_captionLabel->setStyleSheet(QStringLiteral("color:#5f6368;"));

    m_linesLabel = new QLabel(header);
    m_linesLabel->setStyleSheet(QStringLiteral("color:#5f6368;"));

    m_expandBtn = new QToolButton(header);
    m_expandBtn->setAutoRaise(true);
    m_expandBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_expandBtn->setCursor(Qt::PointingHandCursor);
    connect(m_expandBtn, &QToolButton::clicked, this, [this]() {
        setExpanded(!m_expanded);
    });

    // Статус выполнения здесь НЕ показываем: он живёт в пилюле под
    // карточкой (три «Выполнено» подряд читались как три разных факта).
    // Точку убираем, а лейбл оставляем в раскладке пустым: он держит
    // высоту шапки, от которой считается высота всего блока вывода.
    m_statusDot->hide();
    hl->addWidget(m_statusLabel);
    hl->addWidget(m_captionLabel);
    hl->addStretch(1);
    hl->addWidget(m_linesLabel);
    hl->addWidget(m_expandBtn);

    // Заголовок ведёт себя как одна кнопка: клик по любой его части
    // сворачивает/разворачивает тело. Свёрнутость хранится в m_collapsed,
    // поэтому «проверяемое» состояние кнопки не нужно (иначе двойной клик
    // по кнопке «Развернуть» и по заголовку конфликтовал бы).

    // Вставляем заголовок первым элементом.
    m_headerWidget = header;
    m_rootLayout->insertWidget(0, header);

    // Клик по самому заголовку (и по нему целиком) — свернуть/развернуть тело.
    header->installEventFilter(this);

    updateHeader();
}

void OutputWidget::updateHeader()
{
    if (!m_statusLabel)
        return;

    QString dotColor;
    QString label;
    switch (m_status) {
    case Status::None:    dotColor = QStringLiteral("#9aa0a6"); label = tr("Не выполнялось"); break;
    case Status::Running: dotColor = QStringLiteral("#1a73e8"); label = tr("Выполняется…");  break;
    case Status::Ok:      dotColor = QStringLiteral("#34a853"); label = tr("Выполнено");     break;
    case Status::Error:   dotColor = QStringLiteral("#ea4335"); label = tr("Ошибка");        break;
    }
    // См. ensureHeader(): статус в шапке вывода не выводится — его
    // показывает пилюля под карточкой. Лейбл остаётся пустым.
    Q_UNUSED(dotColor);
    Q_UNUSED(label);
    if (m_statusLabel)
        m_statusLabel->setText(QString());

    m_captionLabel->setText(m_executionCaption);

    if (m_totalLines > 0) {
        m_linesLabel->setText(tr("Стр %1 / %2")
                                  .arg(qMin(m_currentLine, m_totalLines))
                                  .arg(m_totalLines));
        m_linesLabel->show();
    } else {
        m_linesLabel->hide();
    }

    m_expandBtn->setText(m_expanded ? tr("Свернуть") : tr("Развернуть"));
    m_expandBtn->setToolTip(m_expanded
                                ? tr("Вернуть ограничение высоты вывода")
                                : tr("Показать вывод целиком, без внутренней прокрутки"));
}

void OutputWidget::setStatus(Status status, const QString &statusText)
{
    m_status = status;
    m_statusText = statusText;
    ensureHeader();
    updateHeader();

    if (status == Status::Error) {
        // Упавший вывод нельзя прятать — пользователь должен видеть трейсбек.
        setCollapsed(false);
    } else if (status == Status::Ok) {
        // Успешный прогон сворачивается автоматически (требование ТЗ).
        setCollapsed(true);
    }
    updateHeight();
}

void OutputWidget::setLineInfo(int currentLine, int totalLines)
{
    m_currentLine = currentLine;
    m_totalLines = totalLines;
    updateHeader();
}

void OutputWidget::setExecutionCaption(const QString &text)
{
    m_executionCaption = text;
    updateHeader();
}

void OutputWidget::onHeaderClicked()
{
    setCollapsed(!m_collapsed);
}

bool OutputWidget::eventFilter(QObject *watched, QEvent *event)
{
    // Клик по заголовочной полосе (не по кнопке «Развернуть» — её сигнал
    // обрабатывается отдельно) сворачивает/разворачивает тело.
    if (event->type() == QEvent::MouseButtonRelease
        && m_statusDot && watched == m_statusDot->parentWidget()) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me && me->button() == Qt::LeftButton) {
            // Убедимся, что клик не пришёлся на кнопку «Развернуть».
            if (m_expandBtn && m_expandBtn->geometry().contains(me->pos()))
                return QWidget::eventFilter(watched, event);
            onHeaderClicked();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

// ---------------------------------------------------------------------------
// Заполнение
// ---------------------------------------------------------------------------
void OutputWidget::clear()
{
    // Удаляем все блоки вывода, оставляя только stretch.
    while (m_bodyLayout->count() > 1) {
        QLayoutItem *item = m_bodyLayout->takeAt(0);
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }
    m_blockCount = 0;
    m_collapsed = true;
    m_status = Status::None;
    m_statusText.clear();
    m_currentLine = 0;
    m_totalLines = 0;
    if (m_statusLabel)
        updateHeader();
    m_bodyScroll->hide();
    updateHeight();
}

void OutputWidget::setOutputs(const QJsonArray &outputs)
{
    clear();
    if (outputs.isEmpty()) {
        updateHeight();
        return;
    }

    bool hasError = false;
    for (const QJsonValue &value : outputs) {
        if (!value.isObject())
            continue;
        const QJsonObject obj = value.toObject();
        const QString type = obj.value(QStringLiteral("output_type")).toString();

        if (type == QLatin1String("stream")) {
            const bool isErr = obj.value(QStringLiteral("name")).toString()
                               == QLatin1String("stderr");
            appendOutputHelper(obj);
        } else if (type == QLatin1String("error")) {
            hasError = true;
            appendOutputHelper(obj);
        } else {
            appendOutputHelper(obj);
        }
    }
    Q_UNUSED(hasError);

    // Свёрнутость по статусу, если статус сильнее «None».
    if (!m_statusText.isEmpty() && m_status == Status::None)
        m_status = Status::Ok;

    if (m_status == Status::Error)
        setCollapsed(false);
    else if (m_status == Status::Ok)
        setCollapsed(true);
    else if (m_bodyScroll)
        m_bodyScroll->show();

    updateHeight();
}

// Вспомогательная точка: разбор одного объекта output в UI-блок.
void OutputWidget::appendOutputHelper(const QJsonObject &obj)
{
    const QString type = obj.value(QStringLiteral("output_type")).toString();

    if (type == QLatin1String("stream")) {
        const bool isErr = obj.value(QStringLiteral("name")).toString()
                           == QLatin1String("stderr");
        addPlainBlock(joinJupyterText(obj.value(QStringLiteral("text"))), isErr);
        return;
    }

    if (type == QLatin1String("error")) {
        addErrorMessage(obj.value(QStringLiteral("ename")).toString(),
                        obj.value(QStringLiteral("evalue")).toString(),
                        joinJupyterText(obj.value(QStringLiteral("traceback"))));
        return;
    }

    // execute_result / display_data
    const QJsonObject data = obj.value(QStringLiteral("data")).toObject();
    if (data.contains(QStringLiteral("text/html"))) {
        addHtmlBlock(joinJupyterText(data.value(QStringLiteral("text/html"))));
    } else if (data.contains(QStringLiteral("text/markdown"))) {
        addHtmlBlock(joinJupyterText(data.value(QStringLiteral("text/markdown"))));
    } else if (data.contains(QStringLiteral("text/plain"))) {
        addPlainBlock(joinJupyterText(data.value(QStringLiteral("text/plain"))), false);
    }
}

void OutputWidget::appendOutput(const QJsonObject &output)
{
    ensureHeader();
    appendOutputHelper(output);
    m_bodyScroll->show();
    m_collapsed = false;
    updateHeight();
}

void OutputWidget::appendStdout(const QString &text)
{
    if (text.isEmpty())
        return;
    ensureHeader();
    addPlainBlock(text, false);
    m_bodyScroll->show();
    updateHeight();
}

void OutputWidget::appendStderr(const QString &text)
{
    if (text.isEmpty())
        return;
    ensureHeader();
    addPlainBlock(text, true);
    m_bodyScroll->show();
    updateHeight();
}

// ---------------------------------------------------------------------------
// Блоки вывода
// ---------------------------------------------------------------------------
void OutputWidget::addPlainBlock(const QString &text, bool isStderr)
{
    if (text.isEmpty())
        return;

    auto *browser = new QTextBrowser(m_body);
    browser->setObjectName(isStderr ? QStringLiteral("OutputStderr")
                                    : QStringLiteral("OutputStdout"));
    browser->setOpenExternalLinks(true);
    browser->setFrameShape(QFrame::NoFrame);
    browser->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    browser->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    browser->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    QFont mono(monoFontFamily());
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSizeF(9.5);
    browser->setFont(mono);

    browser->setStyleSheet(boxStyleSheet(
        isStderr ? QStringLiteral("#fdecea") : QStringLiteral("#f8f9fa"),
        isStderr ? QStringLiteral("#f5c6c2") : QStringLiteral("#dadce0"),
        isStderr ? QStringLiteral("#a50e0e") : QStringLiteral("#202124")));
    browser->setPlainText(text);

    // Высота: по содержимому, но не больше половины лимита, чтобы 200 строк
    // stdout не вытеснили карточку за пределы экрана.
    // Та же формула, что у ошибки (см. outputblocksize.h).
    const int lineH = QFontMetrics(mono).height();
    const int kChrome = 12;
    const int contentPx = OutputBlockSize::documentHeightPx(browser->document(), lineH);
    browser->setFixedHeight(
        qMax(lineH + kChrome,
             OutputBlockSize::compute(contentPx, lineH, /*maxHeight*/ 160 + kChrome,
                                      kChrome)));

    m_bodyLayout->insertWidget(m_bodyLayout->count() - 1, browser);
    ++m_blockCount;
}

void OutputWidget::addHtmlBlock(const QString &html, bool plainFallback)
{
    if (html.isEmpty())
        return;

    auto *browser = new QTextBrowser(m_body);
    browser->setObjectName(QStringLiteral("OutputHtml"));
    browser->setOpenExternalLinks(true);
    browser->setFrameShape(QFrame::NoFrame);
    browser->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    browser->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    browser->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    browser->setStyleSheet(boxStyleSheet(
        QStringLiteral("#ffffff"),
        QStringLiteral("#dadce0"),
        QStringLiteral("#202124")));

    // Pandas формирует <table class="dataframe"> без стилей — даём читаемый вид.
    const QString styled = QStringLiteral(
        "<style>"
        ".dataframe{border-collapse:collapse;font-size:12px;}"
        ".dataframe th{background:#f1f3f4;font-weight:600;padding:4px 10px;"
        "border:1px solid #dadce0;text-align:left;}"
        ".dataframe td{padding:4px 10px;border:1px solid #e8eaed;}"
        "pre{margin:0;}"
        "</style>") + (plainFallback ? html.toHtmlEscaped() : html);

    browser->setHtml(styled);

    const int blockHeight = qMin(240, int(browser->document()->size().height() + 14));
    browser->setFixedHeight(qMax(30, static_cast<int>(blockHeight)));

    m_bodyLayout->insertWidget(m_bodyLayout->count() - 1, browser);
    ++m_blockCount;
}

void OutputWidget::addErrorMessage(const QString &ename, const QString &evalue,
                                   const QString &traceback)
{
    ensureHeader();
    m_status = Status::Error;
    m_statusText = ename.isEmpty() ? evalue
                                   : QStringLiteral("%1: %2").arg(ename, evalue);
    updateHeader();

    auto *browser = new QTextBrowser(m_body);
    browser->setObjectName(QStringLiteral("OutputError"));
    browser->setOpenExternalLinks(false);
    browser->setFrameShape(QFrame::NoFrame);
    // Прокрутка ВКЛЮЧЕНА: трейсбек длиннее потолка не должен «терять»
    // причину ошибки — она почти всегда в последней строке. Как у ячеек:
    // блок показывает столько строк, сколько влезает, остальное листается.
    browser->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    browser->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    // Перенос строк обязателен: путь «File "<cell ...>", line 42» длиннее
    // карточки, а при горизонтальной прокрутке пользователь видел лишь
    // начало строки. Код ошибки должен читаться без прокрутки.
    browser->setLineWrapMode(QTextEdit::WidgetWidth);
    browser->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    browser->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    QFont mono(monoFontFamily());
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSizeF(9.5);
    browser->setFont(mono);

    browser->setStyleSheet(boxStyleSheet(
        QStringLiteral("#fdecea"),
        QStringLiteral("#f5a9a0"),
        QStringLiteral("#a50e0e")));

    // traceback приходит с ANSI-кодами — вырезаем, иначе в <pre> виден мусор.
    const QString cleanTrace = stripAnsi(traceback);
    const QString header = evalue.isEmpty()
                               ? ename
                               : QStringLiteral("%1: %2").arg(ename, evalue);
    browser->setHtml(QStringLiteral(
        "<pre style='margin:0;white-space:pre-wrap;'>%1\n</pre>"
        "<div style='font-weight:600;margin-top:6px;'>%2</div>")
        .arg(cleanTrace.toHtmlEscaped().trimmed(),
             header.toHtmlEscaped()));

    // Высота — по блокам (DocumentSize см. outputblocksize.h): size().height()
    // до раскладки отдаёт строки, а не пиксели. Без этого блок схлопывался
    // до одной строки и «обрезался» на середине.
    const int lineH = QFontMetrics(mono).height();
    const int kErrorBlockCap = 200;   // потолок блока ошибки
    const int kChrome = 12;           // padding 6+6 из boxStyleSheet
    const int contentPx = OutputBlockSize::documentHeightPx(browser->document(), lineH);
    browser->setFixedHeight(
        qMax(lineH + kChrome,
             OutputBlockSize::compute(contentPx, lineH, kErrorBlockCap, kChrome)));

    m_bodyLayout->insertWidget(m_bodyLayout->count() - 1, browser);
    ++m_blockCount;
}

// ---------------------------------------------------------------------------
// Видимость / высота
// ---------------------------------------------------------------------------
bool OutputWidget::isEmpty() const
{
    return m_blockCount == 0;
}

void OutputWidget::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    if (m_bodyScroll)
        m_bodyScroll->setVisible(!collapsed && m_blockCount > 0);
    updateHeight();
    emit collapseRequested();
}

void OutputWidget::setExpanded(bool expanded)
{
    if (m_expanded == expanded)
        return;
    m_expanded = expanded;
    // «Развернуть» означает «показать всё, даже если свёрнуто».
    if (expanded && !isEmpty()) {
        m_collapsed = false;
        if (m_bodyScroll)
            m_bodyScroll->setVisible(true);
    }
    updateHeader();
    updateHeight();
    emit expandToggled(expanded);
}

void OutputWidget::updateHeight()
{

    if (isEmpty() && m_status == Status::None) {
        setVisible(false);
        setFixedHeight(0);
        return;
    }
    setVisible(true);

    // Заголовок всегда виден: «Python 3 · Стр N/M · Развернуть».
    // Высоту берём от самой полосы с нижней границей в 26 px — прежний
    // расчёт через лейбл статуса ломался, когда лейбл скрыт.
    int headerHeight = 26;
    if (m_headerWidget)
        headerHeight = qMax(26, m_headerWidget->sizeHint().height());

    if (m_collapsed || isEmpty()) {
        // Явно скрываем тело: setCollapsed() здесь не вызывается, и при
        // загрузке готовых выводов из файла тело оставалось видимым.
        if (m_bodyScroll)
            m_bodyScroll->hide();
        setFixedHeight(headerHeight);
        return;
    }

    if (m_expanded) {
        // «Развернуть» — показываем всё, но без бесконечности.
        // Показываем тело, чтобы sizeHint() был честным (скрытый виджет
        // возвращает 0, и высота «не разворачивалась»).
        m_bodyScroll->setVisible(true);
        m_bodyScroll->updateGeometry();
        m_body->adjustSize();
        const int content = qMax(m_body->sizeHint().height(),
                                 m_bodyScroll->widget()->sizeHint().height());
        setFixedHeight(headerHeight + qMax(content, m_maxHeight) + 8);
        return;
    }

    setFixedHeight(headerHeight + m_maxHeight);
}

void OutputWidget::rebuildFromBlocks()
{
    // Используется при смене темы/шрифта — сейчас не требуется.
}

// ---------------------------------------------------------------------------
// Служебное
// ---------------------------------------------------------------------------
QString OutputWidget::stripAnsi(const QString &text)
{
    // Удаляем CSI-последовательности (\x1b[...m и прочие).
    static const QRegularExpression ansi(
        QStringLiteral("\\x1b\\[[0-9;]*[A-Za-z]"));
    QString result = text;
    result.remove(ansi);
    return result;
}
