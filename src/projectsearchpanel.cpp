// projectsearchpanel.cpp
#include "projectsearchpanel.h"

#include <QDir>
#include <QAction>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QSortFilterProxyModel>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include "projectsearchworker.h"
#include "searchresultdelegate.h"
#include "searchresultmodel.h"
#include "uimetrics.h"

namespace {

// Классы расширений для чипов-фильтров.
enum class ChipKind { Py, Notebook, CHeader };

// Тёмная палитра дока (Breeze Dark), светлая — из uimetrics.h::Palette.
struct Palette {
    QString bg;
    QString bgSoft;
    QString fg;
    QString dim;
    QString line;
    QString accent;
    QString accentFg;
};

Palette paletteFor(bool dark)
{
    if (dark) {
        return { QStringLiteral("#232629"), QStringLiteral("#2a2e32"),
                 QStringLiteral("#eff0f1"), QStringLiteral("#7f8c8d"),
                 QStringLiteral("#4a4d4f"), QStringLiteral("#3daee9"),
                 QStringLiteral("#ffffff") };
    }
    return { QStringLiteral("#ffffff"), QStringLiteral("#f8f9fa"),
             QStringLiteral("#232629"), QStringLiteral("#5f6368"),
             QStringLiteral("#dadce0"), QStringLiteral("#1a73e8"),
             QStringLiteral("#ffffff") };
}

// Прокси-модель фильтров показа (.py / .ipynb / STM32 C/H).
// Поиск НЕ перезапускает: скрывает уже найденные файлы, чтобы переключение
// чипа было мгновенным.
class ChipFilterProxy : public QSortFilterProxyModel
{
public:
    explicit ChipFilterProxy(QObject *parent = nullptr)
        : QSortFilterProxyModel(parent)
    {
        setDynamicSortFilter(true);
    }

    void setAllowed(bool py, bool notebook, bool ch)
    {
        m_py = py;
        m_notebook = notebook;
        m_ch = ch;
        // Qt 6.9: invalidateFilter() помечен устаревшим, правильный путь —
        // begin/endFilterChange(Invalidate).
        beginFilterChange();
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override
    {
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        if (!idx.isValid())
            return false;

        if (idx.data(SearchResultModel::IsFileRole).toBool()) {
            const QString path = idx.data(SearchResultModel::PathRole).toString();
            const QString suffix = QFileInfo(path).suffix().toLower();
            if (suffix == QLatin1String("py"))
                return m_py;
            if (suffix == QLatin1String("ipynb"))
                return m_notebook;
            if (suffix == QLatin1String("c") || suffix == QLatin1String("h"))
                return m_ch;
            return true;   // .md и requirements.txt показываем всегда
        }

        // Строка результата видна, если видна её «файловая» ветка.
        return filterAcceptsRow(idx.parent().row(), idx.parent().parent());
    }

private:
    bool m_py = true;
    bool m_notebook = true;
    bool m_ch = true;
};

} // namespace

ProjectSearchPanel::ProjectSearchPanel(QWidget *parent)
    : QWidget(parent)
{
    buildUi();

    m_model = new SearchResultModel(this);
    m_delegate = new SearchResultDelegate(this);

    auto *proxy = new ChipFilterProxy(this);
    proxy->setSourceModel(m_model);

    m_tree->setModel(proxy);
    m_tree->setItemDelegate(m_delegate);
    m_tree->setUniformRowHeights(true);
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(false);
    m_tree->setIndentation(0);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setExpandsOnDoubleClick(false);

    connect(m_tree, &QTreeView::activated, this, &ProjectSearchPanel::onTreeActivated);
    connect(m_tree, &QTreeView::clicked, this, [this](const QModelIndex &idx) {
        // Клик по файлу — свернуть/развернуть; по строке — сразу перейти.
        if (idx.data(SearchResultModel::IsFileRole).toBool()) {
            if (m_tree->isExpanded(idx))
                m_tree->collapse(idx);
            else
                m_tree->expand(idx);
        } else {
            onTreeActivated(idx);
        }
    });
    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged,
            this, [this](const QModelIndex &current, const QModelIndex &) {
        onTreeCurrentChanged(current);
    });

