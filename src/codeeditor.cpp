// codeeditor.cpp
#include "codeeditor.h"
#include "celljsonview.h"
#include <algorithm>
#include <QJsonDocument>
#include <QTextBlock>
#include "neuro_programm.h"
#include "lspdiagnosticselections.h"
#include "stickyscrollarea.h"
#include "qhtmldelegate.h"
#include "aipromptwidget.h"
#include "erroroverlaywidget.h"
#include "diagnosticcardwidget.h"

#include <QJsonObject>
#include <QCursor>
#include <QScreen>
#include <QGuiApplication>
#include <QVBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QHash>
#include <QUrl>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QKeyEvent>
#include <QTimer>
#include <QComboBox>
#include <QStackedWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QTextBlock>
#include <QSettings>
#include <QWheelEvent>
#include "minimaparea.h"
#include "breezeflatstyle.h"
#include "ui_neuro_programm.h"
#include <QScrollBar>
#include <QtMath>
#include <QAbstractTextDocumentLayout>
#include "embeddedheight.h"
#include "wheeldispatch.h"
#include <QPolygonF>
#include <QStatusBar>
#include <QDateTime>
#include <QFuture>
#include <QMenu>
#include <QTextBlock>
#include <QTimer>
#include <QPushButton>
#include <QShortcut>
#include <QProcess>
#include <QTemporaryFile>
#include <QTextStream>
#include <QSettings>
#include <QStyleFactory>
#include <qtconcurrentrun.h>
#include <vector>
#include <QUrl>

// Реальный ли это путь к файлу (а не служебный objectName редактора-панели)?
// Панели сплита имеют objectName вида "m_splitPaneEditor_N" — если адресовать
// такой «путь» LSP, pylsp падает с KeyError и перестаёт обслуживать все файлы.
static bool lspPathIsRealFile(const QString &path)
{
    if (path.isEmpty()) return false;
    if (path.startsWith(QStringLiteral("file:")))
        return lspPathIsRealFile(QUrl(path).toLocalFile());
    if (!path.contains(QLatin1Char('/'))) return false;           // не путь вообще
    if (path.contains(QStringLiteral("m_splitPaneEditor"))) return false;
    if (path.endsWith(QLatin1Char('/'))) return false;             // каталог
    return true;
}

QList<CodeEditor::LspErrorData> CodeEditor::currentLspErrors;
QStringList CodeEditor::lastLspDiagnostics;
QString     CodeEditor::lastLspDiagnosticsFilePath;
QColor CodeEditor::s_indentGuideColor(0xb0, 0xb4, 0xbc);

LineNumberArea::LineNumberArea(CodeEditor *editor)
    : QWidget(editor), codeEditor(editor)
{

}

void LineNumberArea::paintEvent(QPaintEvent *event) {
    codeEditor->lineNumberAreaPaintEvent(event);
}

// =========================================================================
// РЕАЛИЗАЦИЯ С НУЛЯ: ПЕРЕХВАТ КЛИКА МЫШИ НА БОКОВОЙ ПОЛОСЕ ЦИФР
// =========================================================================
void LineNumberArea::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        // Если кликнули левой кнопкой — передаем координаты Y в родительский CodeEditor
        if (codeEditor) {
            codeEditor->handleGutterClick(event->pos());
        }
    } else {
        // Клики правой кнопкой мыши (например, для контекстного меню) отдаем дальше виджету
        QWidget::mousePressEvent(event);
    }
}


PythonHighlighter::PythonHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent)
{
    // 1. Ключевые слова Python (Связываем регулярку напрямую с адресом формата класса)
    const QString keywordPatterns[] = {
        "\\bclass\\b", "\\bdef\\b", "\\bimport\\b", "\\bfrom\\b", "\\bas\\b",
        "\\bif\\b", "\\belse\\b", "\\belif\\b", "\\bfor\\b", "\\bwhile\\b",
        "\\bin\\b", "\\breturn\\b", "\\bpass\\b", "\\btry\\b", "\\bexcept\\b",
        "\\bwith\\b", "\\bassert\\b", "\\bbreak\\b", "\\bcontinue\\b",
        "\\blambda\\b", "\\bprint\\b"
    };
    for (const QString &pattern : keywordPatterns) {
        highlightingRulesMap.insert(QRegularExpression(pattern), &keywordFormat);
    }

    // 2. Встроенные константы (True, False, None) (Запись напрямую в QMap)
    highlightingRulesMap.insert(QRegularExpression("\\b(True|False|None)\\b"), &constantFormat);

    // 3. Специфика PyTorch и ИИ (Выделяем классы торча, Модели, Тензоры)
    highlightingRulesMap.insert(QRegularExpression("\\b(torch|nn|optim|utils|data|Tensor|Module|Linear|Conv2d|ReLU|Sequential)\\b"), &pytorchFormat);

    // 4. Функции и методы (Например, __init__, forward, .append)
    highlightingRulesMap.insert(QRegularExpression("\\b[A-Za-z_][A-Za-z0-9_]*(?=\\()"), &functionFormat);

    // 5. Числа (Breeze Value: Терракотовый/Оранжевый)
    highlightingRulesMap.insert(QRegularExpression("\\b\\d+(\\.\\d+)?\\b"), &numberFormat);

    // 6. Однострочные строки в кавычках (Зелёный чистый)
    highlightingRulesMap.insert(QRegularExpression("\".*?\"|'.*?'"), &stringFormat);

    // 7. Однострочные комментарии #
    highlightingRulesMap.insert(QRegularExpression("#.*"), &commentFormat);

    // 8. Многострочные Docstrings-комментарии """ ... """ (Инициализируем регулярки)
    tripleSingleQuote = QRegularExpression("'''");
    tripleDoubleQuote = QRegularExpression("\"\"\"");

    // ЗАПУСКАЕМ ДИНАМИЧЕСКУЮ ЗАГРУЗКУ ЦВЕТОВ ИЗ РЕЕСТРА QSETTINGS
    loadThemeSettings();
}

void PythonHighlighter::highlightBlock(const QString &text)
{
    // Актуальная физическая длина текущего блока строки в ОЗУ
    int blockLength = text.length();
    if (blockLength <= 0) return;

    // =========================================================================
    // 1. ЦИКЛ ОБХОДА МАРКЕРОВ (Ключевые слова, def, class, torch, числа) [0:104]
    // =========================================================================
    auto i = highlightingRulesMap.constBegin();
    while (i != highlightingRulesMap.constEnd()) {
        QRegularExpressionMatchIterator matchIterator = i.key().globalMatch(text);
        while (matchIterator.hasNext()) {
            QRegularExpressionMatch match = matchIterator.next();

            int start = match.capturedStart();
            int length = match.capturedLength();

            // === БРОНИРОВАННАЯ UX-ЗАЩИТА ОТ ВЫЛЕТА ЗА ГРАНИЦЫ СТРОКИ ===
            if (start >= 0 && length > 0 && (start + length) <= blockLength) {
                setFormat(start, length, *(i.value())); // Безопасно красим [0:104]
            }
        }
        ++i;
    }

    // =========================================================================
    // 2. ЦИКЛ ОБРАБОТКИ МНОГОСТРОЧНЫХ DOCSTRINGS И КАВЫЧЕК [0:104]
    // =========================================================================
    setCurrentBlockState(0); // [0:104]
    int startIndex = 0;
    if (previousBlockState() != 1) { // [0:104]
        QRegularExpressionMatch match = tripleDoubleQuote.match(text); // [0:104]
        startIndex = match.capturedStart(); // [0:104]
    }

    while (startIndex >= 0 && startIndex < blockLength) { // Защита условия цикла
        QRegularExpressionMatch match = tripleDoubleQuote.match(text, startIndex + 3); // [0:104]
        int endIndex = match.capturedStart(); // [0:104]
        int commentLength;

        if (endIndex == -1) { // [0:104]
            setCurrentBlockState(1); // [0:104]
            commentLength = blockLength - startIndex; // Считаем строго до конца текущего блока [0:104]
        } else {
            commentLength = endIndex - startIndex + 3; // [0:104]
        }

        // === ВТОРОЙ АППАРАТНЫЙ БАРЬЕР ДЛЯ МНОГОСТРОЧНЫХ КОММЕНТАРИЕВ ===
        if (startIndex >= 0 && commentLength > 0 && (startIndex + commentLength) <= blockLength) {
            setFormat(startIndex, commentLength, multiLineCommentFormat); // Безопасно красим [0:104]
        }

        // Вычисляем следующий индекс с защитой от бесконечного цикла
        int nextMatchStart = tripleDoubleQuote.match(text, startIndex + commentLength).capturedStart();
        if (nextMatchStart == startIndex) break; // Защита от зависания на месте
        startIndex = nextMatchStart;
    }
}

void PythonHighlighter::loadThemeSettings()
{
    QSettings settings("PyTorchStudio", "EditorSettings");

    // Вытягиваем цвета из реестра. Если они отсутствуют, включаются ваши родные дефолтные цвета Breeze
    QColor keyCol(settings.value("Theme/KeywordColor", "#1b6ac7").toString());
    QColor constCol(settings.value("Theme/ConstantColor", "#0057ae").toString());
    QColor torchCol(settings.value("Theme/PytorchColor", "#a31515").toString());
    QColor funcCol(settings.value("Theme/FunctionColor", "#008080").toString());
    QColor numCol(settings.value("Theme/NumberColor", "#b56c00").toString());
    QColor strCol(settings.value("Theme/StringColor", "#047a15").toString());
    QColor commCol(settings.value("Theme/CommentColor", "#898f94").toString());

    // Записываем новые цвета в QTextCharFormat
    keywordFormat.setForeground(keyCol);
    keywordFormat.setFontWeight(QFont::Bold);

    constantFormat.setForeground(constCol);
    constantFormat.setFontWeight(QFont::Bold);

    pytorchFormat.setForeground(torchCol);
    pytorchFormat.setFontWeight(QFont::Bold);

    functionFormat.setForeground(funcCol);
    numberFormat.setForeground(numCol);
    stringFormat.setForeground(strCol);

    commentFormat.setForeground(commCol);
    commentFormat.setFontItalic(true);

    multiLineCommentFormat.setForeground(commCol);
    multiLineCommentFormat.setFontItalic(true);

    // Команда Qt принудительно перерисовать документ новыми цветами темы на экране
    rehighlight();
}


// ---------------------------------------------------------------------------
// JsonSyntaxHighlighter
//
// Почему отдельный класс, а не «режим» внутри PythonHighlighter: у
// QSyntaxHighlighter уже наложенные форматы хранятся в частной структуре
// текущего объекта, и после переключения режима внутри одного объекта часть
// диапазонов теряется (живой замер: раскрашивался только один блок, остальные
// оставались чёрными). Два независимых объекта на одних и тех же цветах ведут
// себя предсказуемо; активен всегда ровно один (CodeEditor::setLanguage).
// ---------------------------------------------------------------------------
JsonSyntaxHighlighter::JsonSyntaxHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent)
{
    loadThemeSettings();
}

void JsonSyntaxHighlighter::loadThemeSettings()
{
    QSettings settings("PyTorchStudio", "EditorSettings");
    const QColor keyCol(settings.value("Theme/KeywordColor", "#1b6ac7").toString());
    const QColor constCol(settings.value("Theme/ConstantColor", "#0057ae").toString());
    const QColor numCol(settings.value("Theme/NumberColor", "#b56c00").toString());
    const QColor strCol(settings.value("Theme/StringColor", "#047a15").toString());
    const QColor commCol(settings.value("Theme/CommentColor", "#898f94").toString());

    // Ключи объекта — как ключевые слова Python (жирные, синие).
    m_keyFormat.setForeground(keyCol);
    m_keyFormat.setFontWeight(QFont::Bold);
    // true / false / null — как константы.
    m_literalFormat.setForeground(constCol);
    m_literalFormat.setFontWeight(QFont::Bold);
    m_numberFormat.setForeground(numCol);
    m_stringFormat.setForeground(strCol);
    // Скобки/запятые/двоеточия — приглушённо, чтобы не отвлекали от значений.
    m_punctFormat.setForeground(commCol);

    rehighlight();
}

// ---------------------------------------------------------------------------
// Подсветка разметки JSON — «показать текст в разметке json как есть».
//
// Текст ячейки НЕ переформатируется: красим токены в текущих строках.
// Порядок обхода важен: сначала строки (внутри них встречаются : , { цифры —
// их перекрашивать нельзя), затем ключи, литералы, числа и пунктуация.
// ---------------------------------------------------------------------------
void JsonSyntaxHighlighter::highlightBlock(const QString &text)
{
    const int blockLength = text.length();
    if (blockLength <= 0)
        return;

    auto apply = [this, blockLength](int start, int len, const QTextCharFormat &fmt) {
        if (start < 0 || len <= 0 || start + len > blockLength)
            return;
        setFormat(start, len, fmt);
    };

    // 1. Строки. Запоминаем их диапазоны, чтобы не красить поверх.
    static const QRegularExpression stringRe(
        QStringLiteral("\"(?:[^\"\\\\]|\\\\.)*\""));
    QVector<QPair<int, int>> strings;
    auto it = stringRe.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        apply(m.capturedStart(), m.capturedLength(), m_stringFormat);
        strings.append({m.capturedStart(), m.capturedStart() + m.capturedLength()});
    }

    auto insideString = [&strings](int pos) {
        for (const auto &range : strings) {
            if (pos >= range.first && pos < range.second)
                return true;
        }
        return false;
    };

    // 2. Ключи: строка, за которой идёт двоеточие. Красим сам литерал —
    //    двоеточие остаётся пунктуацией.
    static const QRegularExpression keyRe(
        QStringLiteral("\"(?:[^\"\\\\]|\\\\.)*\"\\s*:"));
    auto keyIt = keyRe.globalMatch(text);
    while (keyIt.hasNext()) {
        const QRegularExpressionMatch m = keyIt.next();
        const QString matched = m.captured(0);
        const int colon = matched.indexOf(QLatin1Char(':'));
        apply(m.capturedStart(), colon >= 0 ? colon : m.capturedLength(), m_keyFormat);
    }

    // 3. Литералы true / false / null.
    static const QRegularExpression literalRe(
        QStringLiteral("\\b(true|false|null)\\b"));
    auto litIt = literalRe.globalMatch(text);
    while (litIt.hasNext()) {
        const QRegularExpressionMatch m = litIt.next();
        if (insideString(m.capturedStart()))
            continue;
        apply(m.capturedStart(), m.capturedLength(), m_literalFormat);
    }

    // 4. Числа (целые, дробные, с экспонентой).
    static const QRegularExpression numberRe(
        QStringLiteral("-?\\b\\d+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?\\b"));
    auto numIt = numberRe.globalMatch(text);
    while (numIt.hasNext()) {
        const QRegularExpressionMatch m = numIt.next();
        if (insideString(m.capturedStart()))
            continue;
        apply(m.capturedStart(), m.capturedLength(), m_numberFormat);
    }

    // 5. Пунктуация { } [ ] , :
    static const QRegularExpression punctRe(QStringLiteral("[\\{\\}\\[\\],:]"));
    auto puncIt = punctRe.globalMatch(text);
    while (puncIt.hasNext()) {
        const QRegularExpressionMatch m = puncIt.next();
        if (insideString(m.capturedStart()))
            continue;
        apply(m.capturedStart(), 1, m_punctFormat);
    }
}

CodeEditor::CodeEditor(QWidget *parent) : QPlainTextEdit(parent)

{
    // =========================================================================
    // ЖЕСТКАЯ РЕГИСТРАЦИЯ ТИПОВ ДЛЯ МЕЖПОТОКОВОГО СИГНАЛА И INVOKE_METHOD
    // =========================================================================
    qRegisterMetaType<QList<QTextEdit::ExtraSelection>>("QList<QTextEdit::ExtraSelection>");
    qRegisterMetaType<QList<QTextEdit::ExtraSelection>>("const QList<QTextEdit::ExtraSelection>&");

    // Инициализируем флаги и базовые переменные
    this->isLspFreeze = false; //
    this->lspDocumentVersion = 1; // Стартовая версия документа для сессии

    // Наш таймер дебаунса (остается без изменений)
    lspDelayTimer = new QTimer(this);
    lspDelayTimer->setSingleShot(true);
    connect(lspDelayTimer, &QTimer::timeout, this, &CodeEditor::sendLspDidChange);

    // --- КАРТОЧКА-ПОДСКАЗКА ПРИ НАВЕДЕНИИ -------------------------------------
    // Триггер: мышь простояла 450 мс над одним и тем же элементом (словом или
    // оператором). Только после этого отправляем запрос — так исчезает
    // «мигание» при проезде мышью по коду.
    m_hoverTimer = new QTimer(this);
    m_hoverTimer->setSingleShot(true);
    m_hoverTimer->setInterval(450);
    connect(m_hoverTimer, &QTimer::timeout, this, &CodeEditor::triggerHoverQuery);

    // Закрытие с небольшой отсрочкой: даём шанс перевести мышь на карточку,
    // но если курсор так и ушёл с элемента — карточка гаснет сама.
    m_hoverCloseTimer = new QTimer(this);
    m_hoverCloseTimer->setSingleShot(true);
    m_hoverCloseTimer->setInterval(120);
    connect(m_hoverCloseTimer, &QTimer::timeout, this, [this]() {
        if (!m_hoverWindow.isNull() && m_hoverWindow->isVisible()) {
            // Мышь вернулась на карточку — не закрываем.
            if (m_hoverWindow->frameGeometry().contains(QCursor::pos())) return;
        }
        cancelHover();
    });

    // viewport обязан включить трекинг мыши: иначе QMouseEvent::MouseMove до
    // QPlainTextEdit не доходит без зажатой кнопки.
    setMouseTracking(true);
    if (viewport()) viewport()->setMouseTracking(true);
    if (viewport()) viewport()->installEventFilter(this);

    // При любом изменении текста перезапускаем таймер заново
    connect(this, &CodeEditor::textChanged, this, [this]() {
        lspDelayTimer->start();
    });

    // Сигнал contentsChanged() генерируется ядром Qt всегда, пробивая любые блокировки хайлайтеров!
    if (this->document()) {
        connect(this->document(), &QTextDocument::contentsChanged, this, [this]() {
            // if (lspProcess && lspProcess->state() == QProcess::Running) {
            //     // Запускаем или перезапускаем отсчет 300 миллисекунд
            lspDelayTimer->start(300);
            // }
        });
    }

    // --- 3. ИНИЦИАЛИЗАЦИЯ ПАНЕЛЕЙ И РОДНЫХ СИГНАЛОВ QT ТЕКСТОВОГО ПОЛЯ ---
    lineNumberArea = new LineNumberArea(this); //
    m_foldingArea = new FoldingArea(this); //
    lineNumberArea->setAutoFillBackground(true);

    connect(this, &CodeEditor::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth); //
    connect(this, &CodeEditor::updateRequest, this, &CodeEditor::updateLineNumberArea); //

    // Embedded-режим: высота должна следовать за содержимым. Подписываемся на
    // изменения документа напрямую (не на blockCountChanged — перенос строки
    // внутри блока тоже меняет высоту). Подключение БЕЗУСЛОВНО, потому что
    // CodeEditor загружается раньше, чем NotebookWidget включает embedded-режим;
    // в обычном режиме лямбда выходит по флагу за одну проверку.
    if (this->document()) {
        connect(this->document(), &QTextDocument::contentsChanged, this, [this]() {
            if (m_embeddedMode)
                updateEmbeddedHeight();
        });
    }
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
                // Вызываем подсветку строки (она сама внутри соберет и обновит extraSelections)
                this->highlightCurrentLine();

                // Принудительно запускаем перекраску скобок следом
                this->matchBrackets();
            });

    connect(this, &QPlainTextEdit::selectionChanged, this, [this]() {
        this->highlightCurrentLine();
    });
    //connect(this, &CodeEditor::cursorPositionChanged, this, &CodeEditor::matchBrackets);


    // Обновление геометрии фолдинга и отступов
    connect(this, &CodeEditor::textChanged, this, &CodeEditor::updateFoldingData); //

    connect(this, &CodeEditor::updateRequest, this, [this](const QRect &rect, int dy) { //
        if (dy) m_foldingArea->scroll(0, dy); //
        else m_foldingArea->update(0, rect.y(), m_foldingArea->width(), rect.height()); //
    });

    // Принудительная инициализация отрисовщика и хайлайтера при старте
    updateLineNumberAreaWidth(0); //
    highlightCurrentLine(); //

    // Создаем объект подсветки синтаксиса, передавая ему указатель на документ
    m_highlighter = new PythonHighlighter(this->document()); //
    // Хайлайтер Json создаётся сразу, но к документу не подключён (document()
    // == nullptr) до первого setLanguage(Language::Json): у кодовой ячейки и
    // файлов .py работает только PythonHighlighter, как и раньше.
    m_jsonHighlighter = new JsonSyntaxHighlighter(nullptr);

    // Вставить в конструктор вашего текстового редактора CodeEditor:
    this->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &CodeEditor::customContextMenuRequested, this, &CodeEditor::showEditorContextMenu);

    connect(this, &QPlainTextEdit::selectionChanged, this, [this]() {
                // Находим вашу кастомную панель номеров строк (LineNumberArea)
                if (this->lineNumberArea) {
                    this->lineNumberArea->update(); // Принудительно вызываем paintEvent панели
                }
            });
    // ЖЕСТКИЙ ФИКС КРАША: Гарантируем компилятору, что изначально указатель пуст и безопасен
    this->minimapArea = nullptr;

    // Инициализируем флаги и базовые переменные... (ваш остальной код конструктора)
    this->isLspFreeze = false;

    // --- ВНУТРИ КОНСТРУКТОРА CodeEditor ---
    connect(this, &QPlainTextEdit::textChanged, this, [this]() {
        // Страховка: если идет первоначальная загрузка файла, маркеры не ставим
        if (this->property("isLoading").toBool()) return;

        QTextCursor cursor = this->textCursor();
        QTextBlock block = cursor.block();

        if (block.isValid()) {
            FolderBlockData *data = static_cast<FolderBlockData*>(block.userData());
            if (!data) {
                data = new FolderBlockData();
                block.setUserData(data);
            }

            // Если строка еще не была изменена или уже была сохранена — делаем её КРАСНОЙ
            if (data->changeState != FolderBlockData::Modified) {
                data->changeState = FolderBlockData::Modified;

                // Запускаем мгновенную перерисовку панели номеров строк, чтобы маркер появился
                if (lineNumberArea) lineNumberArea->update();
            }
        }
    });

    m_stickyScrollWidget = new StickyScrollArea(this);
    m_stickyScrollWidget->updateGeometrySize();
    m_stickyScrollWidget->show();

    connect(this, &CodeEditor::updateRequest, this, [this](const QRect &rect, int dy) {
        if (dy && m_stickyScrollWidget) {
            // Вызываем метод пересчета напрямую у виджета
            //QMetaObject::invokeMethod(m_stickyScrollWidget, "calculateStickyBlocks", Qt::DirectConnection);
            m_stickyScrollWidget->calculateStickyBlocks();
        }
    });

    // =========================================================================
    // ТОТАЛЬНЫЙ АППАРАТНЫЙ ПЕРЕНОС: ДЕЛАЕМ ОКНО ДОЧЕРНИМ ДЛЯ НАДЁЖНОГО СКРУГЛЕНИЯ
    // =========================================================================
    // =========================================================================
    // СТРАНИЦА 5-6: ИНИЦИАЛИЗАЦИЯ И ПОЛНАЯ АКТИВАЦИЯ КОНТЕКСТНОГО МЕНЮ КНОПКИ
    // =========================================================================
    if (!m_popupWindow) {
        // Делаем окно строго ДОЧЕРНИМ виджетом. Это гарантирует скругление углов по QSS нативно!
        m_popupWindow = new QWidget(this, Qt::FramelessWindowHint);
        m_popupWindow->setObjectName("complPopupWindow");
        m_popupWindow->setAttribute(Qt::WA_TranslucentBackground, true);
        m_popupWindow->setAttribute(Qt::WA_StyledBackground, true);
        m_popupWindow->setAttribute(Qt::WA_ShowWithoutActivating, true);

        QVBoxLayout *popupLayout = new QVBoxLayout(m_popupWindow);
        popupLayout->setContentsMargins(0, 0, 0, 0);
        popupLayout->setSpacing(0);
        m_popupWindow->hide();


        m_listWidget = new QListWidget(m_popupWindow);
        m_listWidget->setObjectName("complListWidget");
        m_listWidget->setItemDelegate(new QHtmlDelegate(this));
        m_listWidget->setStyle(QStyleFactory::create("Fusion"));

        if (m_listWidget->viewport()) {
            m_listWidget->viewport()->setAttribute(Qt::WA_StyledBackground, true);
        }

        m_listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_listWidget->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        popupLayout->addWidget(m_listWidget, 1);

        QWidget *bottomBar = new QWidget(m_popupWindow);
        bottomBar->setObjectName("popupBottomBar");
        bottomBar->setFixedHeight(18);
        bottomBar->setAttribute(Qt::WA_StyledBackground, true);

        QHBoxLayout *bottomLayout = new QHBoxLayout(bottomBar);
        bottomLayout->setContentsMargins(10, 0, 5, 0);
        bottomLayout->setSpacing(0);

        QLabel *tipLabel = new QLabel("Ctrl+Down / Ctrl+Up to navigate", bottomBar);
        bottomLayout->addWidget(tipLabel);
        bottomLayout->addStretch();

        QPushButton *btnMore = new QPushButton("⋮", bottomBar);
        btnMore->setFixedSize(14, 14);
        btnMore->setCursor(Qt::PointingHandCursor);
        btnMore->setStyleSheet(
            "QPushButton { color: #a5a5a5; font-size: 11px; font-weight: bold; border: none; background: transparent; border-radius: 2px; }"
            "QPushButton:hover { background-color: #3a3d41; color: #ffffff; }"
            );
        bottomLayout->addWidget(btnMore);
        popupLayout->addWidget(bottomBar, 0);

        m_listWidget->installEventFilter(this);

        // ЖЕСТКАЯ ПУЛЕНЕПРОБИВАЕМАЯ СВЯЗКА КЛИКА КНОПКИ ТРОЕТОЧИЯ
        connect(btnMore, &QPushButton::clicked, this, [this, btnMore]() {
            // Передаем в качестве родителя m_listWidget, чтобы клик по пунктам не гасил фокус!
            QMenu *menu = new QMenu(m_listWidget);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            menu->setStyleSheet(
                "QMenu { background-color: #232629; color: #eff0f1; border: 1px solid #3a3d41; padding: 4px; font-family: 'JetBrains Mono'; font-size: 11px; }"
                "QMenu::item { padding: 5px 24px; border-radius: 3px; background-color: transparent; }"
                "QMenu::item:selected { background-color: #1a4a6e; color: #ffffff; }"
                "QMenu::separator { height: 1px; background-color: #3a3d41; margin: 4px 0px; }"
                );

            QAction *actSort     = menu->addAction("✓ Сортировка по имени");
            QAction *actDoc      = menu->addAction("Быстрая документация       Ctrl+Q");
            QAction *actDef      = menu->addAction("Перейти к объявлению      Ctrl+Shift+I");
            menu->addSeparator();
            menu->addAction("Code Completion Settings")->setEnabled(false);
            actSort->setEnabled(false);

            // Клик на Быструю Документацию
            // 1. КОННЕКТ ДЛЯ ХОВЕРА СПРАВКИ (QUICK DOCUMENTATION)
            // =====================================================================
            // ЖЕЛЕЗНЫЙ ML-КОННЕКТ: ВОЗВРАЩАЕМ ЗАПРОС ХОВЕРА К СЕРВЕРУ JEDI LSP
            // =====================================================================
            // 1. КЛИК НА БЫСТРУЮ ДОКУМЕНТАЦИЮ (ОКНО ОСТАЕТСЯ ГОРЕТЬ НА ЭКРАНЕ!)
            connect(actDoc, &QAction::triggered, this, [this]() {
                if (!m_listWidget) return;
                int currentRow = m_listWidget->currentRow();
                if (currentRow >= 0 && currentRow < m_listWidget->count()) {
                    QListWidgetItem* currentItem = m_listWidget->item(currentRow);
                    if (currentItem) {
                        QTextCursor cursor = this->textCursor();
                        QString realActivePath = this->objectName().isEmpty() ? this->currentFilePath : this->objectName();

                        // ДИАГНОСТИЧЕСКИЙ ЛОГ №1
                        qDebug() << ">>> [DEBUG STEP 1] Клик по меню! Метод выбран. Отправляю сигнал...";
                        qDebug() << "    Файл:" << realActivePath << "Строка:" << cursor.blockNumber() << "Колонка:" << cursor.columnNumber();

                        if (!realActivePath.isEmpty()) {
                            emit documentationRequested(realActivePath, cursor.blockNumber(), cursor.columnNumber());
                        }

                        // ИСПРАВЛЕНО: Строка m_popupWindow->hide(); полностью удалена!
                        this->setFocus();
                    }
                }
            });

            // 2. КЛИК НА ПЕРЕХОД К ОБЪЯВЛЕНИЮ (ТУТ ОКНО ДОЛЖНО ЗАКРЫТЬСЯ)
            connect(actDef, &QAction::triggered, this, [this]() {
                if (!m_listWidget) return;
                int currentRow = m_listWidget->currentRow();
                if (currentRow >= 0 && currentRow < m_listWidget->count()) {
                    QListWidgetItem* currentItem = m_listWidget->item(currentRow);
                    if (currentItem) {
                        QTextCursor cursor = this->textCursor();
                        QString realActivePath = this->objectName().isEmpty() ? this->currentFilePath : this->objectName();
                        if (!realActivePath.isEmpty()) {
                            emit definitionRequested(realActivePath, cursor.blockNumber(), cursor.columnNumber());
                        }

                        // ТУТ ОСТАВЛЯЕМ: поп-ап гаснет, так как мы прыгаем в глубь библиотек PyTorch!
                        if (m_popupWindow) m_popupWindow->hide();
                        this->setFocus();
                    }
                }
            });

            // Открываем меню асинхронно строго под кнопкой ⋮
            menu->exec(btnMore->mapToGlobal(QPoint(0, btnMore->height())));
        });

        // Накатываем чистый QSS каскад со скруглением 8px
        m_popupWindow->setStyleSheet(
            "QWidget#complPopupWindow { background-color: #232629 !important; border: 1px solid #3a3d41 !important; border-radius: 8px !important; }"
            "QListWidget#complListWidget { background-color: #232629 !important; border: none !important; border-top-left-radius: 7px !important; border-top-right-radius: 7px !important; }"
            "QWidget#popupBottomBar { background-color: #1e2022 !important; border-top: 1px solid #3a3d41 !important; border-bottom-left-radius: 7px !important; border-bottom-right-radius: 7px !important; }"
            "QWidget#popupBottomBar QLabel { color: #b9bbbe !important; font-family: 'JetBrains Mono' !important; font-size: 9px !important; border: none !important; background: transparent !important; }"
            );
    }

    // === ИНТЕГРАЦИЯ AI COPILOT GENERATOR (ХОТКЕЙ CTRL + L) ===
    QShortcut *shortcutAiGenerate = new QShortcut(QKeySequence("Ctrl+L"), this);
    connect(shortcutAiGenerate, &QShortcut::activated, this, [this]() {

                // Создаем окно оверлея
                AiPromptWidget *aiWidget = new AiPromptWidget(this);
                aiWidget->setAttribute(Qt::WA_DeleteOnClose);

                // Вычисляем точные экранные координаты каретки редактора
                QPoint cursorGlobalPos = this->mapToGlobal(this->cursorRect().bottomLeft());
                aiWidget->move(cursorGlobalPos.x(), cursorGlobalPos.y() + 4);

                connect(aiWidget, &AiPromptWidget::promptSubmitted, this, [this, aiWidget](const QString &prompt) {
                    if (prompt.isEmpty()) return;

                    if (Neuro_programm::self) {
                        // Единственный путь: сигнал промпта → Neuro_programm::onPromptSubmitted
                        // → AiChatController (Ollama или внешний API) → вставка в каретку.
                        aiWidget->startGenerationStream();
                        qInfo() << ">>> [AI COPILOT] Промпт отправлен в контроллер ИИ...";
                        QMetaObject::invokeMethod(Neuro_programm::self, "onPromptSubmitted",
                                                  Qt::QueuedConnection,
                                                  Q_ARG(QString, prompt)
                                                  );
                    }
                });

                aiWidget->show();
                aiWidget->lineEdit()->setFocus();
            });

    // Создаем виджет, передавая сам редактор в качестве родителя
    m_errorOverlay = new ErrorOverlayWidget(this);

    // Переход по стрелкам плашки: курсор в позицию проблемы
    connect(m_errorOverlay, &ErrorOverlayWidget::jumpToRequested,
            this, &CodeEditor::moveCursorToLineAndColumn);

    // Клик по стрелке открывает карточку с описанием и быстрыми исправлениями
    connect(m_errorOverlay, &ErrorOverlayWidget::diagnosticActivated,
            this, &CodeEditor::showDiagnosticCard);

    // Перепозиционирование плашки без "прыжков" при изменении содержимого
    connect(m_errorOverlay, &ErrorOverlayWidget::geometryDirty,
            this, &CodeEditor::updateOverlayPosition);

    m_errorOverlay->hide();

    // QTimer::singleShot(1000, this, [this]() {
    //     QList<QTextEdit::ExtraSelection> testSelections;
    //     QTextEdit::ExtraSelection sel;
    //     sel.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
    //     sel.format.setUnderlineColor(Qt::red);
    //     sel.format.setToolTip("Тестовая ошибка компилятора");

    //     QTextCursor cur(this->document());
    //     cur.movePosition(QTextCursor::Start);
    //     cur.movePosition(QTextCursor::EndOfLine, QTextCursor::KeepAnchor);
    //     sel.cursor = cur;
    //     testSelections.append(sel);

    //     this->applySelectionsFromLsp(testSelections);
    // });

    // Без переноса строк: горизонтальная прокрутка для ВСЕХ экземпляров CodeEditor (и слева, и справа).
    // Оба скроллбара всегда видимы и стилизуются централизованно через editorScrollBarStyleSheet()
    // (Neuro_programm::applyThemeColors), поэтому локальный QSS здесь больше не нужен.
    this->setLineWrapMode(QPlainTextEdit::NoWrap);
    this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
}

