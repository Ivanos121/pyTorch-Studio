// codeeditor.h
#ifndef CODEEDITOR_H
#define CODEEDITOR_H

#include "erroroverlaywidget.h"
#include "embeddedheight.h"
#include "diagnosticcardwidget.h"

#include <QPlainTextEdit>
#include <QWidget>
#include <QPainter>
#include <QRect>
#include <QSize>
#include <QCompleter>
#include <QListWidget>
#include <QPaintEvent>
#include <QTextBlockUserData>
#include <QSyntaxHighlighter>
#include <QRegularExpression>
#include <QTextCharFormat>
#include <QProcess>
#include <QTimer>
#include <QPointer>
#include <QMetaType>
#include <QList>
#include <QHelpEvent>
#include <QToolTip>
#include <QTextBlock>
#include <QHBoxLayout>
#include <QList>
#include <QMap>
#include "types.h"


class CodeEditor;
class Neuro_program;
class FoldingArea;
class MinimapArea;
class StickyScrollArea;

// =========================================================================
// ШАГ 1: СТРУКТУРА БЫСТРЫХ ИСПРАВЛЕНИЙ ПЕРЕНЕСЕНА НАВЕРХ (ДО КЛАССА EDITOR)
// =========================================================================
struct QuickFixAction {
    QString title;       // Что увидит пользователь, например: "Import os"
    QString newText;     // Какой текст вставить
    int startLine = 0;   // Координаты замены текста
    int startChar = 0;
    int endLine = 0;
    int endChar = 0;
};

class FolderBlockData : public QTextBlockUserData
{
public:
    int indentLevel = 0;      // Отступ строки в символах (таб = 4)
    bool isHeader = false;    // Строка похожа на заголовок блока Python (заканчивается ':')
    bool isFoldStart = false; // Реальное начало блока: isHeader + следующий отступ больше
    bool isFolded = false;    // Свернут ли блок

    enum ChangeState { Unchanged, Modified, Saved };
    ChangeState changeState = Unchanged;
};

class PythonHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    PythonHighlighter(QTextDocument *parent = nullptr);
    void loadThemeSettings();
    QTextCharFormat keywordFormat;
    QTextCharFormat constantFormat;
    QTextCharFormat pytorchFormat;
    QTextCharFormat functionFormat;
    QTextCharFormat numberFormat;
    QTextCharFormat stringFormat;
    QTextCharFormat commentFormat;
    QTextCharFormat multiLineCommentFormat;

protected:
    void highlightBlock(const QString &text) override;

private:
    QHash<QRegularExpression, QTextCharFormat*> highlightingRulesMap;
    QRegularExpression tripleSingleQuote;
    QRegularExpression tripleDoubleQuote;
};

// ---------------------------------------------------------------------------
// Хайлайтер ячейки «Json».
//
// Отдельный класс, а не режим внутри PythonHighlighter, по технической
// причине: QSyntaxHighlighter хранит уже наложенные форматы в своей частной
// структуре и при смене режима внутри одного объекта часть диапазонов теряется
// (живой замер: раскрашивался только один блок). Два отдельных объекта, каждый
// со своей копией документа, не мешают друг другу.
//
// Текст ячейки НЕ переформатируется — только красим токены в текущих строках
// (требование заказчика: «показать текст в разметке json как есть»).
// Цвета берутся из тех же ключей QSettings("PyTorchStudio","EditorSettings"),
// что и Python-подсветка, поэтому смена темы редактора меняет и Json.
// ---------------------------------------------------------------------------
class JsonSyntaxHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit JsonSyntaxHighlighter(QTextDocument *parent = nullptr);
    void loadThemeSettings();

protected:
    void highlightBlock(const QString &text) override;

private:
    QTextCharFormat m_keyFormat;
    QTextCharFormat m_literalFormat;
    QTextCharFormat m_numberFormat;
    QTextCharFormat m_stringFormat;
    QTextCharFormat m_punctFormat;
};

