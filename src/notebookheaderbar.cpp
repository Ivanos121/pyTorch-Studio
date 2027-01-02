// notebookheaderbar.cpp
#include "notebookheaderbar.h"

#include "notebookheaderdatasource.h"
#include "uimetrics.h"

#include <QAction>
#include <QActionGroup>
#include <QHBoxLayout>
#include <QMenu>
#include <QToolButton>

namespace {

// Пилюля-кнопка («Ошибки: 1»): тот же вид, что QLabel-пилюля, но кликается
// и открывает меню. Клик по пилюле = «показать список этого вида проблем».
QToolButton *makePillButton(QWidget *parent, const QString &objectName)
{
    auto *btn = new QToolButton(parent);
    btn->setObjectName(objectName);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setPopupMode(QToolButton::InstantPopup);
    btn->setFixedHeight(UiMetrics::kControlHeight);
    btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    // Стрелка меню рисуется поверх текста — заменяем её на «▾» в подписи.
    btn->setStyleSheet(QStringLiteral(
        "QToolButton { border-radius:13px; padding:0px 9px;"
        " font-size:11px; }"
        "QToolButton::menu-indicator { image:none; width:0px; }"));
    return btn;
}

// Покрасить пилюлю-кнопку: активная — цвет проблемы, нулевая — серая.
void stylePillButton(QToolButton *btn, bool active, bool isError)
{
    if (!btn)
        return;
    const QString bg = active
        ? QString::fromLatin1(isError ? UiMetrics::Palette::kErrorBg
                                      : UiMetrics::Palette::kWarnBg)
        : QString::fromLatin1(UiMetrics::Palette::kZeroBg);
    const QString border = active
        ? QString::fromLatin1(isError ? UiMetrics::Palette::kErrorBorder
                                      : UiMetrics::Palette::kWarnBorder)
        : QString::fromLatin1(UiMetrics::Palette::kZeroBorder);
    const QString fg = active
        ? QString::fromLatin1(isError ? UiMetrics::Palette::kErrorFg
                                      : UiMetrics::Palette::kWarnFg)
        : QString::fromLatin1(UiMetrics::Palette::kZeroFg);
    btn->setStyleSheet(QStringLiteral(
        "QToolButton { border:1px solid %1; border-radius:13px; padding:0px 10px;"
        " background:%2; color:%3; font-size:11px; }"
        "QToolButton:hover { background:%2; }"
        "QToolButton::menu-indicator { image:none; width:0px; }")
        .arg(border, bg, fg));
    btn->setEnabled(active);
}

} // namespace

NotebookHeaderBar::NotebookHeaderBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("NotebookHeaderBar"));
    buildUi();
}