CodeEditor::~CodeEditor()
{
    // Закрываем карточку проблемы, если она открыта
    DiagnosticCardWidget::dismiss(m_diagnosticCard);

    // Очищаем поп-ап автодополнения, если он существует
    if (m_popupWindow) {
        m_popupWindow->close();
        delete m_popupWindow;
        m_popupWindow = nullptr;
        m_listWidget = nullptr;
    }

    // Очищаем локальные буферы и таймеры конкретно этой вкладки
    if (lspDelayTimer) {
        lspDelayTimer->stop();
        delete lspDelayTimer;
        lspDelayTimer = nullptr;
    }

    // --- УДАЛЯЕМ УБИЙСТВО ГЛОБАЛЬНОГО ПРОЦЕССА! ---
    // Вкладка закрывается мирно, процесс lspProcess НЕ трогаем.
    // Им теперь централизованно управляет главное окно Neuro_programm.
    lspProcess = nullptr;

    // Очищаем бэкапы файлов, если они создавались этой вкладкой
    temporaryOpenFilesBackup.clear();
}

int CodeEditor::lineNumberAreaWidth()
{
    // Ширина жёлоба номеров строк НЕ должна зависеть от текущего количества блоков:
    // иначе при открытии файла она растёт, minimumSizeHint редактора увеличивается,
    // и Qt начинает распирать главное окно шире экрана (правый край уезжает, справа
    // появляется полоса рабочего стола). Считаем место стабильно — под 4-значные
    // номера строк, что покрывает подавляющее большинство файлов.
    constexpr int kReservedDigits = 4;
    int digits = kReservedDigits;

    // Если файл реально длиннее — расширяемся (только в большую сторону), но
    // не более чем под 6 цифр, чтобы не ломать раскладку окна.
    int max = qMax(1, blockCount());
    int actualDigits = 1;
    while (max >= 10) {
        max /= 10;
        ++actualDigits;
    }
    digits = qBound(kReservedDigits, actualDigits, 6);

    // Embedded-режим (ячейка блокнота): жёлоб не должен «отъедать» ширину у
    // коротких ячеек. Резервируем ровно 3 цифры (1..999) — этого хватает
    // любому разумному фрагменту кода. Обычный режим ниже не меняется.
    if (m_embeddedMode) {
        return 10 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * 3
               + kFoldZoneWidth;
    }

    // Ширина для цифр: 10 px слева + цифры. Справа запас до края зоны фолдинга
    // задаётся отдельно в lineNumberAreaPaintEvent() (см. kNumRightGap).
    int space = 10 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;

    // ОБЯЗАТЕЛЬНО: добавляем ширину зоны кнопок сворачивания кодов (фолдинга).
    // Квадрат стоит по центру зоны: по 5 px слева (до цифр) и справа (до линии).
    int foldAreaWidth = kFoldZoneWidth;

    return space + foldAreaWidth;
}

void CodeEditor::updateLineNumberAreaWidth(int /* newBlockCount */) {
    // Левый отступ вьюпорта ДОЛЖЕН быть строго равен полной ширине левой панели.
    // setViewportMargins пересоздаёт значение минимального размера виджета, поэтому
    // вызов в критическом пути resize главного окна провоцирует «разъезд» окна.
    // Откладываем на следующий цикл событий с защитой от повторной постановки.
    if (m_gutterUpdatePending) return;
    m_gutterUpdatePending = true;
    QTimer::singleShot(0, this, [this]() {
        m_gutterUpdatePending = false;
        setViewportMargins(lineNumberAreaWidth() + kTextLeftGutter, 0, 0, 0);
    });
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int dy) {
    if (dy) lineNumberArea->scroll(0, dy);
    else lineNumberArea->update(0, rect.y(), lineNumberArea->width(), rect.height());

    if (rect.contains(viewport()->rect())) updateLineNumberAreaWidth(0);
}

void CodeEditor::setMinimapEnabled(bool enabled)
{
    if (!minimapArea) {
        return;
    }

    // Идемпотентность по СОБСТВЕННОМУ флагу, а не по isVisible():
    // при первом открытии вкладки виджет ещё не показан, и isVisible() == false
    // не должен блокировать первую установку геометрии.
    if (m_minimapEnabled == enabled) {
        return;
    }

    m_minimapEnabled = enabled;
    minimapArea->setVisible(enabled);

    if (enabled) {
        // setVisible(true) лишь сбрасывает флаг скрытия, но НЕ назначает геометрию:
        // после скрытия мы обнулили её в пустой QRect, и без явного вызова
        // миникарта «включилась», оставшись 0x0 в точке (0,0).
        const QRect cr = contentsRect();
        const int rightOffset = (this->verticalScrollBar() && this->verticalScrollBar()->isVisible())
                                    ? this->verticalScrollBar()->width()
                                    : 0;
        minimapArea->setGeometry(QRect(cr.right() - rightOffset - MINIMAP_WIDTH,
                                       cr.top(),
                                       MINIMAP_WIDTH,
                                       cr.height()));
        minimapArea->raise();
    } else {
        // Скрытая миникарта не должна занимать правый край и сдвигать скроллбар.
        minimapArea->setGeometry(QRect());
    }

    // Пересчитать правые панели: стрелки ошибок, липкие строки и т.п.
    if (m_stickyScrollWidget) {
        m_stickyScrollWidget->updateGeometrySize();
    }
    updateOverlayPosition();
    minimapArea->update();
    update();
}

void CodeEditor::setIndentGuideColor(const QColor &color)
{
    s_indentGuideColor = color;
}

bool CodeEditor::isMinimapEnabled() const
{
    return m_minimapEnabled && minimapArea;
}

int CodeEditor::minimapVisibleWidth() const
{
    return isMinimapEnabled() ? MINIMAP_WIDTH : 0;
}

void CodeEditor::resizeEvent(QResizeEvent *e)
{
    static bool isResizing = false;
    if (isResizing) {
        QPlainTextEdit::resizeEvent(e);
        return;
    }
    isResizing = true;

    // 1. Даем базовому классу Qt пересчитать стандартное текстовое окно
    QPlainTextEdit::resizeEvent(e);
    //this->updateOverlayPosition();

    QRect cr = contentsRect();
    int areaWidth = lineNumberAreaWidth();

    if (lineNumberArea) {
        lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), areaWidth, cr.height()));
    }

    updateOverlayPosition();
    int lineNumWidth = lineNumberAreaWidth();
    // Зона фолдинга имеет ФИКСИРОВАННУЮ ширину (kFoldZoneWidth). Растягивать её
    // до полного левого резерва нельзя: зазор kTextLeftGutter «раздувал» зону,
    // и квадрат отъезжал от номеров строк, оставляя пустую полосу справа.
    const int gutterLeftOffset = lineNumberAreaWidth() + kTextLeftGutter;
    const int foldWidth = kFoldZoneWidth;
    const int mWidth = MINIMAP_WIDTH; // Ширина миникарты

    // 2. Позиционируем левые панели
    if (lineNumberArea) {
        lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumWidth, cr.height()));
    }
    if (m_foldingArea) {
        m_foldingArea->setGeometry(QRect(cr.left() + lineNumWidth, cr.top(), foldWidth, cr.height()));
    }

    // =========================================================================
    // Миникарта: ТОЛЬКО когда она реально включена (однопанельный режим).
    // Стоит СЛЕВА от вертикального скроллбара, не наезжая на него.
    // =========================================================================
    if (this->minimapArea != nullptr) {
        if (this->isMinimapEnabled()) {
            const int rightOffset = (this->verticalScrollBar() && this->verticalScrollBar()->isVisible())
                                        ? this->verticalScrollBar()->width()
                                        : 0;
            minimapArea->setGeometry(QRect(cr.right() - rightOffset - mWidth, cr.top(), mWidth, cr.height()));
            minimapArea->raise();
        } else {
            minimapArea->setGeometry(QRect());
        }
    }

    // Вместо прямой строки setViewportMargins вызываем метод обновления с фиксом:
    updateLineNumberAreaWidth(0);

    if (m_stickyScrollWidget) {
        m_stickyScrollWidget->updateGeometrySize();
    }

    // Единое позиционирование панели ошибок (учитывает видимость миникарты и скроллбар)
    this->updateOverlayPosition();

    // Финальная установка геометрии миникарты: срабатывает и при первом показе вкладки,
    // и при переключении сплит-режима, т.к. ориентируется на флаг, а не на isVisible().
    if (this->minimapArea) {
        if (this->isMinimapEnabled()) {
            const int rightOffset = (this->verticalScrollBar() && this->verticalScrollBar()->isVisible())
                                        ? this->verticalScrollBar()->width()
                                        : 0;
            minimapArea->setGeometry(QRect(cr.right() - rightOffset - MINIMAP_WIDTH, cr.top(), MINIMAP_WIDTH, cr.height()));
            minimapArea->raise();
        } else {
            minimapArea->setGeometry(QRect());
        }
    }

    // Липкие строки должны оставаться над текстом после пересчёта геометрии
    if (m_stickyScrollWidget) {
        m_stickyScrollWidget->raise();
    }

    isResizing = false;
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent *event)
{
    QPainter painter(lineNumberArea);

    // 1. ЖЕСТКОЕ ОКРАШИВАНИЕ: Заливаем панель номеров в эталонный серый цвет Breeze (#eff0f1)
    QColor sideBarBreezeColor(239, 240, 241);
    painter.fillRect(event->rect(), sideBarBreezeColor);

    // 1.1. Тонкая линия по левому краю панели номеров строк.
    //      Правую линию рисуем на правом краю зоны фолдинга (m_foldingArea),
    //      т.к. «панель номеров» визуально включает и её.
    const QColor gutterBorderColor(0xbc, 0xbe, 0xbf); // #bcbebf
    painter.setPen(QPen(gutterBorderColor, 1));
    painter.drawLine(0, 0, 0, lineNumberArea->height() - 1);              // левая линия

        QTextCursor cursor = this->textCursor();
        int currentActiveLine = cursor.blockNumber();
        int startLineNum = this->document()->findBlock(cursor.selectionStart()).blockNumber();
        int endLineNum = this->document()->findBlock(cursor.selectionEnd()).blockNumber();
        bool hasSelection = cursor.hasSelection();

        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + static_cast<int>(blockBoundingRect(block).height());

        QColor systemTextColor = this->palette().color(QPalette::Text);

        // Считываем слепок брейкпоинтов и номер текущей строки дебаггера из ОЗУ динамических свойств
        QList<int> currentBps = this->property("activeBreakpoints").value<QList<int>>();
        int currentDebugLine = this->property("currentDebugLine").toInt();

    while (block.isValid() && top <= event->rect().bottom()) {
            if (block.isVisible() && bottom >= event->rect().top()) {
                int currentLine = blockNumber + 1;
                QString number = QString::number(currentLine);

                int centerY = top + (bottom - top) / 2; // Вычисляем точную середину строки по вертикали

                // =========================================================================
                // УМНЫЙ UX-МОСТ: РИСУЕМ КРУПНУЮ И СОЧНУЮ СТРЕЛКУ ДЕБАГГЕРА (➔)
                // =========================================================================
                if (currentDebugLine > 0 && currentLine == currentDebugLine)
                {
                    painter.save();
                    painter.setRenderHint(QPainter::Antialiasing, true);

                    // Выставляем яркий, глубокий синий цвет (акцент на текущую строку)
                    painter.setPen(QPen(QColor(0x0066cc), 2));

                    QFont arrowFont = painter.font();
                    arrowFont.setBold(true);
                    arrowFont.setWeight(QFont::Bold);

                    // КРИТИЧЕСКИЙ UX-ШАГ: Увеличиваем высоту стрелки на +5 пикселей от размера кода
                    arrowFont.setPixelSize(fontMetrics().height() + 5);
                    painter.setFont(arrowFont);

                    // Оптический микросдвиг по вертикали, чтобы крупная стрелка встала идеально по центру
                    // Замеряем высоту получившегося символа
                    QFontMetrics arrowMetrics(arrowFont);
                    int arrowY = centerY + (arrowMetrics.ascent() / 2) - 2;

                    // Рисуем увеличенный символ "➔" (смещаем на X = 2 для зазора от края экрана)
                    painter.drawText(2, arrowY, "➔");

                    painter.restore();
                }

            // =========================================================================
            // 2. КРУПНЫЕ И СОЧНЫЕ КРУЖКИ БРЕЙКПОИНТОВ (РАДИУС 7px, ДИАМЕТР 14px)
            // =========================================================================
            if (currentBps.contains(currentLine)) {
                    painter.save();
                    painter.setRenderHint(QPainter::Antialiasing, true);

                    // Точка останова — ТЁМНЫЙ ТРЕУГОЛЬНИК остриём вправо, как
                    // в отладчиках. Красный кружок сливался с маркером
                    // предупреждения и читался как «ошибка», хотя это
                    // нормальное рабочее состояние.
                    painter.setBrush(this->palette().color(QPalette::Text));
                    painter.setPen(Qt::NoPen);

                    // Тот же центр и габариты, что у прежнего кружка (X = 14,
                    // радиус 7): номера строк не сдвигаются.
                    QPainterPath arrow;
                    arrow.moveTo(7.5, centerY - 6.0);
                    arrow.lineTo(7.5, centerY + 6.0);
                    arrow.lineTo(18.0, centerY);
                    arrow.closeSubpath();
                    painter.drawPath(arrow);
                    painter.restore();
            }

            painter.save();
                QFont font = painter.font();

                // Умная идентификация шрифтов (Ваша оригинальная логика)
                bool isInSelectionRange = hasSelection && (blockNumber >= startLineNum && blockNumber <= endLineNum);
                bool isExactCurrentLine = (blockNumber == currentActiveLine);

                if (isExactCurrentLine) {
                    font.setBold(true);
                    font.setWeight(QFont::Black);
                    font.setPixelSize(fontMetrics().height() - 1);
                    painter.setFont(font);
                    painter.setPen(QColor(QRgb(0x000000)));
            } else if (isInSelectionRange) {
                    font.setBold(true);
                    painter.setFont(font);
                    painter.setPen(QColor(0x111111));
            } else {
                    font.setBold(false);
                    painter.setFont(font);
                    QColor mutedColor = systemTextColor;
                    mutedColor.setAlpha(130);
                    painter.setPen(mutedColor);
            }

            // 3. ОТСТУП ДЛЯ ЦИФР
            // Слева от чисел — 24 px (запас «с прицелом на тысячи» не меняем).
            // Справа ровно 1 px до края резерва номеров: вместе с центрированием
            // квадрата в зоне фолдинга это даёт симметричные 5 px до квадрата и 5 px
            // от квадрата до линии-разделителя (зона 22 px = 5 + 12 + 5).
            constexpr int kNumRightGap = 0;
            int textStartX = 24;
                int textWidth = lineNumberArea->width() - textStartX - kNumRightGap;

                painter.drawText(textStartX, top, textWidth, fontMetrics().height(),
                                 Qt::AlignRight | Qt::AlignVCenter, number);
                painter.restore();

                // Отрисовка вертикальной DIFF-линии Git (Ваша оригинальная логика)
                FolderBlockData *foldData = static_cast<FolderBlockData*>(block.userData());
                if (foldData && foldData->changeState != FolderBlockData::Unchanged) {
                    painter.save();
                    if (foldData->changeState == FolderBlockData::Modified) {
                        painter.setPen(Qt::NoPen);
                        painter.setBrush(QColor(0xff3333));
                } else if (foldData->changeState == FolderBlockData::Saved) {
                        painter.setPen(Qt::NoPen);
                        painter.setBrush(QColor(0x4cf54c));
                }
                int markerWidth = 3;
                    int markerX = lineNumberArea->width() - markerWidth;
                    painter.drawRect(markerX, top, markerWidth, fontMetrics().height());
                    painter.restore();
            }

                // =================================================================
                // EMBEDDED-РЕЖИМ: ИКОНКИ ЗАПУСКА / РЕЗУЛЬТАТА ТЕСТОВ В ГУТТЕРЕ.
                // "▶" у def-строки (запускаемая ячейка/функция), "✔/✖" у тестов.
                // Рисуем только когда m_embeddedMode — для .py-вкладок ничего
                // не меняется (пустая карта и флаг false).
                // =================================================================
                if (m_embeddedMode && !m_gutterMarks.isEmpty()) {
                    const GutterMark mark = m_gutterMarks.value(currentLine, GutterMark::None);
                    if (mark != GutterMark::None) {
                        painter.save();
                        painter.setRenderHint(QPainter::Antialiasing, true);

                        // Позиция: в зоне фолдинга по центру (квадрат фолдинга
                        // тоже занимает центр этой зоны; иконка рисуется ПОВЕРХ
                        // только если фолдинг-квадрата нет — иначе сдвигаем влево).
                        const int iconCx = lineNumberArea->width() - kFoldZoneWidth / 2;
                        const int iconCy = centerY;
                        const int r = 6;
                        const QColor green(0x2e, 0xa0, 0x43);
                        const QColor red(0xc0, 0x39, 0x2b);
                        const QColor blue(0x00, 0x66, 0xcc);

                        if (mark == GutterMark::Runnable) {
                            // Маленький синий треугольник «▶».
                            painter.setPen(Qt::NoPen);
                            painter.setBrush(blue);
                            QPolygonF tri;
                            tri << QPointF(iconCx - 3, iconCy - 4)
                                << QPointF(iconCx - 3, iconCy + 4)
                                << QPointF(iconCx + 4, iconCy);
                            painter.drawPolygon(tri);
                        } else {
                            // Stale рисуем тем же значком, но приглушённым:
                            // форма остаётся узнаваемой, а прозрачность прямо
                            // говорит «это результат ДО правки».
                            const bool stale = (mark == GutterMark::Stale);
                            const QColor fill =
                                (mark == GutterMark::TestPassed) ? green : red;
                            QColor faded = fill;
                            faded.setAlpha(stale ? 90 : 255);
                            painter.setPen(Qt::NoPen);
                            painter.setBrush(faded);
                            painter.drawEllipse(QPoint(iconCx, iconCy), r, r);
                            // Внутри — белый «галочка» / «крест».
                            QColor ink = Qt::white;
                            if (stale)
                                ink.setAlpha(140);
                            painter.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap));
                            if (mark == GutterMark::TestPassed) {
                                painter.drawLine(iconCx - 3, iconCy,
                                                 iconCx - 1, iconCy + 2);
                                painter.drawLine(iconCx - 1, iconCy + 2,
                                                 iconCx + 3, iconCy - 3);
                            } else {
                                painter.drawLine(iconCx - 3, iconCy - 3,
                                                 iconCx + 3, iconCy + 3);
                                painter.drawLine(iconCx - 3, iconCy + 3,
                                                 iconCx + 3, iconCy - 3);
                            }
                        }
                        painter.restore();
                    }
                }
        }

        block = block.next();
            top = bottom;
            bottom = top + static_cast<int>(blockBoundingRect(block).height());
            blockNumber++;
    }
}

// void CodeEditor::highlightCurrentLine()
// {
//     // Центральный буфер для ВСЕХ графических выделений в редакторе [0:427]
//     QList<QTextEdit::ExtraSelection> extraSelections;

//     // Считываем точный объем символов в документе на данную миллисекунду
//     int docTotalChars = this->document() ? this->document()->characterCount() : 0;
//     if (docTotalChars <= 0) return;

//     // 1. ПОДСВЕТКА ТЕКУЩЕЙ СТРОКИ КОДА
//     if (!isReadOnly()) {
//         QTextEdit::ExtraSelection selection;
//         selection.format.setBackground(QColor(228, 242, 252));
//         selection.format.setProperty(QTextFormat::FullWidthSelection, true);
//         selection.cursor = textCursor();

//         // Безопасный предохранитель для текущего системного курсора
//         if (selection.cursor.position() >= 0 && selection.cursor.position() < docTotalChars)
//         {
//             selection.cursor.clearSelection();
//             extraSelections.append(selection);
//         }
//     }

//     // 2. БЕЗОПАСНАЯ ИНТЕГРАЦИЯ ОШИБОК СЕРВЕРА (ФИКС OUT OF RANGE НА ПОЗИЦИЮ 4228)
//     for (const QTextEdit::ExtraSelection &lspSel : std::as_const(m_currentLspSelections))
//     {
//         // Здесь используется строго lspSel.cursor!
//         if (!lspSel.cursor.isNull() && lspSel.cursor.position() < docTotalChars)
//         {
//             extraSelections.append(lspSel);
//         }
//     }

//     // 3. ОТРИСОВКА ВИРТУАЛЬНЫХ КУРСОРОВ ДЛЯ МУЛЬТИКУРСОРНОСТИ [0:427]
//     int mainCaretPos = textCursor().position();
//     for (const QTextCursor &vCursor : std::as_const(m_virtualCursors)) {
//         if (vCursor.position() == mainCaretPos) continue;

//         // Здесь используется строго vCursor!
//         if (!vCursor.isNull() && vCursor.position() < docTotalChars) {
//             QTextEdit::ExtraSelection sel;
//             sel.cursor = vCursor;
//             if (!vCursor.hasSelection()) {
//                 if (!sel.cursor.atEnd()) {
//                     sel.cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 1);
//                 }
//                 QPen caretPen(palette().color(QPalette::Text), 1);
//                 sel.format.setProperty(QTextFormat::OutlinePen, caretPen);
//             } else {
//                 sel.format.setBackground(QColor(0, 120, 215, 80));
//             }
//             extraSelections.append(sel);
//         }
//     }
// //v
//     // 4. Отдаем проверенный монолитный буфер графическому движку Qt [0:428]
//     this->setExtraSelections(extraSelections); // [0:428]