    // Автообновление дерева: когда модель дописала пачку, раскрываем файлы.
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex &parent, int first, int last) {
        Q_UNUSED(first);
        Q_UNUSED(last);
        if (!parent.isValid()) {
            // Появился новый файл — раскрываем, чтобы совпадения были видны сразу.
            QAbstractItemModel *m = m_tree->model();
            for (int r = 0; r < m->rowCount(); ++r)
                m_tree->expand(m->index(r, 0));
        }
        // Плоский порядок пересобираем только по завершении прогона —
        // иначе F3 каждый раз ходил бы по всему дереву.
    });

    m_worker = new ProjectSearchWorker(this);
    connect(m_worker, &ProjectSearchWorker::filesFound,
            this, &ProjectSearchPanel::onWorkerFiles);
    connect(m_worker, &ProjectSearchWorker::progress,
            this, &ProjectSearchPanel::onWorkerProgress);
    connect(m_worker, &ProjectSearchWorker::finished,
            this, &ProjectSearchPanel::onWorkerFinished);
    connect(m_worker, &ProjectSearchWorker::failed,
            this, &ProjectSearchPanel::onWorkerFailed);
}

ProjectSearchPanel::~ProjectSearchPanel()
{
    if (m_worker)
        m_worker->cancel();
}

