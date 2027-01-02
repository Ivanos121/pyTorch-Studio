// notebookwidget.cpp
#include "notebookwidget.h"
#include "viewportanchor.h"

#include "cellwidget.h"
#include <QComboBox>
#include "codeeditor.h"
#include "notebookexecutor.h"
#include "notebooklspbridge.h"
#include "notebookdiagnosticfilter.h"
#include "celljsonview.h"

#include <QFile>
#include "notebooknotifier.h"
#include "notebookrunrouter.h"
#include "notebooktoolbar.h"
#include "testtemplate.h"
#include "lspdiagnosticselections.h"
#include "filekind.h"
#include "outputwidget.h"

#include <QActionGroup>
#include <QApplication>
#include <QDateTime>
#include <QTextBlock>
#include <QTextCursor>
#include <QRegularExpression>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>

#include <functional>
#include <limits>
#include <memory>
#include <QUndoStack>
#include <QVBoxLayout>

#ifdef HAVE_QT_DBUS
#include <QtDBus/QDBusInterface>
#endif


// ---------------------------------------------------------------------------
// Конструктор/деструктор
// ---------------------------------------------------------------------------
NotebookWidget::NotebookWidget(const QString &filePath, QWidget *parent)
    : QWidget(parent)
{
    // objectName = путь: Neuro_programm ищет «уже открыт» по objectName
    // у страницы стека. Это же имя используется для закрытия.
    setObjectName(filePath);
    m_document.setFilePath(filePath);

    m_undoStack = new QUndoStack(this);
    m_undoStack->setUndoLimit(200);

    buildUi();
    load();

    // Тихое автосохранение в кэш: раз в минуту, только если есть правки и
    // только в ~/.cache. Оригинал не трогается — пользователь не должен
    // узнать, что файл «сам сохранился».
    m_autosaveTimer = new QTimer(this);
    m_autosaveTimer->setInterval(kAutosaveIntervalMs);
    connect(m_autosaveTimer, &QTimer::timeout, this, [this]() {
        if (m_autosaveEnabled)
            autosaveToCache();
    });
    if (m_autosaveEnabled)
        m_autosaveTimer->start();

    // Исполнитель создаётся лениво (первый Ctrl+Enter/▶): держать Python-процесс
    // в памяти для блокнота, который просто открыли посмотреть, — лишние ~150 МБ.
    const QString nbPath = m_document.filePath().isEmpty() ? filePath
                                                           : m_document.filePath();
    m_executor = new NotebookExecutor(this);
    m_notifier = new NotebookNotifier(this);

    // Клик по системному уведомлению → хост поднимет окно и покажет ячейку.
    connect(m_notifier, &NotebookNotifier::focusCellRequested, this,
            [this](const QString &cellId) {
                if (!cellId.isEmpty())
                    scrollToCell(cellId);
                emit revealCellRequested(cellId);
            });
    m_executor->setWorkingDirectory(QFileInfo(nbPath).absolutePath());
    connectExecutor();
}

NotebookWidget::~NotebookWidget()
{
    // Немедленно закрываем LSP-документы, не ждём сборщика мусора: иначе
    // pylsp может ещё несколько секунд держать overlay-файлы уже закрытого
    // блокнота (см. Этап 5).
    if (m_lspBridge) {
        m_lspBridge->closeAllCells();
        m_lspBridge->deleteLater();
    }
}

// Проводка исполнителя. Сама трансляция событий ядра в карточки живёт в
// NotebookRunRouter; здесь — только то, что требует модель/фильтр/уведомления.
void NotebookWidget::connectExecutor()
{
    NotebookExecutor *exec = m_executor;
    if (!exec)
        return;

    connect(exec, &NotebookExecutor::statusTextChanged, this,
            [this](const QString &status) {
                if (m_toolbar) {
                    m_toolbar->setKernelText(status);
                    // ⟳ осмысленна только при живом ядре.
                    m_toolbar->setRestartKernelEnabled(m_executor->isKernelReady());
                }
            });

    connect(exec, &NotebookExecutor::kernelReady, this, [this]() {
        if (m_toolbar)
            m_toolbar->setRestartKernelEnabled(true);
    });

    connect(exec, &NotebookExecutor::kernelFailed, this,
            [this](const QString &message) {
                if (m_toolbar) {
                    m_toolbar->setKernelText(tr("Ошибка"));
                    m_toolbar->setRestartKernelEnabled(false);
                }
                showSaveError(message);
            });

    // --- Роутер: события ядра → карточки --------------------------------
    m_router = new NotebookRunRouter(exec, this);
    m_router->setCellLookup([this](const QString &id) { return widgetForCellId(id); });
    m_router->setCellSource([this](int lastIndex) {
        // Только кодовые ячейки: текст/разметка не исполняются.
        QVector<QPair<QString, QString>> cells;
        const int limit = qMin(lastIndex, m_cells.size() - 1);
        for (int i = 0; i <= limit; ++i) {
            CellWidget *cell = m_cells.at(i);
            if (!cell || cell->cellType() != CellType::Code)
                continue;
            cells.append({cell->cellId(), cell->source()});
        }
        return cells;
    });

    connect(m_router, &NotebookRunRouter::cellStatusChanged, this,
            [this](const QString &) {
                // Статус изменился — при активном фильтре карточка может
                // уйти из списка или вернуться.
                if (m_filter != NotebookFilter::All)
                    applyFilterAfterStatusChange();
            });

    connect(m_router, &NotebookRunRouter::batchFinished, this,
            [this](int total, int failed, bool interrupted, qint64 elapsed,
                   const QString &firstFailedCellId) {
                // Кнопки уже вернул в «готов» сигнал busyChanged(false)
                // роутера — здесь только уведомление и фильтр.
                if (m_notifier) {
                    const QString name = QFileInfo(m_document.filePath()).fileName();
                    if (interrupted)
                        m_notifier->notifyInterrupted(
                            name, tr("Выполнение остановлено пользователем "
                                     "(%1 из %2 ячеек).").arg(total - failed).arg(total));
                    else
                        m_notifier->notifyBatchFinished(name, total, failed, elapsed,
                                                        firstFailedCellId);
                }
                if (m_filter != NotebookFilter::All)
                    applyFilterAfterStatusChange();
                emit batchFinished(total, failed);
            });

    connect(m_router, &NotebookRunRouter::busyChanged, this, [this](bool busy) {
        // Пока идёт пачка: «▶» нельзя нажать дважды, «■» становится живой.
        if (m_toolbar) {
            m_toolbar->setStopEnabled(busy);
            m_toolbar->setRunAllEnabled(!busy);
        }
    });

    // --- Запросы из UI ----------------------------------------------------
    connect(this, &NotebookWidget::runAllRequested, this, [this]() {
        m_router->runAll(NotebookExecutor::Mode::Run);
    });
    connect(this, &NotebookWidget::runCellRequested, this, [this](const QString &cellId) {
        CellWidget *cell = widgetForCellId(cellId);
        if (cell && cell->cellType() != CellType::Code)
            return;   // markdown не исполняется — это не ошибка
        m_router->runUpTo(NotebookExecutor::Mode::Run, indexOfCellId(cellId));
    });
    connect(this, &NotebookWidget::runTestsRequested, this, [this](const QString &cellId) {
        if (cellId.isEmpty())
            m_router->runAll(NotebookExecutor::Mode::Tests);
        else
            m_router->runUpTo(NotebookExecutor::Mode::Tests, indexOfCellId(cellId));
    });
    connect(this, &NotebookWidget::dryRunRequested, this, [this]() {
        m_router->runAll(NotebookExecutor::Mode::DryRun);
    });
    connect(this, &NotebookWidget::shapeCheckRequested, this, [this](const QString &cellId) {
        if (cellId.isEmpty())
            m_router->runAll(NotebookExecutor::Mode::ShapeCheck);
        else
            m_router->runUpTo(NotebookExecutor::Mode::ShapeCheck, indexOfCellId(cellId));
    });
    connect(this, &NotebookWidget::stopRequested, this, [this]() { m_router->stop(); });
}

void NotebookWidget::scrollToCell(const QString &cellId)
{
    CellWidget *cell = widgetForCellId(cellId);
    if (!cell || !m_scroll)
        return;
    // Ячейка могла быть скрыта фильтром — иначе «перейти к проблемной» не
    // сработает: показываем всё перед прокруткой.
    if (cell->isHidden())
        cell->show();
    m_scroll->ensureWidgetVisible(cell, 0, 20);
    if (CodeEditor *ed = cell->editor())
        ed->setFocus();
}

void NotebookWidget::revealInCell(const QString &cellId, int line0, int startCol, int endCol)
{
    CellWidget *cell = widgetForCellId(cellId);
    if (!cell)
        return;

    // Скрытую фильтром ячейку сначала показываем: иначе «перейти к
    // совпадению» молча ничего не делает.
    if (cell->isHidden())
        cell->show();
    if (m_scroll)
        m_scroll->ensureWidgetVisible(cell, 0, 20);

    CodeEditor *ed = cell->editor();
    if (!ed || !ed->document())
        return;

    const QTextBlock block = ed->document()->findBlockByLineNumber(qMax(0, line0));
    if (!block.isValid()) {
        ed->setFocus();
        return;
    }

    QTextCursor cursor(ed->document());
    const int lineStart = block.position();
    const int lineLen = qMax(0, block.length() - 1);   // без завершающего \n
    const int from = qBound(0, startCol, lineLen);
    const int to   = qBound(from, endCol, lineLen);

    cursor.setPosition(lineStart + from);
    if (to > from)
        cursor.setPosition(lineStart + to, QTextCursor::KeepAnchor);

    ed->setTextCursor(cursor);
    ed->centerCursor();
    ed->setFocus();
}

bool NotebookWidget::setPythonInterpreter(const QString &pythonPath)
{
    NotebookExecutor *exec = m_executor;
    if (!exec)
        return false;
    if (exec->isRunning() || exec->isKernelReady())
        return true;    // уже взлетел — менять поздно, считаем что всё ок
    const bool changed = (m_pythonPath != pythonPath);
    m_pythonPath = pythonPath;
    exec->setPythonPath(pythonPath);
    // Настройки пришли после открытия файла. НЕ перезапускаем
    // фоновую проверку на каждое открытие вкладки (это лишние две секунды и
    // лишний процесс): только если путь реально сменился и ничего ещё не висит.
    if (!changed || m_pythonPath.trimmed().isEmpty())
        return true;                     // сброс настроек — перепроверять нечем

    // Путь сменился. Если стартовавшая раньше проверка ещё жива — она
    // ушла на старый интерпретатор, её результат устарел: отменяем и перезапускаем.
    // Без этого мы получали ложное «nbformat недоступен»: проверка успевала
    // уйти на python3 из PATH до того, как главное окно передавало интерпретатор проекта.
    if (m_nbformatProcess) {
        m_nbformatProcess->disconnect(this);
        m_nbformatProcess->kill();
        m_nbformatProcess->deleteLater();
        m_nbformatProcess = nullptr;
    }
    startBackgroundNbFormatCheck();
    return true;
}

