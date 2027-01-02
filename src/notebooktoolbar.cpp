// notebooktoolbar.cpp
#include "notebooktoolbar.h"

#include <QAction>
#include <QActionGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

#include "uimetrics.h"

namespace {

// Кнопка текстового стиля (Run/Stop) с индивидуальным стилем.
QToolButton *makeToolButton(const QString &text, const QString &tip,
                            const QString &extraStyle, QWidget *parent)
{
    auto *btn = new QToolButton(parent);
    btn->setText(text);
    btn->setToolTip(tip);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFixedHeight(UiMetrics::kControlHeight);
    btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    btn->setStyleSheet(
        QStringLiteral("QToolButton { border:none; border-radius:6px;"
                       " padding:0px 8px; font-size:12px; %1 }"
                       "QToolButton:hover { background:#e8eaed; }"
                       "QToolButton:disabled { color:#bdc1c6; }")
            .arg(extraStyle));
    return btn;
}

} // namespace

NotebookToolbar::NotebookToolbar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("NotebookToolbar"));
    setStyleSheet(QStringLiteral(
        "QWidget#NotebookToolbar { background:#ffffff;"
        " border-bottom:1px solid #dadce0; }"));

    m_outer = new QVBoxLayout(this);
    m_outer->setContentsMargins(12, 8, 12, 8);
    m_outer->setSpacing(6);

    // Первая строка общего заголовка IDE (макет 2.png):
    //   имя файла, ядро, ↶ ↷, «Отображение», «Тесты», ▶, ■, ⟳.
    // Второй строкой идёт NotebookHeaderBar («+ Ячейка», счётчики проблем,
    // «Диагностика», фильтр «Все (10)») — он живёт в главном окне, а не тут.
    buildRunRow();
}

// ---------------------------------------------------------------------------
// Строка 1: имя файла + бейдж ядра + «▶ Запустить всё» / «■ Стоп» / ⟳
// ---------------------------------------------------------------------------
void NotebookToolbar::buildRunRow()
{
    auto *row = new QHBoxLayout();
    row->setSpacing(8);
    m_outer->addLayout(row);

    m_pathLabel = new QLabel(this);
    m_pathLabel->setStyleSheet(
        QStringLiteral("font-weight:600; color:#202124; font-size:13px;"));
    row->addWidget(m_pathLabel);

    m_kernelBadge = new QLabel(this);
    // Только состояние: версия Python и устройство живут в третьей строке
    // заголовка (NotebookStatusBar), и дублировать их здесь незачем.
    m_kernelBadge->setText(tr("Готово"));
    m_kernelBadge->setFixedHeight(UiMetrics::kControlHeight);
    m_kernelBadge->setAlignment(Qt::AlignCenter);
    m_kernelBadge->setStyleSheet(
        QStringLiteral("border:1px solid #dadce0; border-radius:13px;"
                       " padding:0px 10px; font-size:11px; color:#5f6368;"
                       " background:#f8f9fa;"));
    row->addWidget(m_kernelBadge);

    // Undo/Redo — круглые кнопки сразу после бейджа ядра (макет 2.png).
    m_undoBtn = makeToolButton(QStringLiteral("↶"), tr("Отменить (Ctrl+Z)"),
                               QString(), this);
    m_redoBtn = makeToolButton(QStringLiteral("↷"), tr("Повторить (Ctrl+Y)"),
                               QString(), this);
    for (QToolButton *b : {m_undoBtn, m_redoBtn}) {
        b->setFixedSize(UiMetrics::kControlHeight, UiMetrics::kControlHeight);
        // Радиус = половина стороны: иначе Qt рисует квадрат, а не круг.
        b->setStyleSheet(QStringLiteral(
                             "QToolButton { border:1px solid #e4e7eb; border-radius:%1px;"
                             " background:#ffffff; padding:0px;"
                             " font-size:15px; color:#3c4043; }"
                             "QToolButton:hover { background:#f8f9fa; }"
                             "QToolButton:disabled { color:#c5c9cd; }")
                             .arg(UiMetrics::kSquareRadius));
    }
    m_undoBtn->setEnabled(false);
    m_redoBtn->setEnabled(false);
    connect(m_undoBtn, &QToolButton::clicked, this, &NotebookToolbar::undoRequested);
    connect(m_redoBtn, &QToolButton::clicked, this, &NotebookToolbar::redoRequested);
    row->addSpacing(4);
    row->addWidget(m_undoBtn);
    row->addWidget(m_redoBtn);

    row->addStretch(1);

    // Меню «Отображение» / «Тесты» — в первой строке, как в макете.
    // Это «плашки» фиксированной ширины по подписи: обычная аккордеон-кнопка
    // растягивается и индикатор меню наезжает на текст.
    m_displayBtn = UiMetrics::makeMenuChip(tr("Отображение"), this,
                                           QStringLiteral("ToolbarDisplay"));
    m_testsBtn = UiMetrics::makeMenuChip(tr("Тесты"), this,
                                         QStringLiteral("ToolbarTests"));
    m_displayBtn->setMenu(buildDisplayMenu());
    m_testsBtn->setMenu(buildTestsMenu());
    row->addWidget(m_displayBtn);
    row->addWidget(m_testsBtn);

    m_runAllBtn = makeToolButton(tr("▶ Запустить всё"),
                                 tr("Выполнить все ячейки блокнота"),
                                 QString(), this);
    m_runAllBtn->setFixedHeight(UiMetrics::kControlHeight);
    m_runAllBtn->setStyleSheet(
        QStringLiteral("QToolButton { border:none; border-radius:13px;"
                       " padding:0px 14px; background:#1a73e8; color:#ffffff;"
                       " font-weight:600; font-size:12px; }"
                       "QToolButton:disabled { background:#c6d4f0; }"));
    // Подпись не должна сжиматься: в узкой панели кнопка раньше обрезалась
    // до «▶ Запу..ть всё». Минимальный размер по тексту + запас на паддинги.
    m_runAllBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_runAllBtn->setMinimumWidth(
        m_runAllBtn->fontMetrics().horizontalAdvance(m_runAllBtn->text()) + 34);
    connect(m_runAllBtn, &QToolButton::clicked, this, &NotebookToolbar::runAllRequested);
    row->addWidget(m_runAllBtn);

    m_stopBtn = makeToolButton(tr("■ Стоп"), tr("Остановить выполнение"),
                               QString(), this);
    m_stopBtn->setFixedHeight(UiMetrics::kControlHeight);
    m_stopBtn->setStyleSheet(
        QStringLiteral("QToolButton { border:1px solid #dadce0;"
                       " border-radius:13px; padding:0px 12px;"
                       " background:#ffffff; color:#c0392b; font-size:12px; }"
                       "QToolButton:disabled { color:#bdc1c6; }"));
    m_stopBtn->setEnabled(false);   // включается, пока идёт прогон
    connect(m_stopBtn, &QToolButton::clicked, this, &NotebookToolbar::stopRequested);
    row->addWidget(m_stopBtn);

    // «⟳» — перезапуск ядра: та же круглая плашка, как у Undo/Redo.
    m_restartBtn = makeToolButton(QStringLiteral("⟳"),
                                  tr("Перезапустить ядро (очистить пространство имён)"),
                                  QString(), this);
    m_restartBtn->setFixedSize(UiMetrics::kControlHeight, UiMetrics::kControlHeight);
    m_restartBtn->setStyleSheet(QStringLiteral(
                                    "QToolButton { border:1px solid #e4e7eb; border-radius:%1px;"
                                    " background:#ffffff; padding:0px;"
                                    " font-size:14px; color:#3c4043; }"
                                    "QToolButton:hover { background:#f8f9fa; }"
                                    "QToolButton::disabled { color:#c5c9cd; }")
                                    .arg(UiMetrics::kSquareRadius));
    m_restartBtn->setEnabled(false);   // включится, когда ядро поднимется
    connect(m_restartBtn, &QToolButton::clicked, this,
            &NotebookToolbar::restartKernelRequested);
    row->addWidget(m_restartBtn);
}