// ---------------------------------------------------------------------------
// Вёрстка
// ---------------------------------------------------------------------------
void ProjectSearchPanel::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    const Palette p = paletteFor(m_dark);

    // --- 1. Шапка ---------------------------------------------------------
    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("searchPanelHeader"));
    auto *h1 = new QHBoxLayout(header);
    h1->setContentsMargins(8, 4, 6, 4);
    h1->setSpacing(UiMetrics::kRowSpacing);

    auto *caption = new QLabel(QStringLiteral("🔍  Поиск по проекту"), header);
    caption->setStyleSheet(QStringLiteral("font-size:12px; font-weight:600; color:%1;")
                               .arg(p.fg));

    m_btnSearch = new QToolButton(header);
    m_btnSearch->setObjectName(QStringLiteral("projectSearchBtnRun"));
    m_btnSearch->setText(QStringLiteral("→"));
    m_btnSearch->setToolTip(QStringLiteral("Начать поиск (Enter)"));
    m_btnRefresh = new QToolButton(header);
    m_btnRefresh->setObjectName(QStringLiteral("projectSearchBtnRefresh"));
    m_btnRefresh->setText(QStringLiteral("⟳"));
    m_btnRefresh->setToolTip(QStringLiteral("Обновить результаты"));
    m_btnClose = new QToolButton(header);
    m_btnClose->setObjectName(QStringLiteral("projectSearchBtnClose"));
    m_btnClose->setText(QStringLiteral("✕"));
    m_btnClose->setToolTip(QStringLiteral("Закрыть панель (Esc)"));

    for (QToolButton *b : {m_btnSearch, m_btnRefresh, m_btnClose}) {
        b->setFixedHeight(UiMetrics::kControlHeight);
        b->setFixedWidth(UiMetrics::kControlHeight);
        b->setCursor(Qt::PointingHandCursor);
        b->setAutoRaise(true);
        b->setStyleSheet(QStringLiteral(
            "QToolButton { border:none; border-radius:6px; color:%1; font-size:13px; }"
            "QToolButton:hover { background:%2; }").arg(p.dim, p.line));
    }

    h1->addWidget(caption);
    h1->addStretch(1);
    h1->addWidget(m_btnSearch);
    h1->addWidget(m_btnRefresh);
    h1->addWidget(m_btnClose);
    root->addWidget(header);

    // --- 2. Запрос + флаги ------------------------------------------------
    auto *queryRow = new QWidget(this);
    auto *h2 = new QHBoxLayout(queryRow);
    h2->setContentsMargins(8, 0, 8, 0);
    h2->setSpacing(UiMetrics::kRowSpacing);

    m_input = new QLineEdit(queryRow);
    m_input->setObjectName(QStringLiteral("projectSearchInput"));
    m_input->setPlaceholderText(QStringLiteral("Искать в проекте…"));
    m_input->setClearButtonEnabled(true);
    m_input->setFixedHeight(UiMetrics::kControlHeight);

    auto makeFlag = [&](const QString &text, const QString &tip) {
        auto *btn = new QToolButton(queryRow);
        btn->setText(text);
        btn->setToolTip(tip);
        btn->setCheckable(true);
        btn->setFixedHeight(UiMetrics::kControlHeight);
        btn->setFixedWidth(UiMetrics::kControlHeight);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    m_btnMatchCase = makeFlag(QStringLiteral("Aa"), QStringLiteral("Учитывать регистр"));
    m_btnWholeWord = makeFlag(QStringLiteral("\\b"), QStringLiteral("Слово целиком"));
    m_btnRegex     = makeFlag(QStringLiteral(".*"), QStringLiteral("Регулярное выражение"));

    h2->addWidget(m_input, 1);
    h2->addWidget(m_btnMatchCase);
    h2->addWidget(m_btnWholeWord);
    h2->addWidget(m_btnRegex);
    root->addWidget(queryRow);

    // --- 3. Чипы-фильтры --------------------------------------------------
    auto *chipsRow = new QWidget(this);
    auto *h3 = new QHBoxLayout(chipsRow);
    h3->setContentsMargins(8, 4, 8, 0);
    h3->setSpacing(UiMetrics::kRowSpacing);

    auto makeChip = [&](const QString &text, const QString &tip) {
        auto *btn = new QToolButton(chipsRow);
        btn->setText(text);
        btn->setToolTip(tip);
        btn->setCheckable(true);
        btn->setChecked(true);
        btn->setFixedHeight(UiMetrics::kControlHeight);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    m_chipPy = makeChip(QStringLiteral(".py"), QStringLiteral("Показывать Python-файлы"));
    m_chipNb = makeChip(QStringLiteral(".ipynb"), QStringLiteral("Показывать блокноты"));
    m_chipC  = makeChip(QStringLiteral("STM32 C/H"), QStringLiteral("Показывать файлы прошивок"));

    h3->addWidget(m_chipPy);
    h3->addWidget(m_chipNb);
    h3->addWidget(m_chipC);
    h3->addStretch(1);
    root->addWidget(chipsRow);

    // --- 4. Сводка --------------------------------------------------------
    auto *summaryRow = new QWidget(this);
    auto *h4 = new QHBoxLayout(summaryRow);
    h4->setContentsMargins(8, 4, 8, 4);
    h4->setSpacing(8);

    m_summary = new QLabel(QStringLiteral("Поиск по проекту"), summaryRow);
    m_summary->setObjectName(QStringLiteral("projectSearchSummary"));
    m_summary->setStyleSheet(QStringLiteral("font-size:11px; color:%1;").arg(p.dim));

    m_progress = new QProgressBar(summaryRow);
    m_progress->setRange(0, 0);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(3);
    m_progress->setMaximumWidth(90);
    m_progress->hide();

    h4->addWidget(m_summary);
    h4->addStretch(1);
    h4->addWidget(m_progress);
    root->addWidget(summaryRow);

    // --- 5. Дерево --------------------------------------------------------
    m_tree = new QTreeView(this);
    m_tree->setObjectName(QStringLiteral("projectSearchTree"));
    root->addWidget(m_tree, 1);

    // --- 6. Мини-предпросмотр --------------------------------------------
    m_previewBox = new QWidget(this);
    m_previewBox->setObjectName(QStringLiteral("projectSearchPreview"));
    auto *v6 = new QVBoxLayout(m_previewBox);
    v6->setContentsMargins(0, 0, 0, 0);
    v6->setSpacing(0);

    auto *previewHead = new QWidget(m_previewBox);
    auto *h6 = new QHBoxLayout(previewHead);
    h6->setContentsMargins(8, 2, 8, 2);
    m_previewTitle = new QLabel(QStringLiteral("Мини-предпросмотр"), previewHead);
    m_previewTitle->setStyleSheet(QStringLiteral("font-size:11px; color:%1;").arg(p.dim));
    m_previewWhere = new QLabel(previewHead);
    m_previewWhere->setStyleSheet(QStringLiteral("font-size:10px; color:%1;").arg(p.dim));
    h6->addWidget(m_previewTitle);
    h6->addStretch(1);
    h6->addWidget(m_previewWhere);

    m_previewBody = new QLabel(m_previewBox);
    m_previewBody->setObjectName(QStringLiteral("projectSearchPreviewBody"));
    m_previewBody->setTextFormat(Qt::RichText);
    m_previewBody->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_previewBody->setWordWrap(false);
    m_previewBody->setContentsMargins(8, 2, 8, 6);
    m_previewBody->setMinimumHeight(62);

    v6->addWidget(previewHead);
    v6->addWidget(m_previewBody);
    root->addWidget(m_previewBox);

    applyThemeToWidgets();

    // --- сигналы ----------------------------------------------------------
    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(250);
    connect(m_debounce, &QTimer::timeout, this, &ProjectSearchPanel::restartSearch);

    connect(m_input, &QLineEdit::textChanged, this, &ProjectSearchPanel::onQueryChanged);
    connect(m_input, &QLineEdit::returnPressed, this, &ProjectSearchPanel::onSearchClicked);
    connect(m_btnSearch, &QToolButton::clicked, this, &ProjectSearchPanel::onSearchClicked);
    connect(m_btnRefresh, &QToolButton::clicked, this, &ProjectSearchPanel::restartSearch);
    connect(m_btnClose, &QToolButton::clicked, this, &ProjectSearchPanel::closeRequested);

    for (QToolButton *f : {m_btnMatchCase, m_btnWholeWord, m_btnRegex})
        connect(f, &QToolButton::toggled, this, &ProjectSearchPanel::onFlagsChanged);

    for (QToolButton *c : {m_chipPy, m_chipNb, m_chipC})
        connect(c, &QToolButton::toggled, this, &ProjectSearchPanel::syncChips);

    setFocusProxy(m_input);

    // F3 / Shift+F3 — следующее/предыдущее совпадение. Ставим на всю панель:
    // работать должно и из поля ввода, и из дерева результатов.
    auto nextAct = new QAction(this);
    nextAct->setShortcut(QKeySequence(Qt::Key_F3));
    nextAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(nextAct, &QAction::triggered, this, [this]() { goToNextMatch(1); });
    addAction(nextAct);

    auto prevAct = new QAction(this);
    prevAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3));
    prevAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(prevAct, &QAction::triggered, this, [this]() { goToNextMatch(-1); });
    addAction(prevAct);

    // Esc — вернуть фокус в редактор и закрыть клавиатурный фокус панели.
    auto escAct = new QAction(this);
    escAct->setShortcut(QKeySequence(Qt::Key_Escape));
    escAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(escAct, &QAction::triggered, this, [this]() {
        if (m_tree) m_tree->clearSelection();
        emit closeRequested();
    });
    addAction(escAct);
}