//     // 5. ИНТЕГРАЦИЯ СКОБОК (Вызываем только если скобки лежат в границах ОЗУ) [0:428]
//     if (textCursor().position() < docTotalChars) {
//         this->matchBrackets(); // [0:428]
//     }
// }


void CodeEditor::keyPressEvent(QKeyEvent *e)
{
    // Esc закрывает карточку проблемы
    if (e->key() == Qt::Key_Escape && m_diagnosticCard) {
        closeDiagnosticCard();
        e->accept();
        return;
    }

    // Масштаб с клавиатуры
    if (e->modifiers() & Qt::ControlModifier) {
        if (e->key() == Qt::Key_Plus || e->key() == Qt::Key_Equal) {
            zoomInText(1);
            e->accept();
            return;
        } else if (e->key() == Qt::Key_Minus) {
            zoomOutText(1);
            e->accept();
            return;
        } else if (e->key() == Qt::Key_0) {
            resetTextZoom();
            e->accept();
            return;
        }
    }

    // Заблокированный редактор (замок ячейки закрыт) не перехватывает ввод:
    // ниже живут автодополнение по точке и фильтрация попапа, и каждый такой
    // перехват работает СВОИМ путём — мимо штатной проверки readOnly у
    // базового класса. Именно так текст правился при закрытом замке.
    // Отдаём событие базовому обработчику: он честно ничего не вставит.
    if (isReadOnly()) {
        QPlainTextEdit::keyPressEvent(e);
        return;
    }

    QString textToInsert = e->text();

    // =========================================================================
    // ЧАСТЬ 1: ГЛОБАЛЬНЫЙ ПЕРЕХВАТ ОДИНОЧНОЙ ТОЧКИ ДЛЯ ВЫЗОВА COMPLETION
    // =========================================================================
    if (textToInsert == "." && m_virtualCursors.isEmpty())
    {
        QString realActivePath = this->objectName();
        if (realActivePath.isEmpty() && this->parentWidget()) {
            realActivePath = this->parentWidget()->objectName();
        }
        if (realActivePath.isEmpty()) realActivePath = this->currentFilePath;
        // Панели сплита — служебные objectName, а не путь: не адресуем им LSP.
        if (!lspPathIsRealFile(realActivePath)) realActivePath.clear();
        if (Neuro_programm::self && !realActivePath.isEmpty())
        {
            QTextCursor beforeCursor = this->textCursor();
            int lineBeforeDot = beforeCursor.blockNumber();
            int charBeforeDot = beforeCursor.columnNumber();

            this->blockSignals(true);
            QPlainTextEdit::keyPressEvent(e);
            this->blockSignals(false);

            this->lspDocumentVersion++;
            QJsonObject changeParams;
            QJsonObject textDocumentObj;
            QString cleanPath = QDir::fromNativeSeparators(realActivePath);
            textDocumentObj["uri"] = QUrl::fromLocalFile(cleanPath).toString();
            textDocumentObj["version"] = this->lspDocumentVersion;
            changeParams["textDocument"] = textDocumentObj;

            QJsonObject changeContentObj;
            QString pureText = this->toPlainText();
            pureText.replace(QString::fromUtf8("\xE2\x80\xA9"), "\n");
            if (!pureText.endsWith('\n')) pureText += "\n";
            changeContentObj["text"] = pureText;
            QJsonArray contentChangesArray;
            contentChangesArray.append(changeContentObj);
            changeParams["contentChanges"] = contentChangesArray;
            Neuro_programm::self->sendLspRequest("textDocument/didChange", changeParams);

            // После точки список членов нужен сразу, без выдержки набора:
            // переиспользуем тот же единый путь запроса, но с нулевой паузой.
            QTimer *compDelayTimer = this->findChild<QTimer*>("lspCompletionDelayTimer");
            if (compDelayTimer) compDelayTimer->start(0);
            else this->requestLspCompletion(lineBeforeDot, charBeforeDot + 1);

            e->accept();
            return;
        }
    }

    // =========================================================================
    // ЧАСТЬ 2: НАКОПИТЕЛЬНАЯ ФИЛЬТРАЦИЯ ПРЕФИКСОВ (Когда окно открыто)
    // =========================================================================
    if (m_popupWindow && m_popupWindow->isVisible() && m_listWidget &&
        (!textToInsert.isEmpty() || e->key() == Qt::Key_Backspace))
    {
        e->accept();
        this->blockSignals(true);
        QPlainTextEdit::keyPressEvent(e);
        this->blockSignals(false);

        QTextCursor cursor = this->textCursor();
        QString lineText = cursor.block().text();
        QString leftOfCursor = lineText.left(cursor.columnNumber());
        int lastDotIndex = leftOfCursor.lastIndexOf('.');

        if (lastDotIndex == -1 && e->key() == Qt::Key_Backspace)
        {
            static const QRegularExpression wordCharRegex("[a-zA-Z0-9_]");
            if (!leftOfCursor.contains(wordCharRegex))
            {
                m_popupWindow->hide();
                this->setFocus();
                return;
            }
        }

        QString currentPrefix = "";
        if (lastDotIndex != -1) {
            currentPrefix = leftOfCursor.mid(lastDotIndex + 1).toLower();
        } else {
            static const QRegularExpression lastWordRegex("[a-zA-Z0-9_]+$");
            QRegularExpressionMatch match = lastWordRegex.match(leftOfCursor);
            if (match.hasMatch()) currentPrefix = match.captured(0).toLower();
        }

        if (textToInsert == " ") {
            m_popupWindow->hide();
            this->setFocus();
            return;
        }

        int firstVisibleRow = -1;
        int visibleCount = 0;

        m_listWidget->setUpdatesEnabled(false);
        for (int i = 0; i < m_listWidget->count(); ++i) {
            QListWidgetItem *item = m_listWidget->item(i);
            if (!item) continue;
            QString itemText = item->text();
            if (itemText.contains("<font")) {
                static const QRegularExpression htmlRegex("<[^>]*>");
                itemText.remove(htmlRegex);
            }
            bool matches = itemText.startsWith(currentPrefix, Qt::CaseInsensitive);

            if (matches && !currentPrefix.isEmpty()) {
                QString typedPart = itemText.left(currentPrefix.length());
                QString restPart = itemText.mid(currentPrefix.length());
                item->setText(QString("<font color='#4cc3ff'><b>%1</b></font><font color='#eff0f1'>%2</font>").arg(typedPart, restPart));
            } else {
                item->setText(QString("<font color='#eff0f1'>%1</font>").arg(itemText));
            }
            item->setHidden(!matches);
            if (matches) {
                visibleCount++;
                if (firstVisibleRow == -1) firstVisibleRow = i;
            }
        }
        m_listWidget->setUpdatesEnabled(true);

        if (visibleCount > 0 && firstVisibleRow != -1) {
            m_listWidget->setCurrentRow(firstVisibleRow);
            if (m_listWidget->item(firstVisibleRow)) {
                m_listWidget->setCurrentItem(m_listWidget->item(firstVisibleRow));
            }
            m_popupWindow->show();
        } else {
            m_popupWindow->hide();
            this->setFocus();
        }
        //this->sendLspDidChange();
        return;
    }
    // =========================================================================
    // ЧАСТЬ 3: МАКРОСЫ, ГОРЯЧИЕ КЛАВИШИ И ПАССИВНЫЙ ДЕБАУНС НАБОРА СЛОВ
    // =========================================================================
    if (e->key() == Qt::Key_Z) {
        this->setProperty("isKeyZPressed", true);
    }
    if (e->key() == Qt::Key_Z && this->property("isKeyZPressed").toBool() && e->modifiers() == Qt::NoModifier) {
        if (!m_virtualCursors.isEmpty() || this->underMouse()) {
            e->accept(); return;
        }
    }

    // Shift + Enter — Выполнение выделенного фрагмента кода в терминале
    if ((e->modifiers() & Qt::ShiftModifier) && (e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return)) {
        QTextCursor cursor = textCursor();
        QString textToExecute = cursor.selectedText();
        if (textToExecute.isEmpty()) {
            cursor.select(QTextCursor::LineUnderCursor);
            textToExecute = cursor.selectedText();
        }
        textToExecute.replace(QString::fromUtf8("\xE2\x80\xA9"), "\n");
        emit selectionExecutionRequested(textToExecute);
        e->accept(); return;
    }

    // Ctrl + / — Умное построчное комментирование в стиле Python
    if (e->modifiers() == Qt::ControlModifier && e->key() == Qt::Key_Slash) {
        e->accept(); QTextCursor cursor = this->textCursor();
        int startPos = cursor.selectionStart(); int endPos = cursor.selectionEnd();
        QTextBlock startBlock = this->document()->findBlock(startPos); QTextBlock endBlock = this->document()->findBlock(endPos);
        int startLine = startBlock.blockNumber(); int endLine = endBlock.blockNumber();
        if (startLine > endLine) std::swap(startLine, endLine);
        if (startLine < endLine && cursor.position() == endBlock.position() && cursor.anchor() != cursor.position()) { endLine--; }
        bool shouldComment = false;
        QTextBlock currentBlock = this->document()->findBlockByLineNumber(startLine);
        for (int i = startLine; i <= endLine; ++i) {
            if (currentBlock.isValid()) {
                QString lineText = currentBlock.text().trimmed();
                if (!lineText.isEmpty() && !lineText.startsWith("#")) { shouldComment = true; break; }
                currentBlock = currentBlock.next();
            }
        }
        cursor.beginEditBlock();
        currentBlock = this->document()->findBlockByLineNumber(startLine);
        QTextCursor writeCursor(this->document());
        for (int i = startLine; i <= endLine; ++i) {
            if (currentBlock.isValid()) {
                QString rawText = currentBlock.text();
                writeCursor.setPosition(currentBlock.position());
                if (shouldComment) { writeCursor.insertText("# "); }
                else {
                    if (rawText.startsWith("# ")) { writeCursor.movePosition(QTextCursor::Right, writeCursor.movePosition(QTextCursor::Right) ? QTextCursor::MoveAnchor : QTextCursor::MoveAnchor, 2); writeCursor.removeSelectedText(); }
                    else if (rawText.startsWith("#")) {
                        writeCursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, 1);
                        writeCursor.removeSelectedText();
                    }
                }
                currentBlock = currentBlock.next();
            }
        }
        cursor.endEditBlock(); return;
    }
    // =========================================================================
    // ИСПРАВЛЕНО И ДОПОЛНЕНО: ИНТЕЛЛЕКТУАЛЬНЫЙ ПЕРЕХВАТ ENTER / TAB / ESCAPE / СТРЕЛОК
    // =========================================================================
    if (m_popupWindow && m_popupWindow->isVisible() && m_listWidget) {

        // АППАРАТНАЯ ПОДСТАНОВКА И ВСТАВКА ВЫБРАННОГО СЛОВА В КОД ПО ENTER / TAB
        if (e->key() == Qt::Key_Tab || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        {
            int currentRow = m_listWidget->currentRow();
            if (currentRow >= 0 && currentRow < m_listWidget->count())
            {
                QListWidgetItem *selectedItem = m_listWidget->item(currentRow);
                if (selectedItem)
                {
                    // 1. Очистка HTML тегов и скобок
                    QString itemText = selectedItem->text();
                    if (itemText.contains("<font") || itemText.contains("<span")) {
                        static const QRegularExpression htmlRegex("<[^>]*>");
                        itemText.remove(htmlRegex);
                    }
                    if (itemText.contains("(")) {
                        itemText = itemText.left(itemText.indexOf("(")).trimmed();
                    }

                    // 2. Расчет префикса
                    QTextCursor tc = this->textCursor();
                    QString lineText = tc.block().text().left(tc.columnNumber());
                    int lastDot = lineText.lastIndexOf('.');
                    int charsToErase = 0;

                    if (lastDot != -1) {
                        charsToErase = lineText.length() - (lastDot + 1);
                    } else {
                        static const QRegularExpression wordRegex("[a-zA-Z0-9_]+$");
                        QRegularExpressionMatch match = wordRegex.match(lineText);
                        if (match.hasMatch()) charsToErase = match.captured(0).length();
                    }

                    // 3. БРОНИРОВАННАЯ МОДИФИКАЦИЯ С ПОЛНОЙ БЛОКИРОВКОЙ СИГНАЛОВ
                    if (this->document()) {
                        this->document()->blockSignals(true); // Замораживаем сигналы ядра Qt
                    }
                    this->blockSignals(true); // Замораживаем сигналы самого редактора

                    tc.beginEditBlock();

                    // Очищаем мультикурсоры, так как их индексы гарантированно сломаются
                    if (!m_virtualCursors.isEmpty()) {
                        m_virtualCursors.clear();
                    }

                    if (charsToErase > 0) {
                        int currentBlockPos = tc.position() - tc.block().position();
                        if (charsToErase <= currentBlockPos) {
                            tc.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, charsToErase);
                            tc.removeSelectedText();
                        }
                    }

                    tc.insertText(itemText); // Безопасно вставляем новое слово

                    this->setTextCursor(tc); // Применяем курсор к виджету
                    tc.endEditBlock();

                    // Разморозка сигналов — теперь документ стабилен и пересчитан в ОЗУ
                    if (this->document()) {
                        this->document()->blockSignals(false);
                    }
                    this->blockSignals(false);

                    // Принудительно вызываем обновление интерфейса на чистых координатах
                    this->highlightCurrentLine();
                }
            }

            m_popupWindow->hide();
            this->setFocus();
            e->accept();
            return; // Поглощаем событие
        }

        // НАВИГАЦИЯ СТРЕЛКАМИ С ОБНОВЛЕНИЕМ СИНЕГО ВЫДЕЛЕНИЯ И ОТЛАДОЧНЫМ ЛОГОМ
        if (e->key() == Qt::Key_Down) {
            int currentRow = m_listWidget->currentRow();
            int nextRow = (currentRow < m_listWidget->count() - 1) ? currentRow + 1 : 0;
            m_listWidget->setCurrentRow(nextRow);
            if (m_listWidget->item(nextRow)) {
                m_listWidget->setCurrentItem(m_listWidget->item(nextRow));
                static const QRegularExpression htmlTagRegex("<[^>]*>");
                QString cleanText = m_listWidget->item(nextRow)->text().remove(htmlTagRegex);
                qDebug() << ">>> [STRELI LOG] Нажата стрелка ВНИЗ | Индекс:" << nextRow << "Фрейм:" << cleanText;
            }
            e->accept(); return;
        }
        if (e->key() == Qt::Key_Up) {
            int currentRow = m_listWidget->currentRow();
            int prevRow = (currentRow > 0) ? currentRow - 1 : m_listWidget->count() - 1;
            m_listWidget->setCurrentRow(prevRow);
            if (m_listWidget->item(prevRow)) {
                m_listWidget->setCurrentItem(m_listWidget->item(prevRow));
                static const QRegularExpression htmlTagRegex("<[^>]*>");
                QString cleanText = m_listWidget->item(prevRow)->text().remove(htmlTagRegex);
                qDebug() << ">>> [STRELI LOG] Нажата стрелка ВВЕРХ | Индекс:" << prevRow << "Фрейм:" << cleanText;
            }
            e->accept(); return;
        }

        // ЗАКРЫТИЕ ПО ESCAPE
        if (e->key() == Qt::Key_Escape) {
            m_popupWindow->hide(); this->setFocus(); e->accept(); return;
        }
    }

    // Нативный пассивный ввод символа на экране холста
    QPlainTextEdit::keyPressEvent(e);

    // ИНТЕЛЛЕКТУАЛЬНЫЙ ТРИГГЕР НАБОРА СЛОВ ДЛЯ АВТОПОДСТАНОВКИ НА ЛЕТУ
    // Символ уже вставлен выше. Запрос уходит с выдержкой, чтобы паузами
    // между буквами не заваливать pylsp запросами на каждый символ.
    if (!textToInsert.isEmpty() && m_virtualCursors.isEmpty())
    {
        const QTextCursor cursor = this->textCursor();
        const QString lineText = cursor.block().text().left(cursor.columnNumber());
        static const QRegularExpression wordRegex("[a-zA-Z0-9_]+$");
        if (wordRegex.match(lineText).hasMatch()) {
            QTimer* compDelayTimer = this->findChild<QTimer*>("lspCompletionDelayTimer");
            if (!compDelayTimer) {
                compDelayTimer = new QTimer(this);
                compDelayTimer->setObjectName("lspCompletionDelayTimer");
                compDelayTimer->setSingleShot(true);
            }
            // Пересоздаём привязку: позиция и слово берутся из текущего набора.
            compDelayTimer->disconnect();
            const int savedLine = cursor.blockNumber();
            const int savedChar = cursor.columnNumber();
            connect(compDelayTimer, &QTimer::timeout, this, [this, savedLine, savedChar]() {
                this->requestLspCompletion(savedLine, savedChar);
            });
            compDelayTimer->start(kCompletionDelayMs);
        }
    }
}

void CodeEditor::requestLspCompletion(int line, int character)
{
    if (!Neuro_programm::self) return;

    // Путь документа: у панелей сплита реальный путь лежит в objectName,
    // у обычных вкладок — в currentFilePath.
    const QString activePath = this->objectName().isEmpty() ? this->currentFilePath
                                                            : this->objectName();
    if (activePath.isEmpty()) return;

    QJsonObject compParams;
    QJsonObject compDocObj;
    compDocObj["uri"] = QUrl::fromLocalFile(QDir::fromNativeSeparators(activePath)).toString();
    compParams["textDocument"] = compDocObj;

    QJsonObject positionObj;
    positionObj["line"] = line;
    positionObj["character"] = character;
    compParams["position"] = positionObj;

    Neuro_programm::self->sendLspRequest(QStringLiteral("textDocument/completion"),
                                         compParams, 100);
}

QString CodeEditor::textUnderCursor() const
{
    QTextCursor tc = textCursor();
    // Выделяем слово, на котором сейчас сфокусирован пользователь
    tc.select(QTextCursor::WordUnderCursor);
    return tc.selectedText(); // Возвращаем чистый текст (например: "nn" или "Linear")
}

// =============================================================================
// КАРТОЧКА-ПОДСКАЗКА: показ/сборка HTML и локальный поиск по AST-подобному тексту
// =============================================================================
namespace {

// Экранирование и «мягкая» разметка: в докстрингах часто markdown-ish текст.
QString hoverEscape(const QString &s) { return s.toHtmlEscaped(); }

// Краткая справка по встроенным операторам Python (для наведения на if/for/…).
QString pythonKeywordDoc(const QString &kw)
{
    static const QHash<QString, QString> table = {
        {QStringLiteral("if"),     QStringLiteral("Условный оператор: выполняет блок, если условие истинно.")},
        {QStringLiteral("elif"),   QStringLiteral("Дополнительная ветвь условия после `if`.")},
        {QStringLiteral("else"),   QStringLiteral("Ветвь, выполняемая, если все условия ложны.")},
        {QStringLiteral("for"),    QStringLiteral("Цикл по элементам итерируемого объекта.")},
        {QStringLiteral("while"),  QStringLiteral("Цикл, выполняемый, пока условие истинно.")},
        {QStringLiteral("def"),    QStringLiteral("Объявление функции.")},
        {QStringLiteral("class"),  QStringLiteral("Объявление класса.")},
        {QStringLiteral("return"), QStringLiteral("Возврат значения из функции.")},
        {QStringLiteral("import"), QStringLiteral("Импорт модуля.")},
        {QStringLiteral("from"),   QStringLiteral("Импорт имён из модуля.")},
        {QStringLiteral("try"),    QStringLiteral("Блок обработки исключений.")},
        {QStringLiteral("except"), QStringLiteral("Обработка исключения.")},
        {QStringLiteral("with"),   QStringLiteral("Контекстный менеджер (автозакрытие ресурсов).")},
        {QStringLiteral("lambda"), QStringLiteral("Анонимная функция.")},
        {QStringLiteral("yield"),  QStringLiteral("Генератор: отдаёт значение и приостанавливает функцию.")},
        {QStringLiteral("in"),     QStringLiteral("Проверка вхождения / итерация.")},
        {QStringLiteral("is"),     QStringLiteral("Сравнение идентичности объектов.")},
        {QStringLiteral("not"),    QStringLiteral("Логическое отрицание.")},
        {QStringLiteral("and"),    QStringLiteral("Логическое И (ленивая проверка).")},
        {QStringLiteral("or"),     QStringLiteral("Логическое ИЛИ (ленивая проверка).")},
    };
    return table.value(kw);
}

} // namespace

// Показывает карточку с готовым внутренним HTML и позиционирует её у слова.
void CodeEditor::showHoverCard(const QString &innerHtml)
{
    if (innerHtml.trimmed().isEmpty()) return;
    if (!viewport()) return;

    closeHoverWindow();

    QWidget *win = new QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    win->setObjectName(QStringLiteral("activeLspHoverWindow"));
    win->setAttribute(Qt::WA_ShowWithoutActivating, true);
    win->setAttribute(Qt::WA_DeleteOnClose, true);
    win->setAttribute(Qt::WA_TranslucentBackground, true);

    QVBoxLayout *root = new QVBoxLayout(win);
    root->setContentsMargins(2, 2, 2, 2);

    QFrame *card = new QFrame(win);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background-color:#FFFFFF; border:1px solid #D0D7DE; border-radius:6px; }"));
    QVBoxLayout *lay = new QVBoxLayout(card);
    lay->setContentsMargins(10, 8, 10, 8);

    QLabel *label = new QLabel(card);
    label->setObjectName(QStringLiteral("hoverCardLabel"));
    label->setTextFormat(Qt::RichText);
    label->setText(innerHtml);
    label->setWordWrap(true);
    label->setMaximumWidth(520);
    lay->addWidget(label);
    root->addWidget(card);

    win->adjustSize();

    // Позиция — относительно слова-якоря, а не «вообще мыши»: карточка всегда
    // появляется у того оператора, на который наведён курсор.
    QRect anchorRect = m_hoverAnchor.isNull() ? cursorRect() : cursorRect(m_hoverAnchor);
    QPoint gpos = viewport()->mapToGlobal(anchorRect.bottomRight());
    gpos += QPoint(6, 4);

    // Не вылезать за край экрана.
    if (QScreen *scr = QGuiApplication::screenAt(gpos)) {
        const QRect avail = scr->availableGeometry();
        QSize sz = win->sizeHint();
        if (gpos.x() + sz.width() > avail.right())  gpos.setX(avail.right() - sz.width());
        if (gpos.y() + sz.height() > avail.bottom()) gpos.setY(viewport()->mapToGlobal(anchorRect.topLeft()).y() - sz.height() - 4);
        if (gpos.x() < avail.left()) gpos.setX(avail.left());
        if (gpos.y() < avail.top())  gpos.setY(avail.top());
    }

    win->move(gpos);
    m_hoverWindow = win;
    win->show();
}

// -------------------------------------------------------------------------
// FETCH DOCUMENTATION (как в PyCharm): вызов scripts/fetch_docs.py
// -------------------------------------------------------------------------
void CodeEditor::fetchHoverDocumentation()
{
    if (m_hoverPath.isEmpty() || m_hoverLine < 0) return;

    // Путь к скрипту: рядом с исполняемым файлом или в исходниках проекта.
    static const QString scriptPath = QStringLiteral(PROJECT_SCRIPTS_DIR "/fetch_docs.py");

    // Интерпретатор проекта: в нём живут jedi/pylsp и пакеты (numpy, torch),
    // поэтому именно он умеет разрешить символы под курсором.
    const QString python = Neuro_programm::self ? Neuro_programm::self->pythonInterpreterPath()
                                                : QString();
    if (python.isEmpty()) {
        qWarning() << "[HOVER] fetch_docs: интерпретатор Python не найден";
        return;
    }

    QProcess *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::SeparateChannels);

    // Снимок запроса: к моменту ответа мышь может уже уйти на другой символ.
    const int reqSeq = ++m_hoverSeq;
    const int reqLine = m_hoverLine;
    const QString reqWord = m_hoverWord;
    const QString reqPath = m_hoverPath;

    QJsonObject req;
    req["path"] = reqPath;
    req["line"] = reqLine;
    req["character"] = m_hoverChar;
    const QByteArray payload = QJsonDocument(req).toJson(QJsonDocument::Compact);

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, reqSeq, reqWord, reqLine](int exitCode, QProcess::ExitStatus status) {
        const QByteArray out = proc->readAllStandardOutput().trimmed();
        const QByteArray errOut = proc->readAllStandardError().trimmed();
        proc->deleteLater();

        // Устаревший ответ (курсор ушёл) — тихо игнорируем.
        if (reqSeq != m_hoverSeq || !m_hoverWindow.isNull()) return;
        if (m_hoverWord != reqWord) return;

        if (status != QProcess::NormalExit || exitCode != 0) {
            qWarning() << "[HOVER] fetch_docs завершился с ошибкой:" << exitCode
                       << errOut.left(400);
            return;
        }

        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(out, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            qDebug() << "[HOVER] fetch_docs: некорректный JSON:" << err.errorString()
                     << out.left(200);
            return;
        }
        const QJsonObject o = doc.object();
        if (!o.value("ok").toBool()) {
            const QString why = o.value("error").toString();
            if (!why.isEmpty()) qDebug() << "[HOVER] fetch_docs:" << why;
            return;   // нечего показывать — карточки нет
        }

        Q_UNUSED(reqLine);
        showHoverCard(buildHoverHtml(o));
    });

    proc->start(python, {scriptPath});
    if (!proc->waitForStarted(1500)) {
        qWarning() << "[HOVER] не удалось запустить" << python << scriptPath
                   << proc->errorString();
        proc->deleteLater();
        return;
    }
    proc->write(payload);
    proc->closeWriteChannel();
}