class LineNumberArea : public QWidget {
public:
    LineNumberArea(CodeEditor *editor);
    QSize sizeHint() const override { return QSize(0, 0); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    CodeEditor *codeEditor;
    QList<int> m_breakpoints;
};

// =========================================================================
// ШАГ 2: ОСНОВНОЙ КЛАСС КОРРЕКТНО ВИДИТ ТИП ДАННЫХ QUICKFIXACTION
// =========================================================================
class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
    friend class Neuro_programm;
    friend class FoldingArea;

public:
    CodeEditor(QWidget *parent = nullptr);
    virtual ~CodeEditor();
    void lineNumberAreaPaintEvent(QPaintEvent *event);
    int lineNumberAreaWidth();
    QString textUnderCursor() const;
    QStringList temporaryOpenFilesBackup;
    // Номер последнего отправленного запроса подсказки (ответ приходит
    // асинхронно: по нему отсеиваются устаревшие ответы на уже ушедший курсор).
    int hoverSeq() const { return m_hoverSeq; }
    void updateFoldingData();
    void registerCompletionWidgets(QWidget* popup, QListWidget* list);
    int getHorizontalOffset() const { return static_cast<int>(contentOffset().x()); }
    int getVerticalOffset() const { return static_cast<int>(contentOffset().y()); }
    int foldingAreaWidth() { return kFoldZoneWidth; }

    // Ширина зоны квадратов сворачивания (фолдинга). Фиксирована и НЕ зависит от
    // зазора до кода: иначе квадрат «уезжает» от номеров строк. Квадрат 12 px
    // стоит по центру зоны — по 5 px просвета слева (до цифр) и справа (до линии).
    static constexpr int kFoldZoneWidth = 22;

    // Зазор между правым краем жёлоба (номера строк + зона фолдинга) и первой
    // колонкой кода. Резерв вьюпорта = lineNumberAreaWidth() + kTextLeftGutter.
    // Подобран так, чтобы провод отступа не сливался с линией-разделителем жёлоба.
    static constexpr int kTextLeftGutter = 34;

    // Выдержка перед запросом автодополнения: список всплывает не на каждый
    // символ, а после короткой паузы в наборе.
    static constexpr int kCompletionDelayMs = 180;

    // =========================================================================
    // ВСТРОЕННЫЙ (EMBEDDED) РЕЖИМ — для редактора ячеек Jupyter-блокнота.
    // В этом режиме редактор живёт внутри CellWidget и НЕ является основной
    // вкладкой-документом. Отличия поведения:
    //   * minimap всегда выключена (её роль — у самого NotebookWidget);
    //   * жёлоб номеров строк минимальный (3 цифры) — экономия места в карточке;
    //   * высота подстраивается под содержимое (до m_embeddedMaxHeight);
    //   * обычное колесо вверх/вниз на краю текста прокидывается наружу
    //     (scroll chaining: прокручивает QScrollArea блокнота, а не «залипает»);
    //   * настройки zoom санитизируются по глобальному флагу из настроек.
    // ВАЖНО: при false поведение 1:1 как раньше (все ветки — под if).
    // =========================================================================
    void setEmbeddedMode(bool enabled);
    bool isEmbeddedMode() const { return m_embeddedMode; }

    // Язык подсветки синтаксиса. По умолчанию Python — поведение .py-вкладок
    // и кодовых ячеек блокнота не меняется ни на байт.
    //   Json  — ячейка «Json»: текст показывается как есть (без переформата),
    //           подсвечиваются ключи, строки, числа, true/false/null и скобки.
    //   Plain — без подсветки (резерв; сейчас не используется в UI).
    enum class Language { Python, Json, Plain };
    void setLanguage(Language lang);
    Language language() const { return m_language; }

    // Вернуть подсветку в правильное состояние.
    //
    // Зачем отдельный метод: QSyntaxHighlighter хранит готовые форматы блока,
    // а не пересчитывает их при каждом показе. Если пока документ ещё не
    // разложен (вкладка не видна, документ только что загружен), он не
    // спрашивает хайлайтер вовсе, и сохранённого результата не остаётся.
    // Выходит «пустой» файл: код без цветов, при этом def/class свёрстаны и
    // дерево работает. Перезапуск лечил, потому что документ строился уже
    // на разложенной вкладке.
    //
    // Метод идемпотентен и дешёвый: если хайлайтера нет на документе или
    // документ не нужен вовсе (Plain), просто ничего не делает.
    void refreshHighlighting();