void ProjectSearchPanel::applyThemeToWidgets()
{
    const Palette p = paletteFor(m_dark);

    setStyleSheet(QStringLiteral(
        "QWidget#searchPanelHeader { background:%1; border-bottom:1px solid %2; }"
        "QLineEdit#projectSearchInput {"
        "  border:1px solid %2; border-radius:13px; background:%3;"
        "  color:%4; padding:0 10px; font-size:12px;"
        "}"
        "QLineEdit#projectSearchInput:focus { border:1px solid %5; }"
        "QTreeView#projectSearchTree { border:none; background:%3; color:%4;"
        "  font-size:11px; }"
        "QTreeView#projectSearchTree::item { padding:0px; }"
        "QWidget#projectSearchPreview { background:%1; border-top:1px solid %2; }"
        "QLabel#projectSearchPreviewBody { background:%1; }"
        ).arg(p.bgSoft, p.line, p.bg, p.fg, p.accent));

    // Флаги: выключенный — контур, включённый — акцент (как в макете).
    const QString flagOn = QStringLiteral(
        "QToolButton { border:1px solid %1; border-radius:6px; background:%2;"
        " color:%3; font-size:11px; }").arg(p.accent, p.accent, p.accentFg);
    const QString flagOff = QStringLiteral(
        "QToolButton { border:1px solid %1; border-radius:6px; background:%2;"
        " color:%3; font-size:11px; }").arg(p.line, p.bg, p.dim);

    for (QToolButton *f : {m_btnMatchCase, m_btnWholeWord, m_btnRegex}) {
        if (f)
            f->setStyleSheet(f->isChecked() ? flagOn : flagOff);
    }

    // Чипы: включён — заливка акцентом, выключен — контуром.
    const QString chipOn = QStringLiteral(
        "QToolButton { border:1px solid %1; border-radius:13px; background:%1;"
        " color:%2; padding:0 11px; font-size:11px; }").arg(p.accent, p.accentFg);
    const QString chipOff = QStringLiteral(
        "QToolButton { border:1px solid %1; border-radius:13px; background:transparent;"
        " color:%2; padding:0 11px; font-size:11px; }").arg(p.line, p.dim);

    for (QToolButton *c : {m_chipPy, m_chipNb, m_chipC}) {
        if (c)
            c->setStyleSheet(c->isChecked() ? chipOn : chipOff);
    }

    if (m_delegate)
        m_delegate->setDarkTheme(m_dark);
    if (m_tree)
        m_tree->viewport()->update();
}

