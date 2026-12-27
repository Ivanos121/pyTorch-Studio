#pragma once
#include "stacktablehandler.h"

#include <QPlainTextEdit>
#include <QProcess>
#include <QSplitter>
#include <QWidget>
#include <QFont>

#include <KPluginMetaData>
#include <KPluginFactory>
#include <KParts/ReadOnlyPart>
#include <KParts/Part>

// Предварительное объявление классов KDE, чтобы не тащить тяжелые инклуды в заголовок
namespace KParts { class ReadOnlyPart; }

namespace Ui {
class panel_other;
}

class panel_other : public QWidget
{
    Q_OBJECT
public:
    explicit panel_other(QWidget *parent = nullptr);
    ~panel_other();
    void appendTrainingLog(const QString &text);
    void setSingleTerminalMode(bool onlyLeftTerminal);
    void sendInputToTerminal(const QString &text);
    void setDebugAction(QAction *action);
    void setCallStackData(const QList<StackFrame> &frames);
    void updateErrorTable(const QString &filePath, const QStringList &errorLines);
    void addErrorRow(const QString &filePath, const QString &code, const QString &line, const QString &description);
    void clearErrorsForFile(const QString &filePath);
    enum DisplayMode
    {
        TerminalMode,
        DebugMode,
        TrainingMode
    };
    void activateMode(DisplayMode mode, QSplitter *mainVerticalSplitter);

    // Текущий режим панели (нужен главному окну для корректного пересчёта высоты).
    DisplayMode currentMode() const { return m_currentMode; }

    // Рекомендуемые границы высоты панели в обычном (терминальном) режиме.
    static constexpr int kTerminalDefaultHeight = 250;
    static constexpr int kTerminalMinHeight     = 150;
    static constexpr int kTerminalMaxHeight     = 320;

    Ui::panel_other *ui;

public slots:
    void onDebugModeTriggered(bool checked);

signals:
    void fileNavigationRequested(const QString &filePath, int lineNumber);
    void errorItemDoubleClicked(const QString &filePath, int lineNumber);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:

private slots:
    void onReplReadyRead();

private:
    KParts::ReadOnlyPart *m_terminalPart1;
    QPlainTextEdit *m_replEdit;
    QProcess *m_replProcess;
    int m_splitterMode = 0;
    StackTableHandler *m_stackHandler = nullptr;
    int m_lastValidHeight = 600;
    DisplayMode m_currentMode = TerminalMode;

    // Локальный шрифт левого терминала (не трогает системные профили Konsole).
    QFont m_termFont;
    // Применяет m_termFont к Konsole::TerminalDisplay(ам) внутри парта.
    void applyTerminalFont();
};