// -------------------------------------------------------------------------
// HTML карточки «как в PyCharm»: модуль → сигнатура → докстринг → секции
// -------------------------------------------------------------------------
QString CodeEditor::buildHoverHtml(const QJsonObject &doc)
{
    const QString kind     = doc.value("kind").toString();
    const QString module   = doc.value("module").toString();
    const QString qualname = doc.value("qualname").toString();
    const QString signature= doc.value("signature").toString();
    QString docstring      = doc.value("docstring").toString();
    const QJsonArray over  = doc.value("overloads").toArray();
    const QJsonArray secs  = doc.value("sections").toArray();
    const QJsonObject src  = doc.value("source").toObject();
    const bool callable    = doc.value("callable").toBool();

    // ---- 1. Сигнатуры в докстринге часто дублируются: убираем их -----------
    QStringList docLines = docstring.split(QLatin1Char('\n'));
    const int countOfNames = qMax(1, 1 + over.size());
    int skip = 0;
    while (skip < docLines.size() && skip < countOfNames && docLines.at(skip).contains(QLatin1Char('(')))
        ++skip;
    while (skip < docLines.size() && docLines.at(skip).trimmed().isEmpty()) ++skip;
    const QString bodyDoc = docLines.mid(skip).join(QLatin1Char('\n')).trimmed();

    QString html = QStringLiteral(
        "<div style='font-family:-apple-system,\"Segoe UI\",Helvetica,Arial,sans-serif;"
        "font-size:12px;color:#1F2328;'>");

    // ---- 2. Шапка: иконка + модуль (как «builtins» в PyCharm) --------------
    QString modName = module.isEmpty() ? src.value("name").toString() : module;
    if (kind == QLatin1String("variable")) modName.clear();
    if (!modName.isEmpty()) {
        html += QStringLiteral(
            "<div style='color:#57606A;font-size:11px;margin-bottom:6px;'>"
            "&#128230; %1</div>").arg(modName.toHtmlEscaped());
    }

    // ---- 3. Сигнатура(+перегрузки) в моноширинном блоке --------------------
    if (!signature.trimmed().isEmpty()) {
        QString sigs;
        auto addSig = [&sigs](const QString &sg) {
            QString e = sg.trimmed().toHtmlEscaped();
            // Подсветка «->» результата
            e.replace(QStringLiteral("-&gt;"),
                      QStringLiteral("<span style='color:#8250DF;'>-&gt;</span>"));
            sigs += (sigs.isEmpty() ? QString() : QStringLiteral("<br/>")) + e;
        };
        addSig(signature);
        for (const auto &s : over) addSig(s.toString());
        if (!over.isEmpty()) {
            sigs.prepend(QStringLiteral(
                "<span style='color:#8250DF;font-style:italic;'>@overload</span><br/>"));
        }
        html += QStringLiteral(
            "<div style='font-family:\"JetBrains Mono\",monospace;font-size:11.5px;"
            "white-space:pre-wrap;color:#0550AE;margin-bottom:8px;line-height:140%;'>%1</div>")
            .arg(sigs);
        html += QStringLiteral("<div style='border-top:1px solid #D0D7DE;margin:6px 0 8px 0;'></div>");
    }

    // ---- 4. Основной докстринг --------------------------------------------
    if (!bodyDoc.isEmpty()) {
        QString t = bodyDoc.toHtmlEscaped();
        t.replace(QStringLiteral("\n\n"), QStringLiteral("</p><p style='margin:6px 0;'>"));
        t.replace(QStringLiteral("\n"), QStringLiteral("<br/>"));
        html += QStringLiteral("<div style='line-height:145%;margin-bottom:8px;'>%1</div>").arg(t);
    }

    // ---- 5. Секции параметров/возврата (как «sep ... string inserted») ------
    for (const auto &sv : secs) {
        const QJsonObject sec = sv.toObject();
        const QString title = sec.value("title").toString();
        const QJsonArray items = sec.value("items").toArray();
        if (items.isEmpty() && title.isEmpty()) continue;

        if (!items.isEmpty()) {
            html += QStringLiteral(
                "<table style='border-spacing:0;font-size:11.5px;margin:2px 0 8px 0;'>");
            html += QStringLiteral(
                "<tr><td colspan='2' style='padding:0 0 4px 0;font-weight:600;"
                "color:#24292F;'>%1</td></tr>").arg(title.toHtmlEscaped());
            for (const auto &iv : items) {
                const QJsonObject it = iv.toObject();
                const QString name = it.value("name").toString();
                const QString typ = it.value("type").toString();
                const QString def = it.value("default").toString();
                QString text = it.value("text").toString();

                QString sig;
                if (!name.isEmpty()) sig = name.toHtmlEscaped();
                if (!typ.isEmpty()) sig += QStringLiteral("<span style='color:#953800;'>: ")
                                            + typ.toHtmlEscaped() + QStringLiteral("</span>");
                if (!def.isEmpty()) sig += QStringLiteral("<span style='color:#6E7781;'> = ")
                                            + def.toHtmlEscaped() + QStringLiteral("</span>");

                html += QStringLiteral(
                    "<tr><td style='padding:2px 12px 2px 8px;vertical-align:top;"
                    "font-family:\"JetBrains Mono\",monospace;white-space:nowrap;'>%1</td>")
                    .arg(sig.isEmpty() ? QStringLiteral("&nbsp;") : sig);
                html += QStringLiteral(
                    "<td style='padding:2px 0;vertical-align:top;color:#57606A;'>%1</td></tr>")
                    .arg(text.isEmpty() ? QStringLiteral("&nbsp;") : text.toHtmlEscaped());
            }
            html += QStringLiteral("</table>");
        } else if (!title.isEmpty()) {
            html += QStringLiteral(
                "<div style='font-weight:600;color:#24292F;margin-bottom:4px;'>%1</div>")
                .arg(title.toHtmlEscaped());
        }
    }

    // ---- 6. Подвал: «'print(...)' on docs.python.org» ----------------------
    const QString srcUrl = src.value("url").toString();
    const QString srcKind = src.value("kind").toString();
    if (!qualname.isEmpty() || !srcUrl.isEmpty()) {
        QString label;
        if (callable && !signature.isEmpty()) {
            QString shortSig = signature.simplified();
            if (shortSig.size() > 48) shortSig = shortSig.left(45) + QStringLiteral("…");
            label = QStringLiteral("'%1'").arg(shortSig.toHtmlEscaped());
        } else {
            label = QStringLiteral("'%1'").arg(qualname.toHtmlEscaped());
        }
        if (!srcUrl.isEmpty()) {
            label += QStringLiteral(" on <a href='%1' style='color:#0969DA;'>%2</a>")
                         .arg(srcUrl.toHtmlEscaped(),
                              srcKind == QLatin1String("stdlib")
                                  ? QStringLiteral("docs.python.org")
                                  : srcUrl.toHtmlEscaped());
        } else if (srcKind == QLatin1String("file")) {
            label += QStringLiteral(" <span style='color:#57606A;'>(исходник)</span>");
        }
        html += QStringLiteral(
            "<div style='border-top:1px solid #D0D7DE;margin:8px 0 4px 0;'></div>"
            "<div style='font-size:11px;color:#6E7781;'>%1</div>").arg(label);
    }

    html += QStringLiteral("</div>");
    return html;
}

// 1. ПЕРЕРАСЧЕТ ОТСТУПОВ И ЗАГОЛОВКОВ БЛОКОВ PYTHON НА ЛЕТУ
namespace {
// Отступ строки в символах (таб = 4 пробела, как в setTabStopDistance).
int pyIndent(const QString &text)
{
    int spaces = 0;
    for (const QChar &ch : text) {
        if (ch == QLatin1Char(' ')) spaces += 1;
        else if (ch == QLatin1Char('\t')) spaces += 4;
        else break;
    }
    return spaces;
}

// Убирает хвостовой комментарий "# ...", не находящийся внутри строки/скобок.
// Нужен, чтобы "if x:  # comment" распознавался как заголовок блока.
QString pyStripTrailingComment(const QString &line)
{
    bool inSingle = false, inDouble = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar ch = line.at(i);
        if (ch == QLatin1Char('\\')) { ++i; continue; }
        if (ch == QLatin1Char('\'') && !inDouble) { inSingle = !inSingle; continue; }
        if (ch == QLatin1Char('"') && !inSingle) { inDouble = !inDouble; continue; }
        if (ch == QLatin1Char('#') && !inSingle && !inDouble) {
            return line.left(i);
        }
    }
    return line;
}

// Является ли строка заголовком блока Python по грамматике (строго без "угадывания"):
//  def / async def / class / if / elif / else / for / async for / while /
//  try / except / finally / with / async with / match / case
// Плюс "case" может идти без двоеточия только в ошибках, поэтому требуем ':'.
bool pyIsBlockHeader(const QString &text)
{
    QString code = pyStripTrailingComment(text).trimmed();
    if (!code.endsWith(QLatin1Char(':'))) {
        return false;
    }
    code.chop(1);
    code = code.trimmed();
    if (code.isEmpty()) {
        return false;
    }

    static const QStringList kBlockKeywords = {
        QStringLiteral("def"),    QStringLiteral("async def"),
        QStringLiteral("class"),
        QStringLiteral("if"),     QStringLiteral("elif"),   QStringLiteral("else"),
        QStringLiteral("for"),    QStringLiteral("async for"),
        QStringLiteral("while"),
        QStringLiteral("try"),    QStringLiteral("except"), QStringLiteral("finally"),
        QStringLiteral("with"),   QStringLiteral("async with"),
        QStringLiteral("match"),  QStringLiteral("case")
    };

    for (const QString &kw : kBlockKeywords) {
        if (code == kw) return true;
        if (kw.contains(QLatin1Char(' '))) {
            // "async def" / "async for" / "async with"
            if (code.startsWith(kw + QLatin1Char(' ')) || code.startsWith(kw + QLatin1Char('('))) {
                return true;
            }
        } else if (code.startsWith(kw + QLatin1Char(' ')) || code.startsWith(kw + QLatin1Char('('))) {
            // "def f(" / "if x" / "for i in ..." / "except ValueError" / "case 1"
            return true;
        }
    }
    return false;
}

// Продолжение многострочного выражения: строка открывает скобку и не закрывает её.
bool pyOpensBracket(const QString &text)
{
    QString code = pyStripTrailingComment(text);
    int depth = 0;
    bool inSingle = false, inDouble = false;
    for (const QChar &ch : code) {
        if (ch == QLatin1Char('\\')) continue;
        if (ch == QLatin1Char('\'') && !inDouble) { inSingle = !inSingle; continue; }
        if (ch == QLatin1Char('"') && !inSingle) { inDouble = !inDouble; continue; }
        if (inSingle || inDouble) continue;
        if (ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{')) ++depth;
        else if (ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) --depth;
    }
    return depth > 0;
}

// Многострочная строка (docstring / '''...''')
bool pyOpensTripleQuote(const QString &text, QChar &quoteChar)
{
    int idx1 = text.indexOf(QStringLiteral("\"\"\""));
    int idx2 = text.indexOf(QStringLiteral("'''"));
    int idx = -1;
    if (idx1 >= 0 && (idx2 < 0 || idx1 < idx2)) { idx = idx1; quoteChar = QLatin1Char('"'); }
    else if (idx2 >= 0) { idx = idx2; quoteChar = QLatin1Char('\''); }
    if (idx < 0) return false;

    const QString triple(3, quoteChar);
    // если в этой же строке после открытия есть закрытие — это не незакрытый литерал
    return text.indexOf(triple, idx + 3) < 0;
}

} // namespace

void CodeEditor::updateFoldingData()
{
    QTextBlock block = document()->begin();

    // Состояние многострочных конструкций, чтобы не считать отступы внутри них.
    bool inTriple = false;
    QChar tripleChar = QLatin1Char('"');
    bool inContinuation = false;   // продолжение выражения в скобках
    bool prevEndsWithBackslash = false;

    while (block.isValid())
    {
        const QString text = block.text();

        // Избегаем конфликта имён: переменная называется foldData
        FolderBlockData *foldData = static_cast<FolderBlockData*>(block.userData());
        if (!foldData) {
            foldData = new FolderBlockData();
            block.setUserData(foldData);
        }

        const QString trimmed = text.trimmed();
        const int indent = pyIndent(text);
        const bool isBlank = trimmed.isEmpty();

        // ---- Отступ: внутри многострочных литералов/выражений он не задаёт уровень ----
        const bool skipIndent = inTriple || inContinuation || prevEndsWithBackslash || isBlank;
        foldData->indentLevel = indent;
        foldData->isHeader = false;
        foldData->isFoldStart = false;

        // Обновляем состояние многострочных конструкций
        if (inTriple) {
            const QString triple(3, tripleChar);
            if (text.indexOf(triple) >= 0) {
                inTriple = false;
            }
        } else {
            QChar qc;
            if (pyOpensTripleQuote(text, qc)) {
                inTriple = true;
                tripleChar = qc;
            } else if (!skipIndent) {
                const bool opensBracket = pyOpensBracket(text);
                if (opensBracket) inContinuation = true;
                else if (!inContinuation && (text.count(QLatin1Char(')')) + text.count(QLatin1Char(']')) +
                                             text.count(QLatin1Char('}'))) > 0) {
                    inContinuation = false;
                }
            } else if (inContinuation) {
                const int opens  = text.count(QLatin1Char('(')) + text.count(QLatin1Char('[')) + text.count(QLatin1Char('{'));
                const int closes = text.count(QLatin1Char(')')) + text.count(QLatin1Char(']')) + text.count(QLatin1Char('}'));
                if (closes > opens) inContinuation = false;
            }
        }
        prevEndsWithBackslash = !isBlank && text.endsWith(QLatin1Char('\\'));

        // ---- Заголовок блока: только вне многострочных выражений ----
        if (!isBlank && !inTriple && !inContinuation && !prevEndsWithBackslash) {
            foldData->isHeader = pyIsBlockHeader(text);
        }

        // ---- Реальное начало блока: следующий непустой отступ больше текущего ----
        if (foldData->isHeader) {
            QTextBlock next = block.next();
            while (next.isValid() && next.text().trimmed().isEmpty()) next = next.next();
            if (next.isValid()) {
                const QString nextTrim = pyStripTrailingComment(next.text()).trimmed();
                // комментарий, идущий сразу с отступом больше — тоже часть блока
                const bool nextIsComment = nextTrim.startsWith(QLatin1Char('#'));
                const int nextIndent = pyIndent(next.text());
                if (nextIndent > indent || (nextIsComment && nextIndent >= indent)) {
                    foldData->isFoldStart = true;
                }
            }
        }
        // Совместимость: "def "/"class " всегда были точками сворачивания.
        if (!isBlank && !foldData->isFoldStart &&
            (trimmed.startsWith(QStringLiteral("def ")) ||
             trimmed.startsWith(QStringLiteral("class ")) ||
             trimmed.startsWith(QStringLiteral("async def ")))) {
            foldData->isFoldStart = true;
        }
        block = block.next();
    }

    // Данные построены — сразу перерисовываем зоны. Без этого программный
    // пересчёт (после загрузки файла с заблокированными сигналами) не давал
    // видимого эффекта до следующего события прокрутки/ресайза.
    if (lineNumberArea) lineNumberArea->update();
    if (m_foldingArea) m_foldingArea->update();
}

// 2. ОТРИСОВКА МАРКЕРОВ [+] / [-]
void CodeEditor::foldingAreaPaintEvent(QPaintEvent *event)
{
    QPainter painter(m_foldingArea);
    painter.fillRect(event->rect(), QColor(240, 240, 240));

    // Квадрат маркера — по центру зоны фолдинга. Рамка drawRect с пером 1 px
    // занимает kFoldIconSize+1 реальных пикселей, поэтому центрируем с учётом
    // этого: просвет до цифр слева и до линии-разделителя справа одинаков.
    constexpr int kFoldIconSize = 12;
    const int paintedW = kFoldIconSize + 1; // +1 px толщины пера
    const int foldIconX = qMax(0, (m_foldingArea->width() - paintedW) / 2);

    QTextBlock block = firstVisibleBlock();
    int blockTop = (int) blockBoundingGeometry(block).translated(contentOffset()).top();
    int blockBottom = blockTop + (int) blockBoundingRect(block).height();

    while (block.isValid() && blockTop <= event->rect().bottom())
    {
        if (block.isVisible() && blockBottom >= event->rect().top())
        {
            FolderBlockData *foldData = static_cast<FolderBlockData*>(block.userData());
            if (foldData && foldData->isFoldStart)
            {
                painter.setPen(QColor(35, 38, 41));
                QRect iconRect(foldIconX, blockTop + 4, kFoldIconSize, kFoldIconSize);

                painter.drawRect(iconRect);
                if (foldData->isFolded) {
                    painter.drawText(iconRect, Qt::AlignCenter, "+");
                } else {
                    painter.drawText(iconRect, Qt::AlignCenter, "-");
                }
            }
        }
        block = block.next();
        blockTop = blockBottom;
        blockBottom = blockTop + (int) blockBoundingRect(block).height();
    }

    // Тонкая линия по правому краю серой зоны (граница панели номеров/фолдинга и кода).
    painter.setPen(QPen(QColor(0xbc, 0xbe, 0xbf), 1)); // #bcbebf
    const int rightX = m_foldingArea->width() - 1;
    if (rightX >= 0) {
        painter.drawLine(rightX, 0, rightX, m_foldingArea->height() - 1);
    }
}

void CodeEditor::foldingAreaMousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;

    QTextBlock targetBlock;
    QTextBlock block = firstVisibleBlock();
    int blockTop = (int) blockBoundingGeometry(block).translated(contentOffset()).top();
    int blockBottom = blockTop + (int) blockBoundingRect(block).height();

    // Находим, по какому именно блоку текста кликнул пользователь
    while (block.isValid()) {
        if (event->position().y() >= blockTop && event->position().y() < blockBottom) {
            targetBlock = block;
            break;
        }
        block = block.next();
        blockTop = blockBottom;
        blockBottom = blockTop + (int) blockBoundingRect(block).height();
    }

    if (!targetBlock.isValid()) return;
    FolderBlockData *startData = static_cast<FolderBlockData*>(targetBlock.userData());
    if (!startData || !startData->isFoldStart) return;

    // Меняем флаг свертывания на противоположный
    startData->isFolded = !startData->isFolded;

    // Запускаем процесс скрытия/показа вложенных строк
    QTextBlock nextBlock = targetBlock.next();
    int startIndent = startData->indentLevel;

    document()->markContentsDirty(targetBlock.position(), document()->characterCount() - targetBlock.position());

    while (nextBlock.isValid())
    {
        FolderBlockData *nextData = static_cast<FolderBlockData*>(nextBlock.userData());
        if (!nextData) break;

        // Если встретили строку с таким же или меньшим отступом (конец функции) — останавливаемся
        if (nextBlock.text().trimmed().isEmpty() == false && nextData->indentLevel <= startIndent) {
            break;
        }

        // Прячем или показываем блок текста
        if (startData->isFolded) {
            nextBlock.setVisible(false); // Сворачиваем код
        } else {
            nextBlock.setVisible(true);  // Разворачиваем код
        }

        nextBlock = nextBlock.next();
    }

    // Принудительно заставляем Qt пересчитать геометрию документа и обновить скроллбары редактора
    update();
    m_foldingArea->update();
}

void CodeEditor::paintIndentGuides(QPainter *painter, const QRect &clip)
{
    if (!painter || document()->isEmpty()) {
        return;
    }

    QTextBlock firstBlock = firstVisibleBlock();
    if (!firstBlock.isValid()) {
        return;
    }

    const QFontMetrics fm(this->font());
    const qreal spaceWidth = fm.horizontalAdvance(QLatin1Char(' '));
    if (spaceWidth <= 0) {
        return;
    }
    const qreal indentStep = spaceWidth * 4.0; // tabstop = 4 пробела (setTabStopDistance)

    // Геометрия самой левой колонки текста (после номеров строк и фолдинга)
    const QPointF origin = contentOffset();
    const qreal baseLeftX = blockBoundingGeometry(firstBlock).translated(origin).left();

    // Провода отступов стоят не по самому левому пикселю текста, а по середине
    // невидимой «ячейки отступа»: провод уровня lvl — это направляющая столбца
    // из 4 пробелов. Иначе провод нулевого уровня (у `def`/`class`) прижимается
    // к первой букве и оптически сливается с линией-разделителем жёлоба.
    const qreal guideIndentOffset = spaceWidth * 4.0 * 0.5;

    // Переиспользуемый буфер: без аллокации на каждый кадр
    QVector<int> wireTop;   // wireTop[lvl] = Y открытия провода уровня lvl (-1 = закрыт)

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(QPen(s_indentGuideColor, 1, Qt::SolidLine));

    // Замыкает провод уровня lvl: рисует СТРОГО ОДИН непрерывный сегмент.
    auto closeWire = [&](int lvl, int bottomY) {
        if (lvl < 0 || lvl >= wireTop.size()) return;
        const int openY = wireTop[lvl];
        if (openY < 0) return;
        if (bottomY > openY) {
            const int x = static_cast<int>(baseLeftX + guideIndentOffset + lvl * indentStep);
            painter->drawLine(x, openY, x, bottomY);
        }
        // После закрытия провод больше не может «болтаться» ниже — стоп на последней строке блока.
        wireTop[lvl] = -1;
    };

    // Индекс текущего уровня отступа кода (не «догадки», а фактические отступы строк).
    QTextBlock block = firstBlock;
    while (block.isValid()) {
        const qreal topQ = blockBoundingGeometry(block).translated(origin).top();
        if (topQ > clip.bottom()) {
            break;
        }

        const int top = static_cast<int>(topQ);
        const int bottom = top + static_cast<int>(blockBoundingRect(block).height());

        if (!block.isVisible()) {
            block = block.next();
            continue;
        }

        const QString text = block.text();
        const bool isBlank = text.trimmed().isEmpty();

        // Пустая строка не открывает и не закрывает провода — провод через неё тянется,
        // но её собственная высота к сегменту не добавляется (как в VS Code).
        if (isBlank) {
            block = block.next();
            continue;
        }

        const FolderBlockData *foldData = static_cast<const FolderBlockData *>(block.userData());
        const int indent = foldData ? foldData->indentLevel : pyIndent(text);
        const int level = qMax(0, indent / 4); // количество открытых проводов для этой строки

        // 1. Уровни ВЫШЕ текущего: их блок закончился на предыдущей строке.
        // Закрываем ровно по низу последней строки блока — провод не уходит ниже.
        for (int lvl = wireTop.size() - 1; lvl > level - 1; --lvl) {
            if (lvl < 0) continue;
            closeWire(lvl, top);
        }
        while (wireTop.size() > level) {
            wireTop.removeLast();
        }

        // 2. Открываем недостающие уровни на текущей строке
        while (wireTop.size() < level) {
            wireTop.append(top);
        }

        // 3. Продлеваем открытые провода до низа текущей строки
        for (int lvl = 0; lvl < wireTop.size(); ++lvl) {
            if (wireTop.at(lvl) < 0) continue;
            const int x = static_cast<int>(baseLeftX + guideIndentOffset + lvl * indentStep);
            // lineX должен стоять слева от самого текста строки, чтобы не залезать в символы
            if (x >= static_cast<int>(baseLeftX + indent * spaceWidth)) continue;
            painter->drawLine(x, top, x, bottom);
        }

        block = block.next();
    }

    // 4. Закрываем всё, что осталось открытым ниже видимой области.
    //    Без «болтания»: обрезаем провод по низу последней видимой строки в clip,
    //    а не по clip.bottom() (иначе провод уезжает в пустую область под код).
    const int lastVisibleBottom = qMin(clip.bottom(), bottomOfLastVisibleBlock(firstBlock, clip));
    for (int lvl = wireTop.size() - 1; lvl >= 0; --lvl) {
        closeWire(lvl, lastVisibleBottom);
    }

    painter->restore();
}

int CodeEditor::bottomOfLastVisibleBlock(const QTextBlock &from, const QRect &clip)
{
    const QPointF origin = contentOffset();
    int lastBottom = 0;
    QTextBlock block = from;
    while (block.isValid()) {
        const qreal topQ = blockBoundingGeometry(block).translated(origin).top();
        if (topQ > clip.bottom()) break;
        if (block.isVisible()) {
            lastBottom = static_cast<int>(topQ) + static_cast<int>(blockBoundingRect(block).height());
        }
        block = block.next();
    }
    return lastBottom;
}

void CodeEditor::showEvent(QShowEvent *event)
{
    QPlainTextEdit::showEvent(event);
    // Панель стала видимой: теперь у неё настоящая ширина, и плашку можно
    // поставить по правому краю (до этого move()/raise() делали это впустую).
    this->updateOverlayPosition();
}

void CodeEditor::paintEvent(QPaintEvent *e)
{
    // =========================================================================
    // ЛЕНИВАЯ РЕГИСТРАЦИЯ В JEDI
    // =========================================================================
    static QSet<QString> registeredFiles;
    // QString cleanPath = this->currentFilePath;
    // if (Neuro_programm::self && !cleanPath.isEmpty() && !registeredFiles.contains(cleanPath)) {
    //     this->sendLspDidOpen();
    //     registeredFiles.insert(cleanPath);
    // }

    // БЕЗОПАСНЫЙ СТАРТ: Проверка на пустой экран
    if (this->toPlainText().trimmed().isEmpty()) {
        // Заставка или заглушка при пустом документе
    }

    // Первый показ — единственный надёжный момент, когда документ уже
    // разложен: до него QSyntaxHighlighter мог никогда не вычислить форматы
    // (вкладка была скрыта в момент загрузки), и файл оставался серым.
    // Делаем это ДО базовой отрисовки, чтобы цвета попали в этот же кадр.
    if (!m_firstPaintDone && !m_embeddedMode) {
        m_firstPaintDone = true;
        this->refreshHighlighting();
    }

    // 1. СТАНДАРТНАЯ ОТРИСОВКА ТЕКСТА QT
    QPlainTextEdit::paintEvent(e);

    QPainter painter(this->viewport());
    painter.setFont(this->font());
    painter.setRenderHint(QPainter::Antialiasing, true);

    // =========================================================================
    // 1.5. ВЕРТИКАЛЬНЫЕ ПРОВОДА ОТСТУПОВ (indent guides) ПО СТАНДАРТУ PYTHON
    // =========================================================================
    // Рисуем ДО текста, чтобы линии уходили под символы (как в VS Code / PyCharm).
    // Один проход по видимым строкам: провод уровня L начинается на первой строке,
    // где отступ > L*4, и тянется непрерывно (через пустые и комментарные строки)
    // до строки с отступом <= L*4. Цвет — строго один для всех проводов.
    this->paintIndentGuides(&painter, e->rect());

    // =========================================================================
    // 2. ЦИКЛ ОБХОДА: ПЛАШКИ СВОРАЧИВАНИЯ И ИНЛАЙН-ЗНАЧЕНИЯ
    // =========================================================================
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int blockTop = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
    int blockBottom = blockTop + static_cast<int>(blockBoundingRect(block).height());

    while (block.isValid() && blockTop <= e->rect().bottom())
    {
        if (block.isVisible() && blockBottom >= e->rect().top())
        {
            QString text = block.text();
            QString trimmedText = text.trimmed();
            FolderBlockData *foldData = static_cast<FolderBlockData*>(block.userData());
            QTextLayout *layoutObj = block.layout();
            Q_UNUSED(foldData);

            // Провода отступов отрисованы выше одним проходом (paintIndentGuides).

            // -----------------------------------------------------------------
            // Б. ВСТРОЕННАЯ ИНЖЕКЦИЯ INLINE VALUES VIEW
            // -----------------------------------------------------------------
            if (layoutObj && layoutObj->lineCount() > 0 && !m_inlineValues.isEmpty() && m_inlineValues.contains(blockNumber)) {
                painter.save();
                painter.setPen(QColor(130, 145, 155, 190));
                QFont inlineFont = this->font();
                inlineFont.setItalic(true);
                inlineFont.setPixelSize(this->fontInfo().pixelSize() - 1);
                painter.setFont(inlineFont);

                int lastLineIdx = layoutObj->lineCount() - 1;
                QTextLine lastLine = layoutObj->lineAt(lastLineIdx);
                int inlineX = static_cast<int>(lastLine.naturalTextWidth()) + 20;
                if (inlineX < 60) {
                    inlineX = static_cast<int>(layoutObj->position().x()) + 45;
                }
                int inlineY = blockTop + static_cast<int>(lastLine.y()) + painter.fontMetrics().ascent();
                painter.drawText(inlineX, inlineY, m_inlineValues[blockNumber]);
                painter.restore();
            }

            // -----------------------------------------------------------------
            // В. ЛОГИКА СВЕРТЫВАНИЯ КОДА (Плашка {...})
            // -----------------------------------------------------------------
            if (foldData && foldData->isFoldStart && foldData->isFolded) {
                if (layoutObj && layoutObj->lineCount() > 0) {
                    QTextLine line = layoutObj->lineAt(0);
                    int textWidth = static_cast<int>(line.naturalTextWidth());
                    int badgeX = static_cast<int>(contentOffset().x()) + textWidth + 15;
                    int badgeY = blockTop + 3;
                    int badgeWidth = 35;
                    int badgeHeight = static_cast<int>(blockBoundingRect(block).height()) - 6;
                    QRect badgeRect(badgeX, badgeY, badgeWidth, badgeHeight);

                    painter.save();
                    painter.setRenderHint(QPainter::Antialiasing, true);
                    painter.setPen(QColor(199, 199, 199));
                    painter.setBrush(QColor(239, 240, 241));
                    painter.drawRoundedRect(badgeRect, 3, 3);

                    painter.setPen(QColor(35, 38, 41));
                    QFont font = painter.font();
                    font.setBold(true);
                    painter.setFont(font);
                    painter.drawText(badgeRect, Qt::AlignCenter, "{...}");
                    painter.restore();
                }
            }
        } // if (block.isVisible() ...)

        block = block.next();
        blockTop = blockBottom;
        blockBottom = blockTop + static_cast<int>(blockBoundingRect(block).height());
        blockNumber++;
    } // while (block.isValid() ...)

    // =========================================================================
    // 3. ИНТЕГРИРОВАННЫЙ ВЫВОД ИНТЕРАКТИВНОЙ ЛУПЫ С ПОДСВЕТКОЙ СИНТАКСИСА
    // =========================================================================
    if (this->property("showMinimapLens").toBool() && this->isMinimapEnabled())
    {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        QPoint mousePos = this->property("minimapMousePos").toPoint();
        double totalLines = this->document()->blockCount();

        if (totalLines > 0 && minimapArea->height() > 0)
        {
            double hoverPercent = static_cast<double>(mousePos.y()) / minimapArea->height();
            int targetLineNum = static_cast<int>(hoverPercent * totalLines);
            if (targetLineNum < 0) targetLineNum = 0;
            if (targetLineNum >= totalLines) targetLineNum = totalLines - 1;

            int startLook = qMax(0, targetLineNum - 2);
            int endLook = qMin(static_cast<int>(totalLines) - 1, targetLineNum + 2);

            int lensWidth = 320;
            int lensHeight = 90;
            int lensX = this->viewport()->width() - 70 - lensWidth - 2;
            int lensY = mousePos.y() - (lensHeight / 2);
            if (lensY < 5) lensY = 5;
            if (lensY + lensHeight > this->viewport()->height() - 5) {
                lensY = this->viewport()->height() - lensHeight - 5;
            }

            painter.setBrush(this->palette().color(QPalette::Base));
            painter.setPen(QPen(this->palette().color(QPalette::Mid), 1));
            painter.drawRoundedRect(lensX, lensY, lensWidth, lensHeight, 6, 6);

            QFont lensFont;
            lensFont.setPixelSize(12);
            lensFont.setFamily("Monospace");
            painter.setFont(lensFont);

            int textX = lensX + 12;
            int textY = lensY + 8;
            int lineHeight = fontMetrics().height() - 2;

            for (int l = startLook; l <= endLook; ++l)
            {
                QTextBlock b = this->document()->findBlockByNumber(l);
                if (b.isValid())
                {
                    QString text = b.text();
                    QString clippedText = text.left(45);

                    if (l == targetLineNum) {
                        painter.setPen(this->palette().color(QPalette::Highlight));
                        painter.drawText(textX, textY, "→");
                    }

                    int currentTextX = textX + 14;
                    QTextLayout textLayout(clippedText, lensFont);
                    textLayout.beginLayout();
                    QTextLine line = textLayout.createLine();
                    textLayout.endLayout();

                    QList<QTextLayout::FormatRange> textFormats;
                    if (m_highlighter && b.layout()) {
                        QList<QTextLayout::FormatRange> blockFormats = b.layout()->formats();
                        for (const auto &range : std::as_const(blockFormats)) {
                            if (range.start < 45) {
                                QTextLayout::FormatRange r;
                                r.start = range.start;
                                r.length = qMin(range.length, static_cast<int>(45 - range.start));
                                r.format = range.format;
                                textFormats.append(r);
                            }
                        }
                    }

                    painter.save();
                    painter.setClipRect(QRect(currentTextX, textY, (lensWidth - 35), lineHeight));
                    textLayout.draw(&painter, QPointF(currentTextX, textY), textFormats);
                    painter.restore();

                    textY += lineHeight;
                }
            }
        }
        painter.restore();
    }
}