void ProjectSearchPanel::setDarkTheme(bool dark)
{
    if (m_dark == dark)
        return;
    m_dark = dark;
    applyThemeToWidgets();
}

// ---------------------------------------------------------------------------
// Запрос и запуск
// ---------------------------------------------------------------------------
ProjectSearch::Query ProjectSearchPanel::currentQuery() const
{
    ProjectSearch::Query q;
    q.text      = m_input ? m_input->text() : QString();
    q.matchCase = m_btnMatchCase && m_btnMatchCase->isChecked();
    q.wholeWord = m_btnWholeWord && m_btnWholeWord->isChecked();
    q.regex     = m_btnRegex && m_btnRegex->isChecked();
    return q;
}

void ProjectSearchPanel::activate(const QString &selectedText)
{
    if (!selectedText.trimmed().isEmpty()
        && !selectedText.contains(QChar::ParagraphSeparator)
        && selectedText.size() <= 200) {
        m_input->setText(selectedText.trimmed());
    }

    show();
    raise();
    m_input->setFocus();
    m_input->selectAll();
}

void ProjectSearchPanel::setProjectRoot(const QString &root)
{
    m_root = root.isEmpty() ? QString() : QDir::cleanPath(root);
    if (m_root.isEmpty()) {
        m_model->clear();
        m_summary->setText(QStringLiteral("Проект не открыт — нечего искать"));
        m_previewBody->clear();
        m_previewWhere->clear();
        return;
    }
    updateSummary();
}

void ProjectSearchPanel::onQueryChanged()
{
    // Живой поиск с задержкой: набор символов не должен запускать обход диска
    // на каждую букву. Пустой запрос просто очищает дерево.
    emit queryChanged(m_input->text());
    if (m_input->text().isEmpty()) {
        m_debounce->stop();
        if (m_worker)
            m_worker->cancel();
        m_model->clear();
        m_matchOrder.clear();
        m_matchCursor = -1;
        m_matchesFound = 0;
        m_filesMatched = 0;
        updateSummary();
        m_previewBody->clear();
        m_previewWhere->clear();
        return;
    }
    m_debounce->start();
}