void NotebookHeaderBar::buildUi()
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(8, 2, 8, 2);
    row->setSpacing(UiMetrics::kRowSpacing);

    // «+ Ячейка ▾»
    m_addCellBtn = UiMetrics::makeChipButton(QStringLiteral("+ Ячейка ▾"), this,
                                             QStringLiteral("HeaderAddCell"));
    auto *addMenu = new QMenu(m_addCellBtn);
    connect(addMenu->addAction(tr("Добавить код ниже")), &QAction::triggered,
            this, &NotebookHeaderBar::addCellRequested);
    connect(addMenu->addAction(tr("Добавить код выше")), &QAction::triggered,
            this, &NotebookHeaderBar::addCellAboveRequested);
    connect(addMenu->addAction(tr("Добавить текст ниже")), &QAction::triggered,
            this, &NotebookHeaderBar::addMarkdownCellRequested);
    m_addCellBtn->setMenu(addMenu);

    // «Код ▾» — ГЛОБАЛЬНЫЙ переключатель режима содержимого.
    //
    // Заказчик: «кнопка Код и кнопки с замочком в ячейках — первая работает
    // со всеми ячейками сразу, остальные — каждая со своей ячейкой».
    // Отсюда разделение ролей, которое и закрепилось здесь:
    //   * эта кнопка задаёт, ЧТО видно во всех карточках: «Код» или «Json»;
    //   * замок в шапке каждой карточки решает, МОЖНО ли её править.
    // Раньше кнопка была просто индикатором имени активной ячейки и ничего
    // не переключала — отсюда и вопрос «для чего она сделана».
    m_nameBtn = UiMetrics::makeChipButton(QStringLiteral("Код ▾"), this,
                                          QStringLiteral("HeaderViewMode"));
    m_nameBtn->setPopupMode(QToolButton::InstantPopup);
    m_nameBtn->setToolTip(tr("Режим содержимого всех ячеек: код или разметка .ipynb"));

    auto *modeMenu = new QMenu(m_nameBtn);
    m_viewModeGroup = new QActionGroup(modeMenu);
    m_viewModeGroup->setExclusive(true);
    const struct { const char *label; ViewMode value; const char *hint; } kModes[] = {
        { QT_TR_NOOP("Код"),  ViewMode::Code,
          QT_TR_NOOP("Показать исходный текст всех ячеек") },
        { QT_TR_NOOP("Json"), ViewMode::Json,
          QT_TR_NOOP("Показать разметку всех ячеек, как она лежит в .ipynb") },
    };
    for (const auto &m : kModes) {
        QAction *act = modeMenu->addAction(tr(m.label));
        act->setCheckable(true);
        act->setData(int(m.value));
        act->setToolTip(tr(m.hint));
        m_viewModeGroup->addAction(act);
        if (m.value == ViewMode::Code)
            act->setChecked(true);
    }
    connect(m_viewModeGroup, &QActionGroup::triggered, this, [this](QAction *act) {
        emit viewModeRequested(ViewMode(act->data().toInt()));
    });
    m_nameBtn->setMenu(modeMenu);

    // Пилюли проблем — кликаются, открывают список своего вида.
    m_errorsPill = makePillButton(this, QStringLiteral("HeaderErrorsPill"));
    m_warningsPill = makePillButton(this, QStringLiteral("HeaderWarningsPill"));
    stylePillButton(m_errorsPill, false, true);
    stylePillButton(m_warningsPill, false, false);
    connect(m_errorsPill, &QToolButton::clicked, this, [this]() {
        emit problemsPicked(true);
    });
    connect(m_warningsPill, &QToolButton::clicked, this, [this]() {
        emit problemsPicked(false);
    });

    // «Диагностика (N) ▾» — фильтр видимости ячеек по критерию проблемы.
    m_diagBtn = UiMetrics::makeChipButton(tr("Диагностика"), this,
                                          QStringLiteral("HeaderDiagnostics"));
    m_diagBtn->setMenu(buildFilterMenu());
    m_diagBtn->setToolTip(tr("Показать только ячейки с проблемами"));
    m_diagBtn->setEnabled(false);

    // «Все (10) ▾» — фильтр в КОНЦЕ ряда.
    m_filterBtn = UiMetrics::makeChipButton(tr("Все (0) ▾"), this,
                                            QStringLiteral("HeaderFilter"));
    m_filterBtn->setMenu(buildFilterMenu());
    m_filterBtn->setToolTip(tr("Фильтр ячеек: все / с ошибками / успешные / изменённые"));

    row->addWidget(m_addCellBtn, 0, Qt::AlignVCenter);
    row->addWidget(m_nameBtn, 0, Qt::AlignVCenter);
    // Порядок ровно по макету: влево «+ Ячейка» и имя ячейки, вправо —
    // счётчики, «Диагностика» и последним фильтр «Все (N)».
    row->addStretch(1);
    row->addWidget(m_errorsPill, 0, Qt::AlignVCenter);
    row->addWidget(m_warningsPill, 0, Qt::AlignVCenter);
    row->addWidget(m_diagBtn, 0, Qt::AlignVCenter);
    row->addWidget(m_filterBtn, 0, Qt::AlignVCenter);
}

QMenu *NotebookHeaderBar::buildFilterMenu()
{
    auto *menu = new QMenu(this);
    m_filterGroup = new QActionGroup(menu);
    m_filterGroup->setExclusive(true);

    const struct { const char *label; Filter value; } kFilters[] = {
        // «Диагностика (N)» — фильтр по критерию проблемы; «Все (N)» —
        // тот же механизм плюс «успешные»/«изменённые».
        { QT_TR_NOOP("Все ячейки"),         Filter::All },
        { QT_TR_NOOP("Только с ошибками"),  Filter::Failed },
        { QT_TR_NOOP("Только успешные"),    Filter::Passed },
        { QT_TR_NOOP("Только изменённые"),  Filter::Stale },
    };
    for (const auto &f : kFilters) {
        QAction *act = menu->addAction(tr(f.label));
        act->setCheckable(true);
        act->setData(int(f.value));
        m_filterGroup->addAction(act);
        if (f.value == Filter::All)
            act->setChecked(true);
    }

    connect(m_filterGroup, &QActionGroup::triggered, this, [this](QAction *act) {
        const Filter f = Filter(act->data().toInt());
        if (f == m_filter)
            return;
        m_filter = f;
        emit filterRequested(f);
    });
    return menu;
}

void NotebookHeaderBar::attachTo(NotebookHeaderDataSource *notebook)
{
    detach();
    if (!notebook)
        return;

    // Сигналы принадлежат NotebookWidget (heir интерфейса не может быть
    // QObject — см. notebookheaderdatasource.h), поэтому подключаемся через
    // имена метаобъекта. Строки сверяются тестом notebookheaderbar-tests.
    QObject *source = dynamic_cast<QObject *>(notebook);
    if (!source)
        return;
    m_summaryConn = connect(source, SIGNAL(diagnosticsSummaryChanged(int,int)),
                            this, SLOT(setDiagnosticsSummary(int,int)));
    m_nameConn = connect(source, SIGNAL(activeCellNameChanged(QString)),
                         this, SLOT(setActiveCellName(QString)));
    m_menuConn = connect(source, SIGNAL(problemsMenuChanged(QMenu*)),
                         this, SLOT(setProblemsMenu(QMenu*)));
    m_filterConn = connect(source, SIGNAL(filterSummaryChanged(int,int)),
                           this, SLOT(setFilterSummary(int,int)));

    // Начальное состояние — сразу, а не после первой диагностики.
    setDiagnosticsSummary(notebook->errorCount(), notebook->warningCount());
    setActiveCellName(notebook->activeCellName());
    setFilterText(Filter(int(notebook->notebookFilter())), notebook->visibleCellCount());
}