QString NotebookWidget::resolvePython() const
{
    // Порядок как в исполнителе: сначала настройка проекта, потом PATH.
    if (!m_pythonPath.trimmed().isEmpty() && QFileInfo(m_pythonPath).isExecutable())
        return m_pythonPath;
    return m_executor ? m_executor->pythonPath() : QString();
}

bool NotebookWidget::isNotebookPath(const QString &path)
{
    // Правило живёт в filekind.h: его спрашивают ещё несколько точек входа.
    return kindOfFile(path) == FileKind::Kind::Notebook;
}

// ---------------------------------------------------------------------------
// Построение UI
// ---------------------------------------------------------------------------
void NotebookWidget::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    buildToolbar();
    // Тулбар не кладём в layout: по макету он живёт в общем заголовке окна.
    // Кто его заберёт — см. releaseToolbar(); если никто (например, тест),
    // виджет держится как дочерний и не мешает.
    m_toolbar->setParent(this);
    m_toolbar->hide();

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background:transparent; }"));

    m_container = new QWidget(m_scroll);
    m_container->setObjectName(QStringLiteral("NotebookContainer"));
    m_container->setStyleSheet(QStringLiteral(
        "QWidget#NotebookContainer { background:#f1f3f4; }"));
    m_containerLayout = new QVBoxLayout(m_container);
    m_containerLayout->setContentsMargins(14, 10, 14, 10);
    m_containerLayout->setSpacing(10);
    m_containerLayout->addStretch(1);

    m_scroll->setWidget(m_container);
    root->addWidget(m_scroll, 1);
}

void NotebookWidget::buildToolbar()
{
    m_toolbar = new NotebookToolbar(this);
    m_toolbar->setFilePathToolTip(m_document.filePath());
    m_toolbar->setFileName(QFileInfo(m_document.filePath()).fileName());

    // Панель только эмитит запросы — вся логика остаётся в блокноте.
    connect(m_toolbar, &NotebookToolbar::runAllRequested, this, &NotebookWidget::runAll);
    connect(m_toolbar, &NotebookToolbar::stopRequested, this, &NotebookWidget::stopExecution);
    connect(m_toolbar, &NotebookToolbar::restartKernelRequested, this, [this]() {
        if (!m_executor)
            return;
        m_executor->resetKernel();
        // Ядро живо, но переменные прежние результаты уже не объясняют —
        // гасим вердикты и плашки, как после «Сбросить статусы».
        resetGutterStatuses();
        for (const QPointer<CellWidget> &cell : m_cells) {
            if (!cell)
                continue;
            if (cell->output())
                cell->output()->clear();
            cell->setExecutionCount(QJsonValue());
            cell->hideDiagnosticBanner();
        }
        m_toolbar->setKernelText(tr("Ядро перезапущено"));
    });
    connect(m_toolbar, &NotebookToolbar::undoRequested, this, &NotebookWidget::undoFromToolbar);
    connect(m_toolbar, &NotebookToolbar::redoRequested, this, &NotebookWidget::redoFromToolbar);

    // «+ Ячейка»
    connect(m_toolbar, &NotebookToolbar::insertCodeCellRequested, this,
            [this]() { insertCell(CellType::Code); });
    connect(m_toolbar, &NotebookToolbar::insertMarkdownCellRequested, this,
            [this]() { insertCell(CellType::Markdown); });
    connect(m_toolbar, &NotebookToolbar::insertAboveRequested,
            this, &NotebookWidget::insertCellAbove);
    connect(m_toolbar, &NotebookToolbar::insertBelowRequested,
            this, &NotebookWidget::insertCellBelow);

    // «Отображение»
    // Меню «Отображение → Проверять стиль PEP8»: серый слой pycodestyle.
    connect(m_toolbar, &NotebookToolbar::pep8StyleToggled, this,
            &NotebookWidget::setPep8StyleVisible);

    // Меню «Отображение → Показывать пробелы и табы» (вид Json).
    connect(m_toolbar, &NotebookToolbar::showSpacesToggled, this,
            &NotebookWidget::setShowSpacesVisible);

    connect(m_toolbar, &NotebookToolbar::limitHeightsToggled,
            this, &NotebookWidget::toggleLimitHeights);
    connect(m_toolbar, &NotebookToolbar::expandAllRequested,
            this, &NotebookWidget::expandAllCells);
    connect(m_toolbar, &NotebookToolbar::collapseOutputsRequested,
            this, &NotebookWidget::collapseAllOutputs);
    connect(m_toolbar, &NotebookToolbar::clearOutputsRequested,
            this, &NotebookWidget::clearAllOutputs);
    connect(m_toolbar, &NotebookToolbar::saveOutputsToggled, this, [this](bool on) {
        m_saveOutputs = on;
        markModified();
    });

    // «Тесты»
    connect(m_toolbar, &NotebookToolbar::runAllTestsRequested, this,
            [this]() { emit runTestsRequested(QString()); });
    connect(m_toolbar, &NotebookToolbar::runCellTestsRequested, this, [this]() {
        const int idx = activeCellIndex();
        emit runTestsRequested(idx >= 0 ? m_document.cell(idx).cellId : QString());
    });
    connect(m_toolbar, &NotebookToolbar::restartFailedTestsRequested,
            this, &NotebookWidget::restartFailedTests);
    connect(m_toolbar, &NotebookToolbar::dryRunRequested, this,
            &NotebookWidget::dryRunRequested);
    connect(m_toolbar, &NotebookToolbar::shapeCheckRequested, this, [this]() {
        const int idx = activeCellIndex();
        emit shapeCheckRequested(idx >= 0 ? m_document.cell(idx).cellId : QString());
    });
    connect(m_toolbar, &NotebookToolbar::generateTestTemplateRequested,
            this, &NotebookWidget::generateTestTemplate);
    connect(m_toolbar, &NotebookToolbar::resetGutterStatusesRequested,
            this, &NotebookWidget::resetGutterStatuses);

    // Фильтр ячеек приходит из общего заголовка окна (NotebookHeaderBar):
    // см. setNotebookFilter() — панель блокнота кнопку больше не содержит.
}

// ---------------------------------------------------------------------------
// Загрузка
// ---------------------------------------------------------------------------
bool NotebookWidget::load()
{
    const auto status = m_document.loadFromFile(m_document.filePath());
    if (status != NotebookDocument::LoadStatus::Ok) {
        m_lastError = m_document.lastError();
        m_loaded = false;
        return false;
    }
    m_loaded = true;
    m_lastError.clear();

    // Пересобираем виртуальный .py и пересоздаём карточки.
    m_sourceMap.rebuild(m_document);

    // LSP-мост создаём один раз при первой загрузке.
    if (!m_lspBridge) {
        m_lspBridge = new NotebookLspBridge(this);
        m_lspBridge->setNotebookPath(m_document.filePath());
        m_lspBridge->setSourceMap(&m_sourceMap);
        // Слой стиля PEP8 — по настройке блокнота (по умолчанию выключен).
        m_lspBridge->setStyleEnabled(m_pep8Style);
        connect(m_lspBridge, &NotebookLspBridge::cellDiagnosticsReady,
                this, &NotebookWidget::applyDiagnosticsToCell);
        connect(m_lspBridge, &NotebookLspBridge::cellVerdictChanged,
                this, &NotebookWidget::applyVerdictToCell);
        // Полный список проблем → столбик под карточкой.
        connect(m_lspBridge, &NotebookLspBridge::cellProblemsChanged,
                this, [this](const QString &cellId,
                             const QVector<NotebookLspBridge::CellVerdict::Item> &items) {
                    if (CellWidget *cell = widgetForCellId(cellId)) {
                        QVector<CellWidget::ProblemLine> lines;
                        lines.reserve(items.size());
                        for (const auto &item : items)
                            lines.append({ item.code, item.message, item.line,
                                           item.severity });
                        cell->setLspProblems(lines);
                    }
                });
        // Смена слоя стиля: волны перерисовываются из кэша моста без
        // перестройки карточек ячеек.
        connect(m_lspBridge, &NotebookLspBridge::diagnosticsRefreshed,
                this, [this](const QString &cellId) {
                    applyDiagnosticsToCell(cellId,
                                           m_lspBridge->diagnosticsFor(cellId));
                });
        // Регистрация в хосте (Neuro_programm) — через registerWithHost(),
        // чтобы publishDiagnostics перехватывал overlay-файлы ячеек (Этап 5).
        registerWithHost();
    } else {
        m_lspBridge->setSourceMap(&m_sourceMap);
    }

    rebuildWidgets();
    refreshTitle();
    emit modificationChanged(false);

    // Фоновая проверка схемы: файл мог прийти извне (git checkout, почта) —
    // такое никто не проверял схемой. UI не блокируем, ошибка — только в бейдж и D-Bus.
    startBackgroundNbFormatCheck();
    return true;
}


void NotebookWidget::setFilePath(const QString &path)
{
    m_document.setFilePath(path);
    setObjectName(path);
    if (m_toolbar) {
        m_toolbar->setFileName(QFileInfo(path).fileName());
        m_toolbar->setFilePathToolTip(path);
    }
    m_document.setModified(false);
    refreshTitle();
    if (m_lspBridge)
        m_lspBridge->setNotebookPath(path);
}

void NotebookWidget::showSaveError(const QString &message)
{
    m_lastError = message;
    if (m_toolbar) {
        // Ошибка запуска/сохранения — статус в бейдже ядра, а не модальное
        // окно поверх всей IDE (при «Run All» это раздражает).
        m_toolbar->setKernelText(tr("Ошибка"));
        m_toolbar->kernelBadge()->setToolTip(message);
    }
    qWarning() << "[NOTEBOOK]" << m_document.filePath() << message;
}