    // Вид «Json» в карточке блокнота: отключает перенос строк, чтобы длинная
    // строка уходила вправо под горизонтальную прокрутку, а не ломалась с
    // левого края. Показ пробелов этим НЕ включается (см. ниже).
    // По умолчанию выключено — на .py-вкладки и режим «Код» не влияет.
    void setJsonViewMode(bool on);
    bool jsonViewMode() const { return m_jsonViewMode; }

    // Рисовать пробелы точками, табы — стрелками (как renderWhitespace в
    // VS Code). Действует только в Json-виде: нужен, чтобы отступ кода внутри
    // "source" был отличим от отступа структуры. По умолчанию выключено —
    // Json-вид выглядит ровно как файл в Kate.
    void setShowSpacesAndTabs(bool on);
    bool showSpacesAndTabs() const { return m_showSpacesTabs; }

    // Сколько строк кода ГАРАНТИРОВАННО видно в карточке ячейки — общая
    // константа из embeddedheight.h (её же использует markdown-просмотр).
    static constexpr int kVisibleLines = EmbeddedHeight::kVisibleLines;

    // Максимальная высота редактора в embedded-режиме. Высота = min(контент,
    // максимум), но не меньше kVisibleLines строк. Меняется NotebookWidget'ом.
    void setEmbeddedMaxHeight(int px) { m_embeddedMaxHeight = qMax(24, px); }
    int  embeddedMaxHeight() const { return m_embeddedMaxHeight; }

    // Пересчитать высоту под содержимое (embedded). Вызывается из
    // NotebookWidget после загрузки текста и на каждое изменение документа.
    int  updateEmbeddedHeight();

    // Идентификатор ячейки, к которой привязан этот редактор (для LSP overlay
    // и диагностик). Пустая строка — обычный файл.
    void setCellId(const QString &cellId) { m_cellId = cellId; }
    QString cellId() const { return m_cellId; }

    // --- Гуттер-иконки для блокнота ---------------------------------------
    // "Тестовая" строка: 1-based номер строки -> true (def test_*/class Test*).
    // Отрисовываются только в embedded-режиме как «▶» у def-строки и
    // «✔/✖» у тестовых. Обычный файл (embedded == false) не рисует ничего.
    // Stale — «вердикт был, но код строки изменился»: рисуется приглушённым
    // (полупрозрачным) значком, чтобы пользователь не принял устаревший
    // результат за актуальный.
    enum class GutterMark { None, Runnable, TestPassed, TestFailed, Stale };
    void setGutterMarks(const QMap<int, GutterMark> &marks1Based);
    void clearGutterMarks();
    GutterMark gutterMarkAt(int line1Based) const { return m_gutterMarks.value(line1Based, GutterMark::None); }
    // Клик по иконке в гуттере: возвращает true, если иконка была и сигнал
    // отправлен. Используется LineNumberArea.
    bool handleGutterIconClick(int line1Based);

    // Ширина миникарты и её управление видимостью.
    // В однопанельном режиме миникарта стоит слева от вертикального скроллбара,
    // в сплит-режиме она полностью прячется и не занимает места.
    static constexpr int MINIMAP_WIDTH = 70;
    void setMinimapEnabled(bool enabled);
    bool isMinimapEnabled() const;
    int minimapVisibleWidth() const;

    // Единый цвет вертикальных проводов отступов (indent guides)
    static void setIndentGuideColor(const QColor &color);

    // Окно подсказки (LSP hover), привязанное к этому редактору.
    // Хранится QPointer'ом: если окно закрылось/удалено, указатель сам
    // обнуляется — иначе обращение к нему в event() (Leave/MouseMove) падает.
    // Маркеры диагностик LSP (подчёркивания) — для ИИ-чата (настройка
    // «передавать диагностики / читать лог»). Возвращаем копию: вызывающий
    // читает их из другого потока событий, ничего не меняя.
    const QList<QTextEdit::ExtraSelection> &lspDiagnostics() const {
        return m_lspDiagnosticSelections;
    }

