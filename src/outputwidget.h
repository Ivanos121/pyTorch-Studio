// outputwidget.h
#ifndef OUTPUTWIDGET_H
#define OUTPUTWIDGET_H

// =========================================================================
// OutputWidget — блок вывода одной ячейки блокнота.
//
// Показывает всё, что Jupyter кладёт в cell.outputs:
//   * stream        — stdout / stderr (моноширинно, stderr красноватым);
//   * execute_result/display_data — text/plain, text/html (Pandas → таблица),
//                     text/markdown, image/png;
//   * error         — трейсбек с ANSI-кодами (вырезаются, имя исключения
//                     выделяется).
//
// Виджет самодостаточен: только отображение. Кто и когда его заполняет —
// NotebookExecutor (Этап 7) при прогоне или NotebookWidget при загрузке .ipynb.
// Свёрнутость управляется снаружи (setCollapsed), заголовок «Выполнено /
// Python 3 / Стр N/M / Развернуть» собирается здесь же по данным модели.
//
// Высота: как у ячейки — под контент, но не выше m_maxHeight (внутри —
// собственный QScrollArea с вертикальным скроллбаром).
// =========================================================================

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QWidget>

class QLabel;
class QScrollArea;
class QTextBrowser;
class QToolButton;
class QVBoxLayout;

class OutputWidget : public QWidget
{
    Q_OBJECT

public:
    enum class Status {
        None,       // ещё не выполнялось
        Running,    // выполняется сейчас
        Ok,         // выполнилось без ошибки
        Error,      // упало
    };

    explicit OutputWidget(QWidget *parent = nullptr);
    ~OutputWidget() override;

    // --- Заполнение из Jupyter-модели -------------------------------------
    // Полная замена вывода массивом outputs (как в .ipynb). Внутри — очистка
    // и последовательный рендер всех элементов.
    void setOutputs(const QJsonArray &outputs);

    // Добавление одного элемента вывода по мере выполнения
    // (NotebookExecutor вызывает по сигналу из nb_runner.py).
    void appendOutput(const QJsonObject &output);

    // Программная вставка текста (для stdout-потока).
    void appendStdout(const QString &text);
    void appendStderr(const QString &text);

    // Состояние и подпись «выполняется / упало». statusText — короткая
    // строка вроде "AssertionError: ..." (необязательно).
    void setStatus(Status status, const QString &statusText = QString());
    Status status() const { return m_status; }

    // Сколько строк занимает вывод (для заголовка «Стр N/M»).
    void setLineInfo(int currentLine, int totalLines);

    // Метка исполнения "Python 3" / "In [4]".
    void setExecutionCaption(const QString &text);

    // --- Управление видимостью -------------------------------------------
    bool isEmpty() const;                 // нет ни одного блока вывода
    void clear();

    // Свёрнут ли вывод. Свёрнутый — виден только заголовок.
    void setCollapsed(bool collapsed);
    bool isCollapsed() const { return m_collapsed; }

    // «Развернуть» — снять внутренний лимит высоты (показать всё).
    void setExpanded(bool expanded);
    bool isExpanded() const { return m_expanded; }

    // Максимальная высота свёрнутого/развёрнутого вывода.
    void setMaxHeight(int px) { m_maxHeight = qMax(80, px); updateHeight(); }
    int  maxHeight() const { return m_maxHeight; }

    // Пересчитать высоту под контент (вызывается после каждого рендера).
    void updateHeight();

signals:
    // Пользователь нажал «Развернуть / Свернуть» в заголовке.
    void expandToggled(bool expanded);
    // Пользователь нажал «Свернуть» на самом блоке.
    void collapseRequested();

private slots:
    void onHeaderClicked();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void ensureHeader();
    void addHtmlBlock(const QString &html, bool plainFallback = false);
    void addPlainBlock(const QString &text, bool isStderr);
    void addErrorMessage(const QString &ename, const QString &evalue,
                         const QString &traceback);
    void appendOutputHelper(const QJsonObject &obj);
    void rebuildFromBlocks();
    void updateHeader();
    static QString stripAnsi(const QString &text);

    Status m_status = Status::None;
    QString m_statusText;
    bool m_collapsed = true;     // по умолчанию свёрнут: «Выполнено» без мусора
    bool m_expanded = false;     // лимит высоты снят?
    int  m_maxHeight = 300;
    int  m_currentLine = 0;
    int  m_totalLines = 0;
    QString m_executionCaption = QStringLiteral("Python 3");
    int m_blockCount = 0;        // сколько блоков (для isEmpty)

    // Виджеты заголовка (появляются после первого вывода).
    QWidget *m_headerWidget = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_captionLabel = nullptr;
    QLabel *m_linesLabel = nullptr;
    QToolButton *m_expandBtn = nullptr;

    QWidget *m_body = nullptr;
    QVBoxLayout *m_bodyLayout = nullptr;
    QScrollArea *m_bodyScroll = nullptr;
    QVBoxLayout *m_rootLayout = nullptr;
};

#endif // OUTPUTWIDGET_H