// ---------------------------------------------------------------------------
// Сохранение
// ---------------------------------------------------------------------------
bool NotebookWidget::save()
{
    // Файл не загрузился (битый JSON, nbformat 3, нет прав на чтение) —
    // сохранять НЕЛЬЗЯ: модель пустая, и запись затрёт пользовательский файл
    // пустым блокнотом. Это самая дорогая ошибка сохранения, поэтому проверка
    // стоит первой.
    if (!m_loaded) {
        const QString reason = tr("блокнот не загружен: %1").arg(m_lastError);
        showSaveError(tr("Блокнот не загружен — сохранение отменено, "
                         "чтобы не затереть файл: %1")
                          .arg(m_lastError));
        emit saveFinished(false, m_document.filePath(), reason);
        return false;
    }

    // 1. Правки из редактора приходят в модель сигналом cellSourceEdited —
    //    на каждое изменение текста. Переносить «ещё раз» по всем карточкам
    //    при сохранении не нужно и ОПАСНО: если редактор в этот момент не
    //    успел обновиться (программная правка, режим «Json», undo), старый
    //    текст карточки затрёт свежую правку модели, и Ctrl+S запишет
    //    неизменённый файл.
    //    Тип ячейки тоже меняется через setCellType (там же сигнал в модель).

    // 2. ПРОВЕРКА ЯЧЕЕК ПЕРЕД СОХРАНЕНИЕМ. Заказчик просил: «если в ячейках
    //    ошибки синтаксиса, всё останавливается». Проверяем каждую code-
    //    ячейку; если хоть одна плохая — на диск НЕ пишем и показываем список.
    //    Это дешевле и точнее, чем проверять уже собранный JSON: невалидный
    //    JSON мы бы и так не собрали, а вот syntactically-битый Python
    //    собрался бы прекрасно и затёр рабочий файл.
    if (const QString cellProblems = checkCellsForSave(); !cellProblems.isEmpty()) {
        const QString msg =
            tr("Сохранение отменено: в блокноте есть ошибки синтаксиса.\n\n%1\n\n"
               "Файл на диске не изменён. Исправьте отмеченные ячейки и сохраните снова.")
                .arg(cellProblems);
        m_lastError = msg;
        QMessageBox::warning(this, tr("Сохранение отменено"), msg);
        // В уведомление — первая строка списка, целиком он висит в диалоге.
        emit saveFinished(false, m_document.filePath(),
                          tr("ошибки синтаксиса в ячейках: %1")
                              .arg(cellProblems.split(QLatin1Char('\n')).value(0).trimmed()));
        return false;
    }

    // 2b. Если «Сохранять выводы» ВЫКЛЮЧЕНО — чистим outputs/execution_count.
    //    Галочка по умолчанию включена: по умолчанию сохранение не должно
    //    терять ни одного байта из файла.
    if (!m_saveOutputs) {
        for (int i = 0; i < m_document.cellCount(); ++i) {
            NotebookCell &cell = m_document.cell(i);
            if (cell.isCode()) {
                cell.executionCount = QJsonValue(QJsonValue::Null);
                cell.outputs = QJsonArray();
            }
        }
    }

    // 3. Слияние в файл: дословные срезы + пересборка правленых ячеек,
    //    проверка JSON, атомарная замена оригинала с копией .bak.
    if (!saveDocumentTo(m_document.filePath())) {
        // saveDocumentTo уже положил причину в m_lastError.
        emit saveFinished(false, m_document.filePath(),
                          m_lastError.isEmpty() ? tr("неизвестная ошибка") : m_lastError);
        return false;
    }

    // 4. Запись состоялась: снимаем метку изменений, иначе звёздочка в
    //    заголовке не гаснет никогда (markModified() здесь — ошибка).
    m_document.setModified(false);
    refreshTitle();
    emit modificationChanged(false);
    refreshUndoButtons();
    if (m_lspBridge)
        m_lspBridge->setNotebookPath(m_document.filePath());
    emit saveFinished(true, m_document.filePath(), QString());
    return true;
}

bool NotebookWidget::saveAs(const QString &path)
{
    if (path.trimmed().isEmpty())
        return false;
    return saveDocumentTo(path);
}

bool NotebookWidget::saveDocumentTo(const QString &path)
{
    // Страж отступов: если python-код потерял все строки с отступом, писать
    // НЕЛЬЗЯ — файл, который открывался, перестанет запускаться. Сравниваем
    // то, что было в файле, с тем, что собираемся писать.
    const IndentationGuard::Result guard = checkIndentationLoss();
    if (guard.verdict == IndentationGuard::Verdict::Lost) {
        showSaveError(guard.message);
        return false;
    }
    if (guard.verdict == IndentationGuard::Verdict::Suspicious && m_confirmIndentLoss) {
        const auto answer = QMessageBox::warning(
            this, tr("Проверьте отступы"),
            guard.message + tr("\n\nВсё равно сохранить?"),
            QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Save) {
            m_lastError = tr("Сохранение отменено пользователем");
            return false;
        }
    }

    // Бэкап — один раз за сессию, перед первой перезаписью уже существующего
    // файла. Дешёвая страховка от неудачного первого сохранения.
    if (!m_backupDone && QFileInfo::exists(path)) {
        const QString backup = path + QStringLiteral(".bak");
        if (QFileInfo::exists(backup))
            QFile::remove(backup);
        if (QFile::copy(path, backup))
            m_backupDone = true;
        // Ошибка копии не мешает записи: QSaveFile всё равно атомарен.
    }

    if (!m_document.saveToFile(path)) {
        showSaveError(tr("Ошибка записи %1: %2")
                          .arg(path, m_document.lastError()));
        return false;
    }
    m_lastError.clear();

    // Срезы в модели уже пересчитаны под записанный буфер (saveToFile).
    // Карточкам отдаём новые срезы, иначе вид «Json» показывал бы старый файл.
    for (int i = 0; i < m_cells.size() && i < m_document.cellCount(); ++i) {
        CellWidget *cell = m_cells.at(i);
        if (!cell)
            continue;
        cell->setCellJsonObject(m_document.rawCellToJson(i).isEmpty()
                                    ? m_document.cellToJson(i)
                                    : m_document.rawCellToJson(i));
        cell->setCellJsonText(m_document.rawCellSlice(i));
        cell->refreshJsonView();
    }

    // Файл сохранён — кэш-копия больше не нужна.
    const QString cache = autosavePath();
    if (!cache.isEmpty() && QFileInfo::exists(cache))
        QFile::remove(cache);
    return true;
}

QString NotebookWidget::checkCellsForSave()
{
    // Проходим по всем code-ячейкам, собираем проблемы с номерами ячеек.
    // Метку в шапке ставим/снимаем по ходу — пользователь видит, какие
    // именно ячейки мешают сохранению.
    QStringList report;
    int badCells = 0;

    for (int i = 0; i < m_document.cellCount(); ++i) {
        const NotebookCell &cell = m_document.cell(i);
        CellWidget *widget = (i < m_cells.size()) ? m_cells.at(i).data() : nullptr;
        if (!cell.isCode()) {
            if (widget)
                widget->setSyntaxProblem(QString());
            continue;
        }

        const SyntaxCheck::Result r = SyntaxCheck::check(cell.source);
        if (r.ok()) {
            if (widget)
                widget->setSyntaxProblem(QString());
            continue;
        }

        ++badCells;
        const QString text = tr("Ячейка %1: %2").arg(i + 1).arg(r.summary());
        report << text;
        if (widget) {
            // Синтаксис — самый важный уровень: файл с ним просто не
            // сохранится. Показываем ВСЕ проблемы ячейки столбиком, чтобы не
            // пришлось исправлять по одной за прогон.
            QVector<CellWidget::ProblemLine> lines;
            lines.reserve(r.problems.size());
            for (const SyntaxCheck::Problem &p : r.problems)
                lines.append({ p.code, p.message, p.line, 1 });
            widget->showProblems(lines);
        }
    }

    if (badCells == 0)
        return QString();
    return report.join(QLatin1Char('\n'));
}

IndentationGuard::Result NotebookWidget::checkIndentationLoss() const
{
    // «Было» — python-код как он лежал в файле (срезы неизменённых ячеек и
    // исходный текст ячеек). «Стало» — то, что сейчас в документе.
    QStringList before;
    QStringList after;
    for (int i = 0; i < m_document.cellCount(); ++i) {
        const NotebookCell &cell = m_document.cell(i);
        if (!cell.isCode())
            continue;
        after << cell.source;
        const QJsonObject raw = m_document.rawCellToJson(i);
        if (raw.isEmpty()) {
            // Ячейка добавлена в сессии — «было» для неё это же, что «стало»:
            // потерять отступы, которых в файле не было, нельзя.
            before << cell.source;
        } else {
            before << NotebookDocument::joinSource(raw.value(QStringLiteral("source")));
        }
    }
    return IndentationGuard::check(before, after);
}

bool NotebookWidget::checkCellsWithAst()
{
    // Собираем исходники code-ячеек по порядку; индекс в отчёте — индекс
    // ячейки в документе, поэтому запоминаем соответствие.
    QVector<QString> sources;
    QVector<int> docIndices;
    for (int i = 0; i < m_document.cellCount(); ++i) {
        if (!m_document.cell(i).isCode())
            continue;
        sources.append(m_document.cell(i).source);
        docIndices.append(i);
    }
    if (sources.isEmpty())
        return true;

    AstCheck::Request request;
    request.cellSources = sources;
    // Интерпретатор — тот же, что у исполнителя: проверять одним Python,
    // а исполнять другим — верный способ пропустить версионную разницу.
    if (m_executor)
        request.pythonPath = m_executor->pythonPath();

    const AstCheck::Result result = AstCheck::check(request);
    if (result.unavailable) {
        // Наша поломка (нет python, таймаут) — запуск НЕ блокируем, но
        // говорим об этом, чтобы «почему не проверили» не осталось загадкой.
        qWarning() << "[NOTEBOOK] ast-проверка недоступна:" << result.unavailableReason;
        if (m_toolbar)
            m_toolbar->setKernelText(tr("проверка недоступна"));
        return true;
    }
    if (result.ok())
        return true;

    QStringList report;
    for (const AstCheck::Problem &p : result.problems) {
        const int docIndex =
            (p.cellIndex >= 0 && p.cellIndex < docIndices.size())
                ? docIndices.at(p.cellIndex) : p.cellIndex;
        const QString text =
            p.line > 0
                ? tr("Ячейка %1, строка %2: %3").arg(docIndex + 1).arg(p.line).arg(p.message)
                : tr("Ячейка %1: %2").arg(docIndex + 1).arg(p.message);
        report << text;
        if (docIndex >= 0 && docIndex < m_cells.size())
            if (CellWidget *widget = m_cells.at(docIndex).data())
                // ast даёт настоящий SyntaxError от CPython — это уровень
                // ошибки, а код E201 ставим свой: у парсера его нет,
                // а пилюля над ячейкой без кода бесполезна.
                widget->showProblems({ { QStringLiteral("E201"), p.message,
                                         p.line, 1 } });
    }

    const QString msg = tr("Запуск отменён: Python не может разобрать код.\n\n%1\n\n"
                           "Исправьте и запустите снова.")
                            .arg(report.join(QLatin1Char('\n')));
    m_lastError = msg;
    QMessageBox::warning(this, tr("Запуск отменён"), msg);
    if (m_toolbar)
        m_toolbar->setRunAllEnabled(true);
    return false;
}