void CodeEditor::mouseDoubleClickEvent(QMouseEvent *e)
{
    // Проверяем клик только левой кнопкой мыши
    if (e->button() != Qt::LeftButton) {
        QPlainTextEdit::mouseDoubleClickEvent(e);
        return;
    }

    // 1. Пробегаемся по блокам, чтобы найти, на какую строку пришелся двойной клик
    QTextBlock block = firstVisibleBlock();
    int blockTop = (int) blockBoundingGeometry(block).translated(contentOffset()).top();
    int blockBottom = blockTop + (int) blockBoundingRect(block).height();

    while (block.isValid())
    {
        // Если координата Y мыши попала в границы текущей строки
        if (e->position().y() >= blockTop && e->position().y() < blockBottom)
        {
            FolderBlockData *foldData = static_cast<FolderBlockData*>(block.userData());

            // Нас интересуют только СВЕРНУТЫЕ в данный момент функции
            if (foldData && foldData->isFoldStart && foldData->isFolded)
            {
                QTextLayout *layout = block.layout();
                if (layout && layout->lineCount() > 0)
                {
                    QTextLine line = layout->lineAt(0);
                    int textWidth = (int)line.naturalTextWidth();

                    // Воспроизводим ТУ ЖЕ самую геометрию плашки, что и в paintEvent
                    int badgeX = contentOffset().x() + textWidth + 15;
                    int badgeY = blockTop + 3;
                    int badgeWidth = 35;
                    int badgeHeight = (int)blockBoundingRect(block).height() - 6;

                    QRect badgeRect(badgeX, badgeY, badgeWidth, badgeHeight);

                    // === ПРОВЕРКА ПОПАДАНИЯ МЫШИ В ПЛАШКУ {...} ===
                    if (badgeRect.contains(e->pos()))
                    {
                        // 1. Разворачиваем флаг структуры
                        foldData->isFolded = false;

                        // 2. Пробегаемся по вложенным строкам и возвращаем им видимость
                        QTextBlock nextBlock = block.next();
                        int startIndent = foldData->indentLevel;

                        // Помечаем документ как измененный для перерасчета скроллбара
                        document()->markContentsDirty(block.position(), document()->characterCount() - block.position());

                        while (nextBlock.isValid())
                        {
                            FolderBlockData *nextData = static_cast<FolderBlockData*>(nextBlock.userData());
                            if (!nextData) break;

                            // Конец функции (вернулись на прежний уровень отступа)
                            if (!nextBlock.text().trimmed().isEmpty() && nextData->indentLevel <= startIndent) {
                                break;
                            }

                            nextBlock.setVisible(true); // Разворачиваем строку кода обратно!
                            nextBlock = nextBlock.next();
                        }

                        // 3. Принудительно обновляем интерфейс редактора и боковой панели
                        update();
                        if (m_foldingArea) m_foldingArea->update();

                        return; // Событие полностью обработано, выходим, не передавая клик в Qt
                    }
                }
            }
            break; // Строку нашли, дальше цикл крутить нет смысла
        }

        block = block.next();
        blockTop = blockBottom;
        blockBottom = blockTop + (int) blockBoundingRect(block).height();
    }

    // Если двойной клик произошел просто по тексту (мимо плашки),
    // отдаем его стандартному Qt-обработчику (например, для выделения слова целиком)
    QPlainTextEdit::mouseDoubleClickEvent(e);
}


void CodeEditor::clearErrorHighlights()
{
    QTextCursor cursor(document());
    cursor.select(QTextCursor::Document);

    QTextCharFormat clearFormat;
    clearFormat.setUnderlineStyle(QTextCharFormat::NoUnderline); // Стираем все волнистые линии

    // Блокируем сигналы изменения текста, чтобы вызов mergeCharFormat не вызвал бесконечную лавину didChange пакетов!
    this->blockSignals(true);
    cursor.mergeCharFormat(clearFormat);
    this->blockSignals(false);
}

void CodeEditor::highlightError(int startLine, int startChar, int endLine, int endChar, bool isError)
{
    QTextDocument *doc = document();
    if (!doc) return;

    QTextBlock startBlock = doc->findBlockByLineNumber(startLine);
    QTextBlock endBlock = doc->findBlockByLineNumber(endLine);

    if (!startBlock.isValid() || !endBlock.isValid()) return;

    int absoluteStartPos = startBlock.position() + startChar;
    int absoluteEndPos = endBlock.position() + endChar;

    // КРИТИЧЕСКИЙ ФИКС ДЛЯ КОНЦА СТРОКИ:
    // Если сервер ругается на конец строки (startChar указывает на \n или пустой символ),
    // мы сдвигаем выделение на 1 символ назад. Линия гарантированно ляжет ПОД последнюю букву оператора (например под True)!
    if (absoluteStartPos >= absoluteEndPos || startChar >= startBlock.length() - 1) {
        if (absoluteStartPos > startBlock.position()) {
            absoluteStartPos--; // Захватываем последний видимый символ строки
        } else {
            absoluteEndPos++;
        }
    }

    QTextCursor cursor(doc);
    cursor.setPosition(absoluteStartPos);
    cursor.setPosition(absoluteEndPos, QTextCursor::KeepAnchor);

    QTextCharFormat format;
    format.setUnderlineStyle(QTextCharFormat::WaveUnderline); // Жесткая волнистая линия Qt
    format.setUnderlineColor(isError ? Qt::red : QColor(255, 165, 0)); // Красный или Оранжевый

    // Закрашиваем буквы напрямую в документе
    this->blockSignals(true);
    cursor.mergeCharFormat(format);
    this->blockSignals(false);
}

void CodeEditor::sendLspDidChange()
{
    // Ищем или создаем таймер задержки набора (дебаунс)
    QTimer* activeDelayTimer = this->findChild<QTimer*>("lspActiveDelayTimer");
    if (!activeDelayTimer) {
        activeDelayTimer = new QTimer(this);
        activeDelayTimer->setObjectName("lspActiveDelayTimer");
        activeDelayTimer->setSingleShot(true);
    }

    if (activeDelayTimer != nullptr) {
        activeDelayTimer->disconnect();
    }

    // Подключаем лямбду, которая сработает ПОСЛЕ того, как пользователь перестал нажимать кнопки
    connect(activeDelayTimer, &QTimer::timeout, this, [this]() {
        if (!Neuro_programm::self) return;

        // Извлекаем путь строго из objectName активного виджета
        QString realActivePath = this->objectName();
        if (realActivePath.isEmpty() && this->parentWidget()) {
            realActivePath = this->parentWidget()->objectName();
        }
        if (realActivePath.isEmpty()) realActivePath = this->currentFilePath;
        // Панели сплита — служебные objectName, а не путь: не адресуем им LSP.
        if (realActivePath.isEmpty() || !lspPathIsRealFile(realActivePath)) return;

        this->lspDocumentVersion++;

        QJsonObject textDocument;

// =========================================================================
// ЖЕСТКАЯ НОРМАЛИЗАЦИЯ ПУТИ ДЛЯ LINUX (Защита от Windows разделителей \ в URI)
// =========================================================================
#include <QDir> // Убедитесь, что этот инклуд есть вверху файла codeeditor.cpp
        QString cleanPath = QDir::fromNativeSeparators(realActivePath);
        textDocument["uri"] = QUrl::fromLocalFile(cleanPath).toString();
        textDocument["version"] = this->lspDocumentVersion;

        QJsonObject changeObj;

        // СИНТАКСИЧЕСКИЙ ФИКС СТРОК (Заменяем внутренний мусор Qt на стандартные переносы \n)
        QString pureText = this->toPlainText();
        pureText.replace(QString::fromUtf8("\xE2\x80\xA9"), "\n");

        // Передаем текст в QJsonObject НАПРЯМУЮ, без ручного экранирования слэшей.
        // Qt сам превратит \n в валидный для JSON формат при отправке.
        changeObj["text"] = pureText;

        QJsonArray contentChanges;
        contentChanges.append(changeObj);

        QJsonObject params;
        params["textDocument"] = textDocument;
        params["contentChanges"] = contentChanges;

        // Отправляем чистый сформированный JSON-пакет didChange в сервер
        Neuro_programm::self->sendLspRequest("textDocument/didChange", params);

        QFileInfo debugInfo(cleanPath);
        qDebug() << ">>> [LSP КЛИЕНТ] Пакет изменения текста отправлен после паузы. Версия:"
                 << this->lspDocumentVersion << "(" << debugInfo.fileName() << ") URI:" << textDocument["uri"].toString();
    });

    if (activeDelayTimer) {
        activeDelayTimer->start(350); // Ждем 350мс затухания дребезга клавиш
    }
}

// void CodeEditor::applySelectionsFromLsp(const QList<QTextEdit::ExtraSelection> &selections)
// {
//     // Отладочный лог контроля шлюза данных
//     qDebug() << "=== [LSP ДИАГНОСТИКА] МЕТОД ВЫЗВАН! Прилетело маркеров:" << selections.size();

//     // 1. Запоминаем прилетевшие от pylsp маркеры в памяти класса
//     m_currentLspSelections = selections;

//     if (lineNumberArea) {
//         lineNumberArea->update();
//     }

//     // =========================================================================
//     // ШАГ 2: ПЕРЕДАЧА ДАННЫХ В ПЛАВАЮЩИЙ ВИДЖЕТ И КЭШ КАРТОЧЕК
//     // =========================================================================
//     if (this->m_errorOverlay != nullptr) {
//         std::vector<DiagnosticIssue> overlayIssues;

//         // Очищаем кэш глобальных ошибок студии для карточек ToolTip
//         Neuro_programm::globalLspErrors.clear();

//         for (const auto& selection : std::as_const(m_currentLspSelections)) {
//             DiagnosticIssue issue;
//             issue.line = selection.cursor.blockNumber();

//             int blockStartPos = selection.cursor.block().position();
//             issue.column = qMax(0, selection.cursor.selectionStart() - blockStartPos);
//             issue.message = selection.format.toolTip();
//             issue.isError = (selection.format.underlineColor() == Qt::red);

//             overlayIssues.push_back(issue);

//             // Заполняем структуру LspErrorData для внутренней логики
//             CodeEditor::LspErrorData globalData;
//             globalData.line = issue.line;
//             globalData.startChar = issue.column;
//             globalData.endChar = qMax(0, selection.cursor.selectionEnd() - blockStartPos);
//             globalData.isError = issue.isError;

//             CodeEditor::currentLspErrors.append(globalData);
//         }

//         // Передаем данные в пульт управления в углу
//         this->m_errorOverlay->updateData(overlayIssues);

//         // Принудительно вызываем позиционирование оверлея
//         QResizeEvent fakeEvent(this->size(), this->size());
//         this->resizeEvent(&fakeEvent);
//     }

//     // =========================================================================
//     // ШАГ 3: ОБНОВЛЕНИЕ СТАТУС-БАРА ГЛАВНОГО ОКНА
//     // =========================================================================
//     if (Neuro_programm::self)
//     {
//         int errCount = 0;
//         int warnCount = 0;
//         for (const auto& sel : m_currentLspSelections) {
//             if (sel.format.underlineColor() == Qt::red) errCount++;
//             else warnCount++;
//         }

//         // Вывод первой критической ошибки на нижнюю панель Студии
//         if (!m_currentLspSelections.isEmpty() && Neuro_programm::self->statusBar()) {
//             QString firstErrorMessage = m_currentLspSelections[0].format.toolTip();
//             int errorLine = m_currentLspSelections[0].cursor.blockNumber() + 1;
//             Neuro_programm::self->statusBar()->showMessage(
//                 QString(" Ошибка на строке %1: %2").arg(errorLine).arg(firstErrorMessage),
//                 5000
//                 );
//         }

//         // Синхронизируем счетчики с кнопкой в статус-баре
//         QMetaObject::invokeMethod(Neuro_programm::self, "updateStatusBarErrors",
//                                   Qt::QueuedConnection,
//                                   Q_ARG(int, errCount),
//                                   Q_ARG(int, warnCount));

//         QMetaObject::invokeMethod(Neuro_programm::self, "refreshProblemsTableView",
//                                   Qt::QueuedConnection);
//     }

//     // ГЛАВНЫЙ СБОРЩИК ГРАФИКИ: вызываем монолитный рендер всех слоев одновременно
//     this->updateExtraSelections();
// }

void CodeEditor::applySelectionsFromLsp(const QList<QTextEdit::ExtraSelection> &selections)
{
    // 1. Сохраняем новые маркеры
    m_currentLspSelections = selections;
    m_lspDiagnosticSelections = selections;

    if (lineNumberArea) {
        lineNumberArea->update();
    }

    // =========================================================================
    // ИЗОЛЯЦИЯ СТАТИЧЕСКИХ КЭШЕЙ В EMBEDDED-РЕЖИМЕ.
    // CodeEditor::currentLspErrors / lastLspDiagnostics / globalLspErrors — это
    // глобальные переменные «последнего файла». Ячейки блокнота вызываются по
    // одной на каждое обновление, и если бы они писали туда, кэш перезаписывался
    // бы на каждую ячейку, а .py-вкладки читали бы диагностику чужой ячейки
    // (и наоборот, открытие .py после блокнота оставляло «залипшую» ошибку).
    // В embedded-режиме глобальные кэши НЕ трогаем — только собственные поля
    // этого редактора (m_currentLspSelections / лист всплывающих карточек).
    // Поведение обычного файла (embedded == false) — без изменений.
    // =========================================================================
    const bool skipGlobalCache = m_embeddedMode;

    // 2. Очищаем списки перед заполнением
    if (!skipGlobalCache) {
        Neuro_programm::globalLspErrors.clear();
        CodeEditor::currentLspErrors.clear();
        CodeEditor::lastLspDiagnostics.clear();
        CodeEditor::lastLspDiagnosticsFilePath = this->currentFilePath;
    }

    // ОБЪЯВЛЯЕМ ВЕКТОР ПЕРЕД ЦИКЛОМ:
    std::vector<DiagnosticIssue> overlayIssues;

    for (const auto& selection : std::as_const(m_currentLspSelections)) {
        if (selection.cursor.isNull()) continue;

        QTextBlock blk = selection.cursor.block();
        int blockStartPos = blk.position();

        DiagnosticIssue issue;
        issue.line = blk.blockNumber();
        issue.column = qMax(0, selection.cursor.selectionStart() - blockStartPos);
        issue.message = selection.format.toolTip();
        issue.isError = (selection.format.underlineColor() == Qt::red);
        issue.severity = issue.isError ? 1 : 2;
        issue.endLine = selection.cursor.block().blockNumber();
        issue.endColumn = qMax(issue.column,
                               selection.cursor.selectionEnd()
                                   - document()->findBlock(selection.cursor.selectionEnd()).position());
        issue.code = selection.format.property(QTextFormat::UserProperty).toString();

        overlayIssues.push_back(issue);

        // Для всплывающих карточек ToolTip в Neuro_programm
        if (!skipGlobalCache) {
            Neuro_programm::LspErrorData neuroData;
            neuroData.line = issue.line;
            neuroData.startChar = issue.column;
            neuroData.endChar = qMax(0, selection.cursor.selectionEnd() - blockStartPos);
            neuroData.isError = issue.isError;
            neuroData.message = issue.message;
            Neuro_programm::globalLspErrors.append(neuroData);

            // Кэш для ИИ-чата: человекочитаемая строка на диагностику.
            if (!issue.message.trimmed().isEmpty()) {
                CodeEditor::lastLspDiagnostics << QStringLiteral("%1, строка %2: %3")
                    .arg(issue.isError ? QStringLiteral("ошибка") : QStringLiteral("предупреждение"))
                    .arg(issue.line + 1)
                    .arg(issue.message.trimmed());
            }

            // Для внутреннего списка CodeEditor
            CodeEditor::LspErrorData editorData;
            editorData.line = issue.line;
            editorData.startChar = issue.column;
            editorData.endChar = qMax(0, selection.cursor.selectionEnd() - blockStartPos);
            editorData.isError = issue.isError;
            CodeEditor::currentLspErrors.append(editorData);
        }
    }

    // 3. Отдаем сформированный вектор в ErrorOverlayWidget
    if (this->m_errorOverlay != nullptr) {
        this->m_errorOverlay->updateData(overlayIssues);
        this->updateOverlayPosition();
    }

    // 4. Обновление статус-бара главного окна
    //    В embedded-режиме (ячейка блокнота) НЕ трогаем глобальный статусбар и
    //    таблицу проблем: их владелец — текущая .py-вкладка. Иначе диагностика
    //    одной ячейки вытеснила бы ошибки открытого файла.
    if (Neuro_programm::self && !skipGlobalCache) {
        int errCount = 0;
        int warnCount = 0;
        for (const auto& sel : m_currentLspSelections) {
            if (sel.format.underlineColor() == Qt::red) errCount++;
            else warnCount++;
        }

        if (!m_currentLspSelections.isEmpty() && Neuro_programm::self->statusBar()) {
            QString firstErrorMessage = m_currentLspSelections[0].format.toolTip();
            int errorLine = m_currentLspSelections[0].cursor.blockNumber() + 1;
            Neuro_programm::self->statusBar()->showMessage(
                QString(" Ошибка на строке %1: %2").arg(errorLine).arg(firstErrorMessage),
                5000
                );
        }

        QMetaObject::invokeMethod(Neuro_programm::self, "updateStatusBarErrors",
                                  Qt::QueuedConnection,
                                  Q_ARG(int, errCount),
                                  Q_ARG(int, warnCount));
        QMetaObject::invokeMethod(Neuro_programm::self, "refreshProblemsTableView",
                                  Qt::QueuedConnection);
    }

    // 5. Монолитная отрисовка подчеркиваний на холсте
    this->updateExtraSelections();
}

void CodeEditor::sendLspDidOpen()
{
    // Защита от пустых путей и nullptr синглтона главного окна
    if (this->currentFilePath.isEmpty()) return;
    if (!Neuro_programm::self) return;

    this->lspDocumentVersion = 1; // Начальная версия сессии для открываемого файла всегда 1

    QJsonObject params;
    QJsonObject textDocument;

// 1. ЖЕСТКАЯ НОРМАЛИЗАЦИЯ ПУТИ ДЛЯ LINUX (Защита от Windows разделителей \ в URI)
#include <QDir> // Убедитесь, что этот инклуд есть вверху файла codeeditor.cpp
#include <QPushButton>
#include <QStyleFactory>
    QString cleanPath = QDir::fromNativeSeparators(this->currentFilePath);
    textDocument["uri"] = QUrl::fromLocalFile(cleanPath).toString();

    textDocument["languageId"] = "python";
    textDocument["version"] = this->lspDocumentVersion;

    // 2. СИНТАКСИЧЕСКИЙ ФИКС СТРОК (Заменяем внутренний мусор Qt на стандартные переносы \n)
    QString pureText = this->toPlainText();
    pureText.replace(QString::fromUtf8("\xE2\x80\xA9"), "\n");

    // Передаем текст в QJsonObject НАПРЯМУЮ, без ручной склейки или кастомного экранирования.
    // QJsonDocument сам упакует её в валидный JSON-RPC формат.
    textDocument["text"] = pureText;

    params["textDocument"] = textDocument;

    // Отправляем чистый сформированный JSON-пакетdidOpen в сервер
    Neuro_programm::self->sendLspRequest("textDocument/didOpen", params);

    qDebug() << ">>> [LSP] Вызов didOpen выполнен успешно для файла:" << cleanPath;
}


void CodeEditor::showQuickFixMenu(const QList<QuickFixAction>& fixes)
{
    QList<QuickFixAction> finalFixes = fixes;

    QTextCursor cursor = this->textCursor();
    int currentLine = cursor.blockNumber();

    // =========================================================================
    // Генератор авто-исправлений общий с карточкой проблемы:
    // buildQuickFixesForLine() учитывает текст строки и сообщение линтера.
    // =========================================================================
    QString detectedMessage;
    for (const auto& error : std::as_const(Neuro_programm::globalLspErrors)) {
        if (error.line == currentLine) {
            detectedMessage = error.message;
            break;
        }
    }

    const QList<QuickFixAction> generated = buildQuickFixesForLine(currentLine, detectedMessage);
    for (const auto &fix : generated) {
        finalFixes.prepend(fix);
    }

    // =========================================================================
    // ОРИГИНАЛЬНЫЙ КОД ПОСТРОЕНИЯ QMENU И ЗАМЕНЫ ТЕКСТА (ОСТАЕТСЯ БЕЗ ИЗМЕНЕНИЙ)
    // =========================================================================
    if (finalFixes.isEmpty()) {
        if (Neuro_programm::self && Neuro_programm::self->statusBar()) {
            Neuro_programm::self->statusBar()->showMessage("Jedi: Доступных авто-исправлений нет", 3000);
        }
        return;
    }

    QMenu* menu = new QMenu(this);
    menu->setStyleSheet(
        "QMenu { background-color: #2a2a2a; color: #ffffff; border: 1px solid #555555; padding: 5px; font-size: 13px; }"
        "QMenu::item { padding: 6px 25px 6px 20px; border-radius: 3px; }"
        "QMenu::item:selected { background-color: #ff2a2a; color: #ffffff; }"
        );

    for (const auto& fix : finalFixes) {
        QString displayTitle = fix.title;
        if (!displayTitle.startsWith("💡")) {
            displayTitle = "⚙️ " + displayTitle; // Тяжелый рефакторинг от Rope помечаем шестеренкой
        }
        QAction* action = menu->addAction(displayTitle);
        QVariant data;
        data.setValue(fix);
        action->setData(data);
    }

    QPoint globalCursorPos = this->mapToGlobal(this->cursorRect().bottomLeft());
    QAction* selectedAction = menu->exec(globalCursorPos);

    if (selectedAction) {
        applyQuickFix(selectedAction->data().value<QuickFixAction>());
    }
    menu->deleteLater();
}

// Закрывает окно LSP-подсказки этого редактора, если оно ещё живо.
// Окно создаётся с WA_DeleteOnClose, поэтому достаточно close(): удаление
// произойдёт отложенно (deleteLater) по сигналу closed. Повторный deleteLater
// здесь НЕ нужен и опасен (двойное удаление).
void CodeEditor::closeHoverWindow()
{
    if (m_hoverWindow.isNull()) return;
    QWidget *w = m_hoverWindow.data();
    m_hoverWindow = nullptr;          // снимаем ссылку до close(): сигналы могут прийти сразу
    if (w->isVisible()) w->close();
    else                w->deleteLater();
}