void NotebookHeaderBar::detach()
{
    disconnect(m_summaryConn);
    disconnect(m_nameConn);
    disconnect(m_menuConn);
    disconnect(m_filterConn);
    m_summaryConn = QMetaObject::Connection();
    m_nameConn = QMetaObject::Connection();
    m_menuConn = QMetaObject::Connection();
    m_filterConn = QMetaObject::Connection();
}

void NotebookHeaderBar::setDiagnosticsSummary(int errors, int warnings)
{
    m_errorsPill->setText(tr("Ошибки: %1").arg(errors));
    m_errorsPill->setToolTip(errors > 0 ? tr("Показать ошибки")
                                        : tr("Ошибок нет"));
    stylePillButton(m_errorsPill, errors > 0, true);

    m_warningsPill->setText(tr("Предупр.: %1").arg(warnings));
    m_warningsPill->setToolTip(warnings > 0 ? tr("Показать предупреждения")
                                            : tr("Предупреждений нет"));
    stylePillButton(m_warningsPill, warnings > 0, false);

    setProblemsCount(errors + warnings);
}

void NotebookHeaderBar::setProblemsCount(int count)
{
    m_problems = count;
    m_diagBtn->setEnabled(count > 0);
    UiMetrics::setChipText(m_diagBtn, tr("Диагностика (%1) ▾").arg(count));
}

void NotebookHeaderBar::setActiveCellName(const QString &name)
{
    // Подпись кнопки — РЕЖИМ, а не имя ячейки: она теперь переключатель.
    // Имя активной ячейки ушло в подсказку — на узком окне длинное
    // «Код · some_function_name» наезжало на соседние кнопки (именно так
    // «Блокнот управляется» оказался поверх «Код» на скриншоте заказчика).
    if (m_nameBtn) {
        const QString mode = m_nameBtn->menu() && m_nameBtn->menu()->actions().size() > 0
                                 && m_nameBtn->menu()->actions().at(1)->isChecked()
                             ? QStringLiteral("Json")
                             : QStringLiteral("Код");
        m_nameBtn->setToolTip(
            name.isEmpty()
                ? tr("Режим содержимого всех ячеек: %1").arg(mode)
                : tr("Режим содержимого всех ячеек: %1\nАктивная ячейка: %2")
                      .arg(mode, name));
    }
    m_activeCellName = name;
}

// Блокнот сообщил, какой режим действует. Меню — единственный переключатель,
// поэтому просто отмечаем пункт; сигнал наружу отсюда НЕ идёт.
void NotebookHeaderBar::setNotebookViewMode(int mode)
{
    if (!m_viewModeGroup)
        return;
    const auto actions = m_viewModeGroup->actions();
    for (QAction *act : actions) {
        const bool on = act->data().toInt() == mode;
        if (act->isChecked() != on) {
            QSignalBlocker blocker(act);
            act->setChecked(on);
        }
    }
    if (m_nameBtn) {
        UiMetrics::setChipText(m_nameBtn, mode == int(ViewMode::Json)
                                            ? QStringLiteral("Json ▾")
                                            : QStringLiteral("Код ▾"));
        if (!m_activeCellName.isEmpty()) {
            m_nameBtn->setToolTip(
                tr("Режим содержимого всех ячеек: %1\nАктивная ячейка: %2")
                    .arg(mode == int(ViewMode::Json) ? QStringLiteral("Json")
                                                     : QStringLiteral("Код"),
                         m_activeCellName));
        }
    }
}

// Сводка фильтра из блокнота: enum приходит числом (значения совпадают).
void NotebookHeaderBar::setFilterSummary(int filter, int visibleCount)
{
    setFilterText(Filter(filter), visibleCount);
}

void NotebookHeaderBar::setProblemsMenu(QMenu *menu)
{
    m_errorsPill->setMenu(menu);
    m_warningsPill->setMenu(menu);
}

void NotebookHeaderBar::setFilterText(Filter filter, int visibleCount)
{
    m_filter = filter;
    const QString base = filter == Filter::All    ? tr("Все")
                         : filter == Filter::Failed ? tr("С ошибками")
                         : filter == Filter::Passed ? tr("Успешные")
                                                    : tr("Изменённые");
    UiMetrics::setChipText(m_filterBtn,
                           QStringLiteral("%1 (%2) ▾").arg(base).arg(visibleCount));
}