// ---------------------------------------------------------------------------
// Проверка схемы Jupyter (nbformat)
// ---------------------------------------------------------------------------
bool NotebookWidget::checkNbFormatBeforeRun()
{
    const QString path = m_document.filePath();
    if (path.trimmed().isEmpty() || !m_loaded)
        return true;                        // писать и проверять нечего

    const QString python = resolvePython();
    const NbFormatCheck::Result result = NbFormatCheck::check(path, python);

    if (result.verdict == NbFormatCheck::Verdict::Unavailable) {
        // Наша поломка (нет nbformat, таймаут) — не блокируем: иначе
        // пользователь с «чистым» venv не смог бы запустить вообще ничего.
        qWarning() << "[NOTEBOOK] nbformat-проверка недоступна:"
                   << result.unavailableReason;
        emit nbformatChecked(true, path, result.summary());
        return true;
    }
    if (result.acceptable()) {
        // Предупреждения (MissingIDFieldWarning) не мешают запуску.
        emit nbformatChecked(true, path, result.summary());
        return true;
    }

    const QString msg =
        tr("Запуск отменён: блокнот не соответствует схеме Jupyter (nbformat).\n\n%1\n\n"
           "Файл на диске не изменён. Копия в out/ была бы "
           "непригодна как артефакт воспроизводимости.")
            .arg(result.errors.mid(0, 4).join(QLatin1Char('\n')));
    m_lastError = msg;
    QMessageBox::warning(this, tr("Запуск отменён"), msg);
    if (m_toolbar) {
        m_toolbar->setKernelText(tr("схема нарушена"));
        m_toolbar->kernelBadge()->setToolTip(result.errors.join(QLatin1Char('\n')));
        m_toolbar->setRunAllEnabled(true);
    }
    emit nbformatChecked(false, path, result.summary());
    return false;
}

NbFormatCheck::Result NotebookWidget::checkNbFormatNow()
{
    NbFormatCheck::Result result;
    const QString path = m_document.filePath();
    if (path.trimmed().isEmpty()) {
        result.verdict = NbFormatCheck::Verdict::Unavailable;
        result.unavailableReason = tr("блокнот ещё не сохранён на диск");
        emit nbformatChecked(false, path, result.summary());
        return result;
    }

    const QString python = resolvePython();
    result = NbFormatCheck::check(path, python);

    // Человек нажал пункт меню — отчёт нужен в любом случае,
    // включая «всё в порядке» — иначе непонятно, сработало ли.
    QStringList lines;
    if (result.verdict == NbFormatCheck::Verdict::Unavailable) {
        lines << tr("Проверить не удалось: %1").arg(result.unavailableReason);
        QMessageBox::information(this, tr("Проверка блокнота"), lines.join(QLatin1Char('\n')));
    } else {
        if (result.verdict == NbFormatCheck::Verdict::Ok)
            lines << tr("Файл соответствует схеме Jupyter (nbformat в порядке).");
        for (const QString &e : result.errors)
            lines << QStringLiteral("• ") + e;
        for (const QString &w : result.warnings)
            lines << QStringLiteral("⚠ ") + w;
        QMessageBox box(result.errors.isEmpty() ? QMessageBox::Information : QMessageBox::Warning,
                        tr("Проверка блокнота"),
                        lines.join(QLatin1Char('\n')), QMessageBox::Ok, this);
        box.exec();
    }

    if (m_toolbar)
        m_toolbar->kernelBadge()->setToolTip(result.summary());
    emit nbformatChecked(result.acceptable(), path, result.summary());
    return result;
}

void NotebookWidget::startBackgroundNbFormatCheck()
{
    // Фоном и только при открытии: холодный импорт nbformat — порядка
    // двух секунд, держать UI столько нельзя.
    if (!m_loaded)
        return;
    const QString path = m_document.filePath();
    if (path.trimmed().isEmpty())
        return;
    if (m_nbformatProcess)                   // предыдущая ещё идёт — не плодим процессы
        return;

    const QString python = resolvePython();
    // Кэш «этим python уже проверяли и nbformat там нет» — иначе каждый
    // setPythonInterpreter запускал бы заведомо бесполезный процесс.
    static thread_local QString unusablePython;
    if (!python.isEmpty() && python == unusablePython)
        return;

    auto *process = new QProcess(this);
    m_nbformatProcess = process;
    process->setProgram(python.isEmpty() ? QStringLiteral("python3") : python);
    process->setArguments({ QStringLiteral("-I"), QStringLiteral("-c"),
                            NbFormatCheck::helperScript(), path });

    connect(process, &QProcess::finished, this,
            [this, process, path](int, QProcess::ExitStatus) {
                const QString out = QString::fromUtf8(process->readAllStandardOutput());
                const QString program = process->program();
                process->deleteLater();
                m_nbformatProcess = nullptr;

                QStringList errors, warnings;
                bool unavailable = false;
                for (const QString &line : out.split(QLatin1Char('\n'))) {
                    if (line.trimmed().isEmpty())
                        continue;
                    const int tab = line.indexOf(QLatin1Char('\t'));
                    const QString tag = (tab < 0) ? line : line.left(tab);
                    const QString text = (tab < 0) ? QString() : line.mid(tab + 1);
                    if (tag == QLatin1String("ERROR") || tag == QLatin1String("LOAD"))
                        errors << text;
                    else if (tag == QLatin1String("WARN"))
                        warnings << text;
                    else if (tag == QLatin1String("NOIMPORT")) {
                        unavailable = true;
                        unusablePython = program;
                        qInfo() << "[NOTEBOOK] nbformat недоступен:" << text;
                    }
                }
                if (unavailable)
                    return;                  // наша поломка — молчим

                if (errors.isEmpty()) {
                    // Файл в порядке: ни плашки, ни уведомления — шум на каждое
                    // открытие быстро отучил бы от самой проверки. Предупреждения — в лог.
                    for (const QString &w : warnings)
                        qInfo() << "[NOTEBOOK] nbformat:" << w;
                    return;
                }

                qWarning() << "[NOTEBOOK] файл не по схеме nbformat:" << errors;
                if (m_toolbar) {
                    m_toolbar->setKernelText(tr("схема нарушена"));
                    m_toolbar->kernelBadge()->setToolTip(errors.join(QLatin1Char('\n')));
                }
                emit nbformatChecked(false, path, errors.value(0).left(200));
            });
    connect(process, &QProcess::errorOccurred, this,
            [this, process](QProcess::ProcessError) {
                qInfo() << "[NOTEBOOK] фоновая проверка nbformat не запустилась:"
                        << process->errorString();
                m_nbformatProcess = nullptr;
                process->deleteLater();
            });
    process->start();
}

bool NotebookWidget::saveBeforeRun()
{
    // Ошибку показывать не нужно: save() уже объяснил причину (диалог или
    // плашка). Здесь важно только решение — запускать или нет.
    if (!m_loaded)
        return false;
    if (m_document.filePath().trimmed().isEmpty())
        return false;                       // некуда писать — вызвавший спросит путь
    if (!m_document.isModified())
        return true;                        // на диске уже актуально
    return save();
}

QString NotebookWidget::autosavePath() const
{
    const QString file = m_document.filePath();
    if (file.trimmed().isEmpty())
        return QString();

    // Имя папки — хеш полного пути: у двух блокнотов с одинаковым именем
    // из разных папок не будет общей кэш-копии.
    const QString cacheRoot =
        QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
        + QStringLiteral("/pytorch-studio/nb_autosave");
    const QString hash = QString::number(qHash(file), 16);
    return cacheRoot + QLatin1Char('/') + hash + QLatin1Char('/')
           + QFileInfo(file).fileName();
}

