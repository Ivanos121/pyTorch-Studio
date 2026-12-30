#include "aisessionspage.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QFrame>
#include <QMessageBox>
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <algorithm>

namespace {
const char *kBorder = "#d8dee4";
const char *kText   = "#334155";
const char *kMuted  = "#64748b";
const char *kPaneBg = "#ffffff";
const char *kHover  = "#f1f5f9";

const char *kMono = "font-family:'JetBrains Mono',monospace;";

// Стиль «плоской» строки-кнопки (группы, «+ New Session», «Load More…»).
QString flatRowStyle()
{
    return QStringLiteral(
        "QToolButton { border:none; background:transparent; color:%1;"
        " %2 font-size:12px; text-align:left; padding:6px 4px; }"
        "QToolButton:hover { background:%3; border-radius:4px; }")
        .arg(QLatin1String(kText), QLatin1String(kMono), QLatin1String(kHover));
}

// Значок корзины рисуем вектором: символы вроде 🗑/⧉ зависят от шрифта и
// «прыгают» по базовой линии. Цвет задаётся явно, чтобы иконка совпадала
// с приглушённым текстом строки.
QIcon trashIcon(const QColor &color)
{
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    // Крышка и ручка.
    p.drawLine(QPointF(7, 10), QPointF(25, 10));
    p.drawLine(QPointF(13, 10), QPointF(13, 7));
    p.drawLine(QPointF(19, 10), QPointF(19, 7));
    p.drawLine(QPointF(13, 7), QPointF(19, 7));
    // Боковые стенки.
    p.drawLine(QPointF(9, 10), QPointF(10.5, 25));
    p.drawLine(QPointF(23, 10), QPointF(21.5, 25));
    // Дно.
    p.drawLine(QPointF(10.5, 25), QPointF(21.5, 25));
    // Рёбра.
    p.drawLine(QPointF(14, 14), QPointF(14, 21));
    p.drawLine(QPointF(18, 14), QPointF(18, 21));
    p.end();

    return QIcon(pm);
}
} // namespace

// ---------------------------------------------------------------------------
//  Относительное время: «16 minutes ago», «21 hours ago», «2 days ago».
//  Формат повторяет OpenCode, чтобы макет совпадал 1:1.
// ---------------------------------------------------------------------------
QString AiSessionsPage::formatRelative(const QDateTime &when)
{
    if (!when.isValid()) return QString();

    const qint64 secs = when.secsTo(QDateTime::currentDateTimeUtc());
    if (secs < 60) return QStringLiteral("just now");

    const qint64 mins = secs / 60;
    if (mins < 60)
        return mins == 1 ? QStringLiteral("1 minute ago")
                         : QStringLiteral("%1 minutes ago").arg(mins);

    const qint64 hours = mins / 60;
    if (hours < 24)
        return hours == 1 ? QStringLiteral("1 hour ago")
                          : QStringLiteral("%1 hours ago").arg(hours);

    const qint64 days = hours / 24;
    if (days < 30)
        return days == 1 ? QStringLiteral("1 day ago")
                         : QStringLiteral("%1 days ago").arg(days);

    const qint64 months = days / 30;
    return months == 1 ? QStringLiteral("1 month ago")
                       : QStringLiteral("%1 months ago").arg(months);
}

AiSessionsPage::AiSessionsPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("aiSessionsPage"));
    setStyleSheet(QStringLiteral("QWidget#aiSessionsPage { background:%1; }")
                      .arg(QLatin1String(kPaneBg)));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Подсказка «пусто» создаётся ДО scroll-area и не входит в раскладку
    // контента (иначе принимается за элемент scroll и ломает раскладку).
    m_emptyHint = new QLabel(this);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; %2 font-size:11px; padding:24px 8px; }")
        .arg(QLatin1String(kMuted), QLatin1String(kMono)));
    m_emptyHint->hide();

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("aiSessionsScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background:%1; border:none; }"
        "QScrollArea > QWidget > QWidget { background:%1; }")
        .arg(QLatin1String(kPaneBg)));

    m_content = new QWidget(m_scroll);
    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(10, 8, 10, 12);
    m_contentLayout->setSpacing(2);
    m_scroll->setWidget(m_content);
    root->addWidget(m_scroll, 1);
}

void AiSessionsPage::setProjectRoot(const QString &root)
{
    m_projectRoot = root.isEmpty() ? QString() : QDir::cleanPath(root);
    this->rebuild();
}

