// cellwidget.h
#ifndef CELLWIDGET_H
#define CELLWIDGET_H

// =========================================================================
// CellWidget — карточка одной ячейки Jupyter-блокнота.
//
// Структура (сверху вниз), как на эталонном макете:
//   1. Шапка: «● Блок N» + бейдж типа (Код/Текст) + комбобокс типа +
//      кнопки (✎ режим редактора, ↑ ↓ 🗑). У кодовой — «Вход [n]».
//   2. Редактор: CodeEditor в embedded-режиме (только для Code/Yaml),
//      либо QTextBrowser с Markdown-рендером (для Markdown, с переключением
//      в редактор по «✎» / двойному клику).
//   3. Плашка диагностики (m_diagBanner): скрыта, зелёная при успехе,
//      красная при ошибке, серая при изменении кода.
//   4. OutputWidget: вывод ячейки (свёрнут по умолчанию, развёрнут при ошибке).
//
// Класс НЕ хранит NotebookDocument и не знает о LSP — он получает данные
// через initFromData()/getSource() и ТОЛЬКО эмитит сигналы с изменениями.
// Так можно переиспользовать карточку и в NotebookWidget, и в тестах.
// =========================================================================

#include "problemlines.h"

#include <QFrame>
#include <QJsonArray>
#include <QJsonValue>
#include <QList>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

#include "codeeditor.h"        // CodeEditor::GutterMark
#include "testguttermarks.h"    // TestGutter::Verdicts

#include "notebookdocument.h"   // CellType

class OutputWidget;
class QComboBox;
class QLabel;
class QScrollArea;
class QPushButton;
class QToolButton;
class QTextBrowser;
class QVBoxLayout;
class QWidget;

class CellWidget : public QFrame
{
    Q_OBJECT

public:
    explicit CellWidget(QWidget *parent = nullptr);
    ~CellWidget() override;

    // --- Инициализация/сериализация ячейки -------------------------------
    // cellIndex — структурный индекс (для подписи «Блок N»), cellId — стабильный
    // id из .ipynb (для LSP/диагностик). Источник и outputs — как в модели.
    void initFromData(const QString &cellId, CellType type, const QString &source,
                      const QJsonValue &executionCount, const QJsonArray &outputs);

    QString cellId() const { return m_cellId; }
    CellType cellType() const { return m_type; }
    void setCellType(CellType type);

    // --- Режим просмотра и защёлка правки --------------------------------
    // В шапке карточки есть комбобокс режима и кнопка-защёлка сразу после
    // него. По умолчанию: кнопка отжата, комбобокс заблокирован, ячейка
    // только для чтения. Нажали — правка разрешена и доступен пункт «Json».
    enum class ViewMode {
        Code,   // «Код»: Python в редакторе (для markdown — исходный текст)
        Json    // «Json»: объект ячейки из .ipynb, как есть (см. celljsonview.h)
    };

    // Защёлка. Снимает блокировку ТОЛЬКО у этой карточки.
    void setEditUnlocked(bool unlocked);

    // Метка «синтаксис» в шапке: красная точка + текст в подсказке. Ставится
    // при попытке сохранения, когда прове��ка кода нашла ошибку. Снимается
    // сама, как только ячейку отредактировали.
    void setSyntaxProblem(const QString &message);
    QString syntaxProblem() const { return m_syntaxProblem; }
    bool isEditUnlocked() const { return m_editUnlocked; }

    ViewMode viewMode() const { return m_viewMode; }
    // Программное переключение режима (без сигналов в модель).
    void setViewMode(ViewMode mode);

    // Флаг из общей галочки «Отображение → Показывать пробелы и табы»:
    // значение хранится здесь, применяется только когда открыт Json.
    void setShowSpaces(bool on);
    bool showSpaces() const { return m_showSpaces; }