bool NotebookWidget::autosaveToCache()
{
    const QString cache = autosavePath();
    if (cache.isEmpty())
        return false;
    if (!m_loaded || !m_document.isModified())
        return false;

    // Пишем через ту же дословную сборку, но НЕ трогая состояние документа:
    // автосохранение не должно снимать метку правок и не меняет m_filePath.
    // Поэтому используем отдельный NotebookDocument-«снимок» на том же JSON.
    const QByteArray json = m_document.toJson(true);
    if (json.isEmpty())
        return false;

    if (!QDir().mkpath(QFileInfo(cache).absolutePath()))
        return false;

    QSaveFile file(cache);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(json) != json.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

void NotebookWidget::setAutosaveEnabled(bool on)
{
    m_autosaveEnabled = on;
    if (!m_autosaveTimer)
        return;
    if (on)
        m_autosaveTimer->start();
    else
        m_autosaveTimer->stop();
}



// ---------------------------------------------------------------------------
// Построение карточек
// ---------------------------------------------------------------------------
CellWidget *NotebookWidget::createCellWidget(int index)
{
    const NotebookCell &model = m_document.cell(index);
    auto *cell = new CellWidget(m_container);
    cell->initFromData(model.cellId, model.type, model.source,
                       model.executionCount, model.outputs);
    // Режим «Json» показывает ячейку «точь-в-точь как в файле»:
    // 1) дословный срез объекта из .ipynb (NotebookDocument::rawCellSlice) —
    //    сохраняются пробелы, порядок ключей и кавычки;
    // 2) если среза нет (ячейка добавлена в сессии) — объект модели, чтобы
    //    Json всё равно показывал актуальные данные.
    cell->setCellJsonObject(m_document.rawCellToJson(index).isEmpty()
                                ? m_document.cellToJson(index)
                                : m_document.rawCellToJson(index));
    cell->setCellJsonText(m_document.rawCellSlice(index));
    // Флаг «Показывать пробелы» переживает создание новых карточек.
    cell->setShowSpaces(m_showSpaces);
    cell->setDisplayIndex(index + 1);

    // Режим тоже общий на блокнот: новая ячейка появляется в том виде,
    // в котором сейчас смотрят остальные, а не сбивает их на «Код».
    if (m_allViewMode != int(CellWidget::ViewMode::Code)) {
        cell->setViewMode(CellWidget::ViewMode(m_allViewMode));
    }

    // LSP: overlay-файл ячейки как «путь редактора». По нему pylsp
    // привяжет diagnostic/hover/completion к конкретной ячейке.
    if (m_lspBridge && cell->editor()) {
        const QString overlay = m_lspBridge->overlayPathFor(model.cellId);
        if (!overlay.isEmpty())
            cell->editor()->currentFilePath = overlay;
    }

    connectCellWidget(cell);
    return cell;
}

// Режим содержимого ВСЕХ ячеек сразу. Область действия — весь блокнот:
// заказчик прямо развёл роли («первая работает со всеми ячейками сразу,
// остальные — каждая со своей ячейкой»). Замок каждой карточки при этом
// не трогается: он отвечает за ПРАВКУ, а не за вид, и в Json правки нет
// ни у кого независимо от замка.
void NotebookWidget::setAllViewModes(int mode)
{
    const CellWidget::ViewMode vm = static_cast<CellWidget::ViewMode>(mode);
    if (m_allViewMode == mode)
        return;
    m_allViewMode = mode;

    // Один проход по карточкам. Без пересборки документа и без прокрутки
    // «наверх»: setViewMode подменяет текст редактора на месте.
    for (const QPointer<CellWidget> &cell : m_cells) {
        if (cell)
            cell->setViewMode(vm);
    }
    emit viewModeChanged(mode);
}

void NotebookWidget::connectCellWidget(CellWidget *cell)
{
    connect(cell, &CellWidget::cellSourceEdited,
            this, &NotebookWidget::onCellSourceEdited);
    // Якорь прокрутки — ДО того как комбобокс перестроит карточку.
    connect(cell, &CellWidget::cellTypeAboutToChange,
            this, [this, cell](const QString &) {
                captureScrollAnchor(indexOfCellId(cell->cellId()));
            });
    // Правка Json-вида: metadata/outputs/execution_count одним сигналом.
    connect(cell, &CellWidget::cellJsonEdited,
            this, &NotebookWidget::onCellJsonEdited);
    // Клик по бейджу ошибки — докрутить карточку до плашки описания
    // (плашка стоит под содержимым ячейки, как в макете).
    connect(cell, &CellWidget::diagnosticBannerRevealRequested,
            this, [this, cell](const QString &) {
                if (!m_scroll)
                    return;
                m_scroll->ensureWidgetVisible(cell, 0, 8);
            });
    connect(cell, &CellWidget::runRequested,
            this, &NotebookWidget::onCellRunRequested);
    connect(cell, &CellWidget::moveUpRequested,
            this, &NotebookWidget::onCellMoveUpRequested);
    connect(cell, &CellWidget::moveDownRequested,
            this, &NotebookWidget::onCellMoveDownRequested);
    connect(cell, &CellWidget::deleteRequested,
            this, &NotebookWidget::onCellDeleteRequested);
    connect(cell, &CellWidget::editorGainedFocus, this, [this](const QString &) {
        syncActiveCellFromFocus();
    });
}

void NotebookWidget::rebuildWidgets()
{
    // Удаляем все старые карточки (кроме stretch — он в конце).
    for (const QPointer<CellWidget> &w : std::as_const(m_cells)) {
        if (w) {
            m_containerLayout->removeWidget(w);
            w->deleteLater();
        }
    }
    m_cells.clear();

    for (int i = 0; i < m_document.cellCount(); ++i) {
        CellWidget *cell = createCellWidget(i);
        m_containerLayout->insertWidget(m_containerLayout->count() - 1, cell);
        m_cells.append(cell);
    }
    // Убедимся, что percent-stretch остался в конце.
    refreshCellIndices();
}

void NotebookWidget::rebuildFromIndex(int fromIndex)
{
    const int from = qMax(0, fromIndex);
    // Стратегия: пересоздаём ТОЛЬКО хвост. Усечение карточки удаляет её
    // редактор, а вместе с ним undo-историю ячейки — поэтому трогаем лишь
    // те карточки, у которых изменились модель или позиция, а «голову»
    // оставляем живой. Полная пересборка осталась в rebuildWidgets()
    // (загрузка файла, замена всего набора).
    if (from >= m_cells.size()) {
        refreshCellIndices();
        return;
    }
    for (int i = from; i < m_cells.size(); ++i) {
        CellWidget *w = m_cells.at(i);
        if (!w)
            continue;
        m_containerLayout->removeWidget(w);
        w->deleteLater();
    }
    m_cells.resize(from);

    for (int i = from; i < m_document.cellCount(); ++i) {
        CellWidget *cell = createCellWidget(i);
        m_containerLayout->insertWidget(m_containerLayout->count() - 1, cell);
        m_cells.append(cell);
    }
    refreshCellIndices();
}

// Переключение слоя стиля: мост перестаёт/начинает отдавать PEP8-коды,
// а ячейки получают свежую диагностику (мост пересобирает их сам через
// повторный overlay-didChange — просим его пересчитать всё разом).
void NotebookWidget::setShowSpacesVisible(bool on)
{
    m_showSpaces = on;
    // Только прорисовка: данные, диагностика и сохранение не затрагиваются.
    for (int i = 0; i < m_document.cellCount(); ++i) {
        if (CellWidget *cell = widgetForCellId(m_document.cell(i).cellId))
            cell->setShowSpaces(on);
    }
}

void NotebookWidget::setPep8StyleVisible(bool on)
{
    if (m_pep8Style == on)
        return;
    m_pep8Style = on;
    if (!m_lspBridge) {
        refreshDiagnosticsSummary();
        return;
    }

    m_lspBridge->setStyleEnabled(on);

    // pylsp не присылает диагностику повторно, если текст не менялся, поэтому
    // показываем/прячем слой локально из кэша моста. Карточки НЕ пересоздаём
    // (useStableCellLook) — иначе у ячейки появился бы новый QTextDocument и
    // волны ушли бы вместе со старым. Мост сам отфильтрует кэш по флагу.
    for (int i = 0; i < m_document.cellCount(); ++i) {
        const QString id = m_document.cell(i).cellId;
        if (id.isEmpty())
            continue;
        m_lspBridge->refreshCellDisplay(id);
    }

    refreshDiagnosticsSummary();
}

int NotebookWidget::visibleCellCount() const
{
    int visible = 0;
    for (const QPointer<CellWidget> &cell : m_cells) {
        if (cell && !cell->isHidden())
            ++visible;
    }
    return visible;
}

// Смена фильтра из общего заголовка окна («Все (N)» / «Диагностика (N)»).
void NotebookWidget::setNotebookFilter(NotebookHeaderDataSource::Filter filter)
{
    const NotebookFilter next = NotebookFilter(int(filter));
    if (m_filter == next)
        return;
    m_filter = next;
    applyCellFilter();
}

void NotebookWidget::refreshCellIndices()
{
    for (int i = 0; i < m_cells.size(); ++i) {
        CellWidget *cell = m_cells.at(i);
        if (!cell)
            continue;
        cell->setDisplayIndex(i + 1);
        cell->setMoveEnabled(i > 0, i < m_cells.size() - 1);
    }
    // Счётчик видимых карточек: подпись фильтра «Все (10) ▾» в заголовке окна.
    emit filterSummaryChanged(int(m_filter), visibleCellCount());
}

// Пересчёт подписи счётчика и видимости карточек после смены вердиктов
// (конец прогона, сброс статусов). Отдельно от applyCellFilter, потому что
// в режиме «Все» перерисовка не нужна — только цифра.
void NotebookWidget::applyFilterAfterStatusChange()
{
    if (m_filter == NotebookFilter::All) {
        refreshCellIndices();
        return;
    }
    applyCellFilter();
}

// Фильтр прячет (а не удаляет) карточки: индексы ячеек и undo-стек остаются
// валидными, «Блок N» не пересчитывается.
void NotebookWidget::applyCellFilter()
{
    for (const QPointer<CellWidget> &cell : m_cells) {
        if (!cell)
            continue;
        bool visible = true;
        switch (m_filter) {
        case NotebookFilter::All:
            visible = true;
            break;
        case NotebookFilter::Failed:
            visible = cell->diagnosticKind() == CellWidget::DiagKind::Error;
            break;
        case NotebookFilter::Passed:
            visible = cell->diagnosticKind() == CellWidget::DiagKind::Ok;
            break;
        case NotebookFilter::Stale:
            visible = cell->diagnosticKind() == CellWidget::DiagKind::Stale;
            break;
        }
        cell->setVisible(visible);
    }
    refreshCellIndices();   // обновляет подпись фильтра со счётчиком
}

void NotebookWidget::refreshTitle()
{
    const QString base = QFileInfo(m_document.filePath()).fileName();
    if (m_toolbar)
        m_toolbar->setFileName(isModified() ? base + QStringLiteral(" •") : base);
}

void NotebookWidget::refreshUndoButtons()
{
    if (m_toolbar) {
        m_toolbar->setUndoEnabled(m_undoStack->canUndo());
        m_toolbar->setRedoEnabled(m_undoStack->canRedo());
    }
}

// ---------------------------------------------------------------------------
// Доступ к ячейкам
// ---------------------------------------------------------------------------
CellWidget *NotebookWidget::cellWidget(int index) const
{
    return (index >= 0 && index < m_cells.size()) ? m_cells.at(index) : nullptr;
}

int NotebookWidget::activeCellIndex() const
{
    for (int i = 0; i < m_cells.size(); ++i) {
        CellWidget *cell = m_cells.at(i);
        if (!cell)
            continue;
        if (cell->editor() && cell->editor()->hasFocus())
            return i;
        if (cell->hasFocus())
            return i;
    }
    // Фокус внутри ячейки может быть на вложенном виджете (кнопка шапки,
    // output и т.д.) — поднимаемся по parent'ам.
    QWidget *w = QApplication::focusWidget();
    while (w) {
        for (int i = 0; i < m_cells.size(); ++i)
            if (m_cells.at(i).data() == w)
                return i;
        w = w->parentWidget();
    }
    return m_cells.isEmpty() ? -1 : 0;
}

CellWidget *NotebookWidget::activeCell() const
{
    return cellWidget(activeCellIndex());
}

CodeEditor *NotebookWidget::activeEditor() const
{
    CellWidget *cell = activeCell();
    return cell ? cell->editor() : nullptr;
}

QWidget *NotebookWidget::scrollArea() const
{
    return m_scroll;
}

void NotebookWidget::syncActiveCellFromFocus()
{
    const int idx = activeCellIndex();
    if (idx >= 0 && idx < m_document.cellCount()) {
        emit activeCellChanged(m_document.cell(idx).cellId);
        refreshActiveCellName();
    }
}

CellWidget *NotebookWidget::widgetForCellId(const QString &cellId) const
{
    for (CellWidget *cell : m_cells)
        if (cell && cell->cellId() == cellId)
            return cell;
    return nullptr;
}

int NotebookWidget::indexOfCellId(const QString &cellId) const
{
    for (int i = 0; i < m_cells.size(); ++i)
        if (m_cells.at(i) && m_cells.at(i)->cellId() == cellId)
            return i;
    return -1;
}

// ---------------------------------------------------------------------------
// Сохранение прокрутки при пересборке карточек
//
// Полная пересборка удаляет виджеты, и прокрутка «прыгает»: высота контейнера
// на мгновение падает, scrollbar уходит вверх, и нужная ячейка оказывается
// не там, где была. Чтобы этого не было, запоминаем ячейку в центре вьюпорта
// и возвращаемся к ней по id (пиксельный offset при пересборке бесполезен —
// высоты карточек могли измениться).
// ---------------------------------------------------------------------------
void NotebookWidget::captureScrollAnchor(int anchorIndex)
{
    Q_UNUSED(anchorIndex);

    // ---------------------------------------------------------------------
    // ЯКОРЬ — КАРТОЧКА ПОД ВЕРХОМ ВЬЮПОРТА.
    //
    // Её видно всегда, и она не зависит от того, куда смотрит пользователь в
    // середине экрана. Раньше якорем служила «ячейка в центре» (или
    // изменённая, если её «видно») — и при каждом переключении типа вид полз
    // на несколько строк: центр попадал на отступ между карточками, а
    // изменяемая ячейка часто вообще за пределами экрана (живой замер:
    // inView = false у изменяемой карточки, якорь уезжал на соседнюю).
    //
    // Прокрутка восстанавливается по ВЕРХУ этой карточки, поэтому дрейфа нет
    // вообще, каким бы ни стал новый размер ячейки.
    // ---------------------------------------------------------------------
    m_scrollAnchor = ViewportAnchor::ScrollAnchor();

    if (!m_scroll || m_cells.isEmpty())
        return;

    const int scrollValue = m_scroll->verticalScrollBar()->value();

    QVector<int> tops;
    QVector<int> heights;
    tops.reserve(m_cells.size());
    heights.reserve(m_cells.size());

    // top берём по ФАКТИЧЕСКОЙ геометрии раскладки (mapTo контейнера), а не
    // суммой «высот виджетов + spacing»: у карточки может быть margin/растяжка,
    // и сумма расходится с тем, что пользователь видит на экране. Сумма —
    // запасной вариант, если карточка ещё не имеет геометрии.
    int running = m_containerLayout ? m_containerLayout->contentsMargins().top() : 0;
    const int spacing = m_containerLayout ? m_containerLayout->spacing() : 0;
    for (const QPointer<CellWidget> &cell : m_cells) {
        if (!cell) {
            tops.append(running);
            heights.append(0);
            continue;
        }
        const int mapped = cell->geometry().top();
        const int top = mapped > 0 ? mapped : running;
        tops.append(top);
        heights.append(cell->height());
        running += cell->height() + spacing;
    }

    const int anchor = ViewportAnchor::indexAtViewportTop(tops, heights, scrollValue);
    if (anchor < 0 || anchor >= m_cells.size())
        return;

    m_scrollAnchor = ViewportAnchor::capture(anchor, tops.at(anchor), scrollValue);
}

int NotebookWidget::cellContentTop(int index) const
{
    // Сумма высот карточек ВЫШЕ ячейки index + отступы раскладки.
    //
    // Считается по высотам виджетов в m_cells (порядок совпадает с моделью),
    // а НЕ по mapTo(): до раскладки mapTo() для всех карточек даёт одну
    // точку (0), и «якорь» уезжал на первую ячейку.
    if (!m_containerLayout || index < 0)
        return -1;

    int top = m_containerLayout->contentsMargins().top();
    for (int i = 0; i < index && i < m_cells.size(); ++i) {
        CellWidget *cell = m_cells.at(i);
        if (cell)
            top += cell->height() + m_containerLayout->spacing();
    }
    return top;
}

int NotebookWidget::cellIndexAtViewportCenter(int viewportHeight) const
{
    if (!m_scroll || viewportHeight <= 0)
        return -1;

    // Центр — точка вьюпорта; геометрия карточек тоже во вьюпорте, поэтому
    // текущая прокрутка учтена автоматически.
    QVector<ViewportAnchor::CellRect> rects;
    rects.reserve(m_cells.size());
    for (int i = 0; i < m_cells.size(); ++i) {
        CellWidget *cell = m_cells.at(i);
        if (!cell || !cell->isVisible())
            continue;
        ViewportAnchor::CellRect r;
        r.id = i;    // индекс в m_cells, а не в rects
        r.rect = QRect(cell->mapTo(m_scroll->viewport(), QPoint(0, 0)),
                       cell->size());
        rects.append(r);
    }

    const int hit = ViewportAnchor::indexAtCenter(rects, viewportHeight);
    if (hit < 0 || hit >= rects.size())
        return -1;
    return rects.at(hit).id;
}

bool NotebookWidget::cellWidgetVisibleInViewport(int index, int viewportHeight) const
{
    if (!m_scroll || viewportHeight <= 0 || index < 0 || index >= m_cells.size())
        return false;
    CellWidget *cell = m_cells.at(index);
    if (!cell || !cell->isVisible())
        return false;

    const QRect inViewport(cell->mapTo(m_scroll->viewport(), QPoint(0, 0)),
                           cell->size());
    // Достаточно, чтобы на экране была шапка карточки: по ней и кликают.
    return inViewport.top() < viewportHeight && inViewport.bottom() > 0;
}

void NotebookWidget::restoreScrollToAnchor()
{
    if (!m_scroll)
        return;

    QScrollBar *bar = m_scroll->verticalScrollBar();

    // ---------------------------------------------------------------------
    // ПОЧЕМУ ОТЛОЖЕННО.
    //
    // Сразу после пересборки Qt ещё не разложил контейнер: карточки созданы,
    // но их геометрия (и maximum у скроллбара) не посчитана — живой замер:
    // container 520x455 при десяти карточках по 427 px, barMax = 0. Любое
    // setValue() в этот момент клампится в 0 — документ «прыгает в начало».
    //
    // Поэтому прокрутка ставится, только когда Qt посчитал и высоты, и
    // диапазон. Повторяется на следующих проходах: при фокусе в комбобоксе
    // раскладка откладывается дольше одного прохода.
    //
    // НЕ зовём layout->activate()/adjustSize() до готовности: они фиксируют
    // «нулевую» высоту свежих карточек, и Qt больше не пересчитывает её сам.
    // ---------------------------------------------------------------------
    const ViewportAnchor::ScrollAnchor anchor = m_scrollAnchor;
    auto passes = std::make_shared<int>(0);

    auto apply = std::make_shared<std::function<void()>>();
    *apply = [this, bar, anchor, passes, apply]() {
        const bool firstPass = (*passes == 0);

        // Готовность: Qt уже знает высоты карточек и диапазон прокрутки.
        // На первом проходе карточки ещё имеют высоту «по умолчанию»
        // (~30 px, одна строка) — ставить прокрутку бессмысленно.
        const CellWidget *tallest = nullptr;
        for (const QPointer<CellWidget> &c : m_cells) {
            if (c && (!tallest || c->height() > tallest->height()))
                tallest = c;
        }
        const bool heightsSettled = !tallest || tallest->height() > 60;
        const bool ready = !firstPass && bar->maximum() > 0 && heightsSettled;

        if (!ready) {
            if (++(*passes) <= 10)
                QTimer::singleShot(0, this, [apply]() { (*apply)(); });
            return;
        }

        // Позиция считается по ВЕРХУ якорной карточки: сколько её пикселей
        // срезал верх вьюпорта ДО перестройки, столько же срезает и после.
        //
        // Если тип сменили у ячейки ВЫШЕ якоря, высота её карточки изменилась
        // и весь список ниже неё сдвинулся. Без поправки видимое содержимое
        // «ползёт» на разницу высот при каждом переключении.
        const int newTop = anchor.cellId >= 0 ? cellContentTop(anchor.cellId) : -1;

        // ВНИМАНИЕ: delta НЕ прибавляем. cellContentTop() после перестройки
        // уже посчитан по новым высотам, то есть сдвиг списка в нём учтён.
        // Поправка высот нужна была бы только при счёте по старым высотам —
        // вместе они давали двойной сдвиг (замер: target 2517 вместо 2647).
        const int target = ViewportAnchor::restore(anchor, newTop, bar->maximum());
        bar->setValue(target);
    };

    (*apply)();
}

// ---------------------------------------------------------------------------
// Слоты CellWidget
// ---------------------------------------------------------------------------
void NotebookWidget::onCellSourceEdited(const QString &cellId, const QString &text)
{
    const int idx = m_document.indexOfCellId(cellId);
    if (idx < 0)
        return;
    if (!m_document.setCellSource(idx, text))
        return;

    m_sourceMap.updateCell(idx, text);
    markModified();
    refreshActiveCellName();
    pushCellTextToLsp(cellId);
    emit sourceEdited(cellId);
}

// ---------------------------------------------------------------------------
// Сводка для общего заголовка приложения
// ---------------------------------------------------------------------------
void NotebookWidget::refreshDiagnosticsSummary()
{
    if (!m_lspBridge)
        return;
    int errors = 0;
    int warnings = 0;
    for (int i = 0; i < m_document.cellCount(); ++i) {
        const NotebookLspBridge::CellVerdict v =
            m_lspBridge->verdictFor(m_document.cell(i).cellId);
        errors += v.errors;
        warnings += v.warnings;
    }
    // Пилюли считают только логику (pyflakes): PEP8-слой в verdictFor()
    // уходит в styles и сюда не попадает, иначе «Предупр.: 231» — это не
    // предупреждения, а длина строки.
    if (errors == m_errorCount && warnings == m_warningCount)
        return;
    m_errorCount = errors;
    m_warningCount = warnings;
    emit diagnosticsSummaryChanged(errors, warnings);
    // Меню пилюль «Ошибки»/«Предупр.»: список проблем с переходом к ячейке.
    emit problemsMenuChanged(buildProblemsMenu());
}

QMenu *NotebookWidget::buildProblemsMenu()
{
    auto *menu = new QMenu(this);
    if (!m_lspBridge) {
        menu->addAction(tr("Диагностик нет"))->setEnabled(false);
        return menu;
    }
    bool any = false;
    for (int i = 0; i < m_document.cellCount(); ++i) {
        const NotebookCell &c = m_document.cell(i);
        const NotebookLspBridge::CellVerdict v = m_lspBridge->verdictFor(c.cellId);
        if (v.errors == 0 && v.warnings == 0)
            continue;
        any = true;
        const QString shortMsg = v.firstMessage.left(60);
        QAction *act = menu->addAction(
            tr("Ячейка %1: %2").arg(i + 1).arg(shortMsg.isEmpty()
                                                   ? tr("проблемы")
                                                   : shortMsg));
        const QString cellId = c.cellId;
        connect(act, &QAction::triggered, this, [this, cellId]() {
            scrollToCell(cellId);
        });
    }
    if (!any)
        menu->addAction(tr("Диагностик нет"))->setEnabled(false);
    return menu;
}

QString NotebookWidget::activeCellName() const
{
    const int idx = const_cast<NotebookWidget *>(this)->activeCellIndex();
    if (idx < 0 || idx >= m_document.cellCount())
        return QString();
    // Первое объявление: def/class, иначе первая непустая строка без комментария.
    const QStringList lines = m_document.cell(idx).source.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        QString name;
        if (line.startsWith(QStringLiteral("def ")))
            name = line.mid(4).section(QLatin1Char('('), 0, 0);
        else if (line.startsWith(QStringLiteral("class ")))
            name = line.mid(6).section(QLatin1Char('('), 0, 0)
                       .section(QLatin1Char(':'), 0, 0);
        if (name.isEmpty())
            name = line.left(24);
        return name.trimmed().left(28);
    }
    return QString();
}