void ProjectSearchPanel::onFlagsChanged()
{
    applyThemeToWidgets();
    if (!m_input->text().isEmpty())
        m_debounce->start();
}

void ProjectSearchPanel::onSearchClicked()
{
    m_debounce->stop();
    restartSearch();
}

void ProjectSearchPanel::setQuery(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (m_input->text() == trimmed)
        return;
    m_input->setText(trimmed);
    m_debounce->stop();
    if (trimmed.isEmpty()) {
        if (m_worker)
            m_worker->cancel();
        m_model->clear();
        m_matchOrder.clear();
        m_matchCursor = -1;
        m_matchesFound = 0;
        m_filesMatched = 0;
        updateSummary();
        return;
    }
    restartSearch();
}

void ProjectSearchPanel::restartSearch()
{
    if (!m_worker)
        return;

    const ProjectSearch::Query query = currentQuery();

    m_model->clear();
    m_matchOrder.clear();
    m_matchCursor = -1;
    m_matchesFound = 0;
    m_filesMatched = 0;

    if (query.text.isEmpty()) {
        updateSummary();
        return;
    }
    if (m_root.isEmpty()) {
        m_summary->setText(QStringLiteral("Проект не открыт — нечего искать"));
        return;
    }

    m_progress->show();
    m_btnSearch->setText(QStringLiteral("■"));
    m_btnSearch->setToolTip(QStringLiteral("Остановить поиск"));

    m_activeGeneration = m_worker->start(m_root, query);
    m_summary->setText(QStringLiteral("Ищу…"));
}

// ---------------------------------------------------------------------------
// Сигналы воркера
// ---------------------------------------------------------------------------
void ProjectSearchPanel::onWorkerFiles(quint64 generation,
                                       const QVector<ProjectSearch::FileResult> &results)
{
    if (generation != m_activeGeneration)
        return;   // хвост прошлого поколения — отбрасываем

    m_model->addResults(results);
    for (const ProjectSearch::FileResult &fr : results)
        m_filesMatched += fr.matches.isEmpty() ? 0 : 1;
    updateSummary();
}

void ProjectSearchPanel::onWorkerProgress(quint64 generation, int filesScanned, int matchesFound)
{
    if (generation != m_activeGeneration)
        return;
    Q_UNUSED(filesScanned);   // прогресс показываем «бесконечной» полосой: общее число файлов неизвестно до конца обхода
    m_matchesFound = matchesFound;
    updateSummary();
}

void ProjectSearchPanel::onWorkerFinished(quint64 generation, const ProjectSearch::Stats &stats)
{
    if (generation != m_activeGeneration)
        return;

    m_matchesFound = stats.matchesFound;
    m_filesMatched = stats.filesMatched;
    m_model->setStats(stats);

    m_progress->hide();
    m_btnSearch->setText(QStringLiteral("→"));
    m_btnSearch->setToolTip(QStringLiteral("Начать поиск (Enter)"));

    // Плоский порядок для F3 собираем один раз, по завершении.
    m_matchOrder.clear();
    for (const QModelIndex &idx : m_model->allMatchIndexes())
        m_matchOrder.append(QPersistentModelIndex(idx));
    m_matchCursor = -1;

    updateSummary();

    if (m_matchOrder.isEmpty()) {
        m_previewBody->clear();
        m_previewWhere->clear();
        m_previewTitle->setText(QStringLiteral("Мини-предпросмотр"));
        return;
    }

    // По завершении показываем первое совпадение в предпросмотре: пустая
    // нижняя панель после «N совпадений» читается как «поиск не удался».
    // Строку НЕ делаем текущей — иначе F3 начнёт не с первого.
    QAbstractItemModel *model = m_tree->model();
    for (int f = 0; f < model->rowCount() && m_previewBody->text().isEmpty(); ++f) {
        const QModelIndex fileIdx = model->index(f, 0);
        if (model->rowCount(fileIdx) == 0)
            continue;
        updatePreview(model->index(0, 0, fileIdx));
    }
}

