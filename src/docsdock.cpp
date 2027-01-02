// docsdock.cpp
#include "docsdock.h"

#include <QCloseEvent>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEngineHistory>
#include <QWebEnginePage>
#include <QWebEngineView>

#include "docslookup.h"
#include "idepanewidth.h"

namespace {

const char *kKeyArea  = "Docs/Area";

constexpr int kBarHeight = 26;

QSettings &ideSettings()
{
    static QSettings settings(QStringLiteral("PyTorchStudio"), QStringLiteral("IDE"));
    return settings;
}

// Страница, которая не выпускает браузер за пределы белого списка.
// Ссылки «наружу» честно уводим в системный браузер — пользователь не
// остаётся без результата, но и риск не растёт.
class GuardedPage : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

    std::function<void(const QUrl &)> onExternal;
    std::function<void(const QUrl &)> onBlocked;

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type,
                                 bool isMainFrame) override
    {
        Q_UNUSED(type);
        Q_UNUSED(isMainFrame);   // встроенный браузер однооконный

        // Служебные схемы (about:, data:) не трогаем.
        if (url.scheme() == QStringLiteral("about")
            || url.scheme() == QStringLiteral("data")) {
            return true;
        }
        if (DocsLookup::isAllowedUrl(url.toString()))
            return true;

        if (onExternal)
            onExternal(url);
        return false;
    }
};

} // namespace

DocsDock::DocsDock(QWidget *parent)
    : QDockWidget(tr("Документация"), parent)
{
    setObjectName(QStringLiteral("docsDock"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    setFeatures(QDockWidget::DockWidgetMovable
                | QDockWidget::DockWidgetFloatable
                | QDockWidget::DockWidgetClosable);

    // Ширина СТРОГО как у панели ИИ-чата — см. IdePaneWidth.
    applyFixedPaneWidth();

    // Содержимое строится лениво (см. buildUiIfNeeded): пока кнопку 🎲 не
    // нажали, WebEngine не поднимается вовсе.
}

DocsDock::~DocsDock()
{
    // WebEngine-профиль должен умереть раньше QApplication:
    // явно удаляем страницу, пока жив контроллер.
    if (m_view)
        m_view->setPage(nullptr);
}

void DocsDock::buildUiIfNeeded()
{
    if (m_view)
        return;

    auto *content = new QWidget(this);
    m_root = new QVBoxLayout(content);
    m_root->setContentsMargins(0, 0, 0, 0);
    m_root->setSpacing(0);

    // --- Панель навигации ------------------------------------------------
    auto *bar = new QWidget(content);
    bar->setObjectName(QStringLiteral("docsNavBar"));
    bar->setFixedHeight(kBarHeight);
    bar->setStyleSheet(QStringLiteral(
        "QWidget#docsNavBar { background: #eff0f1; border-bottom: 1px solid #d7d9db; }"
        "QToolButton { border: none; border-radius: 4px; color: #232629; font-size: 13px; }"
        "QToolButton:hover { background: #e0e2e4; }"
        "QToolButton:disabled { color: #a9adb1; }"
        "QLabel#docsSource { color: #5b6066; font-size: 11px; }"));

    auto *barLay = new QHBoxLayout(bar);
    barLay->setContentsMargins(6, 0, 8, 0);
    barLay->setSpacing(2);

    auto makeButton = [bar](const QString &text, const QString &tip) {
        auto *b = new QToolButton(bar);
        b->setText(text);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        b->setFixedSize(22, 22);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };

    m_back = makeButton(QStringLiteral("←"), QStringLiteral("Назад"));
    m_forward = makeButton(QStringLiteral("→"), QStringLiteral("Вперёд"));
    m_reload = makeButton(QStringLiteral("⟳"), QStringLiteral("Обновить"));

    m_sourceLabel = new QLabel(bar);
    m_sourceLabel->setObjectName(QStringLiteral("docsSource"));
    m_sourceLabel->setText(QStringLiteral("Документация"));

    barLay->addWidget(m_back);
    barLay->addWidget(m_forward);
    barLay->addWidget(m_reload);
    barLay->addSpacing(6);
    barLay->addWidget(m_sourceLabel, 1);

    // --- Браузер ---------------------------------------------------------
    m_view = new QWebEngineView(content);
    auto *page = new GuardedPage(m_view);
    page->onExternal = [this](const QUrl &url) {
        // Ссылка за пределы белого списка — в системный браузер.
        QDesktopServices::openUrl(url);
    };
    m_view->setPage(page);

    m_root->addWidget(bar);
    m_root->addWidget(m_view, 1);
    setWidget(content);

    connect(m_back, &QToolButton::clicked, m_view, &QWebEngineView::back);
    connect(m_forward, &QToolButton::clicked, m_view, &QWebEngineView::forward);
    connect(m_reload, &QToolButton::clicked, m_view, &QWebEngineView::reload);

    connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
        Q_UNUSED(ok);
        updateNavState();
    });

    updateNavState();
}