// Фильтр ячеек («Все (10)») переехал в NotebookHeaderBar — в конец второго
// ряда общего заголовка окна. Механизм фильтрации остался в NotebookWidget.

// ---------------------------------------------------------------------------
// Меню «Отображение»
// ---------------------------------------------------------------------------
QMenu *NotebookToolbar::buildDisplayMenu()
{
    auto *menu = new QMenu(m_displayBtn);
    menu->setToolTipsVisible(true);

    m_limitAction = menu->addAction(tr("Ограничивать высоту больших ячеек"));
    m_limitAction->setCheckable(true);
    m_limitAction->setChecked(true);
    m_limitAction->setToolTip(tr("Выше порога (350 px) ячейка получает внутренний "
                                 "скролл вместо растягивания карточки"));
    connect(m_limitAction, &QAction::toggled, this, &NotebookToolbar::limitHeightsToggled);

    // Слой стиля PEP8. В блокноте overlay-файл = код всех ячеек выше, и
    // pylsp честно ругается на длину строки (79) и импорты ниже класса —
    // это стиль, а не логика ячейки. По умолчанию скрыт, чтобы красным
    // было только то, что действительно ломает выполнение.
    menu->addSeparator();
    m_pep8Action = menu->addAction(tr("Проверять стиль PEP8 (E501, W293…)"));
    m_pep8Action->setCheckable(true);
    m_pep8Action->setChecked(false);
    m_pep8Action->setToolTip(tr("Показывает серым слоем замечания pycodestyle: "
                                "длина строки, пробелы, отступы"));
    connect(m_pep8Action, &QAction::toggled, this, &NotebookToolbar::pep8StyleToggled);

    // Json-вид ячейки: пробелы точками, табы стрелками. Нужно, чтобы отступ
    // кода внутри "source" отличался от отступа структуры JSON. По умолчанию
    // выключено — Json-вид выглядит ровно как файл в Kate.
    m_showSpacesAction = menu->addAction(tr("Показывать пробелы и табы"));
    m_showSpacesAction->setCheckable(true);
    m_showSpacesAction->setChecked(false);
    m_showSpacesAction->setToolTip(tr("В режиме «Json» рисует пробелы точками, "
                                      "а табы — стрелками"));
    connect(m_showSpacesAction, &QAction::toggled,
            this, &NotebookToolbar::showSpacesToggled);

    menu->addSeparator();
    QAction *expand = menu->addAction(tr("Развернуть все ячейки целиком"));
    connect(expand, &QAction::triggered, this, [this]() { emit expandAllRequested(true); });

    QAction *collapse = menu->addAction(tr("Свернуть все ячейки до порога"));
    connect(collapse, &QAction::triggered, this, [this]() { emit expandAllRequested(false); });

    menu->addSeparator();
    QAction *collapseOut = menu->addAction(tr("Свернуть все блоки вывода"));
    connect(collapseOut, &QAction::triggered, this, &NotebookToolbar::collapseOutputsRequested);

    QAction *clearOut = menu->addAction(tr("Очистить все выводы"));
    connect(clearOut, &QAction::triggered, this, &NotebookToolbar::clearOutputsRequested);

    menu->addSeparator();
    m_saveOutputsAction = menu->addAction(tr("Сохранять выводы в .ipynb"));
    m_saveOutputsAction->setCheckable(true);
    m_saveOutputsAction->setChecked(true);
    m_saveOutputsAction->setToolTip(tr("По умолчанию включено: сохранение не теряет "
                                       "ни одного байта файла. Снимите галочку, "
                                       "чтобы вычищать outputs и execution_count"));
    connect(m_saveOutputsAction, &QAction::toggled, this,
            &NotebookToolbar::saveOutputsToggled);
    return menu;
}