    // Дословный текст объекта ячейки из .ipynb (см. NotebookDocument::
    // rawCellSlice). Именно он показывается в режиме Json — символ-в-символ,
    // с теми же пробелами и порядком ключей, что в файле.
    // Пустая строка — среза нет (ячейка добавлена в сессии): тогда Json
    // печатает объект, собранный из модели.
    void setCellJsonText(const QString &rawText);
    // Объект ячейки — источник для печати, когда среза нет.
    // Пишется моделью при сборке карточки (NotebookWidget).
    void setCellJsonObject(const QJsonObject &obj);
    // Обновить вид Json после записи на диск: документ пересчитал срезы,
    // и карточка должна показать файл, а не прошлое состояние.
    void refreshJsonView();

    QString source() const;
    // Меняет текст извне (undo/redo, загрузка). НЕ эмитит cellSourceEdited.
    void setSourceSilently(const QString &text);
    void setExecutionCount(const QJsonValue &count);

    // Обновление структурного индекса («Блок N», только подпись).
    void setDisplayIndex(int oneBased);

    // Виджеты для интеграции с LSP/фокусом.
    CodeEditor *editor() const { return m_editor; }
    OutputWidget *output() const { return m_output; }
    QTextBrowser *markdownView() const { return m_markdownView; }

    // Режим отображения markdown: просмотр или редактирование.
    void setMarkdownEditing(bool editing);
    bool isMarkdownEditing() const { return m_mdEditing; }

    // --- Плашка диагностики ----------------------------------------------
    // Ok — зелёная («тесты прошли»), Stale — серая («изменено»), Error и
    // Problem — проблема из LSP; их цвет задаётся уровнем severity
    // (1 ошибка / 2 предупреждение / 3 информация / 4 подсказка), поэтому
    // предупреждение выглядит янтарным, а не серым, как раньше.
    enum class DiagKind { Hidden, Ok, Error, Stale, Problem };
    void showDiagnosticBanner(DiagKind kind, const QString &message);
    // Расширенная форма: код проблемы (E0602) и строка. Код попадает в бейдж
    // первого ряда шапки («Ошибка E0602»), текст — в плашку под ячейкой.
    // severity — уровень LSP, он же красит плашку, бейдж и точку в шапке.
    void showDiagnostic(DiagKind kind, const QString &code,
                        const QString &message, int line1Based,
                        int severity = 1);

    // Одна проблема для столбика под карточкой. Тип общий с чистым
    // слиянием слоёв (problemlines.h) — одна структура, а не две копии.
    using ProblemLine = ProblemLines::Line;

    // ВСЕ проблемы ячейки. В шапке — лейбл самой важной, под ячейкой —
    // столбик остальных. Заказчик: «над ячейкой код ошибки (варнинга),
    // под ней — только её код и описание».
    void showProblems(const QVector<ProblemLine> &problems);

    // Обновить ТОЛЬКО слой LSP, не трогая синтаксический: мост LSP
    // ничего не знает про ast-проверку и не должен сбивать её пустым
    // списком (пока overlay не разобран, диагностик ещё нет).
    void setLspProblems(const QVector<ProblemLine> &problems);

    // Строка последней показанной проблемы (для тестов и навигации).
    QVector<ProblemLine> currentProblems() const { return m_problems; }
    void hideDiagnosticBanner();
    DiagKind diagnosticKind() const { return m_diagKind; }

    // --- Статус выполнения (бейдж «Готово» / «Выполняется» / ошибка) ------
    void setRunStatus(const QString &statusText, const QString &color);

    // --- Статусы тестов в гуттере ----------------------------------------
    // Сводка для пилюли над ячейкой: «тестирование было или нет».
    // Публичная, чтобы проверяться тестом и переиспользоваться хостом.
    struct TestPillInfo {
        bool applicable = false;   // в ячейке есть тесты или исполняемый код
        bool ran = false;          // вердикт уже есть (тесты запускали)
        bool allPassed = false;    // и все прошли
        int  failed = 0;           // сколько упало (включая устаревшие)
        // Результат последнего ВЫПОЛНЕНИЯ ячейки (не тестов): одна пилюля
        // отвечает за всё, что известно о прогоне. Пустая строка — ещё не
        // запускали, тогда пилюля говорит «Не тестировалось».
        QString runText;           // «Выполнено», «Ошибка», …
        QString runColor;          // цвет статуса выполнения
    };
    TestPillInfo testPillInfo() const;