void DocsDock::applyFixedPaneWidth()
{
    resize(IdePaneWidth::kPaneWidth, height());

    QMainWindow *mw = qobject_cast<QMainWindow*>(parentWidget());
    if (!mw || !mw->dockWidgetArea(this))
        return;

    setMinimumWidth(IdePaneWidth::kPaneWidth);
    setMaximumWidth(IdePaneWidth::kPaneWidth);

    // Поиск и документация делят правую область: вторую панель убираем,
    // иначе обе сжимались бы вдвое и требование «строго как у чата» рушилось.
    const auto docks = mw->findChildren<QDockWidget*>();
    for (QDockWidget *other : docks) {
        if (other == this || !other->isVisible())
            continue;
        const QString name = other->objectName();
        if (name == QStringLiteral("docsDock") || name == QStringLiteral("projectSearchDock"))
            other->hide();
    }

    mw->resizeDocks({this}, {IdePaneWidth::kPaneWidth}, Qt::Horizontal);
}

void DocsDock::activate()
{
    buildUiIfNeeded();

    QMainWindow *mw = qobject_cast<QMainWindow*>(parentWidget());
    if (mw && !mw->dockWidgetArea(this)) {
        const int savedArea = ideSettings().value(QString::fromLatin1(kKeyArea),
                                                  int(Qt::RightDockWidgetArea)).toInt();
        const Qt::DockWidgetArea area = (savedArea == int(Qt::LeftDockWidgetArea))
                                            ? Qt::LeftDockWidgetArea
                                            : Qt::RightDockWidgetArea;
        mw->addDockWidget(area, this);
    }

    show();
    raise();

    // После показа: до него QMainWindow ещё не разложил доки.
    applyFixedPaneWidth();
    QTimer::singleShot(0, this, [this]() { applyFixedPaneWidth(); });
}

void DocsDock::open(const QString &url, const QString &source)
{
    buildUiIfNeeded();
    activate();

    m_sourceLabel->setText(source.isEmpty()
                               ? QStringLiteral("Документация")
                               : QStringLiteral("Документация: %1").arg(source));

    // Пустой адрес — вызывающая сторона не смогла определить символ.
    // Не грузим постороннюю страницу, показываем пояснение.
    if (url.isEmpty()) {
        showMessage(QStringLiteral("Не удалось определить символ под курсором. "
                                   "Выделите слово в редакторе или введите запрос "
                                   "в поле поиска и нажмите 🎲."),
                    source);
        return;
    }

    if (!DocsLookup::isAllowedUrl(url)) {
        // Не пускаем внутрь — отдаём системному браузеру, а в панели
        // оставляем пояснение, чтобы действие не выглядело «ничем».
        m_sourceLabel->setText(QStringLiteral("Открыто во внешнем браузере: %1").arg(source));
        QDesktopServices::openUrl(QUrl(url));
        emit blockedUrlRequested(url);
        return;
    }

    loadAllowed(QUrl(url));
}

void DocsDock::showMessage(const QString &text, const QString &source)
{
    buildUiIfNeeded();
    activate();

    if (!source.isEmpty())
        m_sourceLabel->setText(QStringLiteral("Документация: %1").arg(source));
    else
        m_sourceLabel->setText(QStringLiteral("Документация"));

    if (!m_view)
        return;

    // Текст экранируем, а переносы строк переводим в <br>: заметка приходит
    // из DocsLookup обычным текстом, но читать сплошной абзац неудобно.
    QString safe = text.toHtmlEscaped();
    safe.replace(QLatin1String("\n"), QLatin1String("<br>"));

    const QString html = QStringLiteral(
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
        "<style>"
        "body { font-family: sans-serif; background: #fafafa; color: #232629;"
        "       margin: 0; padding: 40px; }"
        ".card { max-width: 640px; margin: 60px auto; background: #ffffff;"
        "        border: 1px solid #d7d9db; border-radius: 10px; padding: 28px 32px; }"
        "h2 { font-size: 16px; margin: 0 0 12px 0; font-weight: 600; }"
        "p { font-size: 13px; line-height: 1.6; margin: 0; color: #5b6066; }"
        "</style></head><body><div class=\"card\">"
        "<h2>Документация не найдена</h2><p>%1</p>"
        "</div></body></html>").arg(safe);

    m_view->setHtml(html);
    updateNavState();
}

void DocsDock::loadAllowed(const QUrl &url)
{
    if (!m_view)
        return;
    m_view->load(url);
}

void DocsDock::updateNavState()
{
    if (!m_view)
        return;
    if (m_back)
        m_back->setEnabled(m_view->history()->canGoBack());
    if (m_forward)
        m_forward->setEnabled(m_view->history()->canGoForward());
}

void DocsDock::saveState() const
{
    QSettings &s = ideSettings();
    Qt::DockWidgetArea area = Qt::RightDockWidgetArea;
    if (QMainWindow *mw = qobject_cast<QMainWindow*>(parentWidget()))
        area = mw->dockWidgetArea(const_cast<DocsDock*>(this));
    s.setValue(QString::fromLatin1(kKeyArea), int(area));
}

void DocsDock::closeEvent(QCloseEvent *event)
{
    saveState();
    QDockWidget::closeEvent(event);
}
