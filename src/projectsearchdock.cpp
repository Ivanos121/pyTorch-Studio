// projectsearchdock.cpp
#include "projectsearchdock.h"

#include <QCloseEvent>
#include <QMainWindow>
#include <QSettings>
#include <QTimer>

#include "idepanewidth.h"
#include "projectsearchpanel.h"

namespace {

// Ключи в QSettings. ASCII по правилам KDE: имена групп и ключей — латиницей,
// иначе они «переезжают» между кодировками при переносе конфига.
const char *kKeyVisible = "ProjectSearch/Visible";
const char *kKeyArea    = "ProjectSearch/Area";

QSettings &ideSettings()
{
    static QSettings settings(QStringLiteral("PyTorchStudio"), QStringLiteral("IDE"));
    return settings;
}

} // namespace

ProjectSearchDock::ProjectSearchDock(QWidget *parent)
    : QDockWidget(tr("Поиск по проекту"), parent)
{
    setObjectName(QStringLiteral("projectSearchDock"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    setFeatures(QDockWidget::DockWidgetMovable
                | QDockWidget::DockWidgetFloatable
                | QDockWidget::DockWidgetClosable);

    m_panel = new ProjectSearchPanel(this);
    setWidget(m_panel);

    // Ширина СТРОГО как у панели ИИ-чата (IdePaneWidth::kPaneWidth).
    // Раньше здесь стоял свой минимум 280, и при переключении
    // «поиск ↔ чат ↔ документация» правая половина окна прыгала.
    applyFixedPaneWidth();

    connect(m_panel, &ProjectSearchPanel::revealRequested,
            this, &ProjectSearchDock::revealRequested);
    connect(m_panel, &ProjectSearchPanel::closeRequested,
            this, &QWidget::close);
}

ProjectSearchDock::~ProjectSearchDock() = default;

// Кладёт панель в правую область и жёстко закрепляет ширину.
// QDockWidget в плавающем/свёрнутом состоянии ширину меняет сам, поэтому
// min/max ставим только когда док пристёгнут к QMainWindow.
void ProjectSearchDock::applyFixedPaneWidth()
{
    resize(IdePaneWidth::kPaneWidth, height());

    QMainWindow *mw = qobject_cast<QMainWindow*>(parentWidget());
    if (!mw || !mw->dockWidgetArea(this))
        return;

    // Ширина правой области = ширина дока + его собственные рамки.
    // setFixedWidth на самом доке конфликтует с раскладкой QMainWindow
    // (она сама распределяет место), поэтому фиксируем через min/max,
    // совпадающие между собой, и resizeDocks.
    setMinimumWidth(IdePaneWidth::kPaneWidth);
    setMaximumWidth(IdePaneWidth::kPaneWidth);

    // Панель поиска и документация занимают одну и ту же правую область.
    // Если открыт док документации, он делит область с поиском и обе
    // сжимались бы вдвое — поэтому вторую панель убираем.
    const auto docks = mw->findChildren<QDockWidget*>();
    for (QDockWidget *other : docks) {
        if (other == this || !other->isVisible())
            continue;
        const QString name = other->objectName();
        if (name == QStringLiteral("docsDock") || name == QStringLiteral("projectSearchDock"))
            other->hide();
    }

    // QMainWindow раскладывает доки по resizeDocks — самый надёжный способ
    // задать «ровно столько пикселей» для горизонтальной области.
    mw->resizeDocks({this}, {IdePaneWidth::kPaneWidth}, Qt::Horizontal);
}

void ProjectSearchDock::activate(const QString &selectedText)
{
    QMainWindow *mw = qobject_cast<QMainWindow*>(parentWidget());

    if (!m_activatedOnce) {
        m_activatedOnce = true;

        // Первый показ: правая область по умолчанию (требование «справа,
        // но с возможностью перенести влево»). Если пользователь уже двигал
        // док в прошлой сессии — restoreState() вернёт его область.
        if (mw && !mw->dockWidgetArea(this)) {
            const int savedArea = ideSettings().value(QString::fromLatin1(kKeyArea),
                                                      int(Qt::RightDockWidgetArea)).toInt();
            const Qt::DockWidgetArea area = (savedArea == int(Qt::LeftDockWidgetArea))
                                                ? Qt::LeftDockWidgetArea
                                                : Qt::RightDockWidgetArea;
            mw->addDockWidget(area, this);
        }
    }

    m_panel->activate(selectedText);
    show();
    raise();

    // Ширину закрепляем ПОСЛЕ показа: до него QMainWindow ещё не разложил
    // доки, и resizeDocks посчитал бы её по нулевой геометрии.
    applyFixedPaneWidth();
    QTimer::singleShot(0, this, [this]() { applyFixedPaneWidth(); });
}

void ProjectSearchDock::setProjectRoot(const QString &root)
{
    m_panel->setProjectRoot(root);
}

void ProjectSearchDock::setDarkTheme(bool dark)
{
    m_panel->setDarkTheme(dark);
}

void ProjectSearchDock::setQuery(const QString &text)
{
    // Запрос из строки меню: панель сама покажет/обновит результаты.
    if (m_panel)
        m_panel->setQuery(text);
}

void ProjectSearchDock::saveState() const
{
    QSettings &s = ideSettings();
    s.setValue(QString::fromLatin1(kKeyVisible), isVisible());

    Qt::DockWidgetArea area = Qt::RightDockWidgetArea;
    if (QMainWindow *mw = qobject_cast<QMainWindow*>(parentWidget()))
        area = mw->dockWidgetArea(const_cast<ProjectSearchDock*>(this));
    s.setValue(QString::fromLatin1(kKeyArea), int(area));
}

void ProjectSearchDock::restoreState()
{
    // Ширина больше не хранится: она общая для всех правых панелей и
    // задаётся IdePaneWidth::kPaneWidth. Сохраняем только область.
    applyFixedPaneWidth();

    // Видимость сознательно НЕ восстанавливаем автоматически: панель поиска
    // при старте IDE поверх редактора — это навязывание. Пользователь
    // откроет её Ctrl+Shift+F, и она встанет в свою прежнюю область.
    hide();
}

void ProjectSearchDock::closeEvent(QCloseEvent *event)
{
    saveState();
    QDockWidget::closeEvent(event);
}