    // Выставить результат конкретной тестовой строки (1-based) после прогона.
    // Строка, которая не является тестом, молча игнорируется.
    void setTestLineStatus(int line1Based, bool passed);
    // Вернуть все отметки к «▶» (меню «Сбросить статусы в гуттере»).
    void resetTestGutterStatuses();
    // Список 1-based номеров упавших тестовых строк.
    QList<int> failedTestLines() const;
    // Есть ли тест, который не прошёл (для «Перезапустить упавшие»).
    bool hasFailedTests() const;
    // Тексты тестовых объявлений («def test_x():», «class TestY:») по порядку.
    QStringList testLines() const;

    // --- Управление кнопками ---------------------------------------------
    // Кнопки ↑/↓/🗑 включены/выключены снаружи (первая/последняя ячейка).
    void setMoveEnabled(bool up, bool down);

signals:
    // Пользователь ввёл символ в редакторе (дебаунс делает NotebookWidget).
    void cellSourceEdited(const QString &cellId, const QString &text);
    // Пользователь ВЫБРАЛ новый тип в комбобоксе, но карточка ещё не
    // перестроена. Единственный момент, когда прокрутка блокнота снимается
    // до изменения высоты ячейки (см. NotebookWidget::captureScrollAnchor).
    void cellTypeAboutToChange(const QString &cellId);
    // Пользователь правил Json-вид и изменил metadata/outputs/execution_count.
    // source идёт обычным путём (cellSourceEdited), но множественные поля
    // (metadata, outputs) одним текстом — этим сигналом.
    void cellJsonEdited(const QString &cellId);
    // Клик по бейджу ошибки: блокнот прокручивает карточку к плашке описания.
    void diagnosticBannerRevealRequested(const QString &cellId);
    // «Исправить» в плашке. Обработчик подключается на уровне блокнота
    // (пока может быть пустым — сигнал уже есть).
    void fixRequested(const QString &cellId, int line1Based, const QString &code);
    // Кнопки шапки.
    void runRequested(const QString &cellId);
    void moveUpRequested(const QString &cellId);
    void moveDownRequested(const QString &cellId);
    void deleteRequested(const QString &cellId);
    // Опционально: NotebookWidget (Этап 6) слушает для фокуса/поиска.
    void editorGainedFocus(const QString &cellId);
    void expandedChanged(const QString &cellId, bool expanded);

private slots:
    void onEditorTextChanged();
    void onEditorTextEdited();
    void onMarkdownViewDoubleClicked();
    void onTypeComboActivated(int index);
    void onEditLockToggled(bool unlocked);

private:
    // Применение правки Json-вида к тексту ячейки (source/metadata/outputs).
    void applyJsonEdits();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildUi();
    void buildHeader();
    void refreshHeader();
    void updateEditorVisibility();
    // Подписи пунктов комбобокса режима: «Код · expand_more» / «Json».
    void updateViewModeComboLabels();
    // Имя содержимого (функция/класс/первая строка) для подписи комбобокса.
    QString viewContentLabel() const;
    // Код/текст первом плана для бейджа диагностики (E0602 → «Ошибка E0602»).
    void setDiagnosticBadge(bool visible, const QString &code,
                            int severity = 1);
    void renderMarkdown();
    void updateTestGutterIcons();

    // Данные
    QString m_cellId;
    CellType m_type = CellType::Code;
    QString m_lastSource;        // для детекта «изменено извне»
    QJsonValue m_executionCount; // null или число (аналог In[n])
    int m_displayIndex = 0;
    DiagKind m_diagKind = DiagKind::Hidden;
    QString m_syntaxProblem;                 // непусто = ошибка синтаксиса
    int      m_diagSeverity = 1;   // уровень LSP последней показанной проблемы
    bool m_editorExpanded = false;
    bool m_mdEditing = false;
    bool m_suppressTextSignals = false;
    bool m_editUnlocked = false;              // защёлка правки (по умолчанию чтение)
    bool m_showSpaces = false;                // точки вместо пробелов в Json-виде
    bool m_moveUpAllowed = false;             // позиция позволяет ↑
    bool m_moveDownAllowed = false;           // позиция позволяет ↓
    ViewMode m_viewMode = ViewMode::Code;     // режим просмотра содержимого
    QJsonObject m_cellJson;                   // объект ячейки для режима Json
    QString m_cellJsonRaw;                    // дословный срез из файла ("" — нет)
    QString m_codeText;                       // исходник до ухода в Json
    bool m_loadingJson = false;               // идёт подстановка Json в редактор