// =============================================================================
// КАРТОЧКА-ПОДСКАЗКА: сборка содержимого под элемент, над которым стоит мышь.
//
// Логика детерминированная и привязана к элементу, а НЕ к тому, что вернёт
// сервер «вообще»:
//   1. Над диагностикой (волнистое подчёркивание) — карточка с кодом ошибки
//      (E/W + номер) и её текстом. Только текущий файл.
//   2. Слово — локальный AST по тексту файла: def / class / import / вызов
//      функции → сигнатура + докстринг. Это гарантирует совпадение содержимого
//      с курсором.
//   3. Параллельно отправляем textDocument/hover в pylsp и ЛИШЬ ДОПОЛНЯЕМ
//      локальную карточку — причём только если ответом пришло тоже самое имя.
// =============================================================================
void CodeEditor::requestLocalHover()
{
    if (!m_hoverTimer) return;
    if (m_hoverLine < 0 || m_hoverPath.isEmpty()) return;

    // --- 1. ДИАГНОСТИКА под курсором -----------------------------------------
    if (m_hoverErrored) {
        // 1a. Свои селекции редактора (работает и в ячейке блокнота, где
        //     глобальный кэш сознательно не пишется), 1b. затем глобальный кэш.
        QList<LspDiagnostics::HoverHit> hits =
            LspDiagnostics::issuesAtPosition(m_currentLspSelections, m_hoverLine, m_hoverChar);
        if (!hits.isEmpty()) {
            const LspDiagnostics::HoverHit &top = hits.first();
            const QColor col = LspDiagnostics::waveColor(top.severity);
            const QString badgeBg = col.lighter(190).name();
            const QString badgeColor = col.darker(125).name();
            const QString badgeText = top.isStyle
                                          ? tr("Стиль")
                                          : LspDiagnostics::severityLabel(top.severity);
            QString codeTag;
            if (!top.code.isEmpty()) {
                codeTag = QStringLiteral(
                              "&nbsp;&nbsp;<span style='color:#57609A;font-family:monospace;"
                              "font-size:11px;'>%1</span>")
                              .arg(top.code.toHtmlEscaped());
            }
            QString extra;
            if (hits.size() > 1)
                extra = QStringLiteral(
                            "<div style='color:#6E7781;font-size:10px;margin-top:4px;'>"
                            "+ ещё %1 на этой строке</div>")
                            .arg(hits.size() - 1);

            const QString html = QString(
                "<div style='font-family:sans-serif;font-size:12px;'>"
                "<div style='margin-bottom:4px;'>"
                "<span style='background-color:%1;color:%2;font-size:10px;font-weight:bold;"
                "padding:1px 6px;border-radius:9px;'>%3</span>%4"
                "</div>"
                "<div style='color:#24292F;line-height:135%;margin-top:3px;'>%5</div>"
                "<div style='color:#6E7781;font-size:10px;margin-top:4px;'>Стр. %6</div>"
                "%7"
                "</div>")
                .arg(badgeBg, badgeColor, badgeText.toHtmlEscaped(), codeTag,
                     top.message.toHtmlEscaped(), QString::number(top.line + 1), extra);

            showHoverCard(html);
            return;
        }
    }

    if (m_hoverErrored && Neuro_programm::self) {
        const QList<Neuro_programm::LspErrorData> errors =
            Neuro_programm::getCachedErrorsForFile(m_hoverPath);
        for (const auto &err : errors) {
            const int endCh = qMax(err.endChar, err.startChar + 1);
            if (err.line != m_hoverLine || m_hoverChar > endCh || m_hoverChar + m_hoverWord.size() < err.startChar)
                continue;

            const bool isErr = err.isError;
            const QString badgeBg    = isErr ? "#FFEBE9" : "#FFF8C5";
            const QString badgeColor = isErr ? "#CF222E" : "#9A6700";
            const QString badgeText  = isErr ? "E" : "W";
            const QString codeTag = err.code.isEmpty() ? QString() :
                QString("&nbsp;&nbsp;<span style='color:#57609A;font-family:monospace;font-size:11px;'>[%1]</span>")
                    .arg(err.code.toHtmlEscaped());

            const QString html = QString(
                "<div style='font-family:sans-serif;font-size:12px;'>"
                "<div style='margin-bottom:4px;'>"
                "<span style='background-color:%1;color:%2;font-size:10px;font-weight:bold;"
                "padding:1px 5px;border-radius:3px;'>%3</span>%4"
                "</div>"
                "<div style='color:#24292F;line-height:135%;margin-top:3px;'>%5</div>"
                "<div style='color:#6E7781;font-size:10px;margin-top:4px;'>Строка %6</div>"
                "</div>")
                .arg(badgeBg, badgeColor, badgeText, codeTag,
                     err.message.toHtmlEscaped(), QString::number(err.line + 1));

            showHoverCard(html);
            return;
        }
        // Ошибка «испарилась» (файл поправили) — дальше обычный путь.
    }

    // --- 2. FETCH DOCUMENTATION: подробное описание из jedi (как в PyCharm) ---
    // Скрипт scripts/fetch_docs.py вызывается в venv и отдаёт JSON с
    // сигнатурой, докстрингом, секциями параметров и источником. Это точнее,
    // чем LSP-hover: pylsp при len(definitions)==1 отдаёт «первое попавшееся»
    // определение (hover.py), из-за чего карточка показывала чужой символ.
    m_hoverSignature.clear();
    m_hoverDocstring.clear();
    fetchHoverDocumentation();
}

bool CodeEditor::event(QEvent *event)
{
    // =========================================================================
    // ЗАКРЫТИЕ ХОВЕРА ПРИ УХОДЕ КУРСОРА С РЕДАКТОРА
    // =========================================================================
    if (event->type() == QEvent::Leave)
    {
        // Ушли из редактора — карточка закрывается сама, без «наведения на неё».
        if (m_hoverWindow.isNull() || !m_hoverWindow->frameGeometry().contains(QCursor::pos())) {
            cancelHover();
        }
        // Прячем карточку проблемы (если курсор не над ней)
        if (m_diagnosticCard && m_diagnosticCard->isVisible()
            && !m_diagnosticCard->frameGeometry().contains(QCursor::pos())) {
            closeDiagnosticCard();
        }
    }
    else if (event->type() == QEvent::Hide || event->type() == QEvent::WindowDeactivate)
    {
        cancelHover();
    }

    // QEvent::ToolTip больше не используется: триггером подсказки служит
    // движение мыши + выдержка (см. scheduleHoverForPosition). Раньше Qt сам
    // присылал это событие в произвольный момент, и карточка открывалась
    // «рандомно» — не над тем элементом, что под курсором.
    if (event->type() == QEvent::ToolTip)
    {
        event->accept();
        return true;
    }

    return QPlainTextEdit::event(event);
}

// =============================================================================
// КАРТОЧКА-ПОДСКАЗКА: определение элемента под курсором и запуск таймера.
// =============================================================================
void CodeEditor::scheduleHoverForPosition(const QPoint &viewportPos)
{
    if (!m_hoverTimer || !viewport()) return;

    // Пока открыт поп-ап автодополнения, подсказки не мешают.
    if (m_popupWindow && m_popupWindow->isVisible()) { cancelHover(); return; }

    // Если карточка открыта и мышь уже над ней — пусть живёт.
    if (!m_hoverWindow.isNull() && m_hoverWindow->isVisible()
        && m_hoverWindow->frameGeometry().contains(QCursor::pos())) {
        m_hoverCloseTimer->stop();
        return;
    }

    QTextCursor cur = cursorForPosition(viewportPos);
    if (cur.isNull() || !cur.block().isValid()) { cancelHover(); return; }

    const int line = cur.blockNumber();
    const int ch = cur.positionInBlock();

    // --- 1. Диагностика под курсором (приоритет: ошибка/предупреждение) -----
    const QString edPath = this->currentFilePath.isEmpty() ? this->objectName() : this->currentFilePath;
    bool overDiag = false;
    if (Neuro_programm::self && !edPath.isEmpty()) {
        const QList<Neuro_programm::LspErrorData> errors = Neuro_programm::getCachedErrorsForFile(edPath);
        for (const auto &err : errors) {
            const int endCh = qMax(err.endChar, err.startChar + 1);
            if (err.line == line && ch >= err.startChar && ch <= endCh) { overDiag = true; break; }
        }
    }

    // --- 2. Ключ «элемента»: слово под курсором (для дедупликации) ----------
    QTextCursor wordCur = cur;
    wordCur.select(QTextCursor::WordUnderCursor);
    const QString word = wordCur.selectedText().trimmed();
    int anchorLine = wordCur.blockNumber();
    int anchorChar = wordCur.selectionStart() - wordCur.block().position();
    if (anchorChar < 0) anchorChar = ch;

    // Слово должно быть осмысленным; иначе карточка не нужна вообще.
    static const QRegularExpression identRx(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    const bool validWord = identRx.match(word).hasMatch() && word.size() >= 2;

    if (!validWord && !overDiag) { cancelHover(); return; }

    // Мышь всё ещё над тем же элементом — таймер не перезапускаем и карточку
    // не закрываем (иначе она мигала бы при микродвижениях внутри слова).
    if (m_hoverTimer->isActive() && m_hoverLine == anchorLine && m_hoverChar == anchorChar
        && m_hoverWord == word && m_hoverErrored == overDiag) {
        return;
    }

    // Элемент сменился: старую карточку гасим, новый таймер запускаем.
    if (m_hoverTimer->isActive()) m_hoverTimer->stop();
    if (!m_hoverWindow.isNull() && m_hoverWindow->isVisible()) closeHoverWindow();
    m_hoverCloseTimer->stop();

    m_hoverLine = anchorLine;
    m_hoverChar = anchorChar;
    m_hoverWord = word;
    m_hoverErrored = overDiag;
    m_hoverPath = edPath;
    m_hoverAnchor = cur;

    // Если карточка уже открыта именно для этого элемента — продлеваем её
    // (не мигаем), иначе запускаем выдержку.
    if (m_hoverWindow.isNull() || !m_hoverWindow->isVisible()) m_hoverTimer->start();
}

// Срабатывание выдержки: элемент подтверждён, формируем карточку.
void CodeEditor::triggerHoverQuery()
{
    if (m_hoverWindow && m_hoverWindow->isVisible()) return; // уже открыта

    // Запрос «опережаем»: сначала локальная часть (диагностика/AST), затем
    // асинхронный hover из pylsp (он уточняет сигнатуру/докстринг).
    requestLocalHover();
}

// Полная отмена: останавливаем таймеры и закрываем карточку.
void CodeEditor::cancelHover()
{
    if (m_hoverTimer && m_hoverTimer->isActive()) m_hoverTimer->stop();
    if (m_hoverCloseTimer && m_hoverCloseTimer->isActive()) m_hoverCloseTimer->stop();
    if (!m_hoverWindow.isNull()) closeHoverWindow();
    m_hoverLine = m_hoverChar = -1;
    m_hoverWord.clear();
    m_hoverErrored = false;
}

void CodeEditor::registerCompletionWidgets(QWidget* popup, QListWidget* list)
{
    // Принудительно сохраняем живые указатели из GUI-потока внутрь класса вкладки!
    this->m_popupWindow = popup;
    this->m_listWidget = list;

    // Сразу фиксируем стартовую позицию текстового курсора для фильтрации букв
    this->m_startPosition = this->textCursor().position();
}

// =========================================================================
// ВСПУМОГАТЕЛЬНЫЙ МЕТОД: Поиск индекса парной скобки с учетом вложенности
// =========================================================================
int CodeEditor::findMatchingBracket(int pos, QChar openBracket, QChar closeBracket, bool directionRight)
{
    QTextDocument *doc = this->document();
    int totalChars = doc->characterCount();
    int matchCount = 1; // Текущий уровень вложенности

    int step = directionRight ? 1 : -1;
    int currentPos = directionRight ? pos : pos - 2;

    while (currentPos >= 0 && currentPos < totalChars - 1)
    {
        QChar ch = doc->characterAt(currentPos);

        if (ch == openBracket) {
            directionRight ? matchCount++ : matchCount--;
        } else if (ch == closeBracket) {
            directionRight ? matchCount-- : matchCount++;
        }

        // Если счетчик вложенности обнулился — пара успешно найдена!
        if (matchCount == 0) {
            return directionRight ? currentPos : currentPos + 1;
        }

        currentPos += step;
    }
    return -1; // Пара не найдена (сломанный синтаксис)
}

// void CodeEditor::matchBrackets()
// {
//     // Буфер для хранения графических выделений скобок
//     QList<QTextEdit::ExtraSelection> bracketSelections;

//     // Важно: мы не должны затирать маркеры ошибок синтаксиса от Jedi!
//     // Поэтому мы берем текущие выделения, отфильтровываем старые скобки и сохраняем ошибки.
//     QList<QTextEdit::ExtraSelection> currentSelections = this->extraSelections();
//     for (const auto& selection : std::as_const(currentSelections)) {
//         // Ошибки синтаксиса у нас имеют WaveUnderline или фоновую заливку,
//         // а у скобок формат будет строго точечный (Background/Outline).
//         if (selection.format.underlineStyle() == QTextCharFormat::WaveUnderline ||
//             selection.format.background().color() == QColor(255, 42, 42, 35))
//         {
//             bracketSelections.append(selection); // Сохраняем ошибки Jedi
//         }
//     }

//     QTextCursor cursor = this->textCursor();
//     int currentPos = cursor.position();
//     QTextDocument *doc = this->document();

//     // Проверяем символы слева и справа от текстовой каретки
//     QChar charRight = (currentPos < doc->characterCount() - 1) ? doc->characterAt(currentPos) : QChar();
//     QChar charLeft = (currentPos > 0) ? doc->characterAt(currentPos - 1) : QChar();

//     int startBracketPos = -1;
//     int endBracketPos = -1;
//     QChar openChar, closeChar;
//     bool directionRight = true;

//     // Шаг 1: Определяем, стоит ли курсор рядом со скобкой
//     if (charRight == '(' || charRight == '[' || charRight == '{') {
//         startBracketPos = currentPos + 1;
//         openChar = charRight;
//         closeChar = (charRight == '(') ? ')' : (charRight == '[') ? ']' : '}';
//         directionRight = true;
//     } else if (charLeft == ')' || charLeft == ']' || charLeft == '}') {
//         startBracketPos = currentPos;
//         closeChar = charLeft;
//         openChar = (charLeft == ')') ? '(' : (charLeft == ']') ? '[' : '{';
//         directionRight = false;
//     } else if (charLeft == '(' || charLeft == '[' || charLeft == '{') {
//         startBracketPos = currentPos;
//         openChar = charLeft;
//         closeChar = (charLeft == '(') ? ')' : (charLeft == '[') ? ']' : '}';
//         directionRight = true;
//     } else if (charRight == ')' || charRight == ']' || charRight == '}') {
//         startBracketPos = currentPos + 1;
//         closeChar = charRight;
//         openChar = (charRight == ')') ? '(' : (charRight == ']') ? '[' : '{';
//         directionRight = false;
//     }

//     // Шаг 2: Если курсор наткнулся на скобку, запускаем сканер поиска пары
//     if (startBracketPos != -1)
//     {
//         endBracketPos = findMatchingBracket(startBracketPos, openChar, closeChar, directionRight);

//         if (endBracketPos != -1)
//         {
//             // Настраиваем красивый, контрастный стиль подсветки скобок (KDE Breeze Light стандарт)
//             QTextEdit::ExtraSelection s1, s2;

//             // Цвет подсветки: мягкий светло-зеленый фон с темно-зелеными буквами
//             QColor bracketBg = QColor::fromRgb(255, 249, 196);
//             QColor bracketBorder = QColor::fromRgb(251, 192, 45);

//             s1.format.setBackground(bracketBg);
//             s1.format.setProperty(QTextFormat::OutlinePen, QPen(bracketBorder, 1));
//             s1.cursor = this->textCursor();
//             s1.cursor.setPosition(startBracketPos - 1);
//             s1.cursor.setPosition(startBracketPos, QTextCursor::KeepAnchor);

//             s2.format.setBackground(bracketBg);
//             s2.format.setProperty(QTextFormat::OutlinePen, QPen(bracketBorder, 1));
//             s2.cursor = this->textCursor();
//             s2.cursor.setPosition(endBracketPos - 1);
//             s2.cursor.setPosition(endBracketPos, QTextCursor::KeepAnchor);

//             bracketSelections.append(s1);
//             bracketSelections.append(s2);
//         }
//     }

//     // Принудительно отдаем обновленный массив selection графическому движку Qt
//     // мы забираем уже существующую полосу строки и ошибки, и просто дописываем скобки в конец!
//     //QList<QTextEdit::ExtraSelection> currentSelections = this->extraSelections();
//     for (const auto& s : bracketSelections) {
//         currentSelections.append(s);
//     }

//     // Принудительно отдаем обновленный массив графическому движку Qt
//     this->setExtraSelections(currentSelections);
// }

void CodeEditor::showEditorContextMenu(const QPoint &pos)
{
    QMenu contextMenu(this);
    contextMenu.setStyleSheet(
        "QMenu { background-color: #252526; color: #CCCCCC; border: 1px solid #3C3C3C; padding: 4px; }"
        "QMenu::item { padding: 4px 24px 4px 28px; }"
        "QMenu::item:selected { background-color: #094771; color: #FFFFFF; }"
        "QMenu::separator { height: 1px; background-color: #3C3C3C; margin: 4px 0px; }"
        );

    // Получаем доступ к базовым проверкам текста
    QTextCursor cursor = textCursor();
    bool hasSelection = cursor.hasSelection();

    // =========================================================================
    // БЛОК 1: ТИПОВЫЕ ОПЕРАЦИИ С PYTHON (Связка с venv Студии)
    // =========================================================================
    QAction *actRunFile = new QAction("▶ Запустить текущий файл в venv", &contextMenu);
    QAction *actCheckSyntax = new QAction("🔍 Проверить синтаксис (Flake8/Pylint)", &contextMenu);

    // Выделяем запуск жирным шрифтом как главное действие
    actRunFile->setFont(QFont(actRunFile->font().family(), -1, QFont::Bold));
    actRunFile->setShortcut(QKeySequence(Qt::Key_F5));

    contextMenu.addAction(actRunFile);
    contextMenu.addAction(actCheckSyntax);
    contextMenu.addSeparator();

    // =========================================================================
    // БЛОК 2: КОММЕНТИРОВАНИЕ КОДА И АВТООТСТУП (Рефакторинг текста)
    // =========================================================================
    QAction *actToggleComment = new QAction("# Закомментировать / Раскомментировать", &contextMenu);
    QAction *actAutoIndent = new QAction("📐 Исправить автоотступы (Форматировать код)", &contextMenu);

    actToggleComment->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Slash)); // Традиционный Ctrl + /
    actAutoIndent->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_I));

    contextMenu.addAction(actToggleComment);
    contextMenu.addAction(actAutoIndent);
    contextMenu.addSeparator();

    // =========================================================================
    // БЛОК 3: ТИПОВОЕ СОДЕРЖИМОЕ МЕНЮ «ПРАВКА» (Стандартные буферы)
    // =========================================================================
    QAction *actUndo = new QAction("Отменить", &contextMenu);
    QAction *actRedo = new QAction("Повторить", &contextMenu);
    actUndo->setShortcut(QKeySequence::Undo);
    actRedo->setShortcut(QKeySequence::Redo);

    // Блокируем отмену/повтор, если история правок чиста
    actUndo->setEnabled(document()->isUndoAvailable());
    actRedo->setEnabled(document()->isRedoAvailable());

    contextMenu.addAction(actUndo);
    contextMenu.addAction(actRedo);
    contextMenu.addSeparator();

    QAction *actCut = new QAction("Cut (Вырезать)", &contextMenu);
    QAction *actCopy = new QAction("Copy (Копировать)", &contextMenu);
    QAction *actPaste = new QAction("Paste (Вставить)", &contextMenu);

    actCut->setShortcut(QKeySequence::Cut);
    actCopy->setShortcut(QKeySequence::Copy);
    actPaste->setShortcut(QKeySequence::Paste);

    // Блокируем вырезание/копирование, если текст не выделен курсором
    actCut->setEnabled(hasSelection);
    actCopy->setEnabled(hasSelection);
    actPaste->setEnabled(canPaste()); // Проверка Qt, есть ли текст в буфере обмена ОС

    contextMenu.addAction(actCut);
    contextMenu.addAction(actCopy);
    contextMenu.addAction(actPaste);

    contextMenu.addSeparator();
    QAction *actSelectAll = new QAction("Выделить всё", &contextMenu);
    actSelectAll->setShortcut(QKeySequence::SelectAll);
    contextMenu.addAction(actSelectAll);
    contextMenu.addSeparator();

    //блок4

    // Добавляем наш пункт форматирования
    QAction *formatAction = new QAction("Выполнить автоотступ (PEP8)", this);
    formatAction->setIcon(QIcon(":/Data/system_icons/format-text.svg"));

    // Активируем пункт только в том случае, если пользователь выделил кусок кода
    formatAction->setEnabled(this->textCursor().hasSelection());
    contextMenu.addAction(formatAction);

    // =========================================================================
    // ПРИВЯЗКА ЛОГИКИ К СИГНАЛАМ (Лямбда-коннекты)
    // =========================================================================
    connect(actRunFile, &QAction::triggered, this, &CodeEditor::onRunCurrentFileRequested);
    connect(actCheckSyntax, &QAction::triggered, this, &CodeEditor::onCheckSyntaxRequested);
    connect(actToggleComment, &QAction::triggered, this, &CodeEditor::onToggleCommentRequested);
    connect(actAutoIndent, &QAction::triggered, this, &CodeEditor::onAutoIndentRequested);
    connect(formatAction, &QAction::triggered, this, &CodeEditor::formatSelectedPythonCode);


    // Прямая адресация на встроенные слоты QPlainTextEdit для блока Правка
    connect(actUndo, &QAction::triggered, this, &CodeEditor::undo);
    connect(actRedo, &QAction::triggered, this, &CodeEditor::redo);
    connect(actCut, &QAction::triggered, this, &CodeEditor::cut);
    connect(actCopy, &QAction::triggered, this, &CodeEditor::copy);
    connect(actPaste, &QAction::triggered, this, &CodeEditor::paste);
    connect(actSelectAll, &QAction::triggered, this, &CodeEditor::selectAll);

    // Выводим меню на экран
    contextMenu.exec(mapToGlobal(pos));
}

// БЛОК 2: Умное комментирование выделенных строк (Ctrl + /)
void CodeEditor::onToggleCommentRequested()
{
    QTextCursor cursor = textCursor();
    if (!cursor.hasSelection()) {
        // Если ничего не выделено — комментируем текущую одиночную строку, где стоит курсор
        cursor.select(QTextCursor::LineUnderCursor);
    }

    int start = cursor.selectionStart();
    int end = cursor.selectionEnd();

    // Перемещаем курсор к началу выделения
    QTextCursor editCursor(document());
    editCursor.setPosition(start);
    editCursor.movePosition(QTextCursor::StartOfLine);

    // Открываем транзакцию отмены (чтобы Ctrl+Z отменял коммит сразу всей группы строк)
    editCursor.beginEditBlock();

    while (editCursor.position() < end) {
        editCursor.movePosition(QTextCursor::StartOfLine);
        QString lineText = editCursor.block().text();

        if (lineText.trimmed().startsWith("#")) {
            // Если строка уже закомментирована — снимаем комментарий
            int commentIdx = lineText.indexOf("#");
            editCursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, commentIdx);
            editCursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 1);
            editCursor.removeSelectedText();
        } else {
            // Если комментария нет — вставляем символ решетки в начало строки
            editCursor.insertText("#");
        }

        // Переходим на следующую строчку
        if (!editCursor.movePosition(QTextCursor::NextBlock)) break;
    }

    editCursor.endEditBlock();
    setTextCursor(cursor); // Возвращаем выделение пользователя обратно
}

// БЛОК 2: Форматирование автоотступов (Замена табуляций на 4 пробела по PEP8)
void CodeEditor::onAutoIndentRequested()
{
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();

    // Полное форматирование документа по стандарту Python PEP8
    QString currentText = toPlainText();
    currentText.replace("\t", "    "); // Заменяем жесткие табы на мягкие 4 пробела
    setPlainText(currentText);

    cursor.endEditBlock();
}

// БЛОК 1: Быстрый вызов Python-кода из редактора
void CodeEditor::onRunCurrentFileRequested()
{
    // Запрашиваем у главного окна через механизм инклюдов или сигналов
    // В данном случае, так как у вас есть переменная пути к открытому файлу:
    if (!this->currentFilePath.isEmpty()) {
        // Излучаем или вызываем метод запуска процесса, разработанный ранее
        // Предполагаем, что у вас настроен вызов глобальной функции Neuro_programm через родителя:
        // mainWin->onExecuteScriptRequested(this->currentFilePath);
    }
}

void CodeEditor::onCheckSyntaxRequested()
{
    // Здесь будет вызываться скрытый QProcess для "flake8 <currentFilePath>"
    // с выводом синтаксических предупреждений прямо на вашу панель panelOther
}

QWidget* CodeEditor::createEditorWithMinimap(QWidget *parent, CodeEditor* &outEditor, MinimapArea* &outMinimap)
{
    // 1. Создаем редактор кода на переданном родителе вкладки
    outEditor = new CodeEditor(parent);

    // 2. Сажаем миникарту ВНУТРЬ редактора кода (Это вернет ее на экран!)
    outMinimap = new MinimapArea(outEditor, outEditor);

    // Записываем карту во внутреннее приватное поле редактора
    outEditor->minimapArea = outMinimap;

    // Вертикальный скроллбар НЕ скрываем: миникарта ставится рядом с ним слева,
    // а в режиме сплита миникарта просто прячется (CodeEditor::setMinimapEnabled).
    outEditor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);

    // Флаг и геометрия миникарты устанавливаются СРАЗУ при создании,
    // а не после первого resize/переключения сплита (иначе при первом открытии
    // файла миникарта не отображалась).
    outEditor->m_minimapEnabled = true;
    outMinimap->setGeometry(QRect(outEditor->contentsRect().right() - MINIMAP_WIDTH,
                                  outEditor->contentsRect().top(),
                                  MINIMAP_WIDTH,
                                  outEditor->contentsRect().height()));

    // Принудительно включаем отображение элементов
    outMinimap->show();
    outEditor->show();

    // 3. Настраиваем фильтр событий, чтобы редактор отдавал движения мыши карте
    outMinimap->installEventFilter(outEditor);

    // Связываем скроллбары напрямую для перемещения каретки
    QObject::connect(outEditor->verticalScrollBar(), &QScrollBar::valueChanged, outMinimap, [outMinimap]() {
        outMinimap->update();
    });
    QObject::connect(outEditor, &QPlainTextEdit::updateRequest, outMinimap, [outMinimap](const QRect &r, int dy) {
        Q_UNUSED(r); Q_UNUSED(dy);
        outMinimap->update();
    });

    return outEditor; // Возвращаем сам редактор, он займет всю рабочую область
}

bool CodeEditor::eventFilter(QObject *obj, QEvent *event)
{
    // =========================================================================
    // ЧАСТЬ 1: ИНТЕРАКТИВНЫЙ ВЫБОР ФУНКЦИИ ИЗ СПИСКА КЛИКОМ МЫШИ
    // =========================================================================
    if (m_listWidget && obj == m_listWidget)
    {
        // Ловим физическое нажатие левой кнопки мыши по элементу списка
        if (event->type() == QEvent::MouseButtonPress)
        {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton)
            {
                // 1. Находим элемент списка, по которому пришелся клик
                QListWidgetItem *clickedItem = m_listWidget->itemAt(mouseEvent->pos());
                if (clickedItem)
                {
                    m_listWidget->setCurrentItem(clickedItem);
                    QString itemText = clickedItem->text();

                    // Очищаем HTML-теги, возвращая чистое имя метода (например, "print")
                    if (itemText.contains("<font") || itemText.contains("<span")) {
                        static const QRegularExpression htmlRegex("<[^>]*>");
                        itemText.remove(htmlRegex);
                    }

                    // 2. Алгоритм удаления префикса и вставки слова под корень
                    QTextCursor tc = this->textCursor();
                    QString lineText = tc.block().text().left(tc.columnNumber());
                    int lastDot = lineText.lastIndexOf('.');
                    int charsToErase = 0;

                    if (lastDot != -1) {
                        charsToErase = lineText.length() - (lastDot + 1);
                    } else {
                        static const QRegularExpression wordRegex("[a-zA-Z0-9_]+$");
                        QRegularExpressionMatch match = wordRegex.match(lineText);
                        if (match.hasMatch()) charsToErase = match.captured(0).length();
                    }

                    tc.beginEditBlock();
                    if (charsToErase > 0) {
                        tc.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, charsToErase);
                        tc.removeSelectedText();
                    }
                    tc.insertText(itemText); // Штампуем выбранный метод в код
                    tc.endEditBlock();
                    this->setTextCursor(tc);
                }

                // Закрываем поп-ап и возвращаем клавиатуру редактору
                if (m_popupWindow) m_popupWindow->hide();
                this->setFocus();
                return true; // Поглощаем событие клика
            }
        }
    }
    // =========================================================================
    // ЧАСТЬ 1.5: КАРТОЧКА-ПОДСКАЗКА ПРИ НАВЕДЕНИИ (viewport редактора)
    // =========================================================================
    if (obj == this->viewport())
    {
        switch (event->type())
        {
        case QEvent::MouseMove: {
            QMouseEvent *me = static_cast<QMouseEvent*>(event);
            // Двигаемся с зажатой кнопкой (выделение текста) — подсказки не нужны.
            if (!(me->buttons() & Qt::LeftButton)) {
                scheduleHoverForPosition(me->position().toPoint());
            } else {
                cancelHover();
            }
            break;
        }
        case QEvent::Leave:
            // Курсор покинул текст: если он не на самой карточке — гасим всё.
            if (m_hoverTimer && m_hoverTimer->isActive()) m_hoverTimer->stop();
            if (m_hoverWindow.isNull() || !m_hoverWindow->frameGeometry().contains(QCursor::pos())) {
                cancelHover();
            }
            break;
        case QEvent::Wheel:
            // Прокрутка колесом: элемент под курсором меняется — карточку убираем.
            cancelHover();
            break;
        default:
            break;
        }
    }

    // =========================================================================
    // ЧАСТЬ 2: ПРОКРУТКА КОЛЕСИКОМ И ЛОГИКА ИНТЕРАКТИВНОЙ МИНИКАРТЫ
    // =========================================================================
    if (m_listWidget && obj == m_listWidget)
    {
        // Перехватываем скролл колесика мыши над окном подсказок
        if (event->type() == QEvent::Wheel)
        {
            QWheelEvent *wheelEvent = static_cast<QWheelEvent*>(event);
            int numDegrees = wheelEvent->angleDelta().y() / 8;
            int numSteps = numDegrees / 15;

            // Сдвигаем синее выделение строки вверх или вниз
            int currentRow = m_listWidget->currentRow();
            int nextRow = currentRow - numSteps;

            if (nextRow >= 0 && nextRow < m_listWidget->count()) {
                m_listWidget->setCurrentRow(nextRow);
                if (m_listWidget->item(nextRow)) m_listWidget->setCurrentItem(m_listWidget->item(nextRow));
            }
            return true; // Блокируем стандартный скрытый скроллбар Qt
        }
    }

    // ЛОГИКА МИНИКАРТЫ: Обработка движений мыши и прорисовка лупы (Ваш родной код)
    if (minimapArea != nullptr && obj == minimapArea)
    {
        if (event->type() == QEvent::MouseMove)
        {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
            this->handleMouseMoveFromEditor(mouseEvent->pos());
            if (mouseEvent->buttons() & Qt::LeftButton) {
                double clickPercent = static_cast<double>(mouseEvent->pos().y()) / minimapArea->height();
                int maxScroll = this->verticalScrollBar()->maximum();
                this->verticalScrollBar()->setValue(static_cast<int>(clickPercent * maxScroll));
            }
            return true;
        }
        else if (event->type() == QEvent::Leave)
        {
            this->handleMouseLeaveFromEditor();
            return true;
        }
    }
    // =========================================================================
    // ЧАСТЬ 3: БЕЗОПАСНАЯ ЛОГИКА ЧАТА И КАНOНИЧНЫЙ ВЫХОД ИЗ ФИЛЬТРА
    // =========================================================================
    if (obj != nullptr && obj->objectName() == "inputChatText")
    {
        if (event->type() == QEvent::KeyPress)
        {
            QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
            // Отправка сообщения по комбинации Ctrl + Enter (Ваш родной код)
            if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) &&
                (keyEvent->modifiers() & Qt::ControlModifier))
            {
                QMetaObject::invokeMethod(this->window(), "sendChatMessageToAI", Qt::QueuedConnection);
                return true;
            }
        }
    }

    // Для всех базовых событий редактора возвращаем стандартное поведение Qt
    return QPlainTextEdit::eventFilter(obj, event);
}