void AiSessionsPage::setSessions(const QList<AiSessionInfo> &sessions)
{
    m_sessions = sessions;

    // Новые сверху.
    std::sort(m_sessions.begin(), m_sessions.end(),
              [](const AiSessionInfo &a, const AiSessionInfo &b) {
                  return a.updatedAt > b.updatedAt;
              });

    // Сбрасываем «показать ещё» и раскрытые группы — список мог смениться.
    m_visibleInProject = m_pageSize;
    m_expandedDirs.clear();
    this->rebuild();
}

void AiSessionsPage::setEmptyHint(const QString &text)
{
    if (m_emptyHint) m_emptyHint->setText(text);
}

// ---------------------------------------------------------------------------
//  Перестроение списка
// ---------------------------------------------------------------------------
void AiSessionsPage::rebuild()
{
    if (!m_contentLayout) return;

    // Удаляем всё из раскладки контента. Строки владеются m_content, удаляем
    // их немедленно (delete, не deleteLater), чтобы при следующем rebuild
    // не оставалось «мёртвых» кнопок и «Load More» не дублировался.
    // Освобождаем только «лишние» элементы раскладки: все, КРОМЕ подсказки
    // «пусто» (она не должна попадать в раскладку контента вообще).
    while (QLayoutItem *item = m_contentLayout->takeAt(0)) {
        const bool isHint = item->widget() && item->widget() == m_emptyHint;
        if (QWidget *w = item->widget(); w && !isHint) {
            w->setParent(nullptr);
            delete w;
        }
        delete item;
    }

    if (m_sessions.isEmpty()) {
        // Стартовый набор показываем и для пустого списка: экран не должен
        // «пропадать» (не остаётся ни «+ New Session», ни «Startup Project»,
        // ни «New Session in Directory…») — именно это выглядело как
        // «нет стартовых страниц» после открытия файла.
        this->rebuildPrimaryAction();

        this->rebuildProjectHint();

        if (m_emptyHint) {
            if (m_emptyHint->text().isEmpty())
                m_emptyHint->setText(QStringLiteral("Сессий пока нет.\n"
                                                    "Начните новую сессию выше."));
            m_contentLayout->addWidget(m_emptyHint);
            m_emptyHint->show();
        }
        m_contentLayout->addStretch(1);
    } else {
        if (m_emptyHint) m_emptyHint->hide();

        // --- «+   New Session» всегда сверху -----------------------------
        // Раньше создание сессии было доступно только внутри группы
        // «Startup Project», т.е. лишь когда в проекте уже есть сессии, —
        // и после «+ Add Chat» (пустой чат) нажать было нечего.
        this->rebuildPrimaryAction();

        // Группировка по cwd, сохраняя порядок первого появления.
        QList<QString> order;
        QHash<QString, QList<AiSessionInfo>> byDir;
        for (const AiSessionInfo &s : std::as_const(m_sessions)) {
            const QString dir = QDir::cleanPath(s.cwd);
            if (!byDir.contains(dir)) order << dir;
            byDir[dir] << s;
        }

        const bool hasProject = !m_projectRoot.isEmpty() && byDir.contains(m_projectRoot);

        if (hasProject) {
            const QList<AiSessionInfo> projectItems = byDir.value(m_projectRoot);
            // --- Заголовок группы «Startup Project (/path)» ---
            auto *header = new QWidget(m_content);
            auto *hl = new QHBoxLayout(header);
            hl->setContentsMargins(4, 4, 4, 4);
            hl->setSpacing(6);

            auto *chev = new QToolButton(header);
            chev->setText(QStringLiteral("⌄"));
            chev->setStyleSheet(QStringLiteral(
                "QToolButton { border:none; background:transparent; color:%1; }")
                .arg(QLatin1String(kMuted)));
            auto *lbl = new QLabel(QStringLiteral("Startup Project (%1)").arg(m_projectRoot),
                                   header);
            lbl->setStyleSheet(QStringLiteral("QLabel { color:%1; %2 font-size:12px; }")
                                   .arg(QLatin1String(kText), QLatin1String(kMono)));
            hl->addWidget(chev, 0);
            hl->addWidget(lbl, 1);
            m_contentLayout->addWidget(header);

            // --- «+ New Session in <имя проекта>» ---
            auto *newBtn = new QToolButton(m_content);
            newBtn->setText(QStringLiteral("+   New Session in %1")
                                .arg(QFileInfo(m_projectRoot).fileName()));
            newBtn->setCursor(Qt::PointingHandCursor);
            newBtn->setStyleSheet(flatRowStyle());
            const QString dir = m_projectRoot;
            connect(newBtn, &QToolButton::clicked, this, [this, dir]() {
                emit newSessionRequested(dir);
            });
            m_contentLayout->addWidget(newBtn);

            this->addGroup(m_projectRoot, projectItems, true, m_visibleInProject);

            // --- «Load More…» ---
            if (projectItems.size() > m_visibleInProject) {
                auto *more = new QToolButton(m_content);
                more->setText(QStringLiteral("Load More…"));
                more->setCursor(Qt::PointingHandCursor);
                more->setStyleSheet(QStringLiteral(
                    "QToolButton { border:none; background:transparent; color:%1;"
                    " %2 font-size:12px; padding:8px; }"
                    "QToolButton:hover { color:%3; }")
                    .arg(QLatin1String(kText), QLatin1String(kMono),
                         QLatin1String(kMuted)));
                connect(more, &QToolButton::clicked, this, &AiSessionsPage::onLoadMore);
                m_contentLayout->addWidget(more, 0, Qt::AlignHCenter);
            }
        } else if (!m_projectRoot.isEmpty()) {
            // Корень есть, а сессий в нём нет: заголовок «Startup Project»
            // всё равно показываем, чтобы экран выглядел одинаково
            // независимо от того, есть ли уже сессии (раньше шапка исчезала).
            this->rebuildProjectHint();
        }

        // --- Прочие каталоги: свернуты («> /path») или раскрыты ---
        for (const QString &dir : std::as_const(order)) {
            if (hasProject && dir == m_projectRoot) continue;
            this->addGroup(dir, byDir.value(dir), m_expandedDirs.contains(dir),
                           m_pageSize);
        }

        m_contentLayout->addStretch(1);
    }

    // --- Разделитель + «New Session in Directory…» (всегда внизу) ---
    auto *sep = new QFrame(m_content);
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet(QStringLiteral("QFrame { color:%1; }").arg(QLatin1String(kBorder)));
    m_contentLayout->addWidget(sep);

    auto *dirBtn = new QToolButton(m_content);
    dirBtn->setText(QStringLiteral("📁  New Session in Directory…"));
    dirBtn->setCursor(Qt::PointingHandCursor);
    dirBtn->setStyleSheet(flatRowStyle());
    connect(dirBtn, &QToolButton::clicked, this, &AiSessionsPage::onCreateInDirectory);
    m_contentLayout->addWidget(dirBtn);
}