void NotebookWidget::refreshActiveCellName()
{
    emit activeCellNameChanged(activeCellName());
}

void NotebookWidget::onCellJsonEdited(const QString &cellId)
{
    const int idx = indexOfCellId(cellId);
    if (idx < 0)
        return;
    // source идёт обычным путём (cellSourceEdited при правке «Кода»), а
    // metadata/outputs из Json-вида модель забирает из карточки при save();
    // здесь достаточно пометить документ изменённым.
    markModified();
}

void NotebookWidget::onCellRunRequested(const QString &cellId)
{
    emit runCellRequested(cellId);
}

void NotebookWidget::onCellMoveUpRequested(const QString &cellId)
{
    const int idx = indexOfCellId(cellId);
    if (idx <= 0)
        return;
    // READ-ONLY: пока защёлка карточки отжата, структуру файла не меняем.
    // Кнопки в шапке уже погашены, но путь через меню/горячие клавиши
    // должен упираться в ту же проверку.
    CellWidget *guardCell = widgetForCellId(cellId);
    if (guardCell && !guardCell->isEditUnlocked())
        return;

    m_undoStack->push(new MoveCellCommand(this, idx, idx - 1));
}

void NotebookWidget::onCellMoveDownRequested(const QString &cellId)
{
    const int idx = indexOfCellId(cellId);
    if (idx < 0 || idx >= m_cells.size() - 1)
        return;
    // READ-ONLY: пока защёлка карточки отжата, структуру файла не меняем.
    // Кнопки в шапке уже погашены, но путь через меню/горячие клавиши
    // должен упираться в ту же проверку.
    CellWidget *guardCell = widgetForCellId(cellId);
    if (guardCell && !guardCell->isEditUnlocked())
        return;

    m_undoStack->push(new MoveCellCommand(this, idx, idx + 1));
}