// =========================================================================
// ФИКС ЛИНКОВЩИКА: ДОБАВЛЯЕМ ФИЗИЧЕСКИЕ МЕТОДЫ УПРАВЛЕНИЯ ЛУПОЙ В CODEEDITOR
// =========================================================================

void CodeEditor::handleMouseMoveFromEditor(const QPoint &pos)
{
    // Записываем параметры в динамические свойства редактора, чтобы их прочитал paintEvent
    this->setProperty("minimapMousePos", pos);
    this->setProperty("showMinimapLens", true);

    // Принудительно вызываем мгновенный paintEvent РЕДАКТОРА для отрисовки большой лупы
    this->update();
}

void CodeEditor::handleMouseLeaveFromEditor()
{
    // Тушим лупу на экране
    this->setProperty("showMinimapLens", false);
    this->update();
}

void CodeEditor::setChangesAsSaved()
{
    // Пробегаемся по абсолютно всем строкам документа сверху вниз
    QTextBlock block = document()->begin();
    while (block.isValid())
    {
        FolderBlockData *data = static_cast<FolderBlockData*>(block.userData());

        // Если строка была изменена (была красной) — переводим её в состояние Saved (зеленая)
        if (data && data->changeState == FolderBlockData::Modified) {
            data->changeState = FolderBlockData::Saved;
        }

        block = block.next();
    }

    // Обновляем панель номеров строк, перекрашивая маркеры в зеленый
    if (lineNumberArea) {
        lineNumberArea->update();
    }
}

void CodeEditor::mousePressEvent(QMouseEvent *e)
{
    // МГНОВЕННЫЙ ФИКС: Если поп-ап горит на экране — прячем его при любом клике по тексту
    if (m_popupWindow && m_popupWindow->isVisible()) {
        m_popupWindow->hide();
    }

    bool isZPressed = this->property("isKeyZPressed").toBool();

    if (isZPressed) {
        QTextCursor clickedCursor = cursorForPosition(e->pos());
        if (!clickedCursor.isNull()) {
            int clickedPos = clickedCursor.position();
            int mainPos = textCursor().position();

            // ЗАЩИТА 1: Если кликнули туда же, где стоит главный системный курсор,
            // игнорируем добавление, чтобы не создавать дубликат каретки!
            if (clickedPos == mainPos) {
                e->accept();
                return;
            }

            // ЗАЩИТА 2: Проверяем, нет ли уже виртуального курсора на этой позиции
            bool isDuplicate = false;
            for (const QTextCursor &vCursor : std::as_const(m_virtualCursors)) {
                if (vCursor.position() == clickedPos) {
                    isDuplicate = true;
                    break;
                }
            }

            // Добавляем курсор только если он уникальный
            if (!isDuplicate) {
                m_virtualCursors.append(clickedCursor);
                updateVirtualCursorHighlights();
            }

            e->accept();
            return;
        }
    } else {
        // Обычный клик без зажатой Z полностью сбрасывает режим мультикурсоров
        if (!m_virtualCursors.isEmpty()) {
            m_virtualCursors.clear();
            updateVirtualCursorHighlights();
        }
    }

    // Передаем управление базовому классу только для обычных кликов
    QPlainTextEdit::mousePressEvent(e);
}

void CodeEditor::updateVirtualCursorHighlights()
{
    // Вызываем обновление экстра-выделений
    this->highlightCurrentLine();
}

void CodeEditor::keyReleaseEvent(QKeyEvent *e)
{
    // Сбрасываем флаг, когда Z отпущена
    if (e->key() == Qt::Key_Z) {
        this->setProperty("isKeyZPressed", false);
    }
    QPlainTextEdit::keyReleaseEvent(e);
}

// =============================================================================
// АРХИТЕКТУРНЫЙ МОСТ: ПЕРЕГРУЗКА МЕТОДА ДЛЯ ПРОБИВА ОШИБКИ NO SUCH METHOD
// =============================================================================
void CodeEditor::showLspCompletionsInGui(const QStringList &completions)
{
    // Быстро конвертируем плоский список строк в формат QJsonArray,
    // чтобы не ломать старые вызовы в кодовой базе проекта!
    QJsonArray temporaryArray;
    for (const QString &text : completions) {
        QJsonObject fakeObj;
        fakeObj["label"] = text;
        fakeObj["insertText"] = text;
        temporaryArray.append(fakeObj);
    }

    // Перенаправляем данные в наш основной рабочий метод
    this->showLspCompletionsInGui(temporaryArray);
}
// =============================================================================


void CodeEditor::showLspCompletionsInGui(const QJsonArray &completionsArray)
{
    if (completionsArray.isEmpty() || !m_listWidget) return;

    // 1. ВКЛЮЧАЕМ БЛОКИРОВКУ ОБНОВЛЕНИЙ И ОЧИЩАЕМ СТАРЫЙ КЭШ
    m_listWidget->setUpdatesEnabled(false);
    m_listWidget->clear();

    // Замеряем актуальный префикс прямо сейчас на экране
    QTextCursor cursor = this->textCursor();
    QString leftOfCursor = cursor.block().text().left(cursor.columnNumber());
    int lastDot = leftOfCursor.lastIndexOf('.');
    QString currentPrefix = "";

    if (lastDot != -1) {
        currentPrefix = leftOfCursor.mid(lastDot + 1).toLower().trimmed();
    } else {
        static const QRegularExpression lastWordRegex("[a-zA-Z0-9_]+$");
        QRegularExpressionMatch match = lastWordRegex.match(leftOfCursor);
        if (match.hasMatch()) currentPrefix = match.captured(0).toLower().trimmed();
    }

    int addedCount = 0;

    // =========================================================================
    // ПАРСИНГ И НАПОРЛНЕНИЕ СТРОК С ЖЕСТКИМ КЭШИРОВАНИЕМ METADATA В USERROLE
    // =========================================================================
    for (int i = 0; i < completionsArray.size(); ++i) {
        QJsonObject itemObj = completionsArray[i].toObject();

        // Извлекаем имя метода (label)
        QString label = itemObj.value("label").toString();
        if (label.isEmpty()) label = itemObj.value("insertText").toString();
        if (label.isEmpty()) continue;

        // Фильтруем подсказки по префиксу букв
        QString cleanCompareText = label;
        static const QRegularExpression htmlTagRegex("<[^>]*>");
        cleanCompareText.remove(htmlTagRegex);
        if (!currentPrefix.isEmpty() && !cleanCompareText.startsWith(currentPrefix, Qt::CaseInsensitive)) {
            continue;
        }

        // Формируем красивый HTML для QHtmlDelegate
        QString finalHtml;
        if (!currentPrefix.isEmpty() && cleanCompareText.startsWith(currentPrefix, Qt::CaseInsensitive)) {
            QString typedPart = cleanCompareText.left(currentPrefix.length());
            QString restPart = cleanCompareText.mid(currentPrefix.length());
            finalHtml = QString("<font color='#4cc3ff'><b>%1</b></font><font color='#eff0f1'>%2</font>")
                            .arg(typedPart, restPart);
        } else {
            finalHtml = QString("<font color='#eff0f1'>%1</font>").arg(label);
        }

        // Создаем физический элемент списка в ОЗУ
        QListWidgetItem *listItem = new QListWidgetItem(finalHtml, m_listWidget);

        // =====================================================================
        // МЕГА-ФИКС ДЛЯ КНОПКИ МЕНЮ: НАМЕРТВО СВЯЗЫВАЕМ СЫРОЙ JSON С ЯЧЕЙКОЙ!
        // Теперь метод completionItem/resolve вытащит из этой строки всё, что нужно!
        // =====================================================================
        listItem->setData(Qt::UserRole, itemObj);
        // =====================================================================

        addedCount++;
    }

    m_listWidget->setUpdatesEnabled(true);
    m_listWidget->doItemsLayout();

    if (addedCount == 0) {
        if (m_popupWindow) m_popupWindow->hide();
        return;
    }

    // =========================================================================
    // ЖЕЛЕЗНЫЙ ФИКС: РАСЧЕТ ИДЕАЛЬНОЙ ШИРИНЫ ОКНА (УСТРАНЕНИЕ ОШИБКИ 2837)
    // =========================================================================
    int maxWidth = 250; // Базовый минимальный порог ширины окна
    if (m_listWidget) {
        QFontMetrics fm(this->font()); // Замеряем метрики текущего шрифта редактора
        for (int i = 0; i < m_listWidget->count(); ++i) {
            QListWidgetItem *item = m_listWidget->item(i);
            if (item && !item->isHidden()) {
                QString cleanText = item->text();
                // Очищаем от HTML-тегов перед замером попиксельной длины
                static const QRegularExpression htmlTagRegex("<[^>]*>");
                cleanText.remove(htmlTagRegex);

                // Добавляем запас под отступы ячейки (+45 пикселей)
                int itemWidth = fm.horizontalAdvance(cleanText) + 45;
                if (itemWidth > maxWidth) maxWidth = itemWidth;
            }
        }
    }
    // Ограничиваем максимальный размер в 450px, чтобы окно не раздувалось на весь монитор
    maxWidth = qMin(450, maxWidth);

    // =========================================================================
    // УМНЫЙ ЛОКАЛЬНЫЙ РАСЧЕТ КООРДИНАТ С ЗАЩИТОЙ ОТ ВЫЛЕТА ЗА ЭКРАН (FLIP-UX)
    // =========================================================================
    // =========================================================================
    // СТРАНИЦА 12: УМНОЕ ПОЗИЦИОНИРОВАНИЕ И РАСЧЕТ ВЫСОТЫ ПОП-АПА
    // =========================================================================
    if (m_popupWindow) {
        // Шаг 1: Вычисляем локальные координаты текстового курсора.
        // Левый резерв вьюпорта = lineNumberAreaWidth() + kTextLeftGutter,
        // поэтому координату курсора переводим в систему координат редактора
        // именно этим смещением (иначе поп-ап уедет левее курсора).
        QRect cursorRectInViewport = this->cursorRect();
        int targetX = cursorRectInViewport.left() + this->lineNumberAreaWidth()
                      + kTextLeftGutter + 5;
        int targetY = cursorRectInViewport.bottom() + 3;

        // Шаг 2: Расчет попиксельной высоты Fusion-строк
        int singleRowHeight = this->fontMetrics().height() + 8; // Свободные 28px под хвостики букв
        int visibleItems = qMin(7, addedCount);
        int listHeight = visibleItems * singleRowHeight;
        int popupHeight = listHeight + 18; // Высота списка + 18px нижнего бара

        // Алгоритм переворота: Если снизу окно режется экраном — выкидываем его НАВЕРХ курсора!
        int availableViewportHeight = this->viewport()->height();
        if (targetY + popupHeight > availableViewportHeight) {
            targetY = cursorRectInViewport.top() - popupHeight - 3;
            if (targetY < 0) targetY = qMax(0, availableViewportHeight - popupHeight - 5);
        }

        // Перемещаем дочернее окно по локальной сетке редактора
        m_popupWindow->move(targetX, targetY);

        if (m_listWidget) {
            m_listWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            m_listWidget->setMinimumHeight(listHeight);
            m_listWidget->setMaximumHeight(listHeight);
            m_listWidget->update();
        }

        m_popupWindow->setMinimumHeight(popupHeight);
        m_popupWindow->setMaximumHeight(popupHeight);
        m_popupWindow->resize(maxWidth, popupHeight);

        // СБРОС МАСКИ: setMask() полностью удален, так как дочернее окно идеально скругляется через QSS!
        m_popupWindow->setStyleSheet(
            "QWidget#complPopupWindow { background-color: #232629 !important; border: 1px solid #3a3d41 !important; border-radius: 8px !important; }"
            "QListWidget#complListWidget { background-color: #232629 !important; border: none !important; border-top-left-radius: 7px !important; border-top-right-radius: 7px !important; }"
            "QWidget#popupBottomBar { background-color: #1e2022 !important; border-top: 1px solid #3a3d41 !important; border-bottom-left-radius: 7px !important; border-bottom-right-radius: 7px !important; }"
            "QWidget#popupBottomBar QLabel { color: #b9bbbe !important; font-family: 'JetBrains Mono' !important; font-size: 9px !important; border: none !important; background: transparent !important; }"
            );

        if (m_listWidget && m_listWidget->viewport()) {
            m_listWidget->viewport()->setStyleSheet(
                "background-color: #232629 !important; border-top-left-radius: 7px !important; border-top-right-radius: 7px !important;"
                );
        }

        m_popupWindow->show();
        m_popupWindow->raise();

        this->setFocus();
        m_listWidget->setCurrentRow(0);
    }
}


void CodeEditor::formatSelectedPythonCode()
{
    QTextCursor cursor = this->textCursor();

    // Если ничего не выделено — форматировать нечего
    if (!cursor.hasSelection()) return;

    // Запоминаем границы выделения
    int startPos = cursor.selectionStart();
    int endPos = cursor.selectionEnd();

    // Переводим операцию в единый транзакционный блок памяти (для Ctrl+Z)
    cursor.beginEditBlock();

    // Определяем базовый отступ (смотрим, сколько пробелов было у первой выделенной строки)
    cursor.setPosition(startPos);
    cursor.movePosition(QTextCursor::StartOfBlock);
    QString firstLine = cursor.block().text();
    int currentIndent = 0;
    for (const QChar &ch : std::as_const(firstLine)) {
        if (ch == ' ') currentIndent++;
        else if (ch == '\t') currentIndent += 4;
        else break;
    }

    // Встаем на начало первой строки выделения
    cursor.setPosition(startPos);
    cursor.movePosition(QTextCursor::StartOfBlock);

    // Проходим циклом по всем строкам, попавшим в выделение
    while (cursor.position() <= endPos && !cursor.atEnd())
    {
        QString lineText = cursor.block().text();
        QString trimmedText = lineText.trimmed();

        // Пропускаем пустые строки, чтобы не забивать их пробелами
        if (!trimmedText.isEmpty())
        {
            // Специфика Python: если строка закрывает блок (например, else:, elif:, except:, finally:),
            // мы принудительно уменьшаем текущий отступ этой строки назад на 4 пробела
            if (trimmedText.startsWith("else:") || trimmedText.startsWith("elif ") ||
                trimmedText.startsWith("except ") || trimmedText.startsWith("finally:"))
            {
                currentIndent = qMax(0, currentIndent - 4);
            }

            // УДАЛЯЕМ старые неправильные пробелы и табы в начале текущей строки
            cursor.movePosition(QTextCursor::StartOfBlock);
            // Захватываем анкором всё расстояние до первого печатного символа
            cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor, lineText.indexOf(trimmedText));
            cursor.removeSelectedText(); // Стираем мусорные пробелы

            // ВСТАВЛЯЕМ идеально ровный новый отступ по пробелам
            cursor.insertText(QString(currentIndent, ' ')); // ТЕПЕРЬ ТУТ ИСПОЛЬЗУЕТСЯ insertText()!

            // Если текущая строка оканчивается на двоеточие ':', значит следующий шаг цикла
            // (следующая строка) должна пойти с шагом вложенности +4 пробела
            if (trimmedText.endsWith(':')) {
                currentIndent += 4;
            }
        }

        // Сдвигаем курсор на следующую текстовую строчку (блок)
        if (!cursor.movePosition(QTextCursor::NextBlock)) {
            break; // Если дошли до самого конца документа — выходим
        }
    }

    // Закрываем блок редактирования
    cursor.endEditBlock();

    // Возвращаем фокус ввода в редактор, чтобы продолжить писать код
    this->setFocus();
}

// =========================================================================
// ДИНАМИЧЕСКИЙ МЕТОД КЛИКА ПО ПОЛОСЕ ЦИФР (БЕЗ ИЗМЕНЕНИЯ CODEEDITOR.H)
// =========================================================================
void CodeEditor::handleGutterClick(const QPoint &pos)
{
    // 1. Берем первый видимый текстовый блок на экране
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();

    int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + static_cast<int>(blockBoundingRect(block).height());

    // Извлекаем список брейкпоинтов из динамических свойств Qt6 на лету
    QVariant listVar = this->property("activeBreakpoints");
    QList<int> currentBps = listVar.isValid() ? listVar.value<QList<int>>() : QList<int>();

    while (block.isValid() && top <= rect().bottom()) {
        if (block.isVisible() && pos.y() >= top && pos.y() <= bottom) {

            int lineNumber = blockNumber + 1; // Человеческий номер строки (с 1)

            // Embedded-режим: клик попал в зону иконки гуттера? Тогда это
            // «▶ запустить» / «✖ повторить тест», а НЕ установка брейкпоинта.
            if (m_embeddedMode && !m_gutterMarks.isEmpty()
                && m_gutterMarks.value(lineNumber, GutterMark::None) != GutterMark::None) {
                // Зона иконки — правый край жёлоба (зона фолдинга по ширине).
                if (pos.x() >= lineNumberAreaWidth() - kFoldZoneWidth) {
                    handleGutterIconClick(lineNumber);
                    break;
                }
            }

            // Инвертируем состояние точки останова в динамическом массиве
            if (currentBps.contains(lineNumber)) {
                currentBps.removeOne(lineNumber); // Убираем брейкпоинт
                qInfo() << "[GUTTER_DEBUG] Точка останова удалена со строки:" << lineNumber;
            } else {
                currentBps.append(lineNumber);  // Добавляем брейкпоинт
                qInfo() << "[GUTTER_DEBUG] Точка останова выставлена на строку:" << lineNumber;
            }

            // Сохраняем обновленный список обратно в память виджета
            this->setProperty("activeBreakpoints", QVariant::fromValue(currentBps));

            // Принудительно заставляем полосу номеров строк обновиться на экране
            if (this->lineNumberArea) {
                this->lineNumberArea->update();
            }
            break;
        }

        block = block.next();
        top = bottom;
        bottom = top + static_cast<int>(blockBoundingRect(block).height());
        blockNumber++;
    }
}

QList<int> CodeEditor::getActiveBreakpoints() const
{
    // Извлекаем и возвращаем чистый массив чисел напрямую из памяти Qt6
    QVariant listVar = this->property("activeBreakpoints");
    return listVar.isValid() ? listVar.value<QList<int>>() : QList<int>();
}

void CodeEditor::updateInlineValues(const QMap<int, QString> &values)
{
    m_inlineValues = values;
    this->viewport()->update(); // Принудительно вызываем перерисовку экрана
}

void CodeEditor::clearInlineValues()
{
    m_inlineValues.clear();
    this->viewport()->update();
}

void CodeEditor::processSubmittedPrompt(const QString &promptText)
{
    if (promptText.isEmpty()) return;

    if (Neuro_programm::self) {
        qInfo() << ">>> [AI COPILOT] Промпт отправлен в контроллер ИИ...";
        // Тот же единственный путь, что и у Ctrl+J (см. Neuro_programm::onPromptSubmitted).
        QMetaObject::invokeMethod(Neuro_programm::self, "onPromptSubmitted",
                                  Qt::QueuedConnection,
                                  Q_ARG(QString, promptText)
                                  );
    }
}

void CodeEditor::wheelEvent(QWheelEvent *e)
{
    // Решение «куда уходит колесо» — в wheeldispatch.h (чистая функция,
    // покрыта тестом). Здесь только применение к виджету.
    QScrollBar *vbar = verticalScrollBar();
    const bool scrollable = vbar && vbar->maximum() > vbar->minimum();

    WheelDispatch::Context ctx;
    ctx.embedded   = m_embeddedMode;
    ctx.focused    = hasFocus();
    ctx.ctrl       = e->modifiers().testFlag(Qt::ControlModifier);
    ctx.shift      = e->modifiers().testFlag(Qt::ShiftModifier);
    ctx.scrollable = scrollable;
    ctx.atTop      = vbar && vbar->value() <= vbar->minimum();
    ctx.atBottom   = vbar && vbar->value() >= vbar->maximum();
    ctx.deltaY     = e->angleDelta().y();

    switch (WheelDispatch::decide(ctx)) {
    case WheelDispatch::Action::ZoomIn:
        zoomInText(1);
        e->accept();
        return;

    case WheelDispatch::Action::ZoomOut:
        zoomOutText(1);
        e->accept();
        return;

    case WheelDispatch::Action::ScrollParent:
        // Ячейка не прокручивается сама — листаем документ.
        e->ignore();
        return;

    case WheelDispatch::Action::ScrollSelf: {
        const int px = WheelDispatch::scrollPixelsFor(ctx.deltaY, fontMetrics().height());
        if (px != 0) {
            vbar->setValue(vbar->value() - px);
            e->accept();
            return;
        }
        // Дельта мельче пикселя (тачпад) — обычная прокрутка текста.
        QPlainTextEdit::wheelEvent(e);
        return;
    }

    case WheelDispatch::Action::PassThrough:
        break;
    }

    // Обычная прокрутка (.py-вкладка и мелкие дельты).
    QPlainTextEdit::wheelEvent(e);
}

// ---------------------------------------------------------------------------
// Embedded-режим
// ---------------------------------------------------------------------------
void CodeEditor::setEmbeddedMode(bool enabled)
{
    if (m_embeddedMode != enabled) {
        m_embeddedMode = enabled;

        if (enabled) {
            // Миникарта в ячейке не нужна и только отнимает место.
            setMinimapEnabled(false);
            // Вертикальная полоса ВСЕГДА: высота карточки ограничена (порог
            // m_embeddedMaxHeight), и полоса честно показывает, что внутри есть
            // ещё код. Раньше она пряталась, и длинные ячейки выглядели
            // «обрубленными» без всякой индикации.
            setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
            setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            // Горизонтальная полоса не должна перекрывать последнюю строку.
            setLineWrapMode(QPlainTextEdit::NoWrap);
            // Жёлоб считаем по-новому (3 цифры вместо 4).
            updateLineNumberAreaWidth(0);
        } else {
            setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            setLineWrapMode(QPlainTextEdit::WidgetWidth);
            setMinimumHeight(0);
            setMaximumHeight(QWIDGETSIZE_MAX);
            updateLineNumberAreaWidth(0);
        }
    }

    // Высоту пересчитываем ВСЕГДА, даже если режим не менялся.
    //
    // Раньше здесь стоял ранний return при уже включённом режиме. В блокноте
    // режим включается в конструкторе редактора, а текст приходит позже
    // (CellWidget::initFromData → setSourceSilently → updateEmbeddedHeight) —
    // и у КАРТОЧЕК, ПЕРЕСОЗДАННЫХ при смене типа ячейки, этого вызова не
    // происходило: все они оставались высотой ~30 px (одна строка). Живой
    // замер при смене типа: heights = 30,30,30,30,30,30,30,30,30,30 вместо
    // 235,452,452,… — из-за этого прокрутка некуда было ставить, и документ
    // прыгал в начало.
    if (enabled)
        updateEmbeddedHeight();
}

void CodeEditor::setJsonViewMode(bool on)
{
    if (m_jsonViewMode == on)
        return;
    m_jsonViewMode = on;

    // Перенос строк в Json-виде выключаем всегда: длинная строка уходит
    // вправо под горизонтальную прокрутку, а не ломается с левого края
    // (именно это создавало впечатление «текста без отступов»).
    this->setWordWrapMode(on ? QTextOption::NoWrap
                             : QTextOption::WrapAtWordBoundaryOrAnywhere);

    // Точки не включаем: Json-вид должен выглядеть как файл в Kate.
    // Показ пробелов — отдельный флаг, см. setShowSpacesAndTabs.
    applyShowSpacesTabs();
    this->viewport()->update();
}

void CodeEditor::setShowSpacesAndTabs(bool on)
{
    if (m_showSpacesTabs == on)
        return;
    m_showSpacesTabs = on;
    applyShowSpacesTabs();
    this->viewport()->update();
}

// Пробелы рисуются только когда включён Json-вид И пользователь попросил
// показать пробелы: иначе на .py-вкладках ничего не меняется.
void CodeEditor::applyShowSpacesTabs()
{
    QTextOption option = this->document()->defaultTextOption();
    option.setFlags(m_jsonViewMode && m_showSpacesTabs
                        ? QTextOption::Flags(QTextOption::ShowTabsAndSpaces)
                        : QTextOption::Flags());
    this->document()->setDefaultTextOption(option);
}

void CodeEditor::setLanguage(Language lang)
{
    if (m_language == lang)
        return;
    m_language = lang;

    // Два независимых хайлайтера, активен ровно один. Переключение
    // «отцепить от документа» — штатный способ Qt выключить подсветку:
    // QSyntaxHighlighter со сменой документа сам снимает свои форматы.
    const bool wantPython = (lang == Language::Python);
    const bool wantJson = (lang == Language::Json);

    if (wantPython && m_highlighter && m_highlighter->document() != document()) {
        m_highlighter->setDocument(document());
        m_highlighter->rehighlight();
    }
    if (!wantPython && m_highlighter && m_highlighter->document())
        m_highlighter->setDocument(nullptr);

    if (wantJson && m_jsonHighlighter) {
        m_jsonHighlighter->setDocument(document());
        m_jsonHighlighter->loadThemeSettings();   // цвета — из текущей темы
    } else if (!wantJson && m_jsonHighlighter && m_jsonHighlighter->document()) {
        m_jsonHighlighter->setDocument(nullptr);
    }
}