// ---------------------------------------------------------------------------
//  Одна группа сессий. expanded=false → строка «> /path» (свёрнуто).
// ---------------------------------------------------------------------------
void AiSessionsPage::addGroup(const QString &cwd, const QList<AiSessionInfo> &items,
                              bool expanded, int limit)
{
    if (!expanded) {
        auto *row = new QToolButton(m_content);
        row->setText(QStringLiteral(">   %1").arg(cwd));
        row->setCursor(Qt::PointingHandCursor);
        row->setStyleSheet(flatRowStyle());
        const QString dir = cwd;
        connect(row, &QToolButton::clicked, this, [this, dir]() {
            if (!m_expandedDirs.contains(dir)) m_expandedDirs << dir;
            this->rebuild();
        });
        m_contentLayout->addWidget(row);
        return;
    }

    const int shown = qMin(limit, items.size());
    for (int i = 0; i < shown; ++i) {
        const AiSessionInfo &s = items.at(i);

        auto *row = new QWidget(m_content);
        row->setObjectName(QStringLiteral("aiSessionRow"));
        row->setStyleSheet(QStringLiteral(
            "QWidget#aiSessionRow { border-radius:4px; }"
            "QWidget#aiSessionRow:hover { background:%1; }")
            .arg(QLatin1String(kHover)));

        auto *rl = new QHBoxLayout(row);
        rl->setContentsMargins(6, 3, 6, 3);
        rl->setSpacing(8);

        const QString fullTitle = s.title.isEmpty() ? QStringLiteral("(без названия)")
                                                    : s.title;
        QString shownTitle = fullTitle;
        if (shownTitle.size() > 34)
            shownTitle = shownTitle.left(32) + QStringLiteral("…");

        auto *title = new QToolButton(row);
        title->setText(shownTitle);
        title->setCursor(Qt::PointingHandCursor);
        title->setToolTip(fullTitle);
        title->setAutoRaise(true);
        title->setStyleSheet(QStringLiteral(
            "QToolButton { border:none; background:transparent; color:%1;"
            " %2 font-size:12px; text-align:left; padding:1px 2px; }"
            "QToolButton:hover { color:%3; text-decoration:underline; }")
            .arg(QLatin1String(kText), QLatin1String(kMono), QLatin1String(kMuted)));

        auto *when = new QLabel(formatRelative(s.updatedAt), row);
        when->setStyleSheet(QStringLiteral("QLabel { color:%1; %2 font-size:11px; }")
                                .arg(QLatin1String(kMuted), QLatin1String(kMono)));

        // Корзина справа: удаляет именно эту сессию. Раньше здесь стояла
        // «▤» — открытие, но открывать теперь можно кликом по названию.
        auto *delIcon = new QToolButton(row);
        delIcon->setIcon(trashIcon(QColor(QLatin1String(kMuted))));
        delIcon->setIconSize(QSize(13, 13));
        delIcon->setToolButtonStyle(Qt::ToolButtonIconOnly);
        delIcon->setAutoRaise(true);
        delIcon->setCursor(Qt::PointingHandCursor);
        delIcon->setToolTip(QStringLiteral("Удалить сессию"));
        delIcon->setStyleSheet(QStringLiteral(
            "QToolButton { border:none; background:transparent; padding:2px; }"
            "QToolButton:hover { background:%1; border-radius:4px; }")
            .arg(QLatin1String(kHover)));

        rl->addWidget(title, 1);
        rl->addWidget(when, 0);
        rl->addWidget(delIcon, 0);

        // Клик по названию (или двойной клик по строке) открывает сессию.
        const AiSessionInfo info = s;
        connect(title, &QToolButton::clicked, this, [this, info]() {
            emit this->sessionActivated(info.id);
        });
        // Корзина: подтверждение обязательно — сессия удаляется безвозвратно.
        connect(delIcon, &QToolButton::clicked, this, [this, info]() {
            const QString name = info.title.isEmpty() ? QStringLiteral("(без названия)")
                                                      : info.title;
            const auto answer = QMessageBox::question(
                this, QStringLiteral("Удалить сессию"),
                QStringLiteral("Удалить сессию «%1»?\nДействие необратимо.").arg(name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes) return;

            // Убираем локально сразу: даже если агент ответит ошибкой,
            // список не должен показывать «удалённую» строку.
            for (int i = this->m_sessions.size() - 1; i >= 0; --i) {
                if (this->m_sessions.at(i).id == info.id) this->m_sessions.removeAt(i);
            }
            emit this->sessionDeleteRequested(info.id);
            this->rebuild();
        });

        m_contentLayout->addWidget(row);
    }
}

// Подсказка «Startup Project (<root>) — сессий пока нет». Нужна и для пустого
// списка, и для непустого без сессий текущего каталога: раскладка экрана не
// должна меняться от того, есть ли уже сессии.
void AiSessionsPage::rebuildProjectHint()
{
    if (m_projectRoot.isEmpty()) return;

    auto *hint = new QLabel(m_content);
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; %2 font-size:11px; padding:2px 6px 6px 26px; }")
        .arg(QLatin1String(kMuted), QLatin1String(kMono)));
    hint->setText(QStringLiteral("Startup Project (%1) — сессий пока нет.")
                      .arg(m_projectRoot));
    m_contentLayout->addWidget(hint);
}

// Верхняя кнопка «+ New Session» — общая для пустого и непустого списка.
void AiSessionsPage::rebuildPrimaryAction()
{
    auto *primary = new QToolButton(m_content);
    primary->setText(QStringLiteral("+   New Session"));
    primary->setCursor(Qt::PointingHandCursor);
    primary->setStyleSheet(flatRowStyle());
    const QString dir = m_projectRoot;
    connect(primary, &QToolButton::clicked, this, [this, dir]() {
        emit newSessionRequested(dir);
    });
    m_contentLayout->addWidget(primary);
}

void AiSessionsPage::onLoadMore(){
    m_visibleInProject += m_pageSize;
    this->rebuild();
}

void AiSessionsPage::onCreateInDirectory()
{
    emit chooseDirectoryRequested();
}