void NotebookWidget::onCellDeleteRequested(const QString &cellId)
{
    const int idx = indexOfCellId(cellId);
    if (idx < 0)
        return;
    // READ-ONLY: пока защёлка карточки отжата, структуру файла не меняем.
    // Кнопки в шапке уже погашены, но путь через меню/горячие клавиши
    // должен упираться в ту же проверку.
    CellWidget *guardCell = widgetForCellId(cellId);
    if (guardCell && !guardCell->isEditUnlocked())
        return;

    if (m_cells.size() == 1) {
        // Удалять последнюю ячейку нельзя — оставляем пустую Code.
        CellWidget *cell = m_cells.at(0);
        if (cell && cell->source().isEmpty())
            return;
    }
    m_undoStack->push(new RemoveCellCommand(this, idx));
}

// ---------------------------------------------------------------------------
// Undo/Redo кнопки
// ---------------------------------------------------------------------------
void NotebookWidget::undoFromToolbar()
{
    // Приоритет у QTextDocument (если курсор в редакторе): Ctrl+Z внутри
    // ячейки должен отменять печать, а не последнюю структурную операцию.
    CodeEditor *ed = activeEditor();
    if (ed && ed->hasFocus() && ed->document()->isUndoAvailable()) {
        ed->undo();
        return;
    }
    if (m_undoStack->canUndo()) {
        m_undoStack->undo();
        refreshUndoButtons();
    }
}

void NotebookWidget::redoFromToolbar()
{
    CodeEditor *ed = activeEditor();
    if (ed && ed->hasFocus() && ed->document()->isRedoAvailable()) {
        ed->redo();
        return;
    }
    if (m_undoStack->canRedo()) {
        m_undoStack->redo();
        refreshUndoButtons();
    }
}

// ---------------------------------------------------------------------------
// NotebookCommandTarget
// ---------------------------------------------------------------------------
int NotebookWidget::insertCellAt(int index, CellType type, const QString &source,
                                 const QJsonArray &outputs)
{
    const int at = m_document.insertCell(index, type);
    m_document.cell(at).source = source;
    if (!outputs.isEmpty() && m_document.cell(at).isCode())
        m_document.cell(at).outputs = outputs;
    return at;
}

bool NotebookWidget::removeCellAt(int index, CellType *type, QString *source,
                                  QJsonArray *outputs)
{
    if (index < 0 || index >= m_document.cellCount())
        return false;
    if (type) *type = m_document.cell(index).type;
    if (source) *source = m_document.cell(index).source;
    if (outputs) *outputs = m_document.cell(index).outputs;
    return m_document.removeCell(index);
}

int NotebookWidget::moveCellFromTo(int from, int to)
{
    return m_document.moveCell(from, to);
}

bool NotebookWidget::changeCellTypeAt(int index, CellType type)
{
    if (index < 0 || index >= m_document.cellCount())
        return false;
    // READ-ONLY: тип ячейки — структура файла, а по умолчанию блокнот открыт
    // только для чтения (защёлка 🔒 в шапке карточки). Без этой проверки
    // undo/redo протаскивал бы смену типа мимо защёлки.
    CellWidget *cell = (index < m_cells.size()) ? m_cells.at(index) : nullptr;
    if (cell && !cell->isEditUnlocked())
        return false;
    m_document.cell(index).type = type;
    m_document.setModified(true);
    return true;
}

void NotebookWidget::rebuildAfterStructuralChange()
{
    m_sourceMap.rebuild(m_document);
    rebuildWidgets();
    if (m_lspBridge) {
        m_lspBridge->setSourceMap(&m_sourceMap);
        m_lspBridge->resyncOpenDocuments();
    }
    refreshUndoButtons();
    refreshTitle();
}



void NotebookWidget::syncWidgetsToModel(int anchorIndex)
{
    // ---------------------------------------------------------------------
    // Пересборка карточек при структурном изменении (смена типа, перемещение).
    //
    // Три дефекта, которые пользователь описал как «весь документ дёргается и
    // устанавливается в самое начало»:
    //
    //   1. старые карточки удалялись ДО вставки новых — контейнер на кадр
    //      схлопывался, scrollbar уезжал в 0;
    //   2. якорь прокрутки снимался ПОСЛЕ перестройки, когда высоты ещё не
    //      посчитаны (все mapTo() == 0) → прокрутка ставилась в 0;
    //   3. якорь брался по ИЗМЕНЁННОЙ ячейке, хотя пользователь правит
    //      комбобокс у карточки, которая могла давно уехать за экран → вид
    //      ехал именно к ней («перебрасывает на первую»).
    //
    // Порядок теперь: снять якорь (карточки целы) → вставить новые, только
    // потом удалить старые → восстановить прокрутку, когда Qt разложит.
    // ---------------------------------------------------------------------
    // Якорь уже снят в точке выбора (CellWidget::cellTypeAboutToChange):
    // здесь карточка УЖЕ перестроена, и снимать его поздно — высота изменилась.
    // Если якоря нет (перемещение/вставка/удаление), снимаем сейчас.
    if (m_scrollAnchor.cellId < 0)
        captureScrollAnchor(anchorIndex);
    m_sourceMap.rebuild(m_document);

    QList<CellWidget *> oldCells;
    oldCells.reserve(m_cells.size());
    for (const QPointer<CellWidget> &w : std::as_const(m_cells)) {
        if (w) {
            m_containerLayout->removeWidget(w);
            w->hide();
            oldCells.append(w);
        }
    }
    m_cells.clear();

    for (int i = 0; i < m_document.cellCount(); ++i) {
        CellWidget *cell = createCellWidget(i);
        m_containerLayout->insertWidget(m_containerLayout->count() - 1, cell);
        m_cells.append(cell);
    }
    refreshCellIndices();

    for (CellWidget *w : std::as_const(oldCells))
        w->deleteLater();

    restoreScrollToAnchor();

    if (m_lspBridge)
        m_lspBridge->resyncOpenDocuments();
    refreshUndoButtons();
    refreshTitle();
}

void NotebookWidget::markModified()
{
    m_document.setModified(true);
    refreshTitle();
    emit modificationChanged(true);
    refreshUndoButtons();
}

// ---------------------------------------------------------------------------
// Вставка/удаление/перестановка через меню и горячие клавиши
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Действия меню «Тесты», которым нужны данные прогона
// ---------------------------------------------------------------------------
// «Перезапустить упавшие»: заново выполняем ТОЛЬКО ячейки, где остался
// красный вердикт в гуттере. Это не то же, что «Запустить всё»: при отладке
// после падения одного теста нет смысла гонять весь блокнот заново.
void NotebookWidget::restartFailedTests()
{
    QVector<QPair<QString, QString>> cells;
    for (const QPointer<CellWidget> &cell : m_cells) {
        if (!cell || cell->cellType() != CellType::Code)
            continue;
        // Включает и «устаревшие» вердикты: после правки кода тест нужно
        // перепроверить, даже если прошлый прогон был зелёным.
        if (!cell->hasFailedTests())
            continue;
        cells.append({cell->cellId(), cell->source()});
    }

    if (cells.isEmpty()) {
        showSaveError(tr("нет упавших тестов — сначала запустите «Тесты»"));
        return;
    }
    if (!m_executor) {
        showSaveError(tr("исполнитель блокнота недоступен"));
        return;
    }

    // Mode::Tests: цепочка идёт с разрывом на первой ошибке, как runAll.
    // Через роутер, чтобы таймер и «первая упавшая» велись в одном месте.
    if (m_router)
        m_router->runCells(cells, NotebookExecutor::Mode::Tests);
}

// «Сбросить статусы в гуттере»: убираем зелёные/красные отметки, оставляя
// «▶» напротив тестов и `forward`. Данные модели (.ipynb) не трогаются —
// вердикты прогона в файл не пишутся вообще.
void NotebookWidget::resetGutterStatuses()
{
    for (const QPointer<CellWidget> &cell : m_cells) {
        if (cell)
            cell->resetTestGutterStatuses();
    }
    if (m_filter != NotebookFilter::All)
        applyFilterAfterStatusChange();
}

// «Сгенерировать шаблон теста для ячейки»: ячейка с `pytest`-заготовкой
// вставляется СЛЕДОМ за текущей. Шаблон опирается на публичные имена,
// которые ячейка определяет (`def f`, `class C`) — это то, что можно
// проверить без знания данных.
void NotebookWidget::generateTestTemplate()
{
    const int active = activeCellIndex();
    if (active < 0 || active >= m_document.cellCount()) {
        showSaveError(tr("выберите ячейку, для которой нужен шаблон теста"));
        return;
    }
    const NotebookCell &cell = m_document.cell(active);
    if (!cell.isCode()) {
        showSaveError(tr("шаблон теста создаётся только для кодовых ячеек"));
        return;
    }

    // Разбор исходника и сборка текста — в testtemplate.h (чистая функция,
    // покрыта тестом). Здесь только решение «куда вставить» и undo.
    const TestTemplate::Result found = TestTemplate::scan(cell.source);
    if (found.isEmpty()) {
        showSaveError(tr("в ячейке нет объявлений `def`/`class` верхнего уровня"));
        return;
    }

    const QString text = TestTemplate::build(found, active + 1);
    m_undoStack->push(new InsertCellCommand(this, active + 1, CellType::Code, text));
}