    // Текст диагностик из last-известного кэша (пришёл из LSP main-поток).
    // Хранится отдельно от маркеров: после закрытия файла редактор удаляется,
    // а кэш остаётся — и ИИ-чат всё ещё может описать постоянные ошибки.
    static QStringList lastLspDiagnostics;        // «строка: сообщение»
    static QString     lastLspDiagnosticsFilePath;

    void setHoverWindow(QWidget *hoverWindow) { m_hoverWindow = hoverWindow; }
    QWidget *hoverWindow() const { return m_hoverWindow.data(); }
    void closeHoverWindow();
    QTextBlock getFirstVisibleBlock() const { return firstVisibleBlock(); }
    int getFirstVisibleBlockTop() const {
        return static_cast<int>(blockBoundingGeometry(firstVisibleBlock()).top());
    }
    static QWidget* createEditorWithMinimap(QWidget *parent, CodeEditor* &outEditor, MinimapArea* &outMinimap);

    int getBlockTop(const QTextBlock &block) const {
        return static_cast<int>(blockBoundingGeometry(block).top());
    }
    // Высота блока в пикселях (для липкой строки и панелей поверх текста)
    int getBlockHeight(const QTextBlock &block) const {
        return static_cast<int>(blockBoundingRect(block).height());
    }
    void handleMouseMoveFromEditor(const QPoint &pos);
    void handleMouseLeaveFromEditor();
    void setChangesAsSaved();
    void handleGutterClick(const QPoint &pos);
    QList<int> getActiveBreakpoints() const;
    // Единая точка запроса автодополнения: собирает textDocument/completion
    // по переданной позиции. Используется и отложенным триггером набора, и
    // немедленным запросом после ввода точки.
    void requestLspCompletion(int line, int character);
    void updateOverlayPosition();

    struct LspErrorData {
        int line;
        int startChar;
        int endChar;
        bool isError;
    };
    static QList<LspErrorData> currentLspErrors;
    QString currentFilePath;
    void updateInlineValues(const QMap<int, QString> &values);
    void clearInlineValues();
    void formatSelectedPythonCode();

    // Методы для обновления отдельных слоев снаружи (из LSP, поиска, отладчика)
    void setLspDiagnostics(const QList<QTextEdit::ExtraSelection> &diags);
    void setSearchSelections(const QList<QTextEdit::ExtraSelection> &selections);
    void setDebuggerSelections(const QList<QTextEdit::ExtraSelection> &selections);
    // Слой подсветки diff панелей сплит-режима (добавлено/удалено/изменено).
    void setDiffSelections(const QList<QTextEdit::ExtraSelection> &selections);

    // Центральный метод сборки и отрисовки всех слоев
    void updateExtraSelections();

signals:
    void logMessage(const QString &message);
    void errorsCountChanged(int count);
    void selectionExecutionRequested(const QString &selectedText);
    void documentationRequested(const QString &filePath, int line, int character);
    void definitionRequested(const QString &filePath, int line, int column);
    // Клик по «▶» у строки в embedded-режиме (запрос на запуск ячейки/теста).
    void gutterRunRequested(const QString &cellId, int line1Based);

public slots:
    // Теперь этот слот скомпилируется без ошибок соответствия типов!
    void showQuickFixMenu(const QList<QuickFixAction>& fixes);
    void zoomInText(int step = 1);
    void zoomOutText(int step = 1);
    void resetTextZoom();
    void applySelectionsFromLsp(const QList<QTextEdit::ExtraSelection> &selections);