void ProjectSearchPanel::onWorkerFailed(quint64 generation, const QString &message)
{
    if (generation != m_activeGeneration)
        return;

    m_progress->hide();
    m_btnSearch->setText(QStringLiteral("→"));
    m_btnSearch->setToolTip(QStringLiteral("Начать поиск (Enter)"));
    m_summary->setText(message);
}

void ProjectSearchPanel::updateSummary()
{
    if (m_root.isEmpty() || m_input->text().isEmpty()) {
        if (m_root.isEmpty())
            m_summary->setText(QStringLiteral("Проект не открыт — нечего искать"));
        else
            m_summary->setText(QStringLiteral("Введите запрос"));
        return;
    }

    const ProjectSearch::Stats stats = m_model->stats();
    const int matches = m_matchesFound;
    const int files = m_filesMatched;

    QString text = QStringLiteral("%1 совпадений · %2 файлов").arg(matches).arg(files);
    if (stats.truncated || matches >= ProjectSearch::Limits().maxMatches)
        text += QStringLiteral("  (обрезано)");
    m_summary->setText(text);
}

// ---------------------------------------------------------------------------
// Дерево и переход
// ---------------------------------------------------------------------------
void ProjectSearchPanel::onTreeActivated(const QModelIndex &proxyIndex)
{
    if (!proxyIndex.isValid())
        return;
    if (proxyIndex.data(SearchResultModel::IsFileRole).toBool())
        return;

    const QString path = proxyIndex.data(SearchResultModel::PathRole).toString();
    const int line0 = proxyIndex.data(SearchResultModel::Line0Role).toInt();
    const int startCol = proxyIndex.data(SearchResultModel::StartColRole).toInt();
    const int endCol = proxyIndex.data(SearchResultModel::EndColRole).toInt();
    const QString cellId = proxyIndex.data(SearchResultModel::CellIdRole).toString();

    m_matchCursor = m_matchOrder.indexOf(QPersistentModelIndex(proxyIndex));
    emit revealRequested(path, line0, startCol, endCol, cellId);
}

void ProjectSearchPanel::onTreeCurrentChanged(const QModelIndex &proxyIndex)
{
    updatePreview(proxyIndex);
}