void NotebookWidget::insertCell(CellType type)
{
    int at = activeCellIndex();
    at = (at < 0) ? m_document.cellCount() : at + 1;
    m_undoStack->push(new InsertCellCommand(this, at, type));
}

void NotebookWidget::insertCellAbove()
{
    int at = activeCellIndex();
    if (at < 0) at = 0;
    m_undoStack->push(new InsertCellCommand(this, at, CellType::Code));
}

void NotebookWidget::insertCellBelow()
{
    int at = activeCellIndex();
    at = (at < 0) ? m_document.cellCount() : at + 1;
    m_undoStack->push(new InsertCellCommand(this, at, CellType::Code));
}

void NotebookWidget::deleteActiveCell()
{
    const int at = activeCellIndex();
    if (at < 0)
        return;
    if (at < m_cells.size() && m_cells.at(at) && !m_cells.at(at)->isEditUnlocked())
        return;
    m_undoStack->push(new RemoveCellCommand(this, at));
}

void NotebookWidget::moveActiveCellUp()
{
    const int at = activeCellIndex();
    if (at <= 0)
        return;
    m_undoStack->push(new MoveCellCommand(this, at, at - 1));
}

void NotebookWidget::moveActiveCellDown()
{
    const int at = activeCellIndex();
    if (at < 0 || at >= m_cells.size() - 1)
        return;
    m_undoStack->push(new MoveCellCommand(this, at, at + 1));
}

// ---------------------------------------------------------------------------
// Выполнение: сигналы-запросы и ленивый старт ядра
// ---------------------------------------------------------------------------
void NotebookWidget::runAll()
{
    // 1. Точная проверка через ast.parse — ТОЛЬКО здесь, перед запуском:
    //    задержка в 100–200 мс не заметна, зато грамматику (которую C++-чекер
    //    не знает) проверит настоящий CPython. Один процесс на весь блокнот.
    if (!checkCellsWithAst())
        return;                            // сообщение уже показано

    // 2. Исполнитель читает overlay-файлы ячеек, а не нашу память. Без записи
    //    на диск запустился бы старый код — поэтому сохраняемся ПЕРЕД запуском.
    if (m_document.isModified() && !m_document.filePath().trimmed().isEmpty()) {
        if (!saveBeforeRun()) {
            // Не смогли записать (страж отступов, права, отменённый диалог) —
            // запуск отменяется: молча исполнить не то, что на экране, хуже.
            if (m_toolbar)
                m_toolbar->setRunAllEnabled(true);
            return;
        }
    }
    // 3. Схема Jupyter: в out/ ложится артефакт воспроизводимости. Если файл
    //    не примет JupyterLab, такая копия бесполезна. Проверяем уже записанный
    //    файл (в benchmark нет — ничего не открыто на диске, тогда смысла нет).
    if (!checkNbFormatBeforeRun()) {
        if (m_toolbar)
            m_toolbar->setRunAllEnabled(true);
        return;
    }

    // 4. Копия в out/<имя>.ipynb.back — ПОСЛЕ записи и ДО запуска: копируем
    //    именно тот файл, который исполнится. Заказчик выбрал: каждый запуск
    //    перезаписывает копию, папка создаётся, а неудача копирования
    //    ОСТАНАВЛИВАЕТ запуск (без копии нет воспроизводимости).
    if (const QString notebookPath = m_document.filePath(); !notebookPath.trimmed().isEmpty()) {
        const RunCopy::Result copy = RunCopy::make(notebookPath);
        if (!copy.ok) {
            const QString msg =
                tr("Запуск отменён: не удалось сохранить копию блокнота.\n\n%1")
                    .arg(copy.error);
            m_lastError = msg;
            QMessageBox::warning(this, tr("Запуск отменён"), msg);
            if (m_toolbar)
                m_toolbar->setRunAllEnabled(true);
            return;
        }
        if (m_toolbar)
            m_toolbar->kernelBadge()->setToolTip(
                tr("Копия для запуска: %1").arg(copy.path));
    }

    // NotebookWidget подписан на этот же сигнал в connectExecutor() —
    // там и вызывается исполнитель.
    emit runAllRequested();
    if (m_toolbar)
        m_toolbar->setRunAllEnabled(false);   // включится по batchFinished
}

void NotebookWidget::stopExecution()
{
    emit stopRequested();
}

void NotebookWidget::runCell(CellWidget *cell)
{
    if (!cell)
        return;
    emit runCellRequested(cell->cellId());
}

// ---------------------------------------------------------------------------
// «Отображение» — операции
// ---------------------------------------------------------------------------
void NotebookWidget::applyDisplayMenuState()
{
    for (CellWidget *cell : m_cells) {
        if (!cell || !cell->editor())
            continue;
        cell->editor()->setEmbeddedMaxHeight(m_limitHeights ? 350 : 4000);
        cell->editor()->updateEmbeddedHeight();
    }
}

void NotebookWidget::toggleLimitHeights(bool limit)
{
    m_limitHeights = limit;
    applyDisplayMenuState();
}

void NotebookWidget::expandAllCells(bool expand)
{
    for (CellWidget *cell : m_cells) {
        if (!cell)
            continue;
        if (expand) {
            if (cell->editor()) {
                cell->editor()->setEmbeddedMaxHeight(4000);
                cell->editor()->updateEmbeddedHeight();
            }
            if (cell->output())
                cell->output()->setExpanded(true);
        } else {
            if (cell->editor()) {
                cell->editor()->setEmbeddedMaxHeight(m_limitHeights ? 350 : 4000);
                cell->editor()->updateEmbeddedHeight();
            }
            if (cell->output())
                cell->output()->setExpanded(false);
        }
    }
}

void NotebookWidget::collapseAllOutputs()
{
    for (CellWidget *cell : m_cells)
        if (cell && cell->output())
            cell->output()->setCollapsed(true);
}

void NotebookWidget::clearAllOutputs()
{
    for (CellWidget *cell : m_cells)
        if (cell && cell->output())
            cell->output()->clear();
    markModified();
}

// ---------------------------------------------------------------------------
// LSP
// ---------------------------------------------------------------------------
void NotebookWidget::sendLspResync()
{
    if (!m_lspBridge)
        return;
    m_lspBridge->setSourceMap(&m_sourceMap);
    m_lspBridge->resyncOpenDocuments();
}

void NotebookWidget::pushCellTextToLsp(const QString &cellId)
{
    if (!m_lspBridge)
        return;
    m_lspBridge->setSourceMap(&m_sourceMap);
    m_lspBridge->cellChanged(cellId);
}

void NotebookWidget::applyDiagnosticsToCell(
    const QString &cellId,
    const QVector<NotebookLspBridge::CellDiagnostic> &diagnostics)
{
    CellWidget *cell = widgetForCellId(cellId);
    if (!cell || !cell->editor())
        return;
    // Преобразование координат — в lspdiagnosticselections.h (чистая функция,
    // покрыта тестом на граничные случаи).
    cell->editor()->setLspDiagnostics(
        LspDiagnostics::forDocument(cell->editor()->document(), diagnostics));
}

void NotebookWidget::applyVerdictToCell(const QString &cellId, int errors,
                                        int warnings, const QString &firstMessage,
                                        int firstLine1Based, const QString &firstCode,
                                        int firstSeverity)
{
    CellWidget *cell = widgetForCellId(cellId);
    if (!cell)
        return;

    // Проблема любого уровня (1..4) показывается одной и той же плашкой,
    // различается только цвет — по severity. Раньше предупреждение рисовалось
    // серой «изменено», и отличить его от информации было нельзя.
    if (errors > 0 || warnings > 0) {
        // Код (E0602) и строка — в бейдж и в плашку под ячейкой;
        // сам текст сообщения — без префиксов «✖ Ошибка (строка N)», потому
        // что код и номер строки уже стоят пилюлей слева (макет заказчика).
        cell->showDiagnostic(CellWidget::DiagKind::Problem, firstCode,
                             firstMessage, firstLine1Based, firstSeverity);
    }
    // Сводка в общем заголовке приложения (пилюли «Ошибки/Предупр.»).
    refreshDiagnosticsSummary();
    // Нулевой вердикт — не трогаем плашку (она может быть от прогона тестов).
}

// ---------------------------------------------------------------------------
// Регистрация моста в главном окне
// ---------------------------------------------------------------------------
void NotebookWidget::registerWithHost()
{
    if (!m_lspBridge || m_bridgeRegistered)
        return;
    m_bridgeRegistered = true;
    // Хост — Neuro_programm — при создании виджета сам присваивает
    // m_notebookLspBridge (см. Этап 9, интеграция в openNewFileInEditor).
    // Здесь только уведомляем о том, что мост готов принимать didChange.
    m_lspBridge->setSourceMap(&m_sourceMap);
    m_lspBridge->openAllCells();
    // Хост (Neuro_programm) получает указатель на мост в Этапе 9 при
    // создании виджета и перехватывает publishDiagnostics для overlay-файлов;
    // здесь только напоминаем хост, что состояние документа сброшено.
    emit modificationChanged(isModified());
}

// ---------------------------------------------------------------------------
// Клавиатура
// ---------------------------------------------------------------------------
void NotebookWidget::keyPressEvent(QKeyEvent *event)
{
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    const bool alt = event->modifiers() & Qt::AltModifier;

    // Ctrl+S / Ctrl+Shift+S — пробрасываем запрос на сохранение в хост.
    if (ctrl && event->key() == Qt::Key_S) {
        emit saveRequested();
        event->accept();
        return;
    }

    // Ctrl+Enter / Shift+Enter / Alt+Enter — запуск текущей ячейки.
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (ctrl) {
            if (CellWidget *cell = activeCell())
                emit runCellRequested(cell->cellId());
            event->accept();
            return;
        }
        if (shift) {
            // Запуск + переход к следующей (в итерации I переход не нужен,
            // выполняем только запуск; ядро появится на Этапе 7).
            if (CellWidget *cell = activeCell())
                emit runCellRequested(cell->cellId());
            event->accept();
            return;
        }
        if (alt) {
            if (CellWidget *cell = activeCell())
                emit runCellRequested(cell->cellId());
            event->accept();
            return;
        }
    }

    QWidget::keyPressEvent(event);
}