    // Переход по клику/стрелкам плашки диагностики
    void moveCursorToLineAndColumn(int line, int column);
    // Карточка проблемы с описанием и быстрыми исправлениями (из плашки)
    void showDiagnosticCard(const DiagnosticIssue &issue);
    void closeDiagnosticCard();

protected:
    void resizeEvent(QResizeEvent *event) override;
    // Плашка диагностики позиционируется и после первого показа: панели
    // сплита создаются скрытыми, и до showEvent у них width()==0 — плашка
    // оставалась с нулевой/зажатой геометрией и не была видна.
    void showEvent(QShowEvent *event) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void foldingAreaPaintEvent(QPaintEvent *event);
    void foldingAreaMousePressEvent(QMouseEvent *event);
    void paintEvent(QPaintEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    bool event(QEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    void mousePressEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void highlightCurrentLine();
    void updateLineNumberArea(const QRect &rect, int dy);
    void sendLspDidChange();
    //void applySelectionsFromLsp(const QList<QTextEdit::ExtraSelection> &selections);
    void matchBrackets();
    void showEditorContextMenu(const QPoint &pos);
    void onToggleCommentRequested();
    void onAutoIndentRequested();
    void onRunCurrentFileRequested();
    void onCheckSyntaxRequested();
    void showLspCompletionsInGui(const QJsonArray &completionsArray);
    void showLspCompletionsInGui(const QStringList &completions);
    void processSubmittedPrompt(const QString &promptText);
    void setAllLspDiagnostics(const QJsonArray &diagnosticsArray);

private:
    QMap<int, QString> m_inlineValues;
    ErrorOverlayWidget* m_errorOverlay = nullptr;
    QCompleter *c = nullptr;
    bool m_isInsertingMultiCaret = false;
    qint64 m_lastKeyPressTime = 0;
    bool isLspFreeze = false;
    QPointer<QWidget> m_popupWindow;
    // Окно LSP-подсказки этого редактора (auto-null при удалении окна).
    QPointer<QWidget> m_hoverWindow;

    // =========================================================================
    // КАРТОЧКА-ПОДСКАЗКА ПРИ НАВЕДЕНИИ
    // =========================================================================
    // Триггер — движение мыши, а не QEvent::ToolTip (Qt выдавал его по своему
    // таймеру в произвольной точке под курсором). Логика:
    //   m_hoverTimer (450 мс) срабатывает, только если мышь остановилась над
    //   ОДНИМ И ТЕМ ЖЕ элементом; элемент (слово/оператор) запоминается.
    QTimer *m_hoverTimer = nullptr;       // выдержка перед запросом подсказки
    QTimer *m_hoverCloseTimer = nullptr;  // отсрочка закрытия при уходе с элемента
    int m_hoverSeq = 0;                   // номер текущего запроса (отсев старых ответов)
    int m_hoverLine = -1;                 // строка элемента, над которым стоим
    int m_hoverChar = -1;                 // символ (начало элемента)
    QString m_hoverPath;                  // файл, к которому относится запрос
    QString m_hoverWord;                  // сам элемент (для дедупликации)
    bool m_hoverErrored = false;          // над курсором диагностика, а не слово
    QTextCursor m_hoverAnchor;            // курсор-якорь на элементе
    QString m_hoverSignature;             // локальная сигнатура (для дополнения из pylsp)
    QString m_hoverDocstring;             // локальный докстринг

    void scheduleHoverForPosition(const QPoint &viewportPos);
    void triggerHoverQuery();
    void cancelHover();                   // остановить таймер и закрыть карточку
    // Публичный API для других модулей (ответ LSP приходит асинхронно).
    void requestLocalHover();
    // Показ карточки (внутренний HTML) с позиционированием у слова-якоря.
    void showHoverCard(const QString &innerHtml);
    // «Fetch documentation»: запрос к scripts/fetch_docs.py (jedi + AST).
    void fetchHoverDocumentation();
    // Сборка HTML карточки в стиле PyCharm из ответа скрипта.
    static QString buildHoverHtml(const QJsonObject &doc);
    QListWidget *m_listWidget = nullptr;
    int m_startPosition = 0;
    FoldingArea *m_foldingArea = nullptr;
    StickyScrollArea *m_stickyScrollWidget = nullptr;
    QProcess *lspProcess = nullptr;
    QTimer *lspDelayTimer = nullptr;
    int m_currentFontSize = 13; // Храним актуальный размер шрифта здесь
    static constexpr int DEFAULT_FONT_SIZE = 13;
    static constexpr int MIN_FONT_SIZE = 8;
    static constexpr int MAX_FONT_SIZE = 48; // Позволит масштабировать до 48px

    void clearErrorHighlights();
    void highlightError(int startLine, int startChar, int endLine, int endChar, bool isError);
    int findMatchingBracket(int pos, QChar openBracket, QChar closeBracket, bool directionRight);
    QList<QTextEdit::ExtraSelection> m_lspDiagnosticSelections;

    QList<QTextEdit::ExtraSelection> lspExtraSelections;
    PythonHighlighter *m_highlighter = nullptr;
    // Второй хайлайтер — только для ячейки «Json». Активен ровно один из двух
    // (см. CodeEditor::setLanguage): иначе они перетягивают формат друг у друга.
    JsonSyntaxHighlighter *m_jsonHighlighter = nullptr;

    // Первый показ документа: на нём перепроверяем подсветку. Один раз на
    // редактор — дешевле, чем событие на каждый repaint.
    bool m_firstPaintDone = false;
    int lspDocumentVersion = 1;
    QList<QTextEdit::ExtraSelection> m_lspSelectionsBuffer;
    QList<QTextEdit::ExtraSelection> m_currentLspSelections;

    // Хранилища независимых слоев выделения
    //QList<QTextEdit::ExtraSelection> m_lspDiagnosticSelections; // Ошибки и предупреждения pylsp
    QList<QTextEdit::ExtraSelection> m_searchSelections;        // Результаты поиска (Ctrl+F)
    QList<QTextEdit::ExtraSelection> m_debugSelections;         // Точки останова / текущая строка отладки
    QList<QTextEdit::ExtraSelection> m_bracketSelections;       // Подсветка парных скобок () [] {}
    QList<QTextEdit::ExtraSelection> m_diffSelections;          // Diff панелей сплита (add/remove/change)

    // Применить флаг показа пробелов (Json-вид + пользовательский выбор).
    void applyShowSpacesTabs();

    // Вспомогательный метод расчета скобок
    void calculateBracketMatches();
    void sendLspDidOpen();
    QWidget *lineNumberArea;
    QWidget *m_foldingAreas;
    MinimapArea *minimapArea;
    bool m_minimapEnabled = true;          // Пользовательский/режимный флаг видимости миникарты
    bool m_embeddedMode = false;           // Режим «ячейка блокнота» (см. setEmbeddedMode)
    Language m_language = Language::Python; // Язык подсветки (см. setLanguage)
    bool m_jsonViewMode = false;           // Json-вид ячейки (см. setJsonViewMode)
    bool m_showSpacesTabs = false;         // точки вместо пробелов (см. setShowSpacesAndTabs)
    int  m_embeddedMaxHeight = 350;        // Потолок авто-высоты ячейки
    QString m_cellId;                      // id ячейки блокнота ("" для файла)
    QMap<int, GutterMark> m_gutterMarks;   // 1-based строка → значок гуттера
    bool m_gutterUpdatePending = false;    // Отложенное обновление ширины жёлоба номеров строк
    static QColor s_indentGuideColor;      // Единый цвет всех проводов отступов
    void paintIndentGuides(QPainter *painter, const QRect &clip);
    int bottomOfLastVisibleBlock(const QTextBlock &from, const QRect &clip);
    QList<QTextCursor> m_virtualCursors;
    void updateVirtualCursorHighlights();
    void setDiagnostics(const std::vector<DiagnosticIssue> &issues);

    // --- Плашка диагностики и карточка проблемы ---
    QPointer<DiagnosticCardWidget> m_diagnosticCard;
    QList<QuickFixAction> buildQuickFixesForLine(int line, const QString &message,
                                                 QStringList *titles = nullptr) const;
    void applyQuickFix(const QuickFixAction &fix);
    void applyAllQuickFixes();
    QPoint diagnosticCardAnchor() const;
};
Q_DECLARE_METATYPE(QList<int>)

class FoldingArea : public QWidget
{
public:
    FoldingArea(CodeEditor *editor) : QWidget(editor), m_editor(editor) {}
    QSize sizeHint() const override { return QSize(m_editor->foldingAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent *event) override { m_editor->foldingAreaPaintEvent(event); }
    void mousePressEvent(QMouseEvent *event) override { m_editor->foldingAreaMousePressEvent(event); }
private:
    CodeEditor *m_editor;
};

// =========================================================================
// ШАГ 3: РЕГИСТРАЦИЯ МЕТАТИПА ОСТАЕТСЯ В САМОМ НИЗУ ВНЕ КЛАССОВ
// =========================================================================
Q_DECLARE_METATYPE(QuickFixAction)

#endif // CODEEDITOR_H