// ---------------------------------------------------------------------------
// Мини-предпросмотр
// ---------------------------------------------------------------------------
void ProjectSearchPanel::updatePreview(const QModelIndex &proxyIndex)
{
    if (!proxyIndex.isValid() || proxyIndex.data(SearchResultModel::IsFileRole).toBool()) {
        return;
    }

    const QString path = proxyIndex.data(SearchResultModel::PathRole).toString();
    const int line0 = proxyIndex.data(SearchResultModel::Line0Role).toInt();
    const int startCol = proxyIndex.data(SearchResultModel::StartColRole).toInt();
    const int endCol = proxyIndex.data(SearchResultModel::EndColRole).toInt();
    const QString preview = proxyIndex.data(SearchResultModel::PreviewRole).toString();

    // Строки контекста: берём из файла (для .ipynb — уже склеенный текст ячейки,
    // поэтому просто подсвечиваем саму строку из модели).
    QStringList lines;
    const QFileInfo info(path);
    if (info.suffix().compare(QLatin1String("ipynb"), Qt::CaseInsensitive) != 0) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
            f.close();
        }
    }
    if (lines.isEmpty())
        lines << preview;

    const int previewLine0 = qBound(0, line0, lines.size() - 1);
    const QVector<ProjectSearch::PreviewLine> ctx =
        ProjectSearch::previewAround(lines, previewLine0, 1);

    const Palette p = paletteFor(m_dark);
    const QString mono = QStringLiteral("monospace");

    QString html = QStringLiteral("<pre style=\"margin:0; font-family:%1; font-size:11px; line-height:1.45;\">").arg(mono);

    for (const ProjectSearch::PreviewLine &pl : ctx) {
        const bool current = (pl.line1 - 1 == previewLine0);
        QString text = pl.text.toHtmlEscaped();
        if (text.isEmpty())
            text = QStringLiteral("&nbsp;");

        if (current) {
            // Вхождение внутри текущей строки — жёлтым, как в макете.
            const QString before = pl.text.left(qBound(0, startCol, pl.text.size())).toHtmlEscaped();
            const QString hit = pl.text.mid(qBound(0, startCol, pl.text.size()),
                                            qMax(0, endCol - startCol)).toHtmlEscaped();
            const QString after = pl.text.mid(qBound(0, endCol, pl.text.size())).toHtmlEscaped();
            text = before
                   + QStringLiteral("<span style=\"background:%1; color:%2;\">%3</span>")
                         .arg(m_dark ? QStringLiteral("#5c4a12") : QStringLiteral("#ffeb9c"),
                              m_dark ? QStringLiteral("#ffe082") : QStringLiteral("#7c4d00"),
                              hit)
                   + after;
            html += QStringLiteral(
                        "<div style=\"background:%1; padding:0 4px;\">"
                        "<span style=\"color:%2;\">%3</span>&nbsp;&nbsp;%4</div>")
                        .arg(m_dark ? QStringLiteral("#2c4a63") : QStringLiteral("#dbeafe"),
                             p.dim,
                             QString::number(pl.line1).rightJustified(2, QLatin1Char(' ')),
                             text);
        } else {
            html += QStringLiteral(
                        "<div style=\"padding:0 4px;\">"
                        "<span style=\"color:%1;\">%2</span>&nbsp;&nbsp;"
                        "<span style=\"color:%3;\">%4</span></div>")
                        .arg(p.dim,
                             QString::number(pl.line1).rightJustified(2, QLatin1Char(' ')),
                             p.dim,
                             text);
        }
    }
    html += QStringLiteral("</pre>");

    m_previewBody->setText(html);
    m_previewWhere->setText(QStringLiteral("%1:%2").arg(info.fileName()).arg(line0 + 1));
}

// ---------------------------------------------------------------------------
// Прочее
// ---------------------------------------------------------------------------
void ProjectSearchPanel::syncChips()
{
    // Пересчитываем стили чипов и фильтр показа.
    applyThemeToWidgets();

    if (auto *proxy = dynamic_cast<ChipFilterProxy*>(m_tree->model())) {
        proxy->setAllowed(m_chipPy->isChecked(),
                          m_chipNb->isChecked(),
                          m_chipC->isChecked());
    }
}

void ProjectSearchPanel::goToNextMatch(int direction)
{
    focusNextMatch(direction);
}

void ProjectSearchPanel::focusNextMatch(int direction)
{
    if (m_matchOrder.isEmpty())
        return;

    m_matchCursor += direction;
    if (m_matchCursor < 0)
        m_matchCursor = m_matchOrder.size() - 1;
    if (m_matchCursor >= m_matchOrder.size())
        m_matchCursor = 0;

    const QModelIndex source = m_matchOrder.at(m_matchCursor);
    if (!source.isValid())
        return;

    auto *proxy = dynamic_cast<ChipFilterProxy*>(m_tree->model());
    const QModelIndex proxyIndex = proxy ? proxy->mapFromSource(source) : source;
    if (proxyIndex.isValid()) {
        m_tree->setCurrentIndex(proxyIndex);
        m_tree->scrollTo(proxyIndex, QAbstractItemView::EnsureVisible);
    }
    onTreeActivated(proxyIndex);
}

bool ProjectSearchPanel::isExtensionAllowed(const QString &path) const
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("py"))
        return m_chipPy->isChecked();
    if (suffix == QLatin1String("ipynb"))
        return m_chipNb->isChecked();
    if (suffix == QLatin1String("c") || suffix == QLatin1String("h"))
        return m_chipC->isChecked();
    return true;
}

QString ProjectSearchPanel::query() const
{
    return m_input ? m_input->text() : QString();
}