// ---------------------------------------------------------------------------
// Меню «Тесты»
// ---------------------------------------------------------------------------
QMenu *NotebookToolbar::buildTestsMenu()
{
    auto *menu = new QMenu(m_testsBtn);
    menu->setToolTipsVisible(true);

    QAction *all = menu->addAction(tr("Запустить все тесты в блокноте"));
    connect(all, &QAction::triggered, this, &NotebookToolbar::runAllTestsRequested);

    QAction *cell = menu->addAction(tr("Запустить тесты текущей ячейки"));
    connect(cell, &QAction::triggered, this, &NotebookToolbar::runCellTestsRequested);

    QAction *failed = menu->addAction(tr("Перезапустить упавшие"));
    connect(failed, &QAction::triggered, this, &NotebookToolbar::restartFailedTestsRequested);

    menu->addSeparator();
    QAction *dry = menu->addAction(tr("Пробный прогон (Dry-Run / 1 батч)"));
    connect(dry, &QAction::triggered, this, &NotebookToolbar::dryRunRequested);

    QAction *shape = menu->addAction(tr("Проверка размерностей (Shape Check)"));
    connect(shape, &QAction::triggered, this, &NotebookToolbar::shapeCheckRequested);

    menu->addSeparator();
    QAction *tpl = menu->addAction(tr("Сгенерировать шаблон теста для ячейки"));
    connect(tpl, &QAction::triggered, this, &NotebookToolbar::generateTestTemplateRequested);

    QAction *reset = menu->addAction(tr("Сбросить статусы в гуттере"));
    connect(reset, &QAction::triggered, this, &NotebookToolbar::resetGutterStatusesRequested);
    return menu;
}

// ---------------------------------------------------------------------------
// Состояние
// ---------------------------------------------------------------------------
void NotebookToolbar::setFileName(const QString &fileName)
{
    m_pathLabel->setText(fileName);
}

void NotebookToolbar::setFilePathToolTip(const QString &path)
{
    m_pathLabel->setToolTip(path);
}

void NotebookToolbar::setKernelText(const QString &text)
{
    m_kernelBadge->setText(text);
}

void NotebookToolbar::setStopEnabled(bool on)
{
    m_stopBtn->setEnabled(on);
}

void NotebookToolbar::setRunAllEnabled(bool on)
{
    m_runAllBtn->setEnabled(on);
}

void NotebookToolbar::setUndoEnabled(bool on)
{
    m_undoBtn->setEnabled(on);
}

void NotebookToolbar::setRedoEnabled(bool on)
{
    m_redoBtn->setEnabled(on);
}

void NotebookToolbar::setRestartKernelEnabled(bool on)
{
    m_restartBtn->setEnabled(on);
}

void NotebookToolbar::setLimitHeightsChecked(bool on)
{
    if (!m_limitAction)
        return;
    QSignalBlocker blocker(m_limitAction);
    m_limitAction->setChecked(on);
}

void NotebookToolbar::setSaveOutputsChecked(bool on)
{
    if (!m_saveOutputsAction)
        return;
    QSignalBlocker blocker(m_saveOutputsAction);
    m_saveOutputsAction->setChecked(on);
}