    // Поля, изменённые в Json-виде (применяются в модель сигналом cellJsonEdited).
    QJsonObject m_pendingMetadata;
    QJsonArray  m_pendingOutputs;
    bool m_jsonLastError = false;

    // Компоновка
    QVBoxLayout *m_rootLayout = nullptr;
    QWidget *m_header = nullptr;
    QWidget *m_editorArea = nullptr;

    // Шапка
    QLabel *m_blockLabel = nullptr;
    // Бейдж диагностики в первом ряду шапки («Ошибка E0602»).
    QLabel *m_diagBadge = nullptr;
    QToolButton *m_diagFixBtn = nullptr;
    void setProblemLabel(const QString &code, int severity);

    // Синтаксические (от ast/SyntaxCheck) и прочие (LSP) проблемы храним
    // раздельно: источники приходят вразнобой и не должны затирать друг
    // друга. m_problems — их объединение в порядке показа.
    QVector<ProblemLine> m_syntaxProblems;
    QVector<ProblemLine> m_otherProblems;
    QVector<ProblemLine> m_problems;   // столбик под карточкой

    // Код принадлежит синтаксическому слою (E1xx от SyntaxCheck, E2xx от
    // CPython-парсера). Нужен, чтобы различить источники одной функции.
    // Пересобрать показ из двух слоёв (синтаксис + LSP).
    void rebuildProblemView();
    // Отрисовка объединённого списка (лейбл + столбик).
    void applyProblemView();
    // Пилюля тестов над списком проблем (и в чистой ячейке с тестами).
    void addTestPill(QVBoxLayout *layout);
    // Высоту столбика задаём сами: QScrollArea не пересчитывает её после
    // добавления строк, и вторая пилюля обрезается.
    void updateProblemAreaHeight();
    // Рамка карточки: красная / жёлтая / зелёная — по итогу тестирования.
    void updateCardBorder();
    // Контейнер списка проблем и сами строки (пересоздаются при каждом
    // обновлении: проблем бывает 0..N, заранее их число неизвестно).
    QWidget      *m_problemBox = nullptr;
    QScrollArea  *m_problemScroll = nullptr;
    QVector<QWidget *> m_problemRows;   // удаляются вместе с контейнером

    QString m_diagCode;
    int     m_diagLine = 0;
    bool    m_diagBadgeWired = false;
    QLabel *m_runStatusBadge = nullptr;
    // Статус последнего выполнения — часть сведений в пилюле тестирования.
    QString m_runStatusText;
    QString m_runStatusColor;
    // Вердикты прогона + пометка «устарело» (привязка к тексту объявления,
    // см. src/testguttermarks.h — логика вынесена ради тестируемости).
    TestGutter::Verdicts m_testVerdicts;
    // Помечает вердикты тестов устаревшими, если изменился текст их
    // объявления (вызывается из onEditorTextChanged).
    void markTestVerdictsStale();
    // 1-based строка → отметка гуттера (текущая раскладка для CodeEditor).
    QMap<int, CodeEditor::GutterMark> m_testMarks;
    QComboBox *m_typeCombo = nullptr;
    // Защёлка правки — сразу после комбобокса (согласовано с заказчиком).
    QToolButton *m_editLockBtn = nullptr;
    QToolButton *m_editToggle = nullptr;
    QToolButton *m_upBtn = nullptr;
    QToolButton *m_downBtn = nullptr;
    QToolButton *m_deleteBtn = nullptr;

    // Редактор
    CodeEditor *m_editor = nullptr;


    // Вывод и плашка
    OutputWidget *m_output = nullptr;
    QTextBrowser *m_markdownView = nullptr;
    QWidget *m_diagBanner = nullptr;
    QLabel *m_diagIcon = nullptr;
    QLabel *m_diagText = nullptr;
    QToolButton *m_diagClose = nullptr;
};

#endif // CELLWIDGET_H