// Повторная раскраска синтаксиса после того, как документ уже разложен.
//
// Проблема, которую это лечит (жалоба «одиночный .py открылся без подсветки,
// перезапуск IDE помогает»): QSyntaxHighlighter считает формат блока ТОЛЬКО
// когда он кому-то понадобился, и хранит результат внутри блока. Документ,
// загруженный в ещё не разложенную вкладку, не запрашивается — результата
// нет. Дальше форматы так и не появляются, хотя код, свёртка и LSP работают.
// rehighlight() пересчитывает все блоки принудительно и недорог для файла
// в несколько тысяч строк.
void CodeEditor::refreshHighlighting()
{
    QTextDocument *doc = document();
    if (!doc)
        return;

    switch (m_language) {
    case Language::Python: {
        // Хайлайтер ищем и в поле, и среди детей документа: поле могло
        // разойтись с документом, если по какой-то ветке setLanguage()
        // отцеплял его (setDocument(nullptr)) и обратно не прицепил.
        PythonHighlighter *hl = m_highlighter;
        if (!hl || hl->document() != doc)
            hl = doc->findChild<PythonHighlighter*>();
        if (!hl)
            return;
        if (hl->document() != doc)
            hl->setDocument(doc);      // сам подхватит документ и пересчитает
        m_highlighter = hl;
        hl->rehighlight();
        break;
    }
    case Language::Json: {
        JsonSyntaxHighlighter *jl = m_jsonHighlighter;
        if (!jl || jl->document() != doc)
            jl = doc->findChild<JsonSyntaxHighlighter*>();
        if (!jl)
            return;
        if (jl->document() != doc)
            jl->setDocument(doc);
        m_jsonHighlighter = jl;
        jl->rehighlight();
        break;
    }
    case Language::Plain:
        break;
    }
}

int CodeEditor::updateEmbeddedHeight()
{
    if (!m_embeddedMode)
        return height();

    // Высота считается по БЛОКАМ (см. embeddedheight.h: document()->size()
    // до первой раскладки отдаёт строки, а не пиксели).
    const int lineH = fontMetrics().height();
    const int chrome = frameWidth() * 2 + 4;   // рамка + документные отступы
    const int contentPx = EmbeddedHeight::documentHeightPx(document(), lineH);

    const EmbeddedHeight::Result r =
        EmbeddedHeight::compute(contentPx, lineH, m_embeddedMaxHeight, chrome);

    // Вертикальная полоса — ВСЕГДА: в карточке видно максимум порог строк,
    // и полоса честно показывает, что внутри есть ещё код. Скрытая полоса
    // делала длинные ячейки «обрубленными» без индикации.
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);

    int target = r.height + verticalScrollBar()->sizeHint().width();
    if (target != height()) {
        setFixedHeight(target);
        updateGeometry();
    }
    return target;
}

// ---------------------------------------------------------------------------
// Гуттер-иконки (embedded-режим)
// ---------------------------------------------------------------------------
void CodeEditor::setGutterMarks(const QMap<int, GutterMark> &marks1Based)
{
    if (m_gutterMarks == marks1Based)
        return;
    m_gutterMarks = marks1Based;
    if (lineNumberArea)
        lineNumberArea->update();
}

void CodeEditor::clearGutterMarks()
{
    setGutterMarks(QMap<int, GutterMark>());
}

bool CodeEditor::handleGutterIconClick(int line1Based)
{
    const GutterMark mark = gutterMarkAt(line1Based);
    // Stale кликабелен так же, как провал: «перепроверить это».
    if (mark != GutterMark::Runnable && mark != GutterMark::TestFailed
        && mark != GutterMark::Stale)
        return false;
    emit gutterRunRequested(m_cellId, line1Based);
    return true;
}

void CodeEditor::zoomInText(int step)
{
    if (m_currentFontSize >= MAX_FONT_SIZE) return;

    m_currentFontSize = qMin(MAX_FONT_SIZE, m_currentFontSize + step);

    QFont f = this->font();
    f.setPixelSize(m_currentFontSize);
    this->setFont(f);

    if (this->document()) {
        this->document()->setDefaultFont(f);
        // Принудительно инвалидируем разметку всех блоков под новый размер шрифта
        this->document()->markContentsDirty(0, this->document()->characterCount());
    }

    // Синхронизируем физическую ширину табуляции (4 пробела) с новым шрифтом
    QFontMetrics fm(f);
    this->setTabStopDistance(fm.horizontalAdvance(QLatin1Char(' ')) * 4);

    updateLineNumberAreaWidth(0);
    this->viewport()->update();
    if (lineNumberArea) lineNumberArea->update();
}

void CodeEditor::zoomOutText(int step)
{
    if (m_currentFontSize <= MIN_FONT_SIZE) return;

    m_currentFontSize = qMax(MIN_FONT_SIZE, m_currentFontSize - step);

    QFont f = this->font();
    f.setPixelSize(m_currentFontSize);
    this->setFont(f);

    if (this->document()) {
        this->document()->setDefaultFont(f);
        // Принудительно инвалидируем разметку всех блоков под новый размер шрифта
        this->document()->markContentsDirty(0, this->document()->characterCount());
    }

    // Синхронизируем физическую ширину табуляции (4 пробела) с новым шрифтом
    QFontMetrics fm(f);
    this->setTabStopDistance(fm.horizontalAdvance(QLatin1Char(' ')) * 4);

    updateLineNumberAreaWidth(0);
    this->viewport()->update();
    if (lineNumberArea) lineNumberArea->update();
}

void CodeEditor::resetTextZoom()
{
    m_currentFontSize = DEFAULT_FONT_SIZE;

    QFont f = this->font();
    f.setPixelSize(m_currentFontSize);
    this->setFont(f);

    if (this->document()) {
        this->document()->setDefaultFont(f);
        // Принудительно инвалидируем разметку всех блоков под новый размер шрифта
        this->document()->markContentsDirty(0, this->document()->characterCount());
    }

    // Синхронизируем физическую ширину табуляции (4 пробела) с дефолтным шрифтом
    QFontMetrics fm(f);
    this->setTabStopDistance(fm.horizontalAdvance(QLatin1Char(' ')) * 4);

    updateLineNumberAreaWidth(0);
    this->viewport()->update();
    if (lineNumberArea) lineNumberArea->update();
}

// void CodeEditor::setLspDiagnostics(const QList<QTextEdit::ExtraSelection> &diags)
// {
//     m_lspDiagnosticSelections = diags;
//     // Сразу же наносим ошибки на экран и форсируем перерисовку!
//     updateExtraSelections();
// }

// void CodeEditor::updateExtraSelections()
// {
//     if (isReadOnly()) return;

//     QList<QTextEdit::ExtraSelection> extraSelections;

//     // -------------------------------------------------------------
//     // СЛОЙ 1: Ошибки и предупреждения от LSP (Красные волнистые линии)
//     // -------------------------------------------------------------
//     extraSelections.append(m_lspDiagnosticSelections);

//     // -------------------------------------------------------------
//     // СЛОЙ 2: Подсветка парных скобок (matchBrackets)
//     // -------------------------------------------------------------
//     // Здесь ваша логика поиска скобок (добавляем результат в extraSelections)
//     // matchBracketsSelections(extraSelections);

//     // -------------------------------------------------------------
//     // СЛОЙ 3: Подсветка текущей строки (highlightCurrentLine)
//     // -------------------------------------------------------------
//     QTextEdit::ExtraSelection currentLineSelection;
//     currentLineSelection.format.setBackground(QColor(40, 44, 52, 100)); // или ваш цвет подсветки строки
//     currentLineSelection.format.setProperty(QTextFormat::FullWidthSelection, true);
//     currentLineSelection.cursor = textCursor();
//     currentLineSelection.cursor.clearSelection();
//     extraSelections.append(currentLineSelection);

//     // Применяем объединенный стек выделений к документу
//     this->setExtraSelections(extraSelections);

//     // КРИТИЧНО ДЛЯ МГНОВЕННОГО ПОЯВЛЕНИЯ БЕЗ КЛИКА МЫШИ:
//     if (this->viewport()) {
//         this->viewport()->repaint();
//     }
// }

// =============================================================================
// ВНЕШНИЕ СЕТТЕРЫ ДЛЯ СЛОЕВ ВЫДЕЛЕНИЯ
// =============================================================================

void CodeEditor::setLspDiagnostics(const QList<QTextEdit::ExtraSelection> &diags)
{
    m_lspDiagnosticSelections = diags;
    // При получении диагностики сразу пересобираем слои
    this->updateExtraSelections();
}

void CodeEditor::setSearchSelections(const QList<QTextEdit::ExtraSelection> &selections)
{
    m_searchSelections = selections;
    this->updateExtraSelections();
}

void CodeEditor::setDebuggerSelections(const QList<QTextEdit::ExtraSelection> &selections)
{
    m_debugSelections = selections;
    this->updateExtraSelections();
}

void CodeEditor::setDiffSelections(const QList<QTextEdit::ExtraSelection> &selections)
{
    m_diffSelections = selections;
    this->updateExtraSelections();
}

// Стандартные слоты теперь просто делегируют задачу главному диспетчеру
void CodeEditor::highlightCurrentLine()
{
    this->updateExtraSelections();
}

void CodeEditor::matchBrackets()
{
    this->calculateBracketMatches();
    this->updateExtraSelections();
}

// =============================================================================
// ВСПОМОГАТЕЛЬНЫЙ РАСЧЕТ ПАРНЫХ СКОБОК
// =============================================================================

void CodeEditor::calculateBracketMatches()
{
    m_bracketSelections.clear();

    QTextCursor cur = this->textCursor();
    QTextDocument *doc = this->document();
    if (!doc) return;

    int pos = cur.position();
    QChar chPrev = (pos > 0) ? doc->characterAt(pos - 1) : QChar();
    QChar chCurr = doc->characterAt(pos);

    auto isBracket = [](QChar c) {
        return c == '(' || c == ')' || c == '{' || c == '}' || c == '[' || c == ']';
    };

    int targetPos = -1;
    QChar bracketChar;

    if (isBracket(chPrev)) {
        targetPos = pos - 1;
        bracketChar = chPrev;
    } else if (isBracket(chCurr)) {
        targetPos = pos;
        bracketChar = chCurr;
    } else {
        return;
    }

    QChar matchChar;
    int direction = 1;
    if (bracketChar == '(') { matchChar = ')'; direction = 1; }
    else if (bracketChar == ')') { matchChar = '('; direction = -1; }
    else if (bracketChar == '{') { matchChar = '}'; direction = 1; }
    else if (bracketChar == '}') { matchChar = '{'; direction = -1; }
    else if (bracketChar == '[') { matchChar = ']'; direction = 1; }
    else if (bracketChar == ']') { matchChar = '['; direction = -1; }

    int depth = 1;
    int searchPos = targetPos + direction;
    int totalLen = doc->characterCount();
    int matchFoundPos = -1;

    while (searchPos >= 0 && searchPos < totalLen) {
        QChar c = doc->characterAt(searchPos);
        if (c == bracketChar) {
            depth++;
        } else if (c == matchChar) {
            depth--;
            if (depth == 0) {
                matchFoundPos = searchPos;
                break;
            }
        }
        searchPos += direction;
    }

    if (matchFoundPos != -1) {
        QTextCharFormat bracketFormat;
        // БЫЛО: темный фон
        // bracketFormat.setBackground(QColor(60, 70, 85, 180));
        // bracketFormat.setFontWeight(QFont::Bold);

        // СТАЛО: классический ярко-желтый / золотистый цвет (стиль PyCharm/QtCreator для светлой темы)
        bracketFormat.setBackground(QColor(255, 235, 140)); // Мягкий приятный желтый фон (#FFE78C)
        bracketFormat.setForeground(QColor(160, 100, 0));   // Контрастный темный контур/текст скобки
        bracketFormat.setFontWeight(QFont::Bold);

        // Первая скобка
        QTextEdit::ExtraSelection sel1;
        sel1.format = bracketFormat;
        sel1.cursor = cur;
        sel1.cursor.setPosition(targetPos);
        sel1.cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 1);
        m_bracketSelections.append(sel1);

        // Вторая скобка
        QTextEdit::ExtraSelection sel2;
        sel2.format = bracketFormat;
        sel2.cursor = cur;
        sel2.cursor.setPosition(matchFoundPos);
        sel2.cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 1);
        m_bracketSelections.append(sel2);
    }
}

// =============================================================================
// ЦЕНТРАЛЬНЫЙ ДИСПЕТЧЕР: updateExtraSelections
// =============================================================================

void CodeEditor::updateExtraSelections()
{
    // Дифф-слой должен отображаться и в read-only панели (например, правая
    // панель только для чтения), поэтому ранний выход по isReadOnly() больше
    // НЕ срабатывает: остальные слои (текущая строка и т.п.) зависят от неё
    // косвенно, но их безопасно собирать и в read-only.

    QList<QTextEdit::ExtraSelection> combinedSelections;

    // 1. Подсветка текущей строки
    QTextEdit::ExtraSelection currentLine;
    QRect rect = cursorRect();
    QLinearGradient gradient(0, rect.top(), this->viewport() ? this->viewport()->width() : 800, rect.top());
    gradient.setColorAt(0.0, QColor(232, 242, 254));
    gradient.setColorAt(0.6, QColor(245, 249, 255));
    gradient.setColorAt(1.0, QColor(255, 255, 255));
    currentLine.format.setBackground(QBrush(gradient));
    currentLine.format.setProperty(QTextFormat::FullWidthSelection, true);
    currentLine.cursor = this->textCursor();
    currentLine.cursor.clearSelection();
    combinedSelections.append(currentLine);

    // 2. Поиск и отладка
    combinedSelections.append(m_searchSelections);
    combinedSelections.append(m_debugSelections);

    // 3. Парные скобки
    combinedSelections.append(m_bracketSelections);

    // 3.1. Diff панелей сплита — ПОД LSP-ошибками, чтобы волны оставались видны.
    combinedSelections.append(m_diffSelections);

    // 4. Ошибки LSP (добавляем маркеры напрямую)
    combinedSelections.append(m_lspDiagnosticSelections);

    // Применение к документу
    this->setExtraSelections(combinedSelections);
}

void CodeEditor::setDiagnostics(const std::vector<DiagnosticIssue>& issues) {
    if (m_errorOverlay) {
        m_errorOverlay->updateData(issues);
        updateOverlayPosition();
    }
}

void CodeEditor::updateOverlayPosition()
{
    if (!m_errorOverlay) return;

    // 0. Пустая плашка не занимает места в правом верхнем углу
    if (m_errorOverlay->isEmpty()) {
        m_errorOverlay->hide();
        return;
    }
    if (!m_errorOverlay->isVisible()) {
        m_errorOverlay->show();
    }

    // 1. Пересчитываем размер под фиксированный набор элементов (иконки + цифры + стрелки)
    m_errorOverlay->adjustSize();

    // 2. Учитываем ширину миникарты ТОЛЬКО если она реально существует и включена
    int minimapWidth = 0;
    if (this->minimapArea && this->isMinimapEnabled() && this->minimapArea->width() > 0) {
        minimapWidth = this->minimapArea->width();
    }

    // 3. Учитываем вертикальный скроллбар (OverviewScrollBar) по политике показа,
    //    а не по isVisible(): до первого показа вкладки isVisible() ещё false,
    //    из-за чего плашка "прыгала" вправо на ширину скроллбара.
    int scrollbarWidth = 0;
    QScrollBar *vbar = this->verticalScrollBar();
    if (vbar && vbar->isVisibleTo(this)) {
        scrollbarWidth = vbar->width();
    }

    // Фиксированный отступ слева от миникарты или скроллбара
    const int marginRight = 12;
    const int topMargin = 8;

    // Правый край плашки фиксируется строго перед миникартой (или перед скроллбаром в сплит-режиме)
    int rightEdge = this->width() - minimapWidth - scrollbarWidth - marginRight;
    int targetX = qMax(8, rightEdge - m_errorOverlay->width());

    // Редактор ещё ни разу не раскладывался (панель сплита создана скрытой):
    // при width()==0 плашка встала бы «в край» и обрезалась. Пересчитаем
    // позицию после фактического показа/раскладки.
    if (this->width() <= 0) {
        if (!this->property("overlayReposScheduled").toBool()) {
            this->setProperty("overlayReposScheduled", true);
            QTimer::singleShot(0, this, [this]() {
                this->setProperty("overlayReposScheduled", false);
                this->updateOverlayPosition();
            });
        }
        return;
    }

    // 4. Устанавливаем координаты и поднимаем поверх текста
    m_errorOverlay->move(targetX, topMargin);
    m_errorOverlay->raise();

    // 5. Открытая карточка проблемы следует за плашкой
    if (m_diagnosticCard) {
        if (m_diagnosticCard->isVisible()) {
            m_diagnosticCard->popupAt(diagnosticCardAnchor());
        }
    }
}

void CodeEditor::scrollContentsBy(int dx, int dy)
{
    QPlainTextEdit::scrollContentsBy(dx, dy);

    // Подсказка привязана к конкретному элементу на экране: после прокрутки
    // его координаты меняются, и карточка «висела» бы не там — закрываем.
    if (m_hoverTimer && m_hoverTimer->isActive()) m_hoverTimer->stop();
    if (!m_hoverWindow.isNull()) closeHoverWindow();

    // Плашка не зависит от прокрутки, но остаётся поверх текста
    if (m_errorOverlay && m_errorOverlay->isVisible()) {
        m_errorOverlay->raise();
    }
    if (m_diagnosticCard && m_diagnosticCard->isVisible()) {
        m_diagnosticCard->popupAt(diagnosticCardAnchor());
    }
}

void CodeEditor::moveCursorToLineAndColumn(int line, int column) {
    QTextBlock block = this->document()->findBlockByNumber(line);
    if (block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, column);
        this->setTextCursor(cursor);
        this->ensureCursorVisible();

        // СБРОС ГОРИЗОНТАЛЬНОГО СКРОЛЛА:
        // Возвращает текст к левому краю, чтобы "def ..." не обрезалось
        if (this->horizontalScrollBar()) {
            this->horizontalScrollBar()->setValue(0);
        }

        this->setFocus();
    }
}

// =========================================================================
// КАРТОЧКА ПРОБЛЕМЫ (открывается по клику на стрелки плашки диагностики)
// =========================================================================
QPoint CodeEditor::diagnosticCardAnchor() const
{
    if (!m_errorOverlay || !m_errorOverlay->isVisible()) {
        return this->mapToGlobal(QPoint(this->width() / 2, 12));
    }

    // Правый верхний угол плашки — карточка раскрывается под ней
    const QRect g = m_errorOverlay->geometry();
    return m_errorOverlay->mapToGlobal(QPoint(qMax(0, g.width() - 8), g.height() + 6));
}

void CodeEditor::closeDiagnosticCard()
{
    DiagnosticCardWidget::dismiss(m_diagnosticCard);
    if (m_errorOverlay) {
        m_errorOverlay->closeCard();
    }
}

void CodeEditor::showDiagnosticCard(const DiagnosticIssue &issue)
{
    // 1. Всегда ставим курсор в позицию проблемы
    moveCursorToLineAndColumn(issue.line, issue.column);

    // 2. Пересоздаём карточку (старая закрывается)
    DiagnosticCardWidget::dismiss(m_diagnosticCard);

    auto *card = new DiagnosticCardWidget(this);
    m_diagnosticCard = card;

    // 3. Содержимое проблемы
    card->setIssue(issue);

    // 4. Быстрые исправления для этой строки
    QStringList titles;
    const QList<QuickFixAction> fixes = buildQuickFixesForLine(issue.line, issue.message, &titles);
    card->setFixes(titles);

    connect(card, &DiagnosticCardWidget::fixRequested, this, [this, fixes](int index) {
        if (index < 0 || index >= fixes.size()) return;
        applyQuickFix(fixes.at(index));
        closeDiagnosticCard();
    });

    connect(card, &DiagnosticCardWidget::fixAllRequested, this, [this]() {
        applyAllQuickFixes();
        closeDiagnosticCard();
    });

    connect(card, &DiagnosticCardWidget::dismissed, this, [this, card]() {
        // Плашка сбрасывает "карточка открыта", чтобы hover не держал флаг
        if (m_errorOverlay) {
            m_errorOverlay->closeCard();
        }
        Q_UNUSED(card);
    });

    card->popupAt(diagnosticCardAnchor());
}

// Собирает доступные авто-исправления для конкретной строки.
// Используется и карточкой проблемы, и контекстным меню (showQuickFixMenu).
QList<QuickFixAction> CodeEditor::buildQuickFixesForLine(int line, const QString &message,
                                                         QStringList *titles) const
{
    QList<QuickFixAction> fixes;

    QString detectedMessage = message.toLower();
    if (detectedMessage.isEmpty()) {
        for (const auto &error : std::as_const(Neuro_programm::globalLspErrors)) {
            if (error.line == line) {
                detectedMessage = error.message.toLower();
                break;
            }
        }
    }

    const int docBlocks = this->document() ? this->document()->blockCount() : 0;
    if (line < 0 || line >= docBlocks) return fixes;

    const QString lineText = this->document()->findBlockByNumber(line).text().trimmed();

    // СЛУЧАЙ А: неиспользуемый импорт
    if (lineText.startsWith("import ") || lineText.startsWith("from ")
        || detectedMessage.contains("unused") || detectedMessage.contains("imported but")
        || detectedMessage.contains("не используется") || detectedMessage.contains("импортирован")) {
        QString moduleName = lineText.split(' ').last().remove(';').trimmed();
        if (moduleName.isEmpty() || moduleName.length() > 20) {
            moduleName = tr("библиотеки");
        }

        QuickFixAction fix;
        fix.title = tr("Удалить неиспользуемый импорт [%1]").arg(moduleName);
        fix.newText = QString();
        fix.startLine = line;
        fix.endLine = line;
        fixes.append(fix);
    }
    // СЛУЧАЙ Б: синтаксический мусор в строке
    else {
        QuickFixAction fix;
        fix.title = tr("Очистить строку от синтаксического мусора");
        fix.newText = QString();
        fix.startLine = line;
        fix.endLine = line;
        fixes.append(fix);
    }

    if (titles) {
        titles->clear();
        for (const auto &fix : fixes) {
            titles->append(fix.title);
        }
    }
    return fixes;
}

void CodeEditor::applyQuickFix(const QuickFixAction &fix)
{
    QTextCursor editCursor = this->textCursor();

    // Наш кастомный С++ фикс удаления строки
    if (fix.newText.isEmpty()) {
        QString linePrefix = QStringLiteral("💡");
        Q_UNUSED(linePrefix);

        editCursor.movePosition(QTextCursor::StartOfBlock);
        editCursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        editCursor.beginEditBlock();
        editCursor.removeSelectedText();
        editCursor.deleteChar(); // Схлопываем пустую строку
        editCursor.endEditBlock();
        return;
    }

    // Серверный WorkspaceEdit
    QTextDocument *doc = this->document();
    QTextCursor lspCursor(doc);
    QTextBlock startBlock = doc->findBlockByLineNumber(fix.startLine);
    int startPos = startBlock.position() + fix.startChar;
    lspCursor.setPosition(startPos);

    QTextBlock endBlock = doc->findBlockByLineNumber(fix.endLine);
    int endPos = endBlock.position() + fix.endChar;
    lspCursor.setPosition(endPos, QTextCursor::KeepAnchor);

    lspCursor.beginEditBlock();
    lspCursor.insertText(fix.newText);
    lspCursor.endEditBlock();
}

void CodeEditor::applyAllQuickFixes()
{
    // Проходим по строкам снизу вверх, чтобы удаление строк не сбивало индексы
    QList<int> lines;
    for (const auto &error : std::as_const(Neuro_programm::globalLspErrors)) {
        if (!lines.contains(error.line)) lines.append(error.line);
    }
    std::sort(lines.begin(), lines.end(), std::greater<int>());

    for (int line : std::as_const(lines)) {
        QString msg;
        for (const auto &error : std::as_const(Neuro_programm::globalLspErrors)) {
            if (error.line == line) { msg = error.message; break; }
        }
        const QList<QuickFixAction> fixes = buildQuickFixesForLine(line, msg);
        if (fixes.isEmpty()) continue;

        QTextBlock block = this->document()->findBlockByNumber(line);
        if (!block.isValid()) continue;

        // Импорт удаляем целиком, синтаксический мусор чистим, только если строка непустая
        const QString lineText = block.text().trimmed();
        if (lineText.isEmpty()) continue;

        QTextCursor cur(block);
        this->setTextCursor(cur);
        applyQuickFix(fixes.first());
    }
}


void CodeEditor::setAllLspDiagnostics(const QJsonArray &diagnosticsArray)
{
    QList<QTextEdit::ExtraSelection> newSelections;
    std::vector<DiagnosticIssue> overlayIssues;

    Neuro_programm::globalLspErrors.clear();
    CodeEditor::currentLspErrors.clear();

    int docTotalChars = this->document() ? this->document()->characterCount() : 0;
    if (docTotalChars <= 0) return;

    for (int i = 0; i < diagnosticsArray.size(); ++i) {
        QJsonObject diagObj = diagnosticsArray[i].toObject();
        QJsonObject range = diagObj.value("range").toObject();
        QJsonObject start = range.value("start").toObject();
        QJsonObject end = range.value("end").toObject();

        int startLine = start.value("line").toInt();
        int startChar = start.value("character").toInt();
        int endLine = end.value("line").toInt();
        int endChar = end.value("character").toInt();
        int severity = diagObj.value("severity").toInt(1); // 1 = Error, 2 = Warning
        QString message = diagObj.value("message").toString();
        QString code = diagObj.value("code").toVariant().toString();

        QTextBlock startBlock = this->document()->findBlockByLineNumber(startLine);
        QTextBlock endBlock = this->document()->findBlockByLineNumber(endLine);

        if (startBlock.isValid() && endBlock.isValid()) {
            int startPos = startBlock.position() + startChar;
            int endPos = endBlock.position() + endChar;

            // Защита границ
            if (startPos < 0) startPos = 0;
            if (endPos >= docTotalChars) endPos = docTotalChars - 1;
            if (startPos >= endPos) {
                // Если диапазон схлопнут в 0 (на конце строки), подчеркиваем минимум 1 символ
                if (startPos > 0) startPos--;
                else endPos++;
            }

            // 1. Создаем графическое выделение (волнистую линию).
            // Цвет — по уровню LSP (ошибка/предупреждение/информация/
            // подсказка), та же палитра, что у блокнота.
            QTextEdit::ExtraSelection sel;
            sel.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            sel.format.setUnderlineColor(LspDiagnostics::waveColor(severity));

            QTextCursor cursor(this->document());
            cursor.setPosition(startPos);
            cursor.setPosition(endPos, QTextCursor::KeepAnchor);
            sel.cursor = cursor;

            newSelections.append(sel);

            // 2. Добавляем в список для плавающего виджета
            DiagnosticIssue issue;
            issue.line = startLine;
            issue.column = startChar;
            issue.endLine = endLine;
            issue.endColumn = endChar;
            issue.message = message;
            issue.code = code;
            issue.severity = severity;
            issue.isError = (severity == 1);
            overlayIssues.push_back(issue);

            // 3. Добавляем в глобальный кэш для ToolTip карточек
            Neuro_programm::LspErrorData gData;
            gData.line = startLine;
            gData.startChar = startChar;
            gData.endChar = endChar;
            gData.message = message;
            gData.isError = (severity == 1);
            gData.code = code;
            Neuro_programm::globalLspErrors.append(gData);
        }
    }

    // Сохраняем ВСЕ накопленные выделения в буфер
    m_currentLspSelections = newSelections;
    m_lspDiagnosticSelections = newSelections;

    // Обновляем оверлей-счетчик всеми найденными ошибками
    if (this->m_errorOverlay) {
        this->m_errorOverlay->updateData(overlayIssues);
        this->updateOverlayPosition();
    }

    if (lineNumberArea) {
        lineNumberArea->update();
    }

    // Принудительно отдаем полный массив всех ошибок в отрисовщик Qt
    this->updateExtraSelections();
}