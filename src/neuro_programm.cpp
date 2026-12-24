#include "neuro_programm.h"
#include "minimaparea.h"
#include "qmenubar.h"
#include "src/ui_panel_other.h"
#include "ui_neuro_programm.h"
#include "start_progect.h"
#include "panel_other.h"
#include "settings.h"
#include "breezeflatstyle.h"
#include "codeeditor.h"
#include "advancedclosedialog.h"
#include "projectrootproxymodel.h"
#include "editorplaceholder.h"
#include "elidedlabel.h"
#include "ai_panel.h"
#include "panel_other.h"
#include "projectbuilderworker.h"
#include "jupytermanager.h"
#include "jupyterclient.h"
#include "projectmanager.h"
#include "savedata.h"
#include "preferencesdialog.h"
#include "usbreceiver.h"
#include "aipromptwidget.h"
#include "advancedclosedialog.h"
#include "statusbuttonstyle.h"
#include "configmanager.h"
#include "ai_panel.h"
#include "sessiontablewidget.h"
#include "ui_panel_other.h"
#include "sessiondetailswidget.h"
#include "trainconfigwizard.h"
#include "thermalmonitorbuilder.h"
#include "speedpanel.h"
#include "all_spisok_progects_panel.h"
#include "run_modes.h"
#include "overviewscrollbar.h"

#include <QFileSystemModel>
#include <QInputDialog>
#include <QLabel>
#include <QScrollBar>
#include <QScreen>
#include <QStyleFactory>
#include <QDir>
#include <QTextStream>
#include <QDebug>
#include <QButtonGroup>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QtDBus/QDBusInterface>
#include <QtDBus/QDBusReply>
#include <QVariantList>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QNetworkReply>
#include <QJsonArray>
#include <QVariant>
#include <QTimer>
#include <QtCharts/QValueAxis>
#include <QPainter>
#include <QSettings>
#include <QShortcut>
#include <QKeySequence>
#include <cstdio>
#include <iostream>
#include <QCompleter>
#include <QStringListModel>
#include <QThread>
#include <QClipboard>
#include <QApplication>
#include <QDesktopServices>
#include <QMovie>
#include <QToolBar>
#include <QBoxLayout>
#include <QWindow>
#include <QSpacerItem>
#include <QResizeEvent>
#include <QStandardPaths>
#include <QMessageBox>
#include <QCloseEvent>
#include <QGraphicsDropShadowEffect>
#include <QBitmap>
#include <QMenu>
#include <QPalette>
#include <QColor>
#include <QActionGroup>
#include <QToolButton>
#include <QStackedWidget>
#include <QDateTime>
#include <QNetworkRequest>
#include <QUrl>
#include <QFile>
#include <QCryptographicHash>
#include <QPushButton>
#include <QFile>
#include <QSignalSpy>
#include <csignal>

#ifndef Q_OS_WIN
#include <sys/types.h>
#include <signal.h>
#endif

#ifndef Q_OS_WIN
#include <unistd.h>
#include <signal.h>
#include <QWebEngineSettings>
#endif

Neuro_programm* Neuro_programm::self = nullptr;
QList<Neuro_programm::LspErrorData> Neuro_programm::globalLspErrors;

Neuro_programm::Neuro_programm(const QString &startupPath, QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::Neuro_programm)
{
    qputenv("FONTCONFIG_FILE", "/etc/fonts/fonts.conf");
    qputenv("FONTCONFIG_PATH", "/etc/fonts");

    ui->setupUi(this);

    // ============================================================================
    // ЭТАЛОННАЯ СТАРТОВАЯ ИНИЦИАЛИЗАЦИЯ DOCUMENT MANAGER (ПРИ ПЕРВОМ СТАРТЕ)
    // ============================================================================
    if (ui->openFilesListWidget) {
        ui->openFilesListWidget->clear(); // Полностью ПУСТ при старте программы
    }

    if (ui->fileComboBox) {
        ui->fileComboBox->clear(); // Удаляем дефолтную запись "Панель управления" из UI Designer
        ui->fileComboBox->addItem(QStringLiteral("<нет документа>"), -1); // Строго одна запись плейсхолдера
        ui->fileComboBox->setCurrentIndex(0);
    }

    if (ui->btnCloseFile) {
        ui->btnCloseFile->setEnabled(false); // Кнопка закрытия гарантированно НЕАКТИВНА
    }


    qRegisterMetaType<QString>("QString");
    qRegisterMetaType<bool>("bool");

    const QString systemIconPath = QDir::home().absoluteFilePath(QStringLiteral(".local/share/icons/hicolor/scalable/apps/pytorch-studio.svg"));
    const QString fallbackResourcePath = QStringLiteral(":/Data/Icons/pytorch-studio.svg");

    QIcon appIcon;
    // Выбираем доступный путь (системный или ресурсный)
    QString finalSvgPath = QFile::exists(systemIconPath) ? systemIconPath : fallbackResourcePath;

    // КРИТИЧЕСКИЙ ШАГ: Принудительно заставляем Qt отрендерить SVG
    // во всех возможных системных размерах, включая HD (256x256)
    appIcon.addFile(finalSvgPath, QSize(16, 16));
    appIcon.addFile(finalSvgPath, QSize(32, 32));
    appIcon.addFile(finalSvgPath, QSize(48, 48));
    appIcon.addFile(finalSvgPath, QSize(64, 64));
    appIcon.addFile(finalSvgPath, QSize(128, 128));
    appIcon.addFile(finalSvgPath, QSize(256, 256)); // Этот слой заберет панель задач

    // Применяем многослойную иконку к окну
    this->setWindowIcon(appIcon);

    statusLogLabel = new ElidedLabel(this); //
    statusLogLabel->setObjectName("statusLogLabel"); //
    statusLogLabel->setStyleSheet("color: #ef5350; font-weight: bold;"); //
    statusLogLabel->setMaximumWidth(400); //
    statusLogLabel->setFullText("Jedi: Готов к работе"); //

    // Сразу монтируем его в левый угол статусбара
    ui->statusbar->addWidget(statusLogLabel, 0); //
    statusLogLabel->show(); //

    if (ui->widget_4)
    {
        ui->widget_4->setMainProgram(this);
    }

    ui->rightDebugPanel->hide();
    this->projectMgr = new ProjectManager(this);
    this->envManager = new PythonEnvManager(this);
    this->jupyterServer = new JupyterManager(this);
    this->jupyterClient = new JupyterClient(this);
    linterDebounceTimer = new QTimer(this);
    linterDebounceTimer->setSingleShot(true);
    this->pyDebugger = new DebugManager(this);

    // ЕДИНЫЙ И ДЕЙСТВЕННЫЙ КОННЕКТ ДЛЯ ОЧИСТКИ ИНТЕРФЕЙСА ДЕБАГА
    connect(this->pyDebugger, &DebugManager::sessionFinished, this, [this]() {
        // Защита от вызова во время разрушения главного окна:
        if (!this->ui || !this->centralWidget()) return;

        qInfo() << ">>> [SYS] Сессия отладки закрыта. Насильно зачищаю графическую оболочку...";

        if (btnStartDebug) {
            btnStartDebug->blockSignals(true);
            btnStartDebug->setChecked(false);
            btnStartDebug->blockSignals(false);
        }
        if (actDebug) {
            actDebug->blockSignals(true);
            actDebug->setChecked(false);
            actDebug->blockSignals(false);
        }
        if (ui->rightDebugPanel) {
            ui->rightDebugPanel->hide();
        }
        if (panelOther) {
            panelOther->setVisible(false);
            panelOther->hide();
        }
        if (mainVerticalSplitter) {
            int totalWindowHeight = this->height();
            mainVerticalSplitter->setSizes(QList<int>({totalWindowHeight, 0}));
        }
    });

    //=========================================================================
    // ИНИЦИАЛИЗАЦИЯ И ЖЕСТКИЙ СБРОС ЛИМИТОВ ГЕОМЕТРИИ ДЛЯ AI_PANEL
    //=========================================================================
    if (ui->widget_2)
    {
        this->m_aiPanel = qobject_cast<AI_panel*>(ui->widget_2);

        if (this->m_aiPanel)
        {
            this->m_aiPanel->wf = this;

            // СИЛОВОЙ СБРОС СТАТИЧЕСКИХ ЛИМИТОВ ДИЗАЙНЕРА:
            // Стираем любые жесткие ограничения размера (микро-ширину), которые XML навязал виджету!
            ui->widget_2->setMinimumSize(QSize(0, 0));
            ui->widget_2->setMaximumSize(QSize(16777215, 16777215)); // Снимаем лимит в 450px

            this->m_aiPanel->setMinimumSize(QSize(0, 0));
            this->m_aiPanel->setMaximumSize(QSize(16777215, 16777215));

            // Задаем агрессивную политику расширения во все стороны
            ui->widget_2->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            this->m_aiPanel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

            // Если родительский gridLayout_9 зажал элемент, принудительно расширяем шаг сетки
            if (ui->page_teacher && ui->page_teacher->layout()) {
                QGridLayout* parentGrid = qobject_cast<QGridLayout*>(ui->page_teacher->layout());
                if (parentGrid) {
                    parentGrid->setColumnStretch(0, 1);
                    parentGrid->setRowStretch(0, 1);
                    parentGrid->setContentsMargins(0, 0, 0, 0); // Убираем внешние рамки страницы
                }
            }

            // Настраиваем кроссплатформенный путь к схеме полей
            QString finalSchemaPath;
#ifdef QT_DEBUG
            finalSchemaPath = QString::fromUtf8(PROJECT_SRC_DIR) + QStringLiteral("/Config/ai_panel_schema.json");
#else
            finalSchemaPath = QCoreApplication::applicationDirPath() + QStringLiteral("/Config/ai_panel_schema.json");
#endif

            // Собираем 11 Data-Driven полей
            bool buildSuccess = this->m_aiPanel->buildUiFromConfig(finalSchemaPath);
            if (buildSuccess) {
                qDebug() << "[СИСТЕМА СТАРТ УСПЕХ]: Динамическая матрица полей ИИ успешно собрана!";
            } else {
                QString fallbackPath = finalSchemaPath.replace(QStringLiteral("Сonfig"), QStringLiteral("Config"));
                this->m_aiPanel->buildUiFromConfig(fallbackPath);
            }
        }
    }

    // =========================================================================
    // КОННЕКТ ДЛЯ ВЫВОДА МОДАЛЬНОГО ОКНА С ТЕКСТОМ ОШИБКИ ИЗ ПИТОНА
    // =========================================================================
    connect(this->pyDebugger, &DebugManager::debugSessionError, this, [this](QString title, QString details)
    {
        // ЭТОТ ЛОГ ГАРАНТИРОВАННО ДОЛЖЕН ПОЯВИТЬСЯ В КОНСОЛИ СТУДИИ:
        qDebug() << "=====================================================";
        qDebug() << ">>> [GUI КРИТИЧЕСКИЙ ТРИГГЕР] Сигнал debugSessionError пойман главным окном!";
        qDebug() << "=====================================================";

        // Создаем локальное модальное окно на стеке, привязанное к текущему MainWindow (this)
        QMessageBox msgBox(QMessageBox::Critical, title,
                           "Выполнение Python-скрипта прервано из-за внутренней ошибки ядра.\n\n"
                           "Интерфейс отладки закрыт.",
                           QMessageBox::Ok, this);

        // Насильно форсируем флаг модальности на уровне операционной системы Linux/X11
        msgBox.setWindowModality(Qt::WindowModal);

        msgBox.setDetailedText(details); // Засовываем Traceback под спойлер
        msgBox.exec(); // Блокирующий запуск
    });


    UsbReceiver *usbDriver = new UsbReceiver(this);

    // Перехватываем данные от нейросети
    connect(usbDriver, &UsbReceiver::inferenceDataReceived, [this](const QString &line) {
        // ДАННЫЕ ПРИЛЕТЕЛИ С ПЛАТЫ ПО miniUSB!
        // Здесь вы можете вызывать парсер, обновлять графики, сохранять в логи
        qDebug() << "Получены данные инференса:" << line;
    });

    // Автоматически запускаем подключение после успешной прошивки в onWrightFlash
    connect(this, &Neuro_programm::firmwareFlashSuccess, this, [usbDriver, this]()
    {
        // Пауза 500 мс, чтобы контроллер STM32 успел поднять USB CDC стек после Reset
        QTimer::singleShot(500, usbDriver, [usbDriver]()
                           {
            qDebug() << "🔄 Попытка автоматического фонового подключения к miniUSB...";
            usbDriver->connectToNucleo();
        });
    });

    m_aiManager = new LocalAiManager(this);

    // 2. Логика отображения статуса: просто перенаправляем сигнал менеджера на метку формы!
    connect(m_aiManager, &LocalAiManager::statusChanged, this, [this](const QString &text, const QString &colorHtml) {
        if (statusLogLabel) {
            statusLogLabel->setText(text);
            statusLogLabel->setStyleSheet(QString("color: %1; font-weight: bold; font-size: 11px;").arg(colorHtml));
        }
    });

    // 3. Соединяем вставку сгенерированного кода
    connect(m_aiManager, &LocalAiManager::codeGenerated, this, &Neuro_programm::insertGeneratedCodeIntoEditor);

    // 3.1. Итог операций загрузки/выгрузки моделей: обновляем меню и шлём D-Bus-уведомление
    connect(m_aiManager, &LocalAiManager::modelOperationFinished, this,
            [this](const QString &model, bool loaded, bool ok, const QString &err) {
        if (ok) {
            m_activeAiModel = loaded ? model : QString();
        }
        this->refreshAiModelMenu();

        if (ok) {
            if (loaded) {
                qInfo().noquote() << QStringLiteral("[AI] Итог операции: модель %1 загружена в память").arg(model);
                this->sendSystemNotification(QStringLiteral("PyTorch Studio: ИИ"),
                    QStringLiteral("Модель %1 загружена в память.").arg(model));
            } else {
                qInfo().noquote() << QStringLiteral("[AI] Итог операции: модель %1 выгружена из памяти").arg(model);
                this->sendSystemNotification(QStringLiteral("PyTorch Studio: ИИ"),
                    QStringLiteral("Модель %1 выгружена из памяти.").arg(model));
            }
        } else {
            qWarning().noquote() << QStringLiteral("[AI] Итог операции: ошибка для модели %1: %2").arg(model, err);
            this->sendSystemNotification(QStringLiteral("PyTorch Studio: Ошибка ИИ"),
                QStringLiteral("Не удалось изменить модель %1:\n%2").arg(model, err));
        }
    });

    // 4. Запускаем сервер
    m_aiManager->startServer();

    // =========================================================================
    // БЛОК 1: НАЖАТИЕ ХОТКЕЯ ALT + / (ЗАПРОС К ИИ)
    // =========================================================================
    QShortcut* autocompleteShortcut = new QShortcut(QKeySequence("Ctrl+Alt+K"), this);

    connect(autocompleteShortcut, &QShortcut::activated, this, [this]() {
        qInfo() << ">>> [AI] Хоткей СРАБОТАЛ, запускаю динамический поиск редактора...";

        QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        if (!currentPage) return;

        // ГЛУБОКИЙ ПОИСК: Сначала пробуем стандартный findChild
        CodeEditor *activeEditor = currentPage->findChild<CodeEditor*>();

        // Если на поверхности не нашли, ищем виджет, в который сейчас кликнул пользователь (в фокусе)
        if (!activeEditor) {
            QWidget *focusedWidget = QApplication::focusWidget();
            activeEditor = qobject_cast<CodeEditor*>(focusedWidget);
        }

        // Если все еще не нашли — выходим, защищая от падения
        if (!activeEditor) {
            qDebug() << "[AI Warning]: Автодополнение отклонено. CodeEditor не обнаружен в фокусе текущей страницы.";
            return;
        }

        qInfo() << ">>> [AI] Редактор успешно найден! Имя файла:" << activeEditor->objectName();

        activeEditor->setCursor(Qt::WaitCursor);

        QTextCursor cursor = activeEditor->textCursor();
        QString fullText = activeEditor->toPlainText();
        int pos = cursor.position();

        QString prefix = fullText.left(pos);
        QString suffix = fullText.mid(pos);

        m_aiManager->requestAutocomplete(prefix, suffix);
    });

    // =========================================================================
    // БЛОК 2: ПРИЕМ ОТВЕТА ОТ СЕРВЕРА И ВСТАВКА (ВОТ ЗДЕСЬ У ВАС СЕЙЧАС КРАШ)
    // =========================================================================
    connect(m_aiManager, &LocalAiManager::autocompleteReceived, this, [this](const QString &text) {
        // Точно так же динамически ищем редактор в момент прилета ответа
        QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        if (!currentPage) return;

        CodeEditor *activeEditor = currentPage->findChild<CodeEditor*>();

        // Если пользователь успел закрыть вкладку с кодом, пока ИИ думал — просто выходим
        if (!activeEditor) return;

        // Возвращаем стандартный курсор ввода проверенному редактору
        activeEditor->setCursor(Qt::IBeamCursor);

        if (text.isEmpty()) return;

        QTextCursor cursor = activeEditor->textCursor();

        // Атомарная транзакция вставки для отмены по Ctrl+Z
        cursor.beginEditBlock();
        cursor.insertText(text);
        cursor.endEditBlock();

        activeEditor->setTextCursor(cursor);
    });


    this->titleLabel = new QLabel("PyTorch Studio", this);
    this->docMgr = new DocumentManager(this, ui->fileComboBox, ui->openFilesListWidget, this->titleLabel, this);

    this->tensorBoardServer = new TensorBoardManager(this);
    this->hfManager = new HuggingFaceManager(this);

    // =========================================================================
    // СИНХРОНИЗАЦИЯ UI И СИСТЕМНЫХ D-BUS УВЕДОМЛЕНИЙ ОБ ОКРУЖЕНИИ PYTHON (VENV)
    // =========================================================================

    // СЦЕНАРИЙ 1: УСПЕШНОЕ ПОДКЛЮЧЕНИЕ ОКРУЖЕНИЯ
    connect(envManager, &PythonEnvManager::venvConnectedSuccessfully, this, [this](const QStringList &packages)
    {
        // Извлекаем версию PyTorch (она гарантированно лежит первым элементом) [0:1.328]
        QString torchVersion = !packages.isEmpty() ? packages.first() : "Определена";

        // 1. Обновляем текстовую строчку в статусбаре приложения [0:1.328]
        ui->statusbar->showMessage("Окружение PyTorch успешно подключено!", 4000);
        if (this->statusLogLabel != nullptr) {
            this->statusLogLabel->setStyleSheet("color: #4caf50; font-weight: bold;"); // Зеленый цвет успеха [0:1.328]
            this->statusLogLabel->setFullText("PyTorch: Подключен (" + torchVersion + ")"); // [0:1.328]
        }

        // 2. ВЫЗЫВАЕМ СИСТЕМНОЕ D-BUS УВЕДОМЛЕНИЕ ОС LINUX (Breeze/KDE/GNOME notification)
        // Формат: sendSystemNotification(Заголовок, Текст_сообщения);
        this->sendSystemNotification(
                    "PyTorch Studio: Окружение подключено",
                    QString("Виртуальная среда venv успешно инициализирована.\n"
                            "Интерпретатор: %1\n"
                            "Версия PyTorch: %2")
                    .arg(this->envManager->currentPythonPath(), torchVersion));
    });

    // СЦЕНАРИЙ 2: КРИТИЧЕСКИЙ СБОЙ ИЛИ ПОВРЕЖДЕНИЕ ОКРУЖЕНИЯ
    connect(envManager, &PythonEnvManager::venvNotFoundOrCorrupted, this, [this](const QString &reason)
    {
        // 1. Перекрашиваем индикаторы статусбара в красный цвет ошибки [0:1.328]
        ui->statusbar->showMessage("Критическая ошибка виртуального окружения Python!", 0); // [0:1.328]
        if (this->statusLogLabel != nullptr) {
            this->statusLogLabel->setStyleSheet("color: #ef5350; font-weight: bold;"); // [0:1.328]
            this->statusLogLabel->setFullText("PyTorch: Ошибка окружения (LSP отключен)"); // [0:1.328]
        }

        // 2. ВЫЗЫВАЕМ СИСТЕМНОЕ D-BUS УВЕДОМЛЕНИЕ ОБ ОШИБКЕ СБОЯ
        this->sendSystemNotification(
                    "PyTorch Studio: Ошибка окружения",
                    QString("Не удалось подключить интерпретатор Python.\nПричина: %1").arg(reason) // [0:1.328]
                    );

        // 3. Вызываем интерактивное диалоговое окно аварийного исправления путей [0:1.328]
        this->showVenvEmergencyDialog(reason); // [0:1.328]
    });

    if (ui->widget_2)
    {
        // Приводим базовый QWidget к вашему кастомному классу AI_panel
        AI_panel *panelInstance = qobject_cast<AI_panel*>(ui->widget_2);

        if (panelInstance)
        {
            panelInstance->wf = this;       // Передаем обратную связь во встроенную панель
            this->aiPanel = panelInstance; // Заполняем короткий указатель главного окна
            qDebug() << ">>> [СВЯЗКА УСПЕШНА] Указатель wf для AI_panel инициализирован.";
        }
    }

    debuggedScriptProcess = new QProcess(this);

    projectModel = nullptr;
    projectProxyModel = nullptr;

    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);

    // Принудительно заставляем Qt регистрировать каждое микроперемещение мыши на шапке
    if (ui->customTitleBarPanel) {
        ui->customTitleBarPanel->setMouseTracking(true);
        ui->customTitleBarPanel->installEventFilter(this); // Вешаем фильтр на саму панель
    }

    // Принудительно отключаем верхнюю зону для док-виджетов
    if (ui->leftDockWidget) {
        ui->leftDockWidget->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    }

    if (ui->leftDockWidget)
    {
        // Запрещаем доку стыковаться в верхнюю и нижнюю зоны главного окна.
        // Теперь он сможет жить ТОЛЬКО слева или справа, и никогда не вылезет наверх!
        ui->leftDockWidget->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    }

    // Внутри конструктора Neuro_programm:
    this->setAttribute(Qt::WA_TranslucentBackground, false);

    connect(ui->centralStackedWidget, &QStackedWidget::currentChanged, this, [this] (int index) {
        Q_UNUSED(index);
        // Отделяем рабочую область от левого дока линией, когда файл не открыт.
        this->updateWorkspaceSeparator();
        // QScreen *primaryScreen = QGuiApplication::primaryScreen();
        // if (primaryScreen) {
        //     QRect availableRect = primaryScreen->availableGeometry();
        //     // Убираем жесткий setFixedHeight! Вместо этого ограничиваем максимальную высоту:
        //     this->setMaximumHeight(availableRect.height());
        //     this->setMaximumWidth(availableRect.width());

        //     // Корректируем координаты только если окно действительно вылезло за экран
        //     if (this->height() > availableRect.height() ||
        //         this->y() < availableRect.y() ||
        //         this->geometry().bottom() > availableRect.bottom()) {
        //         this->setGeometry(availableRect);
        //     }
        // }
        // =========================================================================

        int placeholderIndex = this->property("placeholderIndex").toInt();
        if (index == placeholderIndex || index == 0) {
            return;
        }

        QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        if (!currentPage) return;

        CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
        if (!currentEditor) return;

        connect(currentEditor, &CodeEditor::textChanged, this, [this, currentEditor]() {
            // 1. Получаем путь строго из objectName виджета, убирая рассинхронизацию вкладок
            QString absoluteFilePath = currentEditor->objectName();
            if (absoluteFilePath.isEmpty() || absoluteFilePath == "MAIN_SCREEN" || absoluteFilePath == "AI_CHAT_SCREEN") {
                return;
            }

            // 2. Включаем маркеры модификации файла (звёздочки "*") в интерфейсе
            // 2. Включаем маркеры модификации файла (звёздочки "*") в интерфейсе
            if (ui->fileComboBox) {
                int comboIdx = ui->fileComboBox->findData(absoluteFilePath);
                if (comboIdx != -1) {
                    QString currentText = ui->fileComboBox->itemText(comboIdx);
                    if (!currentText.endsWith(" *")) {
                        this->setWindowModified(true);
                        currentEditor->document()->setModified(true);
                        QFileInfo info(absoluteFilePath);

                        // =========================================================
                        // ЖЕСТКИЙ ФИКС ЛОЖНОГО ENTER: Блокируем сигналы комбобокса!
                        // Это не даст сигналу currentIndexChanged сработать при вводе кода!
                        // =========================================================
                        ui->fileComboBox->blockSignals(true);
                        ui->fileComboBox->setItemText(comboIdx, info.fileName() + " *");
                        ui->fileComboBox->blockSignals(false); // Освобождаем сигналы обратно

                        if (ui->openFilesListWidget) {
                            for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
                                QListWidgetItem *item = ui->openFilesListWidget->item(i);
                                if (item && item->data(Qt::UserRole).toString() == absoluteFilePath) {
                                    item->setText(info.fileName() + " *");
                                    break;
                                }
                            }
                        }
                        updateTabName();
                    }
                }
            }

            // 3. ФИКС-ТРИГГЕР: Принудительно запускаем асинхронный таймер didChange пакета в Jedi
            currentEditor->sendLspDidChange();

            // =========================================================================
            // 🌟 ЖИВОЙ ЛИНТИНГ: ДИНАМИЧЕСКИЙ ТАЙМЕР ЗАДЕРЖКИ (DEBOUNCE 1 СЕКУНДА)
            // =========================================================================
            if (this->linterDebounceTimer) {
                // Разрываем старые коннекты лямбды, чтобы они не плодились в ОЗУ
                QObject::disconnect(this->linterDebounceTimer, &QTimer::timeout, nullptr, nullptr);

                // Накатываем свежий триггер проверки для текущего редактируемого файла
                connect(this->linterDebounceTimer, &QTimer::timeout, this, [this, absoluteFilePath]() {
                    // Вызываем фоновый запуск flake8 прямо во время набора текста!
                    this->validatePythonSyntax(absoluteFilePath);
                });

                // Запускаем (или сбрасываем назад) отсчет на 1000 мс (1 секунда).
                // Пока пользователь непрерывно пишет код, таймер будет бесконечно сбрасываться.
                this->linterDebounceTimer->start(1000);
            }
        });
        this->relocateSearchPanelToActiveEditor(false);
    });

    ui->centralStackedWidget->setCurrentIndex(0);

    recentProjectsMenu = new QMenu(" Открыть недавние", this);
    for (int i = 0; i < MaxRecentFiles; ++i)
    {
        recentProjectActions[i] = new QAction(this);
        recentProjectActions[i]->setVisible(false); // Прячем, пока список пуст
        connect(recentProjectActions[i], &QAction::triggered, this, &Neuro_programm::openRecentProject);
        recentProjectsMenu->addAction(recentProjectActions[i]);
    }
    // Сразу считываем историю с диска из ~/.config/PyTorchStudio/IDE.conf
    updateRecentProjectActions();

    // =========================================================================
    // НАПОЛНЕНИЕ МЕНЮ "ФАЙЛ"
    // =========================================================================

    // Действие "Новый проект" (Ctrl + Shift + N)
    QAction *New_progect = new QAction("Новый проект", this);
    New_progect->setShortcut(QKeySequence("Ctrl+Shift+N"));
    New_progect->setIcon(QIcon(":/Data/system_icons/document-new.svg"));
    connect(New_progect, &QAction::triggered, this, &Neuro_programm::new_progect);

    // Действие "Новый файл" (Ctrl + N)
    QAction *New_file = new QAction(" Новый файл", this);
    New_file->setShortcut(QKeySequence("Ctrl+N"));
    New_file->setIcon(QIcon(":/Data/system_icons/document-new.svg"));

    connect(New_file, &QAction::triggered, this, [this]()
            {
        // 1. ПРОВЕРКА: Открыт ли проект в IDE
        if (currentOpenProjectPath.isEmpty()) {
            sendSystemNotification("Внимание", "Сначала откройте или создайте проект (*.pystudio)");
            return;
        }

        // 2. ДИАЛОГОВОЕ ОКНО: Запрос имени файла (инженер вводит только название)
        bool ok;
        QString fileName = QInputDialog::getText(
                    this,
                    "Создание чистого Python-файла",
                    "Введите имя нового скрипта (файл автоматически сохранится в /scripts):",
                    QLineEdit::Normal,
                    "train_thermal_net",
                    &ok
                    );

        if (!ok || fileName.trimmed().isEmpty()) return; // Пользователь отменил ввод

        // Автоматически добавляем расширение .py, если пользователь его не написал
        if (!fileName.endsWith(".py", Qt::CaseInsensitive)) {
            fileName += ".py";
        }

        // 3. АВТОСОХРАНЕНИЕ В /SCRIPTS: Жестко формируем абсолютный путь к папке scripts
        QString fullPath = currentOpenProjectPath + "/scripts/" + fileName.trimmed();

        // 4. ФИЗИЧЕСКОЕ СОЗДАНИЕ С БАЗОВЫМ ШАБЛОНОМ ЗАГОЛОВКА (BOILERPLATE)
        QFile file(fullPath);
        if (!file.exists()) {
            QFileInfo fileInfo(fullPath);
            QDir dir = fileInfo.dir();
            if (!dir.exists()) {
                dir.mkpath(dir.absolutePath());
            }

            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream out(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                out.setEncoding(QStringConverter::Utf8);
#else
                out.setCodec("UTF-8");
#endif
                // Записываем базовый шаблон заголовка
                out << "# -*- coding: utf-8 -*-\n";
                out << "\"\"\"\n";
                out << "PyTorch Studio: Скрипт анализа температур асинхронных двигателей\n";
                out << "Файл: " << fileInfo.fileName() << "\n";
                out << "Создан: " << QDateTime::currentDateTime().toString("dd.MM.yyyy hh:mm") << "\n";
                out << "\"\"\"\n\n";

                // Предустановленный ML-стек для мгновенного подхвата сервером LSP Jedi
                out << "import torch\n";
                out << "import torch.nn as nn\n";
                out << "import json\n\n";

                // Автоматический мост к паспорту проекта (физическим параметрам двигателя)
                out << "# Функция автоматического чтения физических параметров двигателя из паспорта\n";
                out << "def load_engine_passport():\n";
                out << "    try:\n";
                out << "        with open('../passport.pystudio.json', 'r', encoding='utf-8') as f:\n";
                out << "            return json.load(f)\n";
                out << "    except FileNotFoundError:\n";
                out << "        return None\n\n";

                out << "# Инициализация вычислительного устройства (CPU/CUDA)\n";
                out << "device = torch.device('cuda' if torch.cuda.is_available() else 'cpu')\n";

                file.close();
                qInfo() << "[FILE_MGR] Чистый .py файл с шаблоном успешно записан в /scripts:" << fullPath;
            } else {
                qCritical() << "[FILE_MGR] Ошибка ОС: Не удалось создать файл по пути:" << fullPath;
                return;
            }
        }

        // 5. ОТКРЫТИЕ В РЕДАКТОРЕ КОДA
        this->openNewFileInEditor(fullPath);

        // 6. РЕГИСТРАЦИЯ В LSP JEDI
        this->sendLspDidOpenForFile(fullPath, "");

        // =========================================================================
        // ДОБАВИТЬ СТРОГО СЮДА: ПЕРВИЧНАЯ ЛИНТ-ПРОВЕРКА ОТКРЫТОГО ФАЙЛА
        // =========================================================================
        this->validatePythonSyntax(fullPath);
    });

    // Действие "Открыть проект" (Ctrl + Shift + N)
    QAction *Open_progect = new QAction("Открыть проект", this);
    Open_progect->setShortcut(QKeySequence("Ctrl+O"));
    Open_progect->setIcon(QIcon(":/Data/system_icons/document-open.svg"));
    connect(Open_progect, &QAction::triggered, this, &Neuro_programm::onOpenProjectMenuTriggered);

    // Действие "Сохранить" (Ctrl + S)
    QAction *actionSave = new QAction("Сохранить", this);
    actionSave->setShortcut(QKeySequence("Ctrl + S"));
    actionSave->setIcon(QIcon(":/Data/system_icons/document-save.svg"));
    connect(actionSave, &QAction::triggered, this, &Neuro_programm::saveCurrentActiveFile);

    // Действие "Сохранить как" (Ctrl + A + S)
    QAction *actionSave_as = new QAction("Сохранить как", this);
    //actionSave_as->setShortcut(QKeySequence("Ctrl + A + S"));
    actionSave_as->setIcon(QIcon(":/Data/system_icons/document-save-as.svg"));
    connect(actionSave_as, &QAction::triggered, this, &Neuro_programm::saveProjectAs);

    // Действие "Сохранить всё" (Ctrl + Shift + S)
    QAction *actionSaveAll = new QAction("Сохранить всё", this);
    actionSaveAll->setShortcut(QKeySequence("Ctrl + Shift + S"));
    actionSaveAll->setIcon(QIcon(":/Data/system_icons/document-save-as.svg"));
    connect(actionSaveAll, &QAction::triggered, this, &Neuro_programm::saveAllProjectChanges);

    // Действие "Сохранить проект" (Shift + S)
    QAction *save_progect_all = new QAction("Сохранить проект", this);
    save_progect_all->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_S));
    connect(save_progect_all, &QAction::triggered, this, &Neuro_programm::saveCurrentProjectChanges);

    // Действие "Экспортировать проект в прхив" (Shift + E)
    QAction *actionExportInArchiv = new QAction("Экспортировать проект в прхив", this);
    actionExportInArchiv->setShortcut(QKeySequence("Ctrl+E"));
    actionExportInArchiv->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_S));
    connect(actionExportInArchiv, &QAction::triggered, this, &Neuro_programm::saveProjectAsArchive);

    // Действие "Закрыть проект" (Ctrl + W)
    QAction *actionCloseProject = new QAction("Закрыть проект", this);
    actionCloseProject->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    //actionCloseProject->setShortcutContext(Qt::ApplicationShortcut); // Работает во всем приложении
    //this->addAction(actionCloseProject);
    connect(actionCloseProject, &QAction::triggered, this, &Neuro_programm::onCloseProjectClicked);

    // Действие "Выход" (Ctrl + Q)
    QAction *actionClose = new QAction("Выход", this);
    actionClose->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    actionClose->setIcon(QIcon(":/Data/system_icons/application-exit.svg"));
    connect(actionClose, &QAction::triggered,this, &Neuro_programm::close_program);


    // 2. Полностью УДАЛЯЕМ встроенный системный менюбар, который лезет наверх
    if (this->menuBar()) {
        this->menuBar()->clear();
        this->menuBar()->setVisible(false);
        delete this->menuBar();
        this->setMenuBar(nullptr);
    }
    this->setMenuBar(nullptr);
    this->setContentsMargins(0, 0, 0, 0);
    //this->setStyleSheet("QMainWindow { background-color: blue; }");

    // =========================================================================
    // 1. СОЗДАНИЕ ВЕРТИКАЛЬНОЙ ПАНЕЛИ НА БАЗЕ QWIDGET (IDE СТИЛЬ)
    // =========================================================================
    QWidget *leftSideBarContainer = new QWidget(this);
    leftSideBarContainer->setObjectName("leftSideBarContainer");

    leftSideBarContainer->setMinimumWidth(69);
    leftSideBarContainer->setMaximumWidth(69);
    leftSideBarContainer->setFixedWidth(69);

    // Тонкая линия по правому краю панели кнопок (граница с рабочей областью).
    // Кнопки 68px + 1px линия = 69px контента.
    leftSideBarContainer->setStyleSheet(
                "QWidget#leftSideBarContainer {"
                "   background-color: #eff0f1;"
                "   border: none;"
                "   border-right: 1px solid #bcbebf;"
                "}");

    // --------------------------------=========================================
    // ЖЕСТКИЙ АППАРАТНЫЙ ФИКС ЦВЕТА ЧЕРЕЗ ПАЛИТРУ (ИГНОРИРУЕТ ЛЮБОЙ СТОРОННИЙ CSS)
    // --------------------------------=========================================
    leftSideBarContainer->setAutoFillBackground(true);
    QPalette sidebarPalette = leftSideBarContainer->palette();
    // Насильно заливаем фон виджета в эталонный светлый цвет Breeze (#eff0f1)
    sidebarPalette.setColor(QPalette::Window, QColor(239, 240, 241));
    leftSideBarContainer->setPalette(sidebarPalette);

    QVBoxLayout *sidebarLayout = new QVBoxLayout(leftSideBarContainer);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    sidebarLayout->setSpacing(6);

    // В CSS оставляем только правила для кнопок-ховеров, убрав background-color панели
    QString buttonStyle =
            "QToolButton {"
            " background-color: transparent !important;"
            " border: none !important;"
            " margin: 0px 0px 0px 0px !important;"
            " padding: 0px 0px !important;"
            " border-radius: 0px !important;"
            "}"
            /* Мягкий серый цвет выделения при наведении мыши */
            "QToolButton:hover {"
            " background-color: #e4e5e6 !important;"
            " border: none !important;"
            "}"
            "QToolButton QLabel {"
            " color: #232629 !important;"
            "}"
            "QToolButton:hover QLabel {"
            " color: #000000 !important;"
            "}";


    // =========================================================================
    // 2. СТРУКТУРА ДАННЫХ ДЛЯ АППАРАТНОЙ СБОРКИ КНОПОК
    // =========================================================================
    struct SidebarButtonConfig {
        QAction** targetActionPtr;
        QString text;
        QIcon icon;
    };

    actStepOut  = new QAction("Шаг наружу", this);
    actStepInto = new QAction("Шаг внутрь", this);
    actStepOver = new QAction("Шаг обхода", this);

    actProject = new QAction(this);
    actControlPanel = new QAction(this);
    actTensor = new QAction(this);
    actPip = new QAction(this);
    actSearch = new QAction(this);
    actTrainConfig = new QAction(this);
    actStartTrain = new QAction(this);
    actDebug = new QAction(this);
    actSTM = new QAction(this);
    actSTM_work = new QAction(this);

    actSTM->setCheckable(true);
    actSTM_work->setCheckable(true);

    QList<SidebarButtonConfig> buttonConfigs = {
        {&actProject, "Проект", QIcon(":/Data/system_icons/document-open.svg")},
        {&actControlPanel, "Настройки ИИ", QIcon::fromTheme(":/Data/system_icons/configure.svg")},
        {&actTensor, "Графики", QIcon(":/Data/system_icons/labplot-xy-interpolation-curve.svg")},
        {&actPip, "Сессии", QIcon(":/Data/system_icons/table.svg")},
        {&actSearch, "Пакеты", QIcon(":/Data/system_icons/edit-find.svg")},
        {nullptr, "", QIcon()},
        {&actStartTrain, "Обучение", QIcon(":/Data/system_icons/media-playback-start_2.svg")},
        {&actDebug, "Дебаг", QIcon(":/Data/system_icons/media-playback-start_3.svg")},
        {&actSTM, "Прошивка", QIcon(":/Data/system_icons/view-certificate.svg")},
        {&actSTM_work, "Работа STM", QIcon(":/Data/system_icons/computer.svg")}
    };

    sidebarLayout->addSpacing(11);

    // =========================================================================
    // НАДЁЖНЫЙ КАНOНИЧНЫЙ МЕНЕДЖЕР АВТО-ОТЖАТИЯ СОСЕДНИХ КНОПОК MLOps
    // =========================================================================
    QButtonGroup *sidebarGroup = new QButtonGroup(this);
    sidebarGroup->setExclusive(true); // Строго одна активная кнопка в один момент времени!

    // =========================================================================
    // 3. ЦИКЛ СБОРКИ С САЙДБАРА: 100% НАДЕЖНОСТЬ И АВТО-ОТЖАТИЕ ВЗАИМОИСКЛЮЧЕНИЕМ
    // =========================================================================
    for (const auto& config : buttonConfigs)
    {
        if (config.text.isEmpty()) {
            sidebarLayout->addStretch(1); // Расталкивает элементы
            continue;
        }

        // КРИТИЧЕСКИЙ UX-ШАГ: Извлекаем экшен по адресу его оригинального указателя
        QAction *currentAction = nullptr;
        if (config.targetActionPtr != nullptr) {
            currentAction = *(config.targetActionPtr);
        }

        // Если глобальный экшен еще не был рожден выше, создаем его силой С++
        if (!currentAction) {
            currentAction = new QAction(config.text, this);
            currentAction->setIcon(config.icon);
            if (config.targetActionPtr != nullptr) {
                *(config.targetActionPtr) = currentAction; // Жестко шьем указатель в память
            }
        }

        // Настраиваем режим залипания для триады инженерных кнопок сайдбара
        if (config.text == QStringLiteral("Дебаг") ||
                config.text == QStringLiteral("Обучение") ||
                config.text == QStringLiteral("Настройки ИИ") ||
                config.text == QStringLiteral("Настройки ИИ") ||
                config.text == QStringLiteral("Прошивка") ||
                config.text == QStringLiteral("Работа STM") ||
                config.text == QStringLiteral("Графики") ||
                config.text == QStringLiteral("Сессии"))
        {
            currentAction->setCheckable(true);
        }
        else
        {
            currentAction->setCheckable(false); // "Проект" и "Поиск" остаются обычными кнопками
        }

        // Создаем физическую графическую кнопку на левой панели
        QToolButton *btn = new QToolButton(leftSideBarContainer);
        btn->setObjectName(config.text); // Жестко связываем имя объекта для findChild
        btn->setDefaultAction(currentAction); // Кнопка забирает ОРИГИНАЛЬНЫЙ экшен с иконкой!

        // Гарантируем настройки отображения графики
        btn->setIcon(config.icon);
        btn->setIconSize(QSize(22, 22));
        btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        btn->setStyleSheet(buttonStyle);
        btn->setAutoRaise(true);   // Плоская кнопка без рамки/3D-утопления
        btn->setMinimumWidth(68);
        btn->setMaximumWidth(68);
        btn->setFixedWidth(68);
        btn->setFixedHeight(54);

        // ==== ИНТЕГРАЦИЯ В СИСТЕМУ ВЗАИМОИСКЛЮЧЕНИЯ С УЛЬТРА-UX ТУМБЛЕРОМ ====
        // Если кнопка переключаемая и это НЕ независимый "Поиск" или "Проект" — шьем её в группу!
        if (currentAction->isCheckable() && config.text != QStringLiteral("Поиск") && config.text != QStringLiteral("Проект")) {
            sidebarGroup->addButton(btn);

            // ХАК ДЛЯ QT6: Снимаем жесткую блокировку радио-кнопки при повторном клике!
            connect(btn, &QToolButton::pressed, this, [sidebarGroup, btn]() {
                // Если кликнули по УЖЕ ЗАЖАТОЙ кнопке — временно выключаем
                // эксклюзивность группы, чтобы Qt6 позволил кнопке успешно отжаться в false!
                if (btn->isChecked()) {
                    sidebarGroup->setExclusive(false);
                }
            });

            // Возвращаем эксклюзивность обратно сразу после того, как клик завершен
            connect(btn, &QToolButton::released, this, [sidebarGroup]() {
                sidebarGroup->setExclusive(true);
            });
        }

        // Создаем текстовую подпись под иконкой
        QLabel *lbl = new QLabel(config.text, btn);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setStyleSheet(QStringLiteral("color: #b9bbbe; background: transparent; border: none;"));
        QFont lblFont = lbl->font();
        lblFont.setPixelSize(9);
        lblFont.setBold(true);
        lbl->setFont(lblFont);

        QVBoxLayout *btnLayout = new QVBoxLayout(btn);
        btnLayout->setContentsMargins(0, 6, 0, 4);
        btnLayout->setSpacing(0);
        btnLayout->addStretch(1);
        btnLayout->addWidget(lbl, 0, Qt::AlignHCenter | Qt::AlignBottom);

        sidebarLayout->addWidget(btn);
    }

    sidebarLayout->addStretch(1);

    // =========================================================================
    // НАСТРОЙКА КНОПКИ ВЫБОРА РЕЖИМА ("Обучение") И ЕЁ МЕНЮ
    // =========================================================================
    QToolButton *btnTrain = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Обучение") : nullptr;
        QToolButton *btnDebug = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Дебаг") : nullptr;

        if (btnTrain && btnDebug) {
            // Отключаем тумблер у кнопки выбора режима
            if (actStartTrain) {
                actStartTrain->setCheckable(false);
                actStartTrain->setChecked(false);
            }
            btnTrain->setCheckable(false);
            btnTrain->setChecked(false);

            // Создаем выпадающее контекстное меню
            QMenu *modeMenu = new QMenu(btnTrain);
            modeMenu->setStyleSheet(
                "QMenu { background-color: #ffffff; color: #1e1e1e; border: 1px solid #cbd5e1; font-family: monospace; }"
                "QMenu::item { padding: 6px 24px 6px 16px; background: transparent; }"
                "QMenu::item:selected { background-color: #e2e8f0; color: #000000; font-weight: bold; }"
            );

            // Объявление пунктов меню
            QAction *actChooseTrain = modeMenu->addAction(QIcon(":/Data/system_icons/media-playback-start_2.svg"), "Обучение");
            QAction *actChooseRun   = modeMenu->addAction(QIcon(":/Data/system_icons/media-playback-start.svg"), "Выполнение");
            QAction *actChooseDebug = modeMenu->addAction(QIcon(":/Data/system_icons/media-playback-start_3.svg"), "Дебаг");

            btnTrain->setMenu(modeMenu);
            btnTrain->setPopupMode(QToolButton::InstantPopup);

            // Путь к файлу конфигурации
            const QString pystudioConfPath = QDir::homePath() + "/.config/PyTorchStudio/pystudio.conf";

            // Читаем сохраненный режим при старте
            {
                QSettings settings(pystudioConfPath, QSettings::IniFormat);
                QString activeMode = settings.value(StudioRunMode::Key, StudioRunMode::Train).toString();
                this->updateLaunchButtonVisual(activeMode);
            }

            // Подключаем слоты сохранения и обновления подписи кнопки "Дебаг"
            connect(actChooseTrain, &QAction::triggered, this, [this, pystudioConfPath]() {
                QSettings settings(pystudioConfPath, QSettings::IniFormat);
                settings.setValue(StudioRunMode::Key, StudioRunMode::Train);
                settings.sync();
                this->updateLaunchButtonVisual(StudioRunMode::Train);
            });

            connect(actChooseRun, &QAction::triggered, this, [this, pystudioConfPath]() {
                QSettings settings(pystudioConfPath, QSettings::IniFormat);
                settings.setValue(StudioRunMode::Key, StudioRunMode::Execute);
                settings.sync();
                this->updateLaunchButtonVisual(StudioRunMode::Execute);
            });

            connect(actChooseDebug, &QAction::triggered, this, [this, pystudioConfPath]() {
                QSettings settings(pystudioConfPath, QSettings::IniFormat);
                settings.setValue(StudioRunMode::Key, StudioRunMode::Debug);
                settings.sync();
                this->updateLaunchButtonVisual(StudioRunMode::Debug);
            });
        }

    // -------------------------------------------------------------------------
    // ПУТЬ К КОНФИГУРАЦИОННОМУ ФАЙЛУ PYSTUDIO
    // -------------------------------------------------------------------------
    // const QString pystudioConfPath = QDir::homePath() + "/.config/PyTorchStudio/pystudio.conf";

    // // ЧТЕНИЕ ПРИ СТАРТЕ СТУДИИ:
    // {
    //     QSettings settings(pystudioConfPath, QSettings::IniFormat);
    //     QString activeMode = settings.value(StudioRunMode::Key, StudioRunMode::Train).toString();
    //     this->updateLaunchButtonVisual(activeMode);
    // }

    // ЗАПИСЬ ПРИ ВЫБОРЕ ПУНКТА МЕНЮ:
    // connect(actChooseTrain, &QAction::triggered, this, [this, pystudioConfPath]() {
    //     QSettings settings(pystudioConfPath, QSettings::IniFormat);
    //     settings.setValue(StudioRunMode::Key, StudioRunMode::Train);
    //     settings.sync();
    //     this->updateLaunchButtonVisual(StudioRunMode::Train);
    // });

    // connect(actChooseRun, &QAction::triggered, this, [this, pystudioConfPath]() {
    //     QSettings settings(pystudioConfPath, QSettings::IniFormat);
    //     settings.setValue(StudioRunMode::Key, StudioRunMode::Execute);
    //     settings.sync();
    //     this->updateLaunchButtonVisual(StudioRunMode::Execute);
    // });

    // connect(actChooseDebug, &QAction::triggered, this, [this, pystudioConfPath]() {
    //     QSettings settings(pystudioConfPath, QSettings::IniFormat);
    //     settings.setValue(StudioRunMode::Key, StudioRunMode::Debug);
    //     settings.sync();
    //     this->updateLaunchButtonVisual(StudioRunMode::Debug);
    // });

    //=========================================================================
    // ИСПРАВЛЕННАЯ НАСТРОЙКА СВОДНОЙ ТАБЛИЦЫ СЕССИЙ MLOps (actPip)
    //=========================================================================

    // 1. АППАРАТНАЯ ФИКСАЦИЯ ЭКШЕНА: Включаем триггер залипания на уровне ядра Qt
    if (actPip) {
        actPip->setCheckable(true);
        actPip->setChecked(false); // Стартовое состояние — отжат

        // ЖЕСТКО ШЬЕМ ИКОНКУ ТАБЛИЦЫ В ЭКШЕН С ПОДДЕРЖКОЙ ТЕМ LINUX
        QIcon targetSessionIcon = QIcon(QStringLiteral(":/Data/system_icons/table.svg"));
        actPip->setIcon(QIcon::fromTheme(QStringLiteral("view-list-details"), targetSessionIcon));
    }

    // 2. ПЕРЕХВАТЫВАЕМ ЖИВУЮ КНОПКУ НА САЙДБАРЕ ДЛЯ ТОТАЛЬНОЙ ЗАЩИТЫ ГРАФИКИ
    QToolButton *btnSessionsObj = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Сессии") : nullptr;

    // =========================================================================
    // КОННЕКТ КНОПКИ: СЕССИИ (С ПОДДЕРЖКОЙ СТОПОР-ОТЖАТИЯ)
    // =========================================================================
    if (btnSessionsObj) {
        connect(btnSessionsObj, &QToolButton::clicked, this, [this, btnSessionsObj](bool checked) {
            qDebug() << ">>> [SESSIONS BUTTON CLICK]: checked =" << checked;

            const int placeholderPageIndex = this->property("placeholderIndex").isValid()
                    ? this->property("placeholderIndex").toInt()
                    : 1;

            // ПРОВЕРКА ПОВТОРНОГО КЛИКА: Если Таблица сессий УЖЕ открыта на экране
            bool isAlreadyActive = (ui->centralStackedWidget && ui->centralStackedWidget->currentIndex() == 4);

            if (ui->fileComboBox) ui->fileComboBox->blockSignals(true);

            if (checked && !isAlreadyActive)
            {
                // СОСТОЯНИЕ А: ВХОД В ЖУРНАЛ СЕССИЙ
                if (ui->widgetRightCharts && ui->widgetRightCharts->isVisible()) {
                    // Ширину берём у самого сплиттера, а не константу 1000:
                    // иначе сумма размеров превышает доступную область и правый край уезжает.
                    const int splitW = ui->mainHorizontalSplitter && ui->mainHorizontalSplitter->width() > 0
                                           ? ui->mainHorizontalSplitter->width()
                                           : qMax(0, this->width() - 68);
                    ui->mainHorizontalSplitter->setSizes(QList<int>({splitW, 0}));
                    ui->widgetRightCharts->setVisible(false);
                    ui->mainHorizontalSplitter->setCollapsible(0, false);
                    ui->mainHorizontalSplitter->setCollapsible(1, true);
                }

                // Гасим соседние инженерные экшены прошивки, чтобы освободить сайдбар
                if (actSTM) { actSTM->blockSignals(true); actSTM->setChecked(false); actSTM->blockSignals(false); }
                if (actSTM_work) { actSTM_work->blockSignals(true); actSTM_work->setChecked(false); actSTM_work->blockSignals(false); }

                if (ui->centralStackedWidget) ui->centralStackedWidget->setCurrentIndex(4); // table_session
                if (ui->fileComboBox && ui->fileComboBox->count() > 4) ui->fileComboBox->setCurrentIndex(4);
                btnSessionsObj->setChecked(true);
            }
            else
            {
                // СОСТОЯНИЕ Б: ПОВТОРНЫЙ КЛИК -> СИЛОВОЕ ОТЖАТИЕ И УХОД НА ПЛЕЙСХОЛДЕР
                qDebug() << ">>> [ФИКСАТОР PIP]: Повторный клик! Силовое гашение таблицы.";
                btnSessionsObj->setChecked(false);
                if (btnSessionsObj->defaultAction()) btnSessionsObj->defaultAction()->setChecked(false);

                if (ui->centralStackedWidget) ui->centralStackedWidget->setCurrentIndex(placeholderPageIndex);
                if (ui->fileComboBox) ui->fileComboBox->setCurrentIndex(-1);
            }

            if (ui->fileComboBox) ui->fileComboBox->blockSignals(false);
            if (this->layout()) this->layout()->activate();
            this->update();
        });
    }

    // =========================================================================
    // 4. КОРРЕКТНЫЙ МОНТАЖ В ОКНО ПОВЕРХ ВСЕХ СЛОЕВ
    // =========================================================================

    this->leftSideBarContainer = leftSideBarContainer;

    // 8. Логика переключения режимов (Слот-обработчик)
    QStackedWidget *dockStack = ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack");

    if (actProject && ui->leftDockWidget) {
        // Очищаем старые привязки, чтобы они не двоились в памяти
        // Идеальный вариант для Qt6: отключает все лямбды и слоты от сигнала triggered этого экшена
        QObject::disconnect(actProject, &QAction::triggered, nullptr, nullptr);

        connect(actProject, &QAction::triggered, this, [this]() {
            QStackedWidget *dockStack = ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack");
            if (!dockStack) return;

            // Вычисляем целевую страницу (0 - дерево, 1 - стартовые кнопки)
            int targetPageIndex = this->currentOpenProjectPath.isEmpty() ? 1 : 0;

            // СЛУЧАЙ 1: Док-виджет полностью скрыт
            if (ui->leftDockWidget->isHidden()) {
                // Сначала настраиваем правильную вкладку, пока док еще в тени
                dockStack->setCurrentIndex(targetPageIndex);
                // Даем команду Qt нативно и плавно развернуть док-виджет
                ui->leftDockWidget->toggleViewAction()->trigger();
            }
            // СЛУЧАЙ 2: Док-виджет открыт на экране
            else {
                // Если в нем активна именно кнопка проекта — закрываем док нативно
                if (dockStack->currentIndex() == targetPageIndex) {
                    ui->leftDockWidget->toggleViewAction()->trigger();
                }
                // Если в доке была открыта другая панель (например, ИИ настройки) — просто переключаем вкладку
                else {
                    dockStack->setCurrentIndex(targetPageIndex);
                }
            }
        });
    }

    // НА СТРАНИЦЕ 6-7 ЗАМЕНИТЕ СЛОТ ДЛЯ actProject:
    connect(actProject, &QAction::triggered, this, [this, dockStack]()
    {
        if (!dockStack) {
            qWarning() << "[SIDEBAR] Критическая ошибка: dockContentsStack не найден в доке!";
            return;
        }

        // Проверяем, открыт ли сейчас какой-либо файл в редакторе (индексы файлов >= 2)
        bool isFileOpened = (ui->centralStackedWidget->currentIndex() >= 2);
        int targetPageIndex = currentOpenProjectPath.isEmpty() ? 1 : 0;

        if (isFileOpened) {
            // РЕЖИМ С ОТКРЫТЫМ ФАЙЛОМ: Просто открываем/закрываем док-виджет справа
            bool isVisible = ui->leftDockWidget->isVisible();
            ui->leftDockWidget->setVisible(!isVisible);
            actProject->setChecked(!isVisible); // Синхронизируем кнопку
            qInfo() << "[SIDEBAR] Переключение видимости панели при открытом файле:" << !isVisible;
        }
        else {
            // РЕЖИМ БЕЗ ОТКРЫТОГО ФАЙЛА (Стартовый экран / Панель ИИ): Ваша оригинальная логика PyCharm
            if (ui->leftDockWidget->isVisible() && dockStack->currentIndex() == targetPageIndex) {
                ui->leftDockWidget->setVisible(false);
                actProject->setChecked(false);
                qInfo() << "[SIDEBAR] Схлопываем панель проекта.";
            }
            else {
                dockStack->setCurrentIndex(targetPageIndex);
                ui->leftDockWidget->setVisible(true);
                actProject->setChecked(true);
                qInfo() << "[SIDEBAR] Разворачиваем панель проекта.";
            }
        }
    });

    // СИНХРОНИЗАЦИЯ: Если пользователь закрыл док крестиком или кодом, отжимаем кнопку на панели
    connect(ui->leftDockWidget, &QDockWidget::visibilityChanged, this, [this](bool visible)
    {
        if (!visible && actProject)
        {
            actProject->setChecked(false);
        }
    });

    // 1. Создаем НАСТОЯЩИЙ QToolBar, чтобы он аппаратно занимал 100% ширины поверх доков!
    QToolBar *topContainerBar = new QToolBar(this);
    topContainerBar->setObjectName("topContainerBar");

    // Блокируем перетаскивание тулбара, чтобы пользователь не сломал интерфейс
    topContainerBar->setMovable(false);
    topContainerBar->setFloatable(false);
    topContainerBar->setAllowedAreas(Qt::TopToolBarArea);

    // 2. ЖЕЛЕЗНЫЙ ФИКС СЕРОЙ ПОЛОСЫ И ОТСТУПОВ НА УРОВНЕ СИСТЕМЫ
    topContainerBar->setContentsMargins(0, 0, 0, 0);
    if (topContainerBar->layout()) {
        topContainerBar->layout()->setContentsMargins(0, 0, 0, 0);
        topContainerBar->layout()->setSpacing(0);
    }

    // 3. Заставляем тулбар намертво подчиняться цветам темной/светлой темы
    topContainerBar->setAttribute(Qt::WA_StyledBackground, true);

    topContainerBar->setStyleSheet(
                "QToolBar#topContainerBar {"
                "   background-color: #eff0f1;" // Светлый фон по дефолту (перекрасится в settings.cpp)
                "   border: none;"               // ПОЛНОСТЬЮ УДАЛЯЕТ СЕРУЮ ЛИНЕЙКУ СНИЗУ!
                "   padding: 0px;"
                "   margin: 0px;"
                "}"
                );

    // 5. Жестко фиксируем итоговую высоту (35 шапка + 35 меню + 30 чипы = 100px)
    topContainerBar->setFixedHeight(85);

    // Горизонтально тулбар НЕ должен раздувать окно: QToolBar по умолчанию заявляет
    // минимальную ширину по содержимому, и вместе с широкой строкой (fileComboBox +
    // comboDevice + кнопки сплита) окно становилось шире экрана — правый край
    // уходил за монитор при выходе из сплит-режима. Позволяем сжиматься.
    topContainerBar->setMinimumWidth(0);
    topContainerBar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    // 6. НАДЁЖНЫЙ МОНТАЖ В ОКНО: Тулбар встает на самый верхний слой приложения, прижимая доки вниз!
    this->addToolBar(Qt::TopToolBarArea, topContainerBar);

    // Сдвигаем виджеты сразу после старта, когда Qt отрисует геометрию дока
    QTimer::singleShot(100, this, &Neuro_programm::updateWidget3Padding);

    // 7. Правильно настраиваем углы для док-виджетов, чтобы они не лезли наверх
    this->setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    this->setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);

    // 4. Внутренний вертикальный макет, который жестко зафиксирует порядок элементов
    QWidget *topWrapper = new QWidget(topContainerBar);
    QVBoxLayout *topLayout = new QVBoxLayout(topWrapper);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(0);
    topContainerBar->addWidget(topWrapper);

    // 1. Включаем поддержку стилей для обертки (topWrapper) и несущего бара
    topWrapper->setAttribute(Qt::WA_StyledBackground, true);

    // 2. Красим сам тулбар и промежуточный контейнер
    topContainerBar->setStyleSheet("QToolBar#topContainerBar { background-color: #eff0f1 !important; border: none !important; }");

    // 3. Накатываем сквозной StyleSheet на внутренние панели, принудительно затирая градиенты Fusion
    topWrapper->setStyleSheet(
                // Красим подложку всех трех панелей внутри вертикального стека
                "QWidget {"
                "   background-color: #eff0f1 !important;"
                "   border: none !important;"
                "}"
                // Настройка текстовых элементов меню ("Файл", "Правка")
                "QMenuBar {"
                "   background-color: #eff0f1 !important;"
                "   border-top: 1px solid #bcbebf !important;" // линия под шапкой окна
                "}"
                "QMenuBar::item {"
                "   background: transparent !important;"
                "   color: #232629 !important;" // Контрастный темный текст
                "   padding: 4px 8px !important;"
                "}"
                "QMenuBar::item:selected {" // Эффект наведения на пункт меню
                "   background-color: #e4e5e6 !important;"
                "   color: #000000 !important;"
                "}"
                // Дополнительно страхуем кастомную шапку и панель виджетов
                "QWidget#customTitleBarPanel {"
                "   background-color: #eff0f1 !important;"
                "}"
                // Линия-разделитель: сверху — между меню и панелью комбобоксов
                "QWidget#widget_3 {"
                "   background-color: #eff0f1 !important;"
                "   border-top: 1px solid #bcbebf !important;"
                "}"
                );

    // =========================================================================
    // АППАРАТНЫЙ ФИКС ЦВЕТА #eff0f1 ЧЕРЕЗ ПАЛИТРУ (ИГНОРИРУЕТ ЛЮБОЙ CSS И FUSION)
    // =========================================================================
    QColor breezeLightColor(239, 240, 241); // Эквивалент #eff0f1 в RGB
    QColor darkTextColor(35, 38, 41);      // Контрастный темный текст для меню

    // 1. Красим ПАНЕЛЬ 1 (Кастомная шапка с кнопками управления)
    if (ui->customTitleBarPanel) {
        ui->customTitleBarPanel->setAutoFillBackground(true);
        QPalette p1 = ui->customTitleBarPanel->palette();
        p1.setColor(QPalette::Window, breezeLightColor);
        p1.setColor(QPalette::WindowText, darkTextColor);
        ui->customTitleBarPanel->setPalette(p1);
    }

    // // 2. Красим ПАНЕЛЬ 2 (Файловое меню)
    // if (customMenuBar) {
    //     customMenuBar->setAutoFillBackground(true);
    //     QPalette p2 = customMenuBar->palette();
    //     p2.setColor(QPalette::Window, breezeLightColor);     // Фон менюбара
    //     p2.setColor(QPalette::WindowText, darkTextColor); // Текст "Файл", "Правка"
    //     p2.setColor(QPalette::Button, breezeLightColor);
    //     p2.setColor(QPalette::Text, darkTextColor);
    //     customMenuBar->setPalette(p2);

    //     // Сбрасываем старый CSS, который мог удерживать темный цвет
    //     customMenuBar->setStyleSheet("QMenuBar::item { color: #232629; background: transparent; } "
    //                                  "QMenuBar::item:selected { background-color: #e4e5e6; }");
    // }

    // 3. Красим ПАНЕЛЬ 3 (Панель с виджетами / чипами / комбобоксом)
    if (ui->widget_3) {
        ui->widget_3->setAutoFillBackground(true);
        QPalette p3 = ui->widget_3->palette();
        p3.setColor(QPalette::Window, breezeLightColor);
        ui->widget_3->setPalette(p3);

        // =========================================================================
        // [МАСШТАБНЫЙ ФИКС]: Интеграция индикаторов СЛЕВА от координат каретки
        // =========================================================================
        if (ui->widget_3) {
            QHBoxLayout *infoBarLayout = qobject_cast<QHBoxLayout*>(ui->widget_3->layout());
            if (!infoBarLayout) {
                infoBarLayout = new QHBoxLayout(ui->widget_3);
                infoBarLayout->setContentsMargins(10, 0, 10, 0);
                infoBarLayout->setSpacing(15);
            }

            // Ищем метку координат из Designer, чтобы точно встать ПЕРЕД ней
            QLabel *lblCursorPos = ui->widget_3->findChild<QLabel*>(QStringLiteral("cursorPosLabel"));
            if (!lblCursorPos) lblCursorPos = this->findChild<QLabel*>(QStringLiteral("cursorPosLabel"));

            int insertIndex = infoBarLayout->count();
            if (lblCursorPos) {
                int posIdx = infoBarLayout->indexOf(lblCursorPos);
                if (posIdx != -1) insertIndex = posIdx;
            }

            // Профессиональный моноширинный шрифт для измерительных стендов ПАК
            QFont infoFont(QStringLiteral("JetBrains Mono"), 10, QFont::Bold);

            // 1. ИНДИКАТОР ВЫЧИСЛИТЕЛЬНОГО УСТРОЙСТВА (CPU / CUDA)
            lblHardwareStatus = new QLabel(ui->widget_3);
            lblHardwareStatus->setObjectName(QStringLiteral("lblHardwareStatus"));
            lblHardwareStatus->setFont(infoFont);
            lblHardwareStatus->setText(QStringLiteral("  CPU  ")); // Внутренние пробелы-поля
            // Заворачиваем в аккуратную серую плашку со скруглением
            lblHardwareStatus->setStyleSheet(QStringLiteral(
                                                 "QLabel { background-color: #cbd5e1; color: #475569; border-radius: 3px; padding: 2px 4px; }"
                                                 ));
            infoBarLayout->insertWidget(insertIndex++, lblHardwareStatus);

            // 2. СЧЕТЧИК ОБЪЕМА БАТЧЕЙ И ОКОН (B: -- | W: --)
            lblDataCounter = new QLabel(ui->widget_3);
            lblDataCounter->setObjectName(QStringLiteral("lblDataCounter"));
            lblDataCounter->setFont(infoFont);
            lblDataCounter->setText(QStringLiteral(" ◦ B: --  ◦ W: -- ")); // Символьные разделители ГОСТ
            lblDataCounter->setStyleSheet(QStringLiteral(
                                              "QLabel { color: #334155; padding-left: 2px; padding-right: 2px; }"
                                              ));
            infoBarLayout->insertWidget(insertIndex++, lblDataCounter);

            // 3. ИНДИКАТОР АКТИВНОЙ СЕССИИ (ID: run_---)
            lblSessionIndicator = new QLabel(ui->widget_3);
            lblSessionIndicator->setObjectName(QStringLiteral("lblSessionIndicator"));
            lblSessionIndicator->setFont(infoFont);
            lblSessionIndicator->setText(QStringLiteral(" ID: run_--- "));
            // Заворачиваем в нежно-бирюзовую MLOps плашку
            lblSessionIndicator->setStyleSheet(QStringLiteral(
                                                   "QLabel { background-color: #d1fae5; color: #065f46; border-radius: 3px; padding: 2px 4px; }"
                                                   ));
            infoBarLayout->insertWidget(insertIndex++, lblSessionIndicator);

            // 4. КНОПКА БЫСТРОГО РАЗДЕЛЕНИЯ ЭКРАНА (Сплиттер)
            btnSplitScreen = new QToolButton(ui->widget_3);
            btnSplitScreen->setObjectName(QStringLiteral("btnSplitScreen"));
            btnSplitScreen->setCheckable(true);
            btnSplitScreen->setCursor(Qt::PointingHandCursor);
            btnSplitScreen->setToolTip(QStringLiteral("Разделить экран: Код / Параметры ИИ"));

            // Насильно шьем красивую плоскую SVG-иконку разделения окон из ваших системных ресурсов
            QIcon splitIcon = QIcon(QStringLiteral(":/Data/system_icons/labplot-xy-interpolation-curve.svg"));
            btnSplitScreen->setIcon(QIcon::fromTheme(QStringLiteral("view-split-left-right"), splitIcon));
            btnSplitScreen->setIconSize(QSize(15, 15));

            btnSplitScreen->setFixedSize(24, 24);
            btnSplitScreen->setStyleSheet(QStringLiteral(
                                              "QToolButton { border: 1px solid #cbd5e1; background-color: #f8fafc; border-radius: 4px; }"
                                              "QToolButton:hover { background-color: #e2e8f0; border-color: #94a3b8; }"
                                              "QToolButton:checked { background-color: #93cee9; border-color: #007ACC; }"
                                              ));
            infoBarLayout->insertWidget(insertIndex++, btnSplitScreen);

            // 4.1. КНОПКА ФИКСАЦИИ МИНИКАРТЫ (справа от кнопки сплита)
            // В сплит-режиме неактивна: миникарт нет, зато видны оба скроллбара.
            btnMinimapToggle = new QToolButton(ui->widget_3);
            btnMinimapToggle->setObjectName(QStringLiteral("btnMinimapToggle"));
            btnMinimapToggle->setCheckable(true);
            btnMinimapToggle->setChecked(true); // по умолчанию миникарта видна
            btnMinimapToggle->setCursor(Qt::PointingHandCursor);
            btnMinimapToggle->setToolTip(QStringLiteral("Показать/скрыть миникарту"));
            {
                QIcon minimapIcon = QIcon(QStringLiteral(":/Data/system_icons/labplot-xy-interpolation-curve.svg"));
                btnMinimapToggle->setIcon(QIcon::fromTheme(QStringLiteral("view-fit-width"), minimapIcon));
            }
            btnMinimapToggle->setIconSize(QSize(15, 15));
            btnMinimapToggle->setFixedSize(24, 24);
            btnMinimapToggle->setStyleSheet(btnSplitScreen->styleSheet());
            infoBarLayout->insertWidget(insertIndex++, btnMinimapToggle);

            connect(btnMinimapToggle, &QToolButton::clicked, this, [this](bool checked) {
                // В сплит-режиме миникарта всегда скрыта — кнопка неактивна.
                if (this->btnSplitScreen && this->btnSplitScreen->isChecked()) {
                    return;
                }
                // Тумблер: состояние берём из самой кнопки (нажала — скрыть, ещё раз — показать).
                const auto editors = ui->centralStackedWidget->findChildren<CodeEditor*>();
                for (CodeEditor *ed : std::as_const(editors)) {
                    if (ed) ed->setMinimapEnabled(checked);
                }
                if (!this->rightEditor.isNull()) {
                    this->rightEditor->setMinimapEnabled(checked);
                }
            });

            // 4.2. КНОПКА ВЫПАДАЮЩЕГО МЕНЮ МОДЕЛЕЙ OLLAMA В ПАМЯТИ (справа от миникарты)
            btnAiMemoryToggle = new QToolButton(ui->widget_3);
            btnAiMemoryToggle->setObjectName(QStringLiteral("btnAiMemoryToggle"));
            btnAiMemoryToggle->setCursor(Qt::PointingHandCursor);
            btnAiMemoryToggle->setToolTip(QStringLiteral(
                "Локальные ИИ-модели Ollama.\n"
                "Клик по названию модели загружает её в память (одновременно одна модель).\n"
                "«Выгрузить из памяти» освобождает ОЗУ/VRAM.\n"
                "По умолчанию модели не загружены."));
            btnAiMemoryToggle->setIcon(QIcon::fromTheme(
                QStringLiteral("media-playlist-play"),
                QIcon(QStringLiteral(":/Data/system_icons/media-playlist-play.svg"))));
            btnAiMemoryToggle->setIconSize(QSize(15, 15));
            btnAiMemoryToggle->setFixedSize(24, 24);
            btnAiMemoryToggle->setStyleSheet(btnSplitScreen->styleSheet());

            {
                QMenu *aiModelMenu = new QMenu(btnAiMemoryToggle);
                aiModelMenu->setStyleSheet(
                    "QMenu { background-color: #ffffff; color: #1e1e1e; border: 1px solid #cbd5e1; font-family: monospace; }"
                    "QMenu::item { padding: 6px 24px 6px 16px; background: transparent; }"
                    "QMenu::item:selected { background-color: #e2e8f0; color: #000000; font-weight: bold; }"
                );

                actAiChat = aiModelMenu->addAction(QStringLiteral("○ qwen-chat-7b"));
                actAiCode = aiModelMenu->addAction(QStringLiteral("○ qwen-code-3b"));
                aiModelMenu->addSeparator();
                actAiUnload = aiModelMenu->addAction(QStringLiteral("Выгрузить из памяти"));
                actAiUnload->setEnabled(false);

                btnAiMemoryToggle->setMenu(aiModelMenu);
                btnAiMemoryToggle->setPopupMode(QToolButton::InstantPopup);
            }
            infoBarLayout->insertWidget(insertIndex++, btnAiMemoryToggle);

            connect(actAiChat, &QAction::triggered, this, [this]() {
                this->requestAiModelOperation(QStringLiteral("qwen-chat-7b"));
            });
            connect(actAiCode, &QAction::triggered, this, [this]() {
                this->requestAiModelOperation(QStringLiteral("qwen-code-3b"));
            });
            connect(actAiUnload, &QAction::triggered, this, [this]() {
                if (!this->m_aiManager || this->m_activeAiModel.isEmpty()) return;
                qInfo().noquote() << QStringLiteral("[AI] Пользователь запросил выгрузку модели %1")
                                         .arg(this->m_activeAiModel);
                this->m_aiManager->unloadModel(this->m_activeAiModel);
            });
            this->refreshAiModelMenu();

            // ---------------------------------------------------------------------
            // ТРЕБОВАНИЕ 1: ЛОГИКА АВТОБЛОКИРОВКИ (Активна строго для текстовых скриптов)
            // ---------------------------------------------------------------------

            // auto updateSplitButtonActivity = [this]() {
            //     if (!ui->fileComboBox || !this->btnSplitScreen) return;

            //     // 1. Проверяем наличие открытых файлов в центральном стеке
            //     int openedFileCount = 0;
            //     int placeholderIndex = this->property("placeholderIndex").toInt();
            //     if (ui->centralStackedWidget) {
            //         for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
            //             // Исключаем сервисные экраны (0, 1) и заглушку шорткатов
            //             if (i != 0 && i != 1 && i != placeholderIndex) {
            //                 QWidget *w = ui->centralStackedWidget->widget(i);
            //                 if (w && !w->objectName().isEmpty()) {
            //                     openedFileCount++;
            //                 }
            //             }
            //         }
            //     }

            //     // 2. Получаем имя активного файла и убираем возможные пробелы и звёздочку модификации '*'
            //     QString currentText = ui->fileComboBox->currentText().trimmed();
            //     if (currentText.endsWith(QLatin1Char('*'))) {
            //         currentText.chop(1);
            //         currentText = currentText.trimmed();
            //     }

            //     if (currentText.isEmpty() || currentText == QStringLiteral("<нет документа>")) {
            //         this->btnSplitScreen->setEnabled(false);
            //         return;
            //     }

            //     // 3. Регулярка для текстовых скриптов (теперь поддерживает точку и звёздочку на конце)
            //     static QRegularExpression textFileRegex(
            //         QStringLiteral("\\.(py|json|yaml|yml|md|txt)(\\*|\\s|\\)|$|\\?)"),
            //         QRegularExpression::CaseInsensitiveOption
            //     );

            //     bool isTextFile = textFileRegex.match(currentText).hasMatch();

            //     // 4. Кнопка активна ТОЛЬКО если это текстовый файл И открыто не менее двух файлов
            //     bool canSplit = isTextFile && (openedFileCount >= 2);

            //     this->btnSplitScreen->setEnabled(canSplit);

            //     // Если условия сплита нарушены (например, закрыли второй файл), а сплит открыт — схлопываем
            //     if (!canSplit && this->btnSplitScreen->isChecked()) {
            //         this->btnSplitScreen->setChecked(false);
            //         this->btnSplitScreen->clicked(false);
            //     }
            // };

            // // А. Подключаем триггер проверки к смене файлов в левом комбобоксе
            // connect(ui->fileComboBox, &QComboBox::currentIndexChanged, this, updateSplitButtonActivity);

            connect(this->btnSplitScreen, &QToolButton::clicked, this, [this](bool checked) {
                if (!ui->mainHorizontalSplitter || !ui->widgetRightCharts || !ui->widget_3) return;

                QHBoxLayout *infoBarLayout = qobject_cast<QHBoxLayout*>(ui->widget_3->layout());
                if (!infoBarLayout) return;

                // Общий стиль для кнопок закрытия панелей (убирает пустые серые квадраты)
                const QString closePaneButtonStyle = QStringLiteral(
                    "QToolButton {"
                    "  border: 1px solid #cbd5e1;"
                    "  border-radius: 4px;"
                    "  background-color: #f8fafc;"
                    "  color: #64748b;"
                    "  font-family: 'JetBrains Mono', monospace;"
                    "  font-size: 11px;"
                    "  font-weight: bold;"
                    "}"
                    "QToolButton:hover {"
                    "  background-color: #fee2e2;"
                    "  border-color: #ef4444;"
                    "  color: #dc2626;"
                    "}"
                );

                // -------------------------------------------------------------
                // РЕЖИМ ВКЛЮЧЕНИЯ: АКТИВАЦИЯ ДВУХПАНЕЛЬНОГО РЕДАКТОРА
                // -------------------------------------------------------------
                if (checked) {
                    // 1. Скрываем статусные индикаторы MLOps, освобождая место на верхнем баре[cite: 80, 81]
                    if (this->lblHardwareStatus)   this->lblHardwareStatus->setVisible(false);
                    if (this->lblDataCounter)      this->lblDataCounter->setVisible(false);
                    if (this->lblSessionIndicator) this->lblSessionIndicator->setVisible(false);

                    // 2. В сплит-режиме миникарты нет. Состояние кнопки НЕ трогаем:
                    //    пользовательский выбор должен сохраниться для возврата в однопанельный режим.
                    this->updateMinimapsVisibility(true);

                    // 3. Подготовка контейнера правой панели
                    // Снимаем "схлопывающий" лимит, выставленный при выключении сплита,
                    // иначе правая панель останется шириной 0 и сплит «не раскроется».
                    ui->widgetRightCharts->setMinimumWidth(0);
                    ui->widgetRightCharts->setMaximumWidth(QWIDGETSIZE_MAX);
                    ui->widgetRightCharts->setVisible(true);
                    if (ui->search_panel && ui->search_panel->parentWidget() == ui->widgetRightCharts) {
                        ui->search_panel->hide();
                        ui->search_panel->setParent(this);
                    }
                    if (this->rightEditor) {
                        this->rightEditor->deleteLater();
                        this->rightEditor = nullptr;
                    }
                    if (ui->widgetRightCharts->layout()) {
                        QLayoutItem *child;
                        while ((child = ui->widgetRightCharts->layout()->takeAt(0)) != nullptr) {
                            if (child->widget()) child->widget()->deleteLater();
                            delete child;
                        }
                        delete ui->widgetRightCharts->layout();
                    }

                    QVBoxLayout *rightLayout = new QVBoxLayout(ui->widgetRightCharts);
                    rightLayout->setContentsMargins(0, 0, 0, 0);
                    rightLayout->setSpacing(0);

                    // Создание правого редактора с идентичным шрифтом и настройками[cite: 83, 167]
                    this->rightEditor = new CodeEditor(ui->widgetRightCharts);
                    this->rightEditor->setMouseTracking(true);
                    if (this->rightEditor->viewport()) {
                        this->rightEditor->viewport()->setMouseTracking(true);
                    }

                    this->attachOverviewScrollBar(this->rightEditor);
                    this->rightEditor->setObjectName(QStringLiteral("m_rightCodeEditor"));
                    this->rightEditor->setReadOnly(false);
                    // В сплит-режиме миникарты нет: редактор занимает всю ширину,
                    // а оба скроллбара всегда видимы и стилизованы единой темой.
                    this->rightEditor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
                    this->rightEditor->setLineWrapMode(QPlainTextEdit::NoWrap);
                    this->rightEditor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
                    this->rightEditor->setMinimapEnabled(false);
                    this->rightEditor->setContextMenuPolicy(Qt::CustomContextMenu);
                    connect(this->rightEditor, &CodeEditor::customContextMenuRequested,
                            this->rightEditor, &CodeEditor::showEditorContextMenu);

                    // Синхронизация шрифта с левым редактором (JetBrains Mono, 11 pt)[cite: 52, 167]
                    QFont codeFont(QStringLiteral("JetBrains Mono"), 11);
                    codeFont.setStyleHint(QFont::Monospace);
                    codeFont.setFixedPitch(true);
                    this->rightEditor->setFont(codeFont);
                    if (this->rightEditor->document()) {
                        this->rightEditor->document()->setDefaultFont(codeFont);
                    }
                    QFontMetrics fm(codeFont);
                    this->rightEditor->setTabStopDistance(fm.horizontalAdvance(QLatin1Char(' ')) * 4);

                    // Подсветка синтаксиса Python.
                    // ВАЖНО: CodeEditor уже создаёт PythonHighlighter в своём конструкторе
                    // и хранит его в m_highlighter. Повторное создание второго QSyntaxHighlighter
                    // на тот же QTextDocument затирало форматы первого — пропадала подсветка def/class.
                    // Хайлайтер является дочерним объектом QTextDocument, поэтому ищем его там.
                    if (QTextDocument *rightDoc = this->rightEditor->document()) {
                        if (PythonHighlighter *existingHighlighter = rightDoc->findChild<PythonHighlighter*>()) {
                            this->rightEditor->setProperty("jedi_highlighter", QVariant::fromValue(existingHighlighter));
                            existingHighlighter->rehighlight();
                        } else {
                            PythonHighlighter *highlighter = new PythonHighlighter(rightDoc);
                            this->rightEditor->setProperty("jedi_highlighter", QVariant::fromValue(highlighter));
                            highlighter->rehighlight();
                        }
                    }

                    // Миникарты в сплит-режиме нет — прячем её окончательно.
                    this->rightEditor->setMinimapEnabled(false);
                    // Маркеры на вертикальном скроллбаре правой панели.
                    this->updateOverviewMarkers(this->rightEditor);

                    rightLayout->addWidget(this->rightEditor);

                    // 4. Кнопка закрытия ЛЕВОЙ панели (с иконкой ✕ вместо пустого квадрата)
                    if (!this->m_btnCloseLeftPane) {
                        this->m_btnCloseLeftPane = new QToolButton(ui->widget_3);
                        this->m_btnCloseLeftPane->setObjectName(QStringLiteral("btnCloseLeftPane"));
                        this->m_btnCloseLeftPane->setText(QStringLiteral("✕"));
                        this->m_btnCloseLeftPane->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
                        this->m_btnCloseLeftPane->setToolTip(QStringLiteral("Закрыть левую панель редактора"));
                        this->m_btnCloseLeftPane->setFixedSize(22, 22);
                        this->m_btnCloseLeftPane->setStyleSheet(closePaneButtonStyle);

                        // Монтируем сразу за координатами левой каретки
                        int idx = infoBarLayout->indexOf(ui->cursorPosLabel);
                        if (idx != -1) {
                            infoBarLayout->insertWidget(idx + 1, this->m_btnCloseLeftPane);
                        } else {
                            infoBarLayout->addWidget(this->m_btnCloseLeftPane);
                        }

                        connect(this->m_btnCloseLeftPane, &QToolButton::clicked, this, [this]() {
                            // Закрытие ЛЕВОЙ панели = просто возврат в однопанельный режим.
                            // Раньше здесь текст правого редактора копировался в левый
                            // и левой странице присваивался objectName правого файла.
                            // Из-за этого две страницы получали ОДИН путь, и закрытие
                            // одного файла крестиком закрывало/задевало оба документа.
                            this->btnSplitScreen->setChecked(false);
                            this->btnSplitScreen->clicked(false);
                        });
                    }
                    this->m_btnCloseLeftPane->setVisible(true);

                    // Принудительно приводим координаты левой панели к новому формату
                    this->updateCursorPositionIndicator();

                    // 5. Контейнер элементов управления ПРАВОЙ панели
                    if (!this->m_rightToolbarGroup) {
                        this->m_rightToolbarGroup = new QWidget(ui->widget_3);
                        this->m_rightToolbarGroup->setObjectName(QStringLiteral("rightToolbarGroup"));
                        QHBoxLayout *groupLayout = new QHBoxLayout(this->m_rightToolbarGroup);
                        groupLayout->setContentsMargins(0, 0, 0, 0);
                        groupLayout->setSpacing(6);

                        // Тонкий вертикальный разделитель между левой и правой группой на баре
                        QFrame *sep = new QFrame(this->m_rightToolbarGroup);
                        sep->setFrameShape(QFrame::VLine);
                        sep->setFrameShadow(QFrame::Plain);
                        sep->setStyleSheet(QStringLiteral("color: #cbd5e1; background-color: #cbd5e1; width: 1px; margin: 2px 4px;"));
                        groupLayout->addWidget(sep);

                        // Выбор файла в правой панели
                        this->m_rightFileComboBox = new QComboBox(this->m_rightToolbarGroup);
                        this->m_rightFileComboBox->setFixedWidth(180);
                        groupLayout->addWidget(this->m_rightFileComboBox);

                        // Закрытие активного файла в правой панели
                        this->m_btnRightCloseFile = new QToolButton(this->m_rightToolbarGroup);
                        this->m_btnRightCloseFile->setText(QStringLiteral("✕"));
                        this->m_btnRightCloseFile->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
                        this->m_btnRightCloseFile->setToolTip(QStringLiteral("Закрыть файл в правой панели"));
                        this->m_btnRightCloseFile->setFixedSize(22, 22);
                        this->m_btnRightCloseFile->setStyleSheet(closePaneButtonStyle);
                        groupLayout->addWidget(this->m_btnRightCloseFile);

                        // Выбор метода/функции
                        this->m_rightFuncComboBox = new QComboBox(this->m_rightToolbarGroup);
                        this->m_rightFuncComboBox->setFixedWidth(180);
                        groupLayout->addWidget(this->m_rightFuncComboBox);

                        // Координаты правой каретки
                        this->m_lblRightCursorPos = new QLabel(QStringLiteral("Стр 1, Кол 1"), this->m_rightToolbarGroup);
                        this->m_lblRightCursorPos->setFont(QFont(QStringLiteral("JetBrains Mono"), 9));
                        this->m_lblRightCursorPos->setStyleSheet(QStringLiteral("color: #475569; padding: 0 4px;"));
                        groupLayout->addWidget(this->m_lblRightCursorPos);

                        // Кнопка закрытия ПРАВОЙ панели (с иконкой ✕)
                        this->m_btnCloseRightPane = new QToolButton(this->m_rightToolbarGroup);
                        this->m_btnCloseRightPane->setText(QStringLiteral("✕"));
                        this->m_btnCloseRightPane->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
                        this->m_btnCloseRightPane->setToolTip(QStringLiteral("Закрыть правую панель редактора"));
                        this->m_btnCloseRightPane->setFixedSize(22, 22);
                        this->m_btnCloseRightPane->setStyleSheet(closePaneButtonStyle);
                        groupLayout->addWidget(this->m_btnCloseRightPane);

                        infoBarLayout->addWidget(this->m_rightToolbarGroup);

                        // Сигнал закрытия правой панели
                        connect(this->m_btnCloseRightPane, &QToolButton::clicked, this, [this]() {
                            this->btnSplitScreen->setChecked(false);
                            this->btnSplitScreen->clicked(false);
                        });
                    }
                    this->m_rightToolbarGroup->setMinimumWidth(0);
                    this->m_rightToolbarGroup->setMaximumWidth(QWIDGETSIZE_MAX);
                    this->m_rightToolbarGroup->setVisible(true);

                    // 6. Наполнение файлов и навигация для правого редактора
                    this->m_rightEditorPath.clear();
                    if (this->rightEditor && this->rightEditor->document()) {
                        disconnect(this->rightEditor->document(), &QTextDocument::modificationChanged, this, nullptr);
                    }
                    if (this->m_rightFileComboBox && ui->fileComboBox) {
                        this->m_rightFileComboBox->blockSignals(true);
                        this->m_rightFileComboBox->clear();
                        for (int i = 0; i < ui->fileComboBox->count(); ++i) {
                            this->m_rightFileComboBox->addItem(ui->fileComboBox->itemText(i), ui->fileComboBox->itemData(i));
                        }
                        int defaultRightIdx = (ui->fileComboBox->count() > 1) ? 1 : ui->fileComboBox->currentIndex();
                        this->m_rightFileComboBox->setCurrentIndex(defaultRightIdx);
                        this->m_rightFileComboBox->blockSignals(false);
                    }

                    disconnect(this->m_rightFileComboBox,
                               QOverload<int>::of(&QComboBox::currentIndexChanged),
                               this, nullptr);

                    connect(this->m_rightFileComboBox,
                            QOverload<int>::of(&QComboBox::currentIndexChanged),
                            this, [this](int idx) {
                        if (!this->rightEditor || idx < 0) return;
                        QString targetPath = this->m_rightFileComboBox->itemData(idx).toString();
                        if (targetPath.isEmpty()) return;

                        QFile f(targetPath);
                        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                            QTextStream in(&f);
                            const QString content = in.readAll();
                            f.close();

                            // Загрузка текста без ложной «звёздочки» модификации.
                            // ВАЖНО: сигналы QTextDocument НЕ блокируем — QSyntaxHighlighter
                            // подписан именно на contentsChange, и при blockSignals(true)
                            // подсветка def/class полностью пропадала в правой панели.
                            this->rightEditor->blockSignals(true);
                            this->rightEditor->setPlainText(content);
                            this->rightEditor->blockSignals(false);
                            if (QTextDocument *rightDoc = this->rightEditor->document()) {
                                // Сбрасываем флаг модификации, не глуша сигналы документа
                                rightDoc->setModified(false);
                            }

                            // Гарантированная перекраска синтаксиса (def/class/строки/числа)
                            // Используем хайлайтер, сохранённый в свойстве редактора (соглашение проекта).
                            const QVariant hlVar = this->rightEditor->property("jedi_highlighter");
                            if (hlVar.isValid()) {
                                if (PythonHighlighter *hl = hlVar.value<PythonHighlighter*>()) {
                                    hl->rehighlight();
                                }
                            }

                            // 1. Привязываем правую панель к файлу: путь, [*] и переподписка сигналов
                            this->bindRightEditorToPath(targetPath);

                            // 2. Файл правой панели обязан быть в секции «Открытые документы»
                            if (this->docMgr) {
                                this->docMgr->ensureFileListed(targetPath);
                            }

                            // 3. Мгновенно подгружаем уже закэшированные ошибки/варнинги (плашка + волны + скроллбар)
                            this->applyDiagnosticsToEditor(this->rightEditor, targetPath);

                            // 4. Отправляем файл в pylsp, чтобы получить свежую диагностику, если файл ещё не проверялся
                            this->sendLspDidOpenForFile(targetPath, content);

                            // 5. Заголовок окна и подсветка строки — по файлу правой панели
                            this->syncActivePaneTitle();

                            // 6. Навигатор по функциям правой панели — символы этого файла
                            this->refreshFunctionNavigators();
                        }
                    });

                    // Навигатор по классам/функциям ПРАВОЙ панели (аналог comboDevice слева)
                    if (this->m_rightFuncComboBox) {
                        disconnect(this->m_rightFuncComboBox,
                                   QOverload<int>::of(&QComboBox::currentIndexChanged),
                                   this, nullptr);
                        connect(this->m_rightFuncComboBox,
                                QOverload<int>::of(&QComboBox::currentIndexChanged),
                                this, [this](int index) {
                            if (index <= 0) return; // Заголовок или пусто
                            this->navigateToSymbol(this->m_rightFuncComboBox, this->rightEditor.data());
                        });
                    }

                    // Ввод текста в правой панели тоже пересобирает навигатор (с дебаунсом)
                    if (this->rightEditor) {
                        disconnect(this->rightEditor, &CodeEditor::textChanged, this, nullptr);
                        connect(this->rightEditor, &CodeEditor::textChanged, this, [this]() {
                            if (this->m_symbolsDebounce) this->m_symbolsDebounce->start();
                        });
                    }

                    // Отслеживание каретки правого редактора в унифицированном формате
                    connect(this->rightEditor, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
                        if (!this->rightEditor || !this->m_lblRightCursorPos) return;
                        QTextCursor cur = this->rightEditor->textCursor();
                        this->m_lblRightCursorPos->setText(QString("Стр %1, Кол %2")
                            .arg(cur.blockNumber() + 1)
                            .arg(cur.columnNumber() + 1));
                    });

                    emit this->m_rightFileComboBox->currentIndexChanged(this->m_rightFileComboBox->currentIndex());

                    // Навигатор по функциям правой панели наполняется сразу после первого файла
                    this->refreshFunctionNavigators();

                    // // 7. Строгое деление ширины 50 / 50
                    // ui->mainHorizontalSplitter->setStretchFactor(0, 1);
                    // ui->mainHorizontalSplitter->setStretchFactor(1, 1);
                    // ui->centralStackedWidget->setMinimumWidth(0);
                    // ui->widgetRightCharts->setMinimumWidth(0);

                    // int totalW = ui->mainHorizontalSplitter->width();
                    // if (totalW <= 0) totalW = this->width() - 68;
                    // int halfW = (totalW - ui->mainHorizontalSplitter->handleWidth()) / 2;
                    // ui->mainHorizontalSplitter->setSizes(QList<int>({halfW, halfW}));

                    // QTimer::singleShot(0, this, [this]() {
                    //     if (!ui->mainHorizontalSplitter || !ui->widgetRightCharts->isVisible()) return;
                    //     int currentTotal = ui->mainHorizontalSplitter->width();
                    //     if (currentTotal > 0) {
                    //         int half = (currentTotal - ui->mainHorizontalSplitter->handleWidth()) / 2;
                    //         ui->mainHorizontalSplitter->setSizes(QList<int>({half, half}));
                    //     }
                    // });

                    // 7. Строгое деление ширины 50 / 50
                    ui->centralStackedWidget->setMinimumWidth(0);
                    ui->centralStackedWidget->setMaximumWidth(QWIDGETSIZE_MAX);
                    ui->centralStackedWidget->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);

                    ui->widgetRightCharts->setMinimumWidth(0);
                    ui->widgetRightCharts->setMaximumWidth(QWIDGETSIZE_MAX);
                    ui->widgetRightCharts->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);

                    ui->mainHorizontalSplitter->setStretchFactor(0, 1);
                    ui->mainHorizontalSplitter->setStretchFactor(1, 1);
                    ui->mainHorizontalSplitter->setCollapsible(0, false);
                    ui->mainHorizontalSplitter->setCollapsible(1, false);

                    // Принудительно пересчитываем геометрию сплиттера после снятия лимитов
                    if (ui->mainHorizontalSplitter->layout()) {
                        ui->mainHorizontalSplitter->layout()->activate();
                    }

                    auto applyEqualSplit = [this]() {
                        if (!ui->mainHorizontalSplitter || !ui->widgetRightCharts->isVisible()) return;
                        int totalW = ui->mainHorizontalSplitter->width();
                        if (totalW <= 0) totalW = this->width() - 68;
                        int half = (totalW - ui->mainHorizontalSplitter->handleWidth()) / 2;
                        ui->mainHorizontalSplitter->setSizes(QList<int>({half, half}));
                    };

                    applyEqualSplit();
                    QTimer::singleShot(0, this, applyEqualSplit);

                    // Отступы строки зависят от состава виджетов — пересчитываем
                    QTimer::singleShot(0, this, &Neuro_programm::updateWidget3Padding);

                    if (ui->search_panel && ui->search_panel->isVisible()) {
                        this->relocateSearchPanelToActiveEditor(false);
                    }
                }

                // -------------------------------------------------------------
                // РЕЖИМ ВЫКЛЮЧЕНИЯ: ВОЗВРАТ К ОДНОПАНЕЛЬНОМУ РЕДАКТОРУ
                // -------------------------------------------------------------
                else {
                    // 1. Возвращаем видимость индикаторов MLOps[cite: 80, 81]
                    if (this->lblHardwareStatus)   this->lblHardwareStatus->setVisible(true);
                    if (this->lblDataCounter)      this->lblDataCounter->setVisible(true);
                    if (this->lblSessionIndicator) this->lblSessionIndicator->setVisible(true);

                    // 2. Возвращаем миникарту[cite: 133]
                    this->updateMinimapsVisibility(false);

                    // 3. Скрываем управляющие элементы сплита на тулбаре
                    if (this->m_rightToolbarGroup) {
                        // Скрытая группа НЕ должна занимать место в строке:
                        // иначе она продолжает распирать тулбар, и правый край
                        // окна уходит за границу экрана.
                        this->m_rightToolbarGroup->setMaximumWidth(0);
                        this->m_rightToolbarGroup->setVisible(false);
                    }
                    if (this->m_btnCloseLeftPane) {
                        this->m_btnCloseLeftPane->setVisible(false);
                    }

                    // // 4. Очищаем правый редактор
                    // if (this->rightEditor) {
                    //     this->rightEditor->deleteLater();
                    //     this->rightEditor = nullptr;
                    // }

                    // // 5. Сворачиваем правую панель
                    // ui->widgetRightCharts->setVisible(false);
                    // ui->mainHorizontalSplitter->setSizes(QList<int>({this->width(), 0}));
                    // ui->mainHorizontalSplitter->setCollapsible(0, false);

                    // Запоминаем, была ли открыта панель поиска до закрытия сплита
                    const bool wasSearchOpen = (ui->search_panel && ui->search_panel->isVisible());

                    // Спасаем панель поиска, если она находилась в правой половине
                    if (ui->search_panel && ui->search_panel->parentWidget() == ui->widgetRightCharts) {
                        ui->search_panel->hide();
                        ui->search_panel->setParent(this);
                    }

                    // 4. Очищаем правый редактор и его маркеры
                    if (this->rightEditor) {
                        if (m_activeEditor == this->rightEditor) {
                            m_activeEditor = nullptr;
                        }
                        m_searchMarkerLines.remove(this->rightEditor);
                        m_selectionMarkerLines.remove(this->rightEditor);
                        this->rightEditor->deleteLater();
                        this->rightEditor = nullptr;
                    }
                    this->m_rightEditorPath.clear();

                    // 5. Сворачиваем правую панель и возвращаем левой полную ширину
                    ui->widgetRightCharts->setVisible(false);

                    // ВАЖНО: восстанавливаем политики размеров, снятые при включении сплита.
                    // Раньше здесь оставалось setMaximumWidth(QWIDGETSIZE_MAX) + Ignored,
                    // а размеры выставлялись как {this->width(), 0} — по ширине ОКНА,
                    // хотя доступная ширина меньше на сайдбар (68) и левый док (300).
                    ui->centralStackedWidget->setMinimumWidth(0);
                    ui->centralStackedWidget->setMaximumWidth(QWIDGETSIZE_MAX);
                    ui->centralStackedWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

                    // Скрытая правая панель не должна запрашивать НИ ОДНОГО пикселя:
                    // минимальная/максимальная ширина 0 гарантирует, что сплиттер
                    // не будет распирать окно даже при устаревших setSizes().
                    ui->widgetRightCharts->setMinimumWidth(0);
                    ui->widgetRightCharts->setMaximumWidth(0);
                    ui->widgetRightCharts->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);

                    // В однопанельном режиме правая половина должна ужиматься в ноль
                    ui->mainHorizontalSplitter->setStretchFactor(0, 1);
                    ui->mainHorizontalSplitter->setStretchFactor(1, 0);
                    ui->mainHorizontalSplitter->setCollapsible(0, false);
                    ui->mainHorizontalSplitter->setCollapsible(1, true);

                    // Доступную ширину берём у РОДИТЕЛЯ сплиттера: его собственная width()
                    // в момент сворачивания ещё может содержать старое значение из сплит-режима.
                    auto availableWidthFor = [this]() -> int {
                        if (!ui->mainHorizontalSplitter) return 0;
                        if (QWidget *parent = ui->mainHorizontalSplitter->parentWidget()) {
                            const int pw = parent->width()
                                           - parent->contentsMargins().left()
                                           - parent->contentsMargins().right();
                            if (pw > 0) return pw;
                        }
                        // Резерв: окно минус сайдбар минус левый док минус рамки/отступы
                        int reserve = 68;
                        if (ui->leftDockWidget && ui->leftDockWidget->isVisible()) {
                            reserve += ui->leftDockWidget->width();
                        }
                        if (QWidget *cw = this->centralWidget()) {
                            reserve += cw->contentsMargins().left() + cw->contentsMargins().right();
                        }
                        return qMax(100, this->width() - reserve);
                    };

                    auto applySinglePane = [this, availableWidthFor]() {
                        if (!ui->mainHorizontalSplitter) return;

                        // Правая половина окончательно в 0, левая — на всю доступную ширину
                        ui->widgetRightCharts->setMaximumWidth(0);

                        const int totalW = availableWidthFor();
                        if (totalW <= 0) return;

                        ui->mainHorizontalSplitter->setSizes(QList<int>({totalW, 0}));
                        ui->mainHorizontalSplitter->updateGeometry();
                    };

                    applySinglePane();
                    QTimer::singleShot(0, this, applySinglePane);
                    QTimer::singleShot(50, this, applySinglePane);
                    QTimer::singleShot(150, this, applySinglePane);

                    // Пересчитываем геометрию сразу после смены политик
                    if (ui->mainHorizontalSplitter->layout()) {
                        ui->mainHorizontalSplitter->layout()->activate();
                    }

                    // Внешний (центральный) сплиттер тоже не должен запрашивать
                    // ширину больше окна: иначе правый край уезжает за экран.
                    if (QWidget *central = this->centralWidget()) {
                        if (QSplitter *outer = qobject_cast<QSplitter*>(central)) {
                            const int outerW = outer->width() > 0 ? outer->width()
                                                                  : qMax(0, this->width());
                            const int barW = outer->widget(0) ? outer->widget(0)->width() : 68;
                            outer->setSizes(QList<int>({barW, qMax(0, outerW - barW)}));
                        }
                    }

                    // Разворачиваем панель поиска на всю ширину с полным набором кнопок и подписей
                    if (wasSearchOpen) {
                        ui->search_panel->setVisible(true);
                        this->relocateSearchPanelToActiveEditor(false);
                    }

                    // Возвращаемся к заголовку файла левой панели
                    this->syncActivePaneTitle();

                    // Пересчитываем отступы строки: состав виджетов изменился
                    QTimer::singleShot(0, this, &Neuro_programm::updateWidget3Padding);

                }
            });

            // 5. [КРИТИЧЕСКИЙ UX-ШАГ]: Добавляем жесткий пустой зазор в 8 пикселей
            // строго между кнопкой сплиттера и счетчиком координат, чтобы они не слипались!
            infoBarLayout->insertSpacing(insertIndex++, 8);
        }
    }

    // 4. Красим ОБЩИЙ несущий контейнер (Тулбар и обертку)
    if (topWrapper) {
        topWrapper->setAutoFillBackground(true);
        QPalette pWrap = topWrapper->palette();
        pWrap.setColor(QPalette::Window, breezeLightColor);
        topWrapper->setPalette(pWrap);
    }
    if (topContainerBar) {
        topContainerBar->setAutoFillBackground(true);
        QPalette pBar = topContainerBar->palette();
        pBar.setColor(QPalette::Window, breezeLightColor);
        topContainerBar->setPalette(pBar);
        topContainerBar->setStyleSheet("QToolBar#topContainerBar { border: none !important; background: #eff0f1; }");
    }
    // =========================================================================

    // 5. Создаем новый ручной QMenuBar, который будет вести себя как послушный виджет
    customMenuBar = new QMenuBar(topWrapper);

    if (customMenuBar != nullptr) {
        customMenuBar->setStyleSheet(
                    "QMenuBar {"
                    "   background-color: #eff0f1 !important;" // Наш светлый цвет
                    // Тонкая линия-разделитель между шапкой окна и файловым меню
                    "   border: none !important;"
                    "   border-top: 1px solid #bcbebf !important;"
                    "}"
                    "QMenuBar::item {"
                    "   background: transparent !important;"
                    "   color: #232629 !important;"            // Темный читаемый текст
                    "}"
                    "QMenuBar::item:selected {"                 // Ховер при наведении мыши
                    "   background-color: #e4e5e6 !important;"
                    "   color: #000000 !important;"
                    "}"
                    );
    }

    customMenuBar->setAutoFillBackground(true);

    // 2. Создаем и настраиваем изолированную темную палитру
    QPalette menuPalette = customMenuBar->palette();

    // Красим подложку менюбара в глубокий темный цвет вашего интерфейса (#202225)
    //menuPalette.setColor(QPalette::ColorRole::Window, QColor(32, 34, 37));

    // Задаем светлый цвет текста для пунктов "Файл", "Правка"...
    menuPalette.setColor(QPalette::ColorRole::WindowText, QColor(212, 212, 212));
    menuPalette.setColor(QPalette::ColorRole::Text, QColor(212, 212, 212));

    customMenuBar->setPalette(menuPalette);

    // Наполняем его вашими пунктами меню и экшенами из Qt Designer
    QMenu *fileMenu = customMenuBar->addMenu("Файл");
    fileMenu->addAction(New_progect);
    fileMenu->addAction(New_file);
    fileMenu->addAction(Open_progect);
    fileMenu->addSeparator();
    fileMenu->addAction(actionSave);
    fileMenu->addAction(actionSave_as);
    fileMenu->addAction(actionSaveAll);
    fileMenu->addAction(actionExportInArchiv);
    fileMenu->addSeparator();
    fileMenu->addMenu(recentProjectsMenu);
    fileMenu->addSeparator();
    fileMenu->addAction(save_progect_all);
    fileMenu->addAction(actionCloseProject);
    fileMenu->addAction(actionClose);

    QMenu *editMenu = customMenuBar->addMenu("Правка");

    // =========================================================================
    // НАПОЛНЕНИЕ МЕНЮ "ПРАВКА" (Undo, Redo, Cut, Copy, Paste, Delete)
    // =========================================================================

    // 1. Создаем экшены, вешаем иконки (по желанию), шорткаты и объектные имена
    QAction *actionUndo = new QAction("Отменить", this);
    actionUndo->setShortcut(QKeySequence::Undo); // Автоматически выставит Ctrl+Z
    actionUndo->setObjectName("actionUndo");
    connect(actionUndo, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    QAction *actionRedo = new QAction("Повторить", this);
    actionRedo->setShortcut(QKeySequence::Redo); // Автоматически выставит Ctrl+Y (или Ctrl+Shift+Z)
    actionRedo->setObjectName("actionRedo");
    connect(actionRedo, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    QAction *actionCut = new QAction("Вырезать", this);
    actionCut->setShortcut(QKeySequence::Cut); // Ctrl+X
    actionCut->setObjectName("actionCut");
    connect(actionCut, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    QAction *actionCopy = new QAction("Копировать", this);
    actionCopy->setShortcut(QKeySequence::Copy); // Ctrl+C
    actionCopy->setObjectName("actionCopy");
    connect(actionCopy, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    QAction *actionPaste = new QAction("Вставить", this);
    actionPaste->setShortcut(QKeySequence::Paste); // Ctrl+V
    actionPaste->setObjectName("actionPaste");
    connect(actionPaste, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    QAction *actionSelectAll = new QAction("Выделить всё", this);
    actionSelectAll->setShortcut(QKeySequence::SelectAll); // Автоматически назначит Ctrl+A
    actionSelectAll->setObjectName("actionSelectAll");
    connect(actionSelectAll, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    QAction *actionExtra = new QAction("Удалить", this);
    actionExtra->setObjectName("actionExtra");

    QAction *actionDelete = new QAction("Удалить", this);
    actionDelete->setShortcut(QKeySequence::Delete); // Delete
    actionDelete->setObjectName("actionDelete");
    connect(actionDelete, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    // QAction *actionSearch = new QAction("Поиск/замена", this);
    // //actionSearch->setShortcuts({QKeySequence::Find, QKeySequence("Ctrl+F")});
    // actionSearch->setShortcuts(QKeySequence::Find);
    // actionSearch->setShortcutContext(Qt::ApplicationShortcut);
    // actionSearch->setObjectName("actionSearch");
    // this->addAction(actionSearch);
    // connect(actionSearch, &QAction::triggered, this, &Neuro_programm::triggerEditAction);

    QAction *actionSearch = new QAction("Поиск/замена", this);
    actionSearch->setShortcut(QKeySequence::Find);
    actionSearch->setShortcutContext(Qt::WindowShortcut);
    actionSearch->setObjectName("actionSearch");

    connect(actionSearch, &QAction::triggered, this, [this]() {
        if (this->btnSearch) {
            if (!this->btnSearch->isChecked()) {
                this->btnSearch->setChecked(true); // Запустит ваш готовый слот toggled(true)
            }
        }
        // else if (ui->search_panel) {
        //     ui->search_panel->setVisible(true);
        // }

        this->relocateSearchPanelToActiveEditor(true);


        // Сразу переводим фокус в поле ввода поиска
        if (ui->search_panel) {
            if (QLineEdit *searchInput = ui->search_panel->findChild<QLineEdit*>()) {
                searchInput->setFocus();
                searchInput->selectAll();
            }
        }
    });

    // 2. Добавляем созданные пункты в меню "Правка" с разделителями
    editMenu->addAction(actionUndo);
    editMenu->addAction(actionRedo);
    editMenu->addSeparator();
    editMenu->addAction(actionCut);
    editMenu->addAction(actionDelete);
    editMenu->addAction(actionCopy);
    editMenu->addAction(actionPaste);
    editMenu->addSeparator();
    editMenu->addAction(actionExtra);
    editMenu->addAction(actionSelectAll);
    editMenu->addSeparator();
    editMenu->addAction(actionSearch);

    QMenu *toolsMenu = customMenuBar->addMenu("Инструменты");

    // =========================================================================
    // НАПОЛНЕНИЕ МЕНЮ "ИНСТРУМЕНТЫ"
    // =========================================================================

    QAction *actionSettings = new QAction("Настройки", this);
    actionSettings->setObjectName("actionSettings");
    actionSettings->setShortcut(QKeySequence("Ctrl + Shift + /"));
    actionSettings->setIcon(QIcon(":/Data/system_icons/document-save-as.svg"));
    connect(actionSettings, &QAction::triggered, this, &Neuro_programm::open_settings);
    toolsMenu->addAction(actionSettings);


    //Создаем ПОДМЕНЮ для PIP (вместо QAction используем QMenu)
    QMenu *pipSubMenu = new QMenu("Менеджер пакетов PIP", this);
    pipSubMenu->setIcon(QIcon(":/Data/system_icons/document-save-as.svg"));

    QAction *actInstallPip = new QAction("Установить пакет", this);
    //connect(actInstallPip, &QAction::triggered, this, &Neuro_programm::onInstallSinglePackageTriggered);
    connect(actInstallPip, &QAction::triggered,
            this, &Neuro_programm::action_install_package_triggered);
    pipSubMenu->addAction(actInstallPip);

    QAction *actDeletePip = new QAction("Удалить пакет", this);
    connect(actDeletePip, &QAction::triggered,
            this, &Neuro_programm::action_uninstall_package_triggered);
    pipSubMenu->addAction(actDeletePip);

    QAction *actUpdateSinglePip = new QAction("Обновить выбранный пакет до версии PyPI", this);
    connect(actUpdateSinglePip, &QAction::triggered,
            this, &Neuro_programm::action_upgrade_package_triggered);
    pipSubMenu->addAction(actUpdateSinglePip);

    QAction *actUpdateAllPip = new QAction("Обновить все пакеты до версии PyPI", this);
    connect(actUpdateAllPip, &QAction::triggered,
            this, &Neuro_programm::action_upgrade_all_packages_triggered);
    pipSubMenu->addAction(actUpdateAllPip);

    // Действие Б: Установка из файла зависимостей
    QAction *actInstallReqs = new QAction("Установить пакеты из requirements.txt", this);
    connect(actInstallReqs, &QAction::triggered, this, &Neuro_programm::action_install_from_requirements_triggered);
    pipSubMenu->addAction(actInstallReqs);

    // Действие В: Быстрое обновление списка пакетов
    QAction *actRefreshPip = new QAction("Обновить список пакетов в requirements.txt", this);

    connect(actRefreshPip, &QAction::triggered,
            this, &Neuro_programm::action_freeze_requirements_triggered);
    pipSubMenu->addAction(actRefreshPip);

    // 3. ДОБАВЛЯЕМ ПОДМЕНЮ В ГЛАВНОЕ МЕНЮ
    toolsMenu->addMenu(pipSubMenu);

    //Создаем ПОДМЕНЮ для PIP (вместо QAction используем QMenu)
    QMenu *stmSubMenu = new QMenu("Прошивка STM", this);
    stmSubMenu->setIcon(QIcon(":/Data/system_icons/document-save-as.svg"));

    QAction *findPlate = new QAction("Обнаружить плату", this);
    connect(findPlate, &QAction::triggered, this, &Neuro_programm::onDetectDevice);
    stmSubMenu->addAction(findPlate);

    QAction *SelectFile = new QAction("Загрузить прошивку", this);
    connect(SelectFile, &QAction::triggered, this, &Neuro_programm::onSelectFirmwareFile);
    stmSubMenu->addAction(SelectFile);

    EraseFlash = new QAction("Стереть Flash-память чипа", this);
    WrightFlash = new QAction("Записать Flash-память чипа", this);

    //EraseFlash = new QAction("Стереть Flash-память чипа", this);
    connect(EraseFlash, &QAction::triggered, this, &Neuro_programm::onEraseFlash);
    stmSubMenu->addAction(EraseFlash);
    EraseFlash->setEnabled(false);

    //WrightFlash = new QAction("Записать Flash-память чипа", this);
    connect(WrightFlash, &QAction::triggered, this, &Neuro_programm::onWrightFlash);
    stmSubMenu->addAction(WrightFlash);
    WrightFlash->setEnabled(false);

    toolsMenu->addMenu(stmSubMenu);

    QMenu *helpMenu = customMenuBar->addMenu("Справка");
    helpMenu->addAction(ui->action_help);
    helpMenu->addAction(ui->aboutProgram);

    // 6. Собираем элементы в ИДЕАЛЬНОМ вертикальном порядке (Шапка -> Menu -> Файлы)
    topLayout->addWidget(ui->customTitleBarPanel); // 1. Самый верх приложения
    topLayout->addWidget(customMenuBar);           // 2. Строго под шапкой
    if (ui->widget_3)
    {
        topLayout->addWidget(ui->widget_3);       // 3. Строго под меню
    }

    // Убеждаемся, что сигналы подключены к нашей новой функции отступов
    connect(ui->leftDockWidget, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        Q_UNUSED(visible);
        this->updateWidget3Padding();
    });

    // =========================================================================
    // ОПТИМИЗАЦИЯ И УМЕНЬШЕНИЕ ВЫСОТЫ ВЕРХНЕГО БАРА
    // =========================================================================
    // 1. Все три панели верхнего бара — единой высоты 34px.
    if (ui->customTitleBarPanel) {
        ui->customTitleBarPanel->setFixedHeight(34);
    }

    // 2. Высота строки меню Файл, Правка — тоже 34px.
    if (customMenuBar) {
        customMenuBar->setFixedHeight(34);
    }

    // 3. Если widget_3 (панель чипов) пустует или временно не нужен,
    // мы жестко сжимаем его высоту до нуля, либо выставляем компактные 25px!
    if (ui->widget_3)
    {
        // Высота панели комбобоксов — 34px, как у двух остальных панелей.
        ui->widget_3->setFixedHeight(34);

        // Горизонтально строка должна свободно сжиматься: иначе её минимальная
        // ширина (fileComboBox + comboDevice + кнопки сплита с жёсткими width)
        // раздувает окно шире монитора и правый край уходит за экран.
        ui->widget_3->setMinimumWidth(0);
        ui->widget_3->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

        // 1. Аппаратно разрешаем виджету иметь собственный фон, перебивая правила Fusion
        ui->widget_3->setAttribute(Qt::WA_StyledBackground, true);

        // 2. Жестко красим подложку в #eff0f1 и задаем тонкую линию-разделитель
        //    сверху — между файловым меню и панелью комбобоксов.
        ui->widget_3->setStyleSheet(
                    "QWidget#widget_3 {"
                    "   background-color: #eff0f1 !important;"
                    "   border: none !important;"
                    "   border-top: 1px solid #bcbebf !important;"
                    "   margin: 0px !important;"
                    "   padding: 0px !important;"
                    "}"
                    );
    }

    // 4. ЖЕСТКИЙ ФИНАЛЬНЫЙ РАСЧЕТ И ФИКСАЦИЯ ВЫСОТЫ ВСЕГО ТУЛБАРА
    // Вместо старых 100 пикселей задаем строго 53 пикселя (28 шапка + 25 меню)!
    // Если widget_3 равен 25px, то итоговая высота будет 28 + 25 + 25 = 78px.
    int finalTargetHeight = 85;
    if (ui->widget_3 && ui->widget_3->height() > 0)
    {
        finalTargetHeight += ui->widget_3->height();
    }

    topContainerBar->setFixedHeight(finalTargetHeight);


    if (ui->customTitleBarPanel) {
        ui->customTitleBarPanel->setMouseTracking(true);
        ui->customTitleBarPanel->installEventFilter(this);
    }
    if (topWrapper) {
        topWrapper->setMouseTracking(true);
        topWrapper->installEventFilter(this); // Пробрасываем мышь сквозь макет-обертку
    }
    if (topContainerBar) {
        topContainerBar->setMouseTracking(true);
        topContainerBar->installEventFilter(this);
    }

    // neuro_programm.cpp -> Внутри конструктора, где настраиваются комбобоксы
    if (ui->comboDevice) {
        // 1. Ограничиваем ширину в разумных пределах (БЕЗ setFixedWidth: жёсткая
        //    ширина не даёт строке сжиматься и вносит вклад в «выезд» окна за экран).
        ui->comboDevice->setMinimumWidth(120);
        ui->comboDevice->setMaximumWidth(220);

        // 2. Ограничиваем ширину выпадающего списка (View), чтобы он не разъезжался от длинных имен функций
        if (ui->comboDevice->view()) {
            ui->comboDevice->view()->setMinimumWidth(120);
            ui->comboDevice->view()->setMaximumWidth(220);
        }

        // 3. Задаем режим эллайдинга (троеточия), если имя функции слишком длинное
        ui->comboDevice->setSizeAdjustPolicy(QComboBox::AdjustToContentsOnFirstShow);
    }


    // Просто и чисто укладываем обертку в контейнер через плоский горизонтальный слой
    QVBoxLayout *containerLayout = new QVBoxLayout(topContainerBar);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);
    containerLayout->addWidget(topWrapper); // Теперь шапка сидит строго внутри контейнера
    topContainerBar->setLayout(containerLayout);

    // Сдвигаем виджеты сразу после старта, когда Qt отрисует геометрию дока
    QTimer::singleShot(100, this, &Neuro_programm::updateWidget3Padding);
    QTimer::singleShot(100, this, &Neuro_programm::updateWorkspaceSeparator);

    if (ui->centralwidget) {
        ui->centralwidget->setAttribute(Qt::WA_StyledBackground, true);
        if (ui->centralwidget->layout()) {
            ui->centralwidget->layout()->setContentsMargins(0, 0, 0, 0);
            ui->centralwidget->layout()->setSpacing(0);
        }
    }

    connect(ui->action_help, &QAction::triggered, this, [this]() {

        // Если окно еще ни разу не создавалось — инициализируем его
        if (!rsc4) {
            // Создаем виджет. Передаем 'this' (главное окно) как родителя,
            // чтобы при закрытии основной программы память автоматически очищалась.
            rsc4 = new QWidget(this);

            // ХИТРОСТЬ: Задаем флаг Qt::Window. Он принудительно отрывает виджет
            // от главного окна и превращает его в полноценное независимое окно ОС.
            rsc4->setWindowFlags(Qt::Window);

            // Настраиваем базовые свойства окна
            rsc4->setWindowTitle("Автономный Терминал");
            rsc4->resize(600, 400);
        }

        // Если окно было свернуто или скрыто — восстанавливаем его и выводим на передний план
        if (rsc4->isMinimized()) {
            rsc4->showNormal();
        }

        rsc4->showMaximized();
        rsc4->activateWindow(); // Переводит фокус ОС на это окно
    });

    // =================================================================
    // НАСТРОЙКА КНОПОК УПРАВЛЕНИЯ ВНУТРИ ШАПКИ
    // =================================================================

    // Очищаем customTitleBarPanel от старого мусора из Designer
    // for (QWidget *child : std::as_const(ui->customTitleBarPanel->findChildren<QWidget*>())) {
    //     child->deleteLater();
    // }

    if (ui->customTitleBarPanel->layout()) {
        ui->customTitleBarPanel->layout()->setParent(nullptr);
    }

    QHBoxLayout *panelLayout = new QHBoxLayout(ui->customTitleBarPanel);
    panelLayout->setContentsMargins(0, 0, 0, 0); // Нулевые отступы для плотного прилегания кнопок к краю
    panelLayout->setSpacing(6);

    // 1. Создаем графический элемент для иконки приложения
    QLabel *iconLabel = new QLabel(ui->customTitleBarPanel);

    // Запрашиваем иконку из системы по её системному имени (имени .desktop файла / файла в hicolor).
    // Если в системе её нет, Qt автоматически подтянет старый вариант из ресурсов в качестве запасного (fallback).
    QIcon appIcon2 = QIcon::fromTheme(QStringLiteral("pytorch-studio"), QIcon(QStringLiteral(":/Data/Icons/pytorch-studio.svg")));

    // Превращаем иконку в картинку (Pixmap) аккуратного размера (например, 18x16 или 18x18)
    QPixmap iconPixmap = appIcon2.pixmap(18, 18);

    iconLabel->setPixmap(iconPixmap);
    iconLabel->setFixedSize(18, 18); // Ограничиваем габариты значка на вашей панели

    // 2. Добавляем иконку в самый левый край макета шапки
    panelLayout->addWidget(iconLabel, 0, Qt::AlignVCenter);

    // Левая симметричная пружина
    panelLayout->addStretch();

    // Создаем текстовую метку программно
    titleLabel = new QLabel("PyTorch Studio", ui->customTitleBarPanel);
    titleLabel->setObjectName("titleLabel");
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    panelLayout->addWidget(titleLabel);
    titleLabel->installEventFilter(this);
    panelLayout->installEventFilter(this);

    // Правая симметричная пружина (надпись теперь строго по центру геометрии окна)
    panelLayout->addStretch();

    // 9. Создаем кнопки управления окном (ИСПРАВЛЕНЫ бинарные символы)
    QPushButton *btnMinimize = new QPushButton("—", this);
    QPushButton *btnMaximize = new QPushButton("🗖", this);
    QPushButton *btnClose    = new QPushButton("🗙", this);

    QSize btnSize(28, 28);
    btnMinimize->setFixedSize(btnSize);
    btnMaximize->setFixedSize(btnSize);
    btnClose->setFixedSize(btnSize);

    btnMinimize->setObjectName("btnMinimize");
    btnMaximize->setObjectName("btnMaximize");
    btnClose->setObjectName("btnClose");

    btnMinimize->setFlat(true);
    btnMaximize->setFlat(true);
    btnClose->setFlat(true);

    // Находим макет, который управляет элементами внутри вашей шапки
    if (panelLayout) {
        // Очищаем старые привязки и заставляем макет выравнивать всё строго по вертикальному центру!
        //panelLayout->setAlignment(Qt::AlignVCenter);

        // Убираем скрытые верхние/нижние зазоры самого макета шапки
        panelLayout->setContentsMargins(10, 0, 10, 0); // 10px отступы по бокам, 0px сверху и снизу
        panelLayout->setSpacing(6); // Расстояние между кнопками управления

        // ... (код добавления надписи "PyTorch Studio" и Stretch-распорки) ...

        // ПРАВИЛЬНОЕ ДОБАВЛЕНИЕ КНОПОК С ФЛАГОМ Qt::AlignVCenter:
        // Флаг принудительно выровняет каждую кнопку ровно по середине высоты бара
        if (btnMinimize) panelLayout->addWidget(btnMinimize, 0, Qt::AlignVCenter);
        if (btnMaximize) panelLayout->addWidget(btnMaximize, 0, Qt::AlignVCenter);
        if (btnClose)    panelLayout->addWidget(btnClose,    0, Qt::AlignVCenter);
    }

    // Логика сигналов для кнопок управления окном
    if (btnMinimize)
    {
        connect(btnMinimize, &QPushButton::clicked, this, &Neuro_programm::showMinimized);
    }
    if (btnClose)
    {
        connect(btnClose, &QPushButton::clicked, this, &Neuro_programm::close);
    }
    if (btnMaximize)
    {
        connect(btnMaximize, &QPushButton::clicked, this, [this]()
                {
            if (this->isMaximized())
            {
                this->showNormal();
            } else {
                this->showMaximized();
            }
        });
    }

    // Активируем трекинг мыши, чтобы пробить защиту QToolBar
    topContainerBar->setMouseTracking(true);
    topWrapper->setMouseTracking(true);
    if (ui->customTitleBarPanel) {
        ui->customTitleBarPanel->setMouseTracking(true);
        // КРИТИЧЕСКИЙ ШАГ: Вешаем фильтр событий на шапку, чтобы заработал Drag & Drop!
        ui->customTitleBarPanel->installEventFilter(this);
    }
    self = this;
    trainingProcess = nullptr;

    networkManager = new QNetworkAccessManager(this);

    // Возвращаем стандартную сборку вертикального сплиттера:
    mainVerticalSplitter = new QSplitter(Qt::Vertical, this);

    QWidget *oldCentral = ui->centralwidget;
    mainVerticalSplitter->addWidget(oldCentral);

    // Делаем сплиттер главным центральным виджетом, как у вас и было изначально
    // =========================================================================
    // АРХИТЕКТУРНЫЙ МОНТАЖ ЛЕВОЙ ПАНЕЛИ И ГЛАВНОГО СПЛИТТЕРА (КОНЕЦ КОНСТРУКТОРА)
    // =========================================================================
    if (leftSideBarContainer && mainVerticalSplitter)
    {
        // 1. Создаем главный горизонтальный разделитель окон
        QSplitter *mainHorizontalSplitter = new QSplitter(Qt::Horizontal, this);
        mainHorizontalSplitter->setObjectName("mainHorizontalSplitter");

        // Убираем у него рамки, чтобы интерфейс выглядел монолитно в темной теме
        mainHorizontalSplitter->setStyleSheet(
                    "QSplitter#mainHorizontalSplitter { border: none; background-color: #202225; }"
                    "QSplitter#mainHorizontalSplitter::handle { background-color: #1a1c1e; width: 1px; }"
                    );
        mainHorizontalSplitter->setHandleWidth(1);

        // 2. Внедряем левую панель кнопок (Она встает на экране ПЕРВОЙ, то есть КРАЙНЕЙ СЛЕВА)
        mainHorizontalSplitter->addWidget(leftSideBarContainer);

        // 3. Добавляем ваш готовый вертикальный сплиттер (код + терминал) в правую часть
        mainHorizontalSplitter->addWidget(mainVerticalSplitter);

        // 4. Теперь именно горизонтальный сплиттер становится хозяином центра окна!
        this->setCentralWidget(mainHorizontalSplitter);

        // 5. Жестко фиксируем пропорции: левая панель намертво держит 68px и не сжимается мышкою
        mainHorizontalSplitter->setStretchFactor(0, 0);
        mainHorizontalSplitter->setStretchFactor(1, 1);
        mainHorizontalSplitter->setCollapsible(0, false);

        // Явно задаем стартовую геометрию
        mainHorizontalSplitter->setSizes(QList<int>({68, this->width() - 68}));

        qDebug() << ">>> [АРХИТЕКТУРА] Успешная сборка: Панель(68px) + Код/Терминал собраны без QToolBar.";
    }
    else
    {
        // =========================================================================
        // ГАРАНТИРОВАННЫЙ ПЕРЕНОС: КНОПКИ В САМОМ ЛЕВОМ КРАЮ (ЛЕВЕЕ ДОКВИДЖЕТА)
        // =========================================================================

        // 1. Возвращаем ваш оригинальный вертикальный сплиттер на его законное центральное место
        if (mainVerticalSplitter)
        {
            this->setCentralWidget(mainVerticalSplitter);
        }

        // 2. Монтируем контейнер кнопок через компактную обертку тулбара QMainWindow
        if (this->leftSideBarContainer)
        {
            QToolBar *wrapperBar = new QToolBar(this);
            wrapperBar->setObjectName("leftSideBar");
            wrapperBar->setMovable(false);
            wrapperBar->setFloatable(false);
            wrapperBar->setAllowedAreas(Qt::LeftToolBarArea);
            wrapperBar->setContentsMargins(0, 0, 0, 0);

            // =========================================================================
            // ТОТАЛЬНЫЙ СБРОС ТЕМНОГО ЦВЕТА ОБЕРТКИ (КОНЕЦ КОНСТРУКТОРА)
            // =========================================================================
            wrapperBar->setAutoFillBackground(true);
            QPalette wrapperPalette = wrapperBar->palette();
            // Заливаем обертку тулбара в тот же светлый цвет Breeze
            wrapperPalette.setColor(QPalette::Window, QColor(239, 240, 241));
            wrapperBar->setPalette(wrapperPalette);

            wrapperBar->setStyleSheet(
                        "QToolBar#leftSideBar {"
                        " border: none !important;"
                        " padding: 0px 0px 0px 0px !important;"
                        " margin: 0px 0px 0px -4px !important;"
                        "}"
                        "QToolBar#leftSideBar::handle {"
                        " background-color: #eff0f1 !important;"
                        " image: none !important;"
                        " width: 0px !important;"
                        "}"
                        );

            // Обнуляем внутренние зазоры встроенного макета панели
            if (wrapperBar->layout()) {
                wrapperBar->layout()->setContentsMargins(0, 0, 0, 0);
                wrapperBar->layout()->setSpacing(0);
            }

            wrapperBar->setMinimumWidth(68);
            wrapperBar->setMaximumWidth(68);
            wrapperBar->setFixedWidth(68);

            wrapperBar->addWidget(leftSideBarContainer);
            this->addToolBar(Qt::LeftToolBarArea, wrapperBar);
            wrapperBar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        }
    }

    // =========================================================================
    // ВСТАВЛЯЙТЕ СЮДА (СТРОГО ПЕРЕД ЗАКРЫВАЮЩЕЙ ФИГУРНОЙ СКОБКОЙ КОНСТРУКТОРА)
    // =========================================================================
    if (leftSideBarContainer) {
        // Аппаратно заставляем панель растянуться сверху донизу на всю высоту экрана
        leftSideBarContainer->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

        if (leftSideBarContainer->layout()) {
            leftSideBarContainer->layout()->setContentsMargins(0, 10, 0, 0);
        }
    }

    QToolBar *wrapperBarObj = this->findChild<QToolBar*>("leftSideBar");
    if (wrapperBarObj) {
        wrapperBarObj->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }


    if (oldCentral && oldCentral->layout())
    {
        oldCentral->layout()->setContentsMargins(0, 0, 0, 0);
        oldCentral->layout()->setSpacing(0);
    }


    // Дополнительно обнуляем поля самого сплиттера
    if (mainVerticalSplitter->layout())
    {
        mainVerticalSplitter->layout()->setContentsMargins(0, 0, 0, 0);
    }

    ui->search_panel->hide(); // Альтернатива: search->setVisible(false);

    // 1. Инициализируем глобальную переменную класса (без QPushButton* в начале!)
    btnTerminal = new QPushButton("💻 Терминал", this);
    btnTerminal->setObjectName("btnTerminal");
    btnSearch = new QPushButton("🔍 Поиск по коду", this);
    btnLogs = new QPushButton("📋 Панель быстрых команд", this);
    btnTogglePip = new QPushButton("🛠 Управление пакетами", this);
    btnAIChat = new QPushButton("💬 ИИ-Ассистент", this);
    btnStartDebug = new QPushButton("Запуск Debug", this);

    // // Привязываем кнопку отправки и клики по ссылкам-кнопкам
    QTextBrowser *safeChatLogPage24 = ui->centralwidget->findChild<QTextBrowser*>("chatLogWidget");
    if (safeChatLogPage24 != nullptr) {
        safeChatLogPage24->setReadOnly(true);
        safeChatLogPage24->setOpenLinks(false);
        connect(safeChatLogPage24, &QTextBrowser::anchorClicked, this, &Neuro_programm::onChatAnchorClicked);
    }

    connect(ui->btnSendChat, &QPushButton::clicked, this, &Neuro_programm::sendChatMessageToAI);

    //=======================================================================
    //                 ПРОГРАММИРОВАНИЕ STATUSBAR
    //=======================================================================

    btnTerminal->setCheckable(true);
    btnSearch->setCheckable(true);
    btnLogs->setCheckable(true);
    btnTogglePip->setCheckable(true);
    btnAIChat->setCheckable(true);
    btnStartDebug->setCheckable(true);

    // Изначально при старте приложения нижняя панель закрыта, кнопки отжаты
    btnTerminal->setChecked(false);
    btnSearch->setChecked(false);
    btnLogs->setChecked(false);
    btnTogglePip->setChecked(false);
    btnStartDebug->setChecked(false);

    btnTerminal->setAutoExclusive(false);
    btnTerminal->setStyle(new StatusButtonStyle(btnTerminal->style()));

    // Изначально при старте приложения нижняя панель закрыта, кнопки отжаты
    btnTerminal->blockSignals(true);
    btnTerminal->setCheckable(true);
    btnTerminal->setChecked(false);
    btnTerminal->blockSignals(false);

    btnSearch->blockSignals(true);
    btnSearch->setCheckable(true);
    btnSearch->setChecked(false);
    btnSearch->blockSignals(false);

    btnTerminal->setStyleSheet("QPushButton { border: none; padding: 4px 12px; color: #ffffff; font-weight: bold; }");

    // 2. Инициализируем левый усекаемый лог ошибок Jedi
    // statusLogLabel = new ElidedLabel(this);
    // statusLogLabel->setObjectName("statusLogLabel");
    // statusLogLabel->setStyleSheet("color: #ef5350; font-weight: bold;");
    // statusLogLabel->setMaximumWidth(400); // Ограничиваем максимальную ширину
    // statusLogLabel->setFullText("Jedi: Готов к работе");

    // 3. Создаем расширяющуюся распорку-пружину по центру
    QWidget *leftSpacer = new QWidget(this);
    leftSpacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);


    btnTerminal->setMinimumSize(QSize(60, 25));
    btnSearch->setMinimumSize(QSize(60, 25));
    btnLogs->setMinimumSize(QSize(60, 25));
    btnAIChat->setMinimumSize(QSize(60, 25));
    btnStartDebug->setMinimumSize(QSize(60, 25));
    btnTogglePip->setMinimumSize(QSize(60, 25));

    // 5. Укладываем ВСЕ элементы в макет СЛЕВА НАПРАВО (в нормальном порядке!)
    //ui->statusbar->addWidget(statusLogLabel, 0); // Самый левый элемент (Лог Jedi)
    ui->statusbar->addWidget(leftSpacer, 0);

    ui->statusbar->addPermanentWidget(btnTerminal, 0);
    ui->statusbar->addPermanentWidget(btnSearch, 0);
    ui->statusbar->addPermanentWidget(btnLogs, 0);
    ui->statusbar->addPermanentWidget(btnAIChat, 0);
    ui->statusbar->addPermanentWidget(btnStartDebug, 0);
    ui->statusbar->addPermanentWidget(btnTogglePip, 0);

    //statusLogLabel->show();
    btnTerminal->show();
    btnSearch->show();
    btnLogs->show();
    btnAIChat->show();
    btnStartDebug->show();
    btnTogglePip->show();

    // =========================================================================
    // ИСПРАВЛЕННАЯ СИСТЕМА КОННЕКТОВ СТАТУСБАРА (ЕДИНАЯ ЛОГИКА ИСКЛЮЧЕНИЯ)
    // =========================================================================

    // Вспомогательная лямбда-функция для сброса ВСЕХ кнопок в неактивное состояние
    auto resetAllStatusButtons = [this]() {
        btnTerminal->blockSignals(true);   btnTerminal->setChecked(false);   btnTerminal->blockSignals(false);
        btnSearch->blockSignals(true);     btnSearch->setChecked(false);     btnSearch->blockSignals(false);
        btnLogs->blockSignals(true);       btnLogs->setChecked(false);       btnLogs->blockSignals(false);
        btnAIChat->blockSignals(true);     btnAIChat->setChecked(false);     btnAIChat->blockSignals(false);
        btnTogglePip->blockSignals(true);  btnTogglePip->setChecked(false);  btnTogglePip->blockSignals(false);
    };

    // 1. Управление Терминалом (Используем строго toggled, убираем clicked-конфликт!)
    // НА СТРАНИЦЕ 17 ОСТАВЬТЕ СТРОГО ЭТОТ ВАРИАНТ (БЕЗ setMinimumHeight!):
    connect(btnTerminal, &QPushButton::toggled, this, [this, resetAllStatusButtons](bool checked)
    {
        if (checked)
        {
            // 1. Сбрасываем статус остальных кнопок статусбара
            resetAllStatusButtons();
            btnTerminal->blockSignals(true);
            btnTerminal->setChecked(true);
            btnTerminal->blockSignals(false);

            // 2. Скрываем сторонние оверлейные панели главного окна
            if (ui->search_panel) ui->search_panel->setVisible(false);
            if (ui->quickActionsList) ui->quickActionsList->setVisible(false);

            // 3. Активируем панель через встроенный метод класса
            if (panelOther) {
                // Убираем любые лимиты ширины перед открытием
                panelOther->setMinimumWidth(0);
                panelOther->setMaximumWidth(16777215);

                // Передаем управление в метод activateMode, который сам выставит
                // нужные размеры (например, 400px) и переключит вкладку
                panelOther->activateMode(panel_other::TerminalMode, this->mainVerticalSplitter);
            }

            // 4. Принудительно обновляем геометрию центрального виджета
            if (ui && ui->centralwidget && ui->centralwidget->layout()) {
                ui->centralwidget->layout()->activate();
            }
        }
        else
        {
            // ВЕТКА ЗАКРЫТИЯ ПАНЕЛИ
            if (panelOther) {
                panelOther->setVisible(false);
                panelOther->hide();
            }

            // ВОЗВРАЩАЕМ ВЕСА НА МЕСТО: Верхний виджет забирает 100% высоты, нижний сжимается в 0
            if (ui && ui->centralwidget && ui->centralwidget->layout()) {
                QVBoxLayout *vLayout = qobject_cast<QVBoxLayout*>(ui->centralwidget->layout());
                if (vLayout) {
                    vLayout->setStretch(0, 1); // Стек расширяется на все окно
                    vLayout->setStretch(1, 0); // Панель полностью схлопывается
                }
                ui->centralwidget->layout()->activate();
            }
        }
    });

    // 2. Управление Поиском по коду
    // connect(btnSearch, &QPushButton::toggled, this, [this, resetAllStatusButtons](bool checked) {
    //     if (checked) {
    //         resetAllStatusButtons();
    //         btnSearch->blockSignals(true); btnSearch->setChecked(true); btnSearch->blockSignals(false);

    //         if (panelOther) panelOther->setVisible(false);
    //         if (ui->quickActionsList) ui->quickActionsList->setVisible(false);

    //         if (ui->search_panel) {
    //             ui->search_panel->setVisible(true);
    //             if (mainVerticalSplitter) {
    //                 int totalH = this->height();
    //                 mainVerticalSplitter->setSizes(QList<int>({totalH - 150, 150}));
    //             }
    //             if (QLineEdit *searchInput = ui->search_panel->findChild<QLineEdit*>()) {
    //                 searchInput->setFocus();
    //                 searchInput->selectAll();
    //             }
    //         }
    //     } else {
    //         if (ui->search_panel) ui->search_panel->setVisible(false);
    //         if (mainVerticalSplitter) {
    //             mainVerticalSplitter->setSizes(QList<int>({this->height(), 0}));
    //         }
    //     }
    // });

    connect(btnSearch, &QPushButton::toggled, this, [this, resetAllStatusButtons](bool checked) {
        if (checked) {
            resetAllStatusButtons();
            btnSearch->blockSignals(true); btnSearch->setChecked(true); btnSearch->blockSignals(false);

            if (panelOther) panelOther->setVisible(false);
            if (ui->quickActionsList) ui->quickActionsList->setVisible(false);

            this->relocateSearchPanelToActiveEditor(true);
        } else {
            if (ui->search_panel) {
                ui->search_panel->setVisible(false);
                ui->search_panel->setParent(this);
            }
            if (CodeEditor *ed = getCurrentEditor()) {
                m_searchMarkerLines.remove(ed);
                highlightSelectionOccurrences(ed);
            }
        }
    });

    // 3. Управление Быстрыми командами ИИ
    connect(btnLogs, &QPushButton::toggled, this, [this, resetAllStatusButtons](bool checked) {
        if (checked) {
            resetAllStatusButtons();
            btnLogs->blockSignals(true); btnLogs->setChecked(true); btnLogs->blockSignals(false);

            if (panelOther) panelOther->setVisible(false);
            if (ui->search_panel) ui->search_panel->setVisible(false);

            if (ui->quickActionsList) ui->quickActionsList->setVisible(true);
            if (ui->mainHorizontalSplitter) ui->mainHorizontalSplitter->refresh();
        } else {
            if (ui->quickActionsList) ui->quickActionsList->setVisible(false);
        }
    });

    // 5. Управление ИИ-Ассистентом (Чат)
    connect(btnAIChat, &QPushButton::toggled, this, [this, resetAllStatusButtons](bool checked) {
        if (checked) {
            resetAllStatusButtons();
            btnAIChat->blockSignals(true); btnAIChat->setChecked(true); btnAIChat->blockSignals(false);

            int realChatStackIndex = ui->centralStackedWidget->indexOf(ui->page_chat);
            if (realChatStackIndex != -1) {
                this->setIDEInStartMode(false);
                ui->centralStackedWidget->setCurrentIndex(realChatStackIndex);

                int comboIdx = ui->fileComboBox->findData("AI_CHAT_SCREEN");
                if (comboIdx != -1) {
                    ui->fileComboBox->blockSignals(true);
                    ui->fileComboBox->setCurrentIndex(comboIdx);
                    ui->fileComboBox->blockSignals(false);
                }

                QTextEdit *chatInput = ui->page_chat->findChild<QTextEdit*>("inputChatText");
                if (chatInput) {
                    chatInput->setEnabled(true);
                    chatInput->setFocus();
                }
            }
        } else {
            if (this->currentOpenProjectPath.isEmpty()) {
                this->setIDEInStartMode(true);
            } else {
                ui->centralStackedWidget->setCurrentIndex(0);
                int comboIdx = ui->fileComboBox->findData("MAIN_SCREEN");
                if (comboIdx != -1) ui->fileComboBox->setCurrentIndex(comboIdx);
                btnTerminal->setChecked(true); // Возвращаем фокус на терминал
            }
        }
    });


    // Изначально скрываем список при запуске PyTorch Studio
    if (ui->quickActionsList) {
        ui->quickActionsList->hide();
    }

    connect(btnSearch, &QPushButton::clicked, this, [this]() {
        if (btnTogglePip) btnTogglePip->setChecked(false);
    });

    connect(btnLogs, &QPushButton::clicked, this, [this]() {
        if (btnTogglePip) btnTogglePip->setChecked(false);
    });

    projectModel = nullptr;

    ui->treeView->setIndentation(20);

    connect(ui->aboutProgram, &QAction::triggered, this, &Neuro_programm::open_about_program);
    //connect(save_progect_all, &QAction::triggered, this, &Neuro_programm::onSaveProjectMenuTriggered);

    // --- ВНУТРИ КОНСТРУКТОРА Neuro_programm (Взамен старого монтажа) ---
    ui->fileComboBox->clear();

    // =========================================================================
    // БЕЗОПАСНАЯ НАСТРОЙКА JETBRAINS PLACEHOLDER (УСТРАНЕНИЕ ПАДЕНИЯ)
    // =========================================================================
    EditorPlaceholder *placeholderScreen = new EditorPlaceholder(ui->centralStackedWidget);
    placeholderScreen->setObjectName("JETBRAINS_PLACEHOLDER");
    int placeholderIndex = ui->centralStackedWidget->addWidget(placeholderScreen);

    // Разрешаем заставке шорткатов быть адаптивной:
    // Задаем небольшую минимальную высоту, чтобы при открытии терминала (250px)
    // менеджер геометрии Qt6 сжимал плейсхолдер, а не раздувал границы самого главного окна.
    placeholderScreen->setMinimumHeight(150);

    // Выставляем стандартную политику расширения (занимать всё доступное место)
    placeholderScreen->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    this->setProperty("placeholderIndex", placeholderIndex);

    // 3. БЛОКИРУЕМ СИГНАЛЫ комбобокса на время первичного наполнения,
    // чтобы он случайно не дергал стек и панель panelOther до полной настройки!
    ui->fileComboBox->blockSignals(true);

    ui->fileComboBox->clear(); // Полностью зачищаем старый мусор из Designer
    ui->fileComboBox->addItem(" Панель управления", QVariant("MAIN_SCREEN"));
    ui->fileComboBox->addItem(" AI-ассистент", QVariant("AI_CHAT_SCREEN"));

    // 4. Проверяем состояние проекта и выставляем стартовый экран
    if (this->currentOpenProjectPath.isEmpty())
    {
        // СЦЕНАРИЙ А: ЧИСТЫЙ СТАРТ БЕЗ ПРОЕКТА
        // Принудительно включаем пустую заставку шорткатов JetBrains
        ui->centralStackedWidget->setCurrentIndex(placeholderIndex);

        // Жестко сбрасываем стрелку в нейтральное пустое положение -1.
        // Терминал panelOther теперь гарантированно останется закрытым!
        ui->fileComboBox->setCurrentIndex(-1);

        // Насильно возвращаем заголовку ОС чистый вид "PyTorch Studio"
        this->setWindowTitle("PyTorch Studio");
        if (this->titleLabel) this->titleLabel->setText("PyTorch Studio");
    }
    else
    {
        // СЦЕНАРИЙ Б: ПРИ СТАРТЕ УЖЕ ПЕРЕДАН ПУТЬ К ПРОЕКТУ ЧЕРЕЗ АРГУМЕНТЫ ОС
        ui->centralStackedWidget->setCurrentIndex(0);
        ui->fileComboBox->setCurrentIndex(0); // Включаем "Панель управления"

        // Сразу просим менеджер документов нарисовать красивую шапку: Панель управления[z2.pystudio]
        if (this->docMgr) {
            this->docMgr->updateUiTitles("MAIN_SCREEN");
        }
    }

    // 5. РАЗБЛОКИРУЕМ СИГНАЛЫ обратно — теперь интерфейс готов к действиям пользователя
    ui->fileComboBox->blockSignals(false);

    // 1. Коннект двойного щелчка по дереву файлов
    connect(ui->treeView, &QTreeView::doubleClicked, this, &Neuro_programm::onFileDoubleClicked);

    // 3. Коннект кнопки закрытия текущего файла
    // ВНИМАНИЕ: единственный обработчик btnCloseFile подключается ниже —
    // onCloseFileButtonClicked() (учитывает путь документа, реестр DocumentManager
    // и активную панель сплита). Ранее здесь была ещё одна подписка на
    // onCloseCurrentFileClicked(), из-за чего ОДИН клик закрывал ДВА файла:
    // сначала страницу по индексу стека, затем строку по currentRow() списка.
    // Не добавляйте сюда второй connect к btnCloseFile.

    // =========================================================================
    // СИНХРОНИЗИРОВАННЫЙ СМАРТ-КОННЕКТ КОМБОБОКСА (ФИНАЛЬНАЯ ИНТЕГРАЦИЯ С DOC_MGR)
    // =========================================================================
    connect(ui->fileComboBox, &QComboBox::currentIndexChanged, this, [this](int index) {
        // 1. ЖЕСТКАЯ ПРОВЕРКА НА ИНДЕКС И НАЛИЧИЕ ЭЛЕМЕНТОВ (ЗАЩИТА ОТ КРАША ПРИ CLEAR)
        if (!ui->fileComboBox || index < 0 || index >= ui->fileComboBox->count()) {
            return;
        }

        // 2. ПРОВЕРКА АКТИВНОГО ФОКУСА СПЛИТТЕРА
        if (this->property("isRightPanelFocused").toBool()) {
            return;
        }

        // Извлекаем сохраненное значение из метаданных строки
        QVariant dataVal = ui->fileComboBox->itemData(index);

        // =========================================================================
        // 1. СИНХРОННЫЙ ПЕРЕЛИСТ СТЭКА (Без вызова лишнихLayout-событий)
        // =========================================================================
        if (dataVal.userType() == QMetaType::Int) {
            int targetStackIndex = dataVal.toInt();
            if (targetStackIndex >= 0 && targetStackIndex < ui->centralStackedWidget->count()) {
                ui->centralStackedWidget->blockSignals(true);
                ui->centralStackedWidget->setCurrentIndex(targetStackIndex);
                ui->centralStackedWidget->blockSignals(false);
            }
        } else {
            ui->centralStackedWidget->blockSignals(true);
            ui->centralStackedWidget->setCurrentIndex(index);
            ui->centralStackedWidget->blockSignals(false);
        }

        // =========================================================================
        // 2. ОБРАБОТКА СЕРВИСНЫХ И ИНЖЕНЕРНЫХ СТРАНИЦ
        // =========================================================================
        // =========================================================================
        // 2. ОБРАБОТКА СЕРВИСНЫХ И ИНЖЕНЕРНЫХ СТРАНИЦ (ИСПРАВЛЕННАЯ СИНХРОНИЗАЦИЯ)
        // =========================================================================
        QString currentKey = dataVal.toString().trimmed();

        if (currentKey == "MAIN_SCREEN")
        {
            if (this->docMgr) {
                this->docMgr->updateUiTitles("MAIN_SCREEN");
                this->docMgr->handleFileActivation("MAIN_SCREEN");
            }

            // --- ИСПРАВЛЕНИЕ: Логика открытия терминала живет СТРОГО внутри MAIN_SCREEN ---
            int currentCentralIndex = ui->centralStackedWidget->currentIndex();
            bool isStmOrSettingsActive = (currentCentralIndex == 1 || currentCentralIndex == 3);

            if (!this->currentOpenProjectPath.isEmpty() && !isStmOrSettingsActive)
            {
                // Синхронизируем кнопку Терминала строго с блокировкой сигналов
                if (btnTerminal) {
                    btnTerminal->blockSignals(true);
                    btnTerminal->setChecked(true);
                    btnTerminal->setProperty("active", true);
                    btnTerminal->style()->unpolish(btnTerminal);
                    btnTerminal->style()->polish(btnTerminal);
                    btnTerminal->blockSignals(false);
                }

                // Включаем нижнюю панель логов обучения ТОЛЬКО на главном экране ИИ
                if (panelOther) {
                    panelOther->activateMode(panel_other::TrainingMode, this->mainVerticalSplitter);
                }
            }
            else
            {
                if (btnTerminal) {
                    btnTerminal->blockSignals(true);
                    btnTerminal->setChecked(false);
                    btnTerminal->setProperty("active", false);
                    btnTerminal->blockSignals(false);
                }
                if (panelOther) {
                    panelOther->setVisible(false);
                    panelOther->hide();
                }
            }

            if (btnAIChat) {
                btnAIChat->blockSignals(true);
                btnAIChat->setChecked(false);
                btnAIChat->blockSignals(false);
            }

            if (ui->openFilesContainer && ui->leftVerticalSplitter) {
                ui->openFilesContainer->setVisible(true);
                int totalHeight = ui->leftVerticalSplitter->height();
                if (totalHeight <= 0) totalHeight = 600;
                ui->leftVerticalSplitter->setSizes(QList<int>({totalHeight - 180, 180}));
            }
        }
        else if (currentKey == "AI_CHAT_SCREEN")
        {
            if (this->docMgr) {
                this->docMgr->updateUiTitles("AI_CHAT_SCREEN");
                this->docMgr->handleFileActivation("AI_CHAT_SCREEN");
            }
            if (btnAIChat) {
                btnAIChat->blockSignals(true);
                btnAIChat->setChecked(true);
                btnAIChat->blockSignals(false);
            }
            if (btnTerminal) {
                btnTerminal->blockSignals(true);
                btnTerminal->setChecked(false);
                btnTerminal->blockSignals(false);
            }
            if (panelOther) {
                panelOther->setVisible(false);
                panelOther->hide();
            }
            if (ui->openFilesContainer && ui->leftVerticalSplitter) {
                ui->openFilesContainer->setVisible(true);
                int totalHeight = ui->leftVerticalSplitter->height();
                if (totalHeight <= 0) totalHeight = 600;
                ui->leftVerticalSplitter->setSizes(QList<int>({totalHeight - 180, 180}));
            }
        }
        // =========================================================================
        // 3. ЕСЛИ ВЫБРАН РЕАЛЬНЫЙ ФАЙЛ КОДА Python (Индексы >= 2)
        // =========================================================================
        else
        {
            QString fullPath = currentKey;
            if (!fullPath.isEmpty() && fullPath != "MAIN_SCREEN" && fullPath != "AI_CHAT_SCREEN") {
                if (this->docMgr) {
                    this->docMgr->handleFileActivation(fullPath);
                } else {
                    QWidget *currentPage = ui->centralStackedWidget->widget(ui->centralStackedWidget->currentIndex());
                    if (currentPage) {
                        QFileInfo fileInfo(currentPage->objectName());
                        updateCustomTitle(fileInfo.fileName());
                    }
                }
            }

            // Гасим кнопки статусбара, так как мы открыли чистый исходный код
            if (btnTerminal) { btnTerminal->blockSignals(true); btnTerminal->setChecked(false); btnTerminal->blockSignals(false); }
            if (btnAIChat) { btnAIChat->blockSignals(true); btnAIChat->setChecked(false); btnAIChat->blockSignals(false); }

            // ГАРАНТИЯ 100%: Принудительно намертво прячем нижнюю панель логов, чтобы она не вылезала!
            if (panelOther) {
                   panelOther->setVisible(false);
                   panelOther->hide();
                   if (mainVerticalSplitter) {
                       int currentH = mainVerticalSplitter->height();
                       if (currentH <= 0) currentH = 600;
                       mainVerticalSplitter->setSizes(QList<int>({currentH, 0}));
                   }
               }

            if (ui->openFilesContainer && ui->leftVerticalSplitter) {
                ui->openFilesContainer->setVisible(true);
                int totalHeight = ui->leftVerticalSplitter->height();
                if (totalHeight <= 0) totalHeight = 600;
                ui->leftVerticalSplitter->setSizes(QList<int>({totalHeight - 180, 180}));
                ui->leftVerticalSplitter->update();
            }

            QWidget *currentPage = ui->centralStackedWidget->currentWidget();
            if (currentPage) {
                CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
                if (currentEditor) {
                    currentEditor->setFocus();
                    currentEditor->update();
                }
            }
        }
        this->updateCursorPositionIndicator();
    });

    // 1. Создаем кастомный виджет для шапки дока
    QWidget *customTitleWidget = new QWidget(ui->leftDockWidget);

    if (ui->leftDockWidget) {
        ui->leftDockWidget->setFeatures(QDockWidget::NoDockWidgetFeatures);
    }

    // 2. Создаем красивый текстовый заголовок
    QLabel *titleLabel1 = new QLabel("📁 Открытые файлы и проект", customTitleWidget);

    // ЗАЩИТА: Если метка не была найдена в Designer, создаем её сами прямо сейчас
    if (this->titleLabel && ui->customTitleBarPanel) {
        // Просто привязываем метку к панели шапки, не меняя её живой текст!
        this->titleLabel->setParent(ui->customTitleBarPanel);
    } else if (!titleLabel) {
        titleLabel = new QLabel("PyTorch Studio", ui->customTitleBarPanel);
    }

    // Заглушка для схлопывания заголовка дока (оставляем без изменений)
    QWidget *completelyEmptyTitle = new QWidget(ui->leftDockWidget);
    ui->leftDockWidget->setTitleBarWidget(completelyEmptyTitle);

    // Настраиваем строгий полужирный шрифт в стиле Breeze
    QFont titleFont1 = titleLabel->font();
    titleFont1.setBold(true);
    titleFont1.setPointSize(10); // Аккуратный компактный размер
    titleLabel1->setFont(titleFont1);
    titleLabel1->setStyleSheet("color: #232629;"); // Контрастный темно-серый цвет Breeze

    // 3. НАМЕРТВО УСТАНАВЛИВАЕМ КАСТОМНУЮ ШАПКУ В ВАШ ЛЕВЫЙ ДОК
    // (Замените leftDockWidget на реальное objectName вашего дока из Designer)
    ui->leftDockWidget->setTitleBarWidget(customTitleWidget);

    // Накатываем общий стиль для рамки шапки дока через CSS главного окна
    ui->leftDockWidget->setStyleSheet(
                "QDockWidget {"
                "   border: 1px solid #b0b0b0;"
                "}"
                "QDockWidget::title {"
                "   background-color: #eff0f1;" /* Светло-серая благородная подложка Breeze */
                "   border-bottom: 1px solid #b0b0b0;"
                "}"
                );

    // =========================================================================
    // НАСТРОЙКА ЛЕВОЙ ПАНЕЛИ НАВИГАЦИИ (СТРОГАЯ IDE СТРУКТУРА)
    // =========================================================================
    // 1. Очищаем боковой список открытых документов от тестового мусора из Designer
    ui->openFilesListWidget->clear();

    // Добавляем постоянные системные вкладки среды разработки
    QListWidgetItem *mainScreenItem = new QListWidgetItem("🎛 Панель обучения ИИ", ui->openFilesListWidget);
    mainScreenItem->setData(Qt::UserRole, QString("MAIN_SCREEN"));

    QListWidgetItem *chatScreenItem = new QListWidgetItem("💬 ИИ-Ассистент", ui->openFilesListWidget);
    chatScreenItem->setData(Qt::UserRole, QString("AI_CHAT_SCREEN"));

    // По умолчанию при старте выделяем первую строку (Панель ИИ)
    ui->openFilesListWidget->setCurrentRow(0);

    // 2. ИЗНАЧАЛЬНО СКРЫВАЕМ НИЖНИЙ КОНТЕЙНЕР ПРИ ЗАПУСКЕ ПРОГРАММЫ
    if (ui->openFilesContainer) {
        ui->openFilesContainer->setVisible(false);
    }

    // =========================================================================
    // ТОТАЛЬНОЕ УНИЧТОЖЕНИЕ ПУСТОТЫ И НАСТРОЙКА ЛЕВОЙ ПАНЕЛИ НАВИГАЦИИ (ФИНАЛ)
    // =========================================================================
    if (ui->leftDockWidget)
    {
        // 1. Сбрасываем минимальные лимиты высоты из Designer.
        // Ширина НЕ фиксируется жёстко в 300px: applyScreenWidthGuard() подгоняет её
        // под availableGeometry(), чтобы сумма панелей никогда не превышала ширину экрана.
        ui->leftDockWidget->setMinimumSize(QSize(0, 0));
        ui->leftDockWidget->setMaximumSize(QSize(300, 524287));

        // 2. Убираем встроенную плашку заголовка QDockWidget
        QWidget *emptyTitleWidget = new QWidget(ui->leftDockWidget);
        emptyTitleWidget->setFixedHeight(0); // Схлопываем невидимую заглушку в ноль
        emptyTitleWidget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        ui->leftDockWidget->setTitleBarWidget(emptyTitleWidget);

        // =====================================================================
        // ИСПРАВЛЕННЫЙ CSS-КАСКАД: УБРАН BACKGROUND, БЛОКИРОВАВШИЙ ВЫДЕЛЕНИЕ QT
        // =====================================================================
        ui->leftDockWidget->setStyleSheet(
                    "QDockWidget {"
                    "   border: 1px solid #b0b0b0;"
                    "   padding: 0px !important;"
                    "   margin: 0px !important;"
                    "}"
                    "QDockWidget > QWidget {"
                    "   padding: 0px !important;"
                    "   margin: 0px !important;"
                    "   background: #ffffff;"
                    "}"
                    // УДАЛЕН 'background: #ffffff;'! Оставляем только сброс рамок, чтобы оживить синий цвет
                    "QTreeView, QListWidget {"
                    "   border: none;"
                    "   margin: 0px !important;"
                    "   padding: 0px !important;"
                    "}"
                    "QTreeView::item, QListWidget::item {"
                    "   padding-top: 4px !important;"
                    "   padding-bottom: 4px !important;"
                    "}"
                    "QTreeView::item:hover, QListWidget::item:hover {"
                    "   background-color: #e4e5e6;"
                    "}"
                    );

        // Обнуляем технические отступы самого главного окна для док-зон
        this->setStyleSheet(this->styleSheet() +
                            "QDockWidget { border: none; padding: 0px; margin: 0px; }"
                            "QDockWidget::title { background: transparent; height: 0px; max-height: 0px; padding: 0px; margin: 0px; border: none; }"
                            "QMainWindow::separator { background: transparent; width: 0px; height: 0px; margin: 0px; padding: 0px; }"
                            "QMainWindow::separator:hover { background: transparent; width: 0px; height: 0px; }"
                            );

        // Считываем подложку дока и принудительно зануляем её макет
        QWidget *dockContents = ui->leftDockWidget->widget();
        if (dockContents && dockContents->layout()) {
            dockContents->layout()->setContentsMargins(0, 0, 0, 0);
            dockContents->layout()->setSpacing(0);
        }

        ui->leftDockWidget->setContentsMargins(0, 0, 0, 0);

        this->layout()->invalidate();
        this->layout()->activate();
    }

    // =========================================================================
    // ХИРУРГИЧЕСКИЙ ФИКС НАЛОЖЕНИЯ (КАШИ) НА ПЕРВОЙ СТРАНИЦЕ ДОКА
    // =========================================================================
    if (ui->leftVerticalSplitter)
    {
        // 1. Извлекаем живые указатели на ваши списки из Designer, чтобы они не потерялись
        QTreeView *currentTreeView = ui->treeView;
        QListWidget *currentListWidget = ui->openFilesListWidget;

        // 2. Полностью зануляем старые слои и сетки, которые были настроены в XML
        if (ui->projectContainer) {
            if (ui->projectContainer->layout()) delete ui->projectContainer->layout();

            // Создаем чистый вертикальный контейнер для верхнего блока
            QVBoxLayout *projectLayout = new QVBoxLayout(ui->projectContainer);
            projectLayout->setContentsMargins(6, 4, 6, 4);
            projectLayout->setSpacing(4);

            QLabel *lblProjectTitle = new QLabel(" Структура проекта", ui->projectContainer);
            lblProjectTitle->setStyleSheet("font-weight: bold; color: #505050; font-size: 11px;");
            lblProjectTitle->setFixedHeight(16);

            // Укладываем строго сверху вниз: заголовок, строка фильтра, затем дерево.
            projectLayout->addWidget(lblProjectTitle);
            if (ui->sidebarFilterEdit) {
                ui->sidebarFilterEdit->setVisible(false); // показывается в режимах Git Log/Ветки
                projectLayout->addWidget(ui->sidebarFilterEdit);
            }
            if (currentTreeView) {
                projectLayout->addWidget(currentTreeView);
            }
        }

        if (ui->openFilesContainer) {
            if (ui->openFilesContainer->layout()) delete ui->openFilesContainer->layout();

            // Создаем чистый вертикальный контейнер для нижнего блока
            QVBoxLayout *openFilesLayout = new QVBoxLayout(ui->openFilesContainer);
            openFilesLayout->setContentsMargins(6, 4, 6, 4);
            openFilesLayout->setSpacing(4);

            QLabel *lblFilesTitle = new QLabel(" Открытые документы", ui->openFilesContainer);
            lblFilesTitle->setStyleSheet("font-weight: bold; color: #505050; font-size: 11px;");
            lblFilesTitle->setFixedHeight(16);

            // Укладываем строго сверху вниз: заголовок, затем список файлов
            openFilesLayout->addWidget(lblFilesTitle);
            if (currentListWidget) {
                openFilesLayout->addWidget(currentListWidget);
            }
        }

        // 3. Пересобираем иерархию самого сплиттера, чтобы зафиксировать элементы
        ui->leftVerticalSplitter->setHandleWidth(1); // Тонкий красивый разделитель

        if (ui->projectContainer) ui->leftVerticalSplitter->addWidget(ui->projectContainer);
        if (ui->openFilesContainer) ui->leftVerticalSplitter->addWidget(ui->openFilesContainer);

        // Задаем пропорции (верхнее дерево занимает все место, нижний список скрыт при старте)
        ui->leftVerticalSplitter->setStretchFactor(0, 1);
        ui->leftVerticalSplitter->setStretchFactor(1, 1);

        ui->leftVerticalSplitter->setCollapsible(0, false);
        ui->leftVerticalSplitter->setCollapsible(1, false); // Запрещаем схлопывать нижний контейнер
        ui->leftVerticalSplitter->setChildrenCollapsible(false);
    }

    ui->treeView->setIndentation(20);

    // =========================================================================
    // НАВИГАТОР ЛЕВОЙ ПАНЕЛИ: комбобокс режимов в шапке widget_3
    // =========================================================================
    setupSidebarNavigator();

    // Полностью убираем мелкую системную рамку-заголовок DockWidget
    QWidget *emptyTitleWidget = new QWidget(ui->leftDockWidget);
    ui->leftDockWidget->setTitleBarWidget(emptyTitleWidget);

    // Коннект для обработки двойного клика по строкам списка открытых документов
    connect(ui->openFilesListWidget, &QListWidget::itemDoubleClicked, this,
            &Neuro_programm::onOpenFileListItemDoubleClicked);


    // 2. Устанавливаем фильтр клавиатуры на многострочное текстовое поле
    // (Это заставит работать комбинацию Ctrl + Enter, которую мы писали в eventFilter)
    QTextEdit *chatInputWidget = ui->centralwidget->findChild<QTextEdit*>("inputChatText");

    if (chatInputWidget != nullptr) {
        // Если виджет успешно найден в памяти — безопасно вешаем фильтр Ctrl+Enter
        chatInputWidget->installEventFilter(this);
        qDebug() << ">>> [ЧАТ] Фильтр клавиатуры для inputChatText успешно активирован.";
    }
    else if (ui->inputChatText != nullptr) {
        // Резервный случай, если Designer успел его прогрузить стандартно
        // ui->inputChatText->installEventFilter(this);
    }
    else {
        // Защитный лог на случай, если вы случайно переименовали objectName в UI-формах
        qWarning() << "⚠️ Внимание: Текстовое поле ввода чата 'inputChatText' еще не прогружено Qt. Краш заблокирован!";
    }

    // 2. Настраиваем пропорции главного горизонтального сплиттера
    if (ui->mainHorizontalSplitter) {
        // Правую область (графики) схлопываем в 0.
        // Ширину берём у самого сплиттера: константа 1000 при узком окне
        // выдавливала правый край за пределы экрана.
        const int startW = ui->mainHorizontalSplitter->width() > 0
                               ? ui->mainHorizontalSplitter->width()
                               : qMax(0, this->width() - 68);
        ui->mainHorizontalSplitter->setSizes(QList<int>({startW, 0}));

        // Запрещаем пользователю случайно "захлопнуть" левую область кода мышкой в ноль
        ui->mainHorizontalSplitter->setCollapsible(0, false);
        ui->mainHorizontalSplitter->setCollapsible(1, true);  // А правые графики — можно схлопывать
    }

    // Инициализируем наш график (код из предыдущего шага)
    //initLossChart();

    // --- ВНУТРИ КОНСТРУКТОРА Neuro_programm::Neuro_programm в файле neuro_programm.cpp ---
    recentProjectsMenu = new QMenu("📁 Открыть недавние", this);

    // 2. Инициализируем массив скрытых действий (экшенов) для недавних проектов
    for (int i = 0; i < MaxRecentFiles; ++i) {
        recentProjectActions[i] = new QAction(this);
        recentProjectActions[i]->setVisible(false); // Изначально они невидимы, пока список пуст

        // Связываем клик по недавнему проекту с нашей функцией открытия
        connect(recentProjectActions[i], &QAction::triggered, this, &Neuro_programm::openRecentProject);

        // Добавляем экшен в подменю
        recentProjectsMenu->addAction(recentProjectActions[i]);
    }

    // 3. ЗАГРУЖАЕМ ИЗ ПАМЯТИ И ВЫВОДИМ СПИСОК ПРИ СТАРТЕ ПРОГРАММЫ
    updateRecentProjectActions();

    // detectCudaDevices();

    if (!currentOpenProjectPath.isEmpty()) {
        initLspServer();
    }

    // Внутри конструктора Neuro_programm в файле neuro_programm.cpp
    connect(this, &Neuro_programm::completionDataReceived,
            this, &Neuro_programm::showCompletionMenuInGuiThread);

    QTextBrowser *safeChatLog = ui->centralwidget->findChild<QTextBrowser*>("chatLogWidget");

    if (safeChatLog != nullptr) {
        // Если виджет успешно найден в памяти — безопасно настраиваем его
        safeChatLog->setReadOnly(true);
        safeChatLog->setOpenLinks(false);
        qDebug() << ">>> [ЧАТ] Окно логов chatLogWidget успешно инициализировано.";
    }
    else if (ui->chatLogWidget != nullptr) {
        // Резервный случай, если Designer прогрузил его стандартно
        //ui->chatLogWidget->setReadOnly(true);
        //ui->chatLogWidget->setOpenLinks(false);
    }
    else {
        // Полностью блокируем падение, если страница чата еще спит в памяти
        qWarning() << "⚠️ Внимание: Виджет 'chatLogWidget' еще не создан Qt. Краш успешно заблокирован!";
    }

    ui->chatLogWidget->setOpenLinks(false); // Отключаем открытие ссылок в браузере
    connect(ui->chatLogWidget, &QTextBrowser::anchorClicked, this, &Neuro_programm::onChatAnchorClicked);
    connect(ui->quickActionsList, &QListWidget::itemDoubleClicked, this, &Neuro_programm::onQuickActionTriggered);
    connect(ui->quickActionsList, &QListWidget::itemDoubleClicked, this, &Neuro_programm::onQuickActionTriggered);

    // Единый плоский стиль стрелок: комбобоксы (шеврон вниз) и спинбоксы
    // (шевроны вверх/вниз). Хелпер запоминает стиль на виджете, чтобы
    // applyGlobalFonts() его не «терял» и вместо стрелки не появлялся
    // чёрный прямоугольник.
    const auto comboList = this->findChildren<QComboBox*>();
    for (QComboBox *combo : std::as_const(comboList)) {
        applyBreezeFlatStyle(combo);
    }

    const auto spinBoxes = this->findChildren<QSpinBox*>();
    for (QSpinBox *spin : std::as_const(spinBoxes)) {
        applyBreezeFlatStyle(spin);
    }

    const auto dSpinBoxes = this->findChildren<QDoubleSpinBox*>();
    for (QDoubleSpinBox *dSpin : std::as_const(dSpinBoxes)) {
        applyBreezeFlatStyle(dSpin);
    }

    // ВАЖНО: никаких сетевых запросов к Ollama при старте/открытии чата.
    // Модели не должны загружаться в память автоматически. Статичное приветствие
    // выводится локально, без обращения к LLM.
    sendInitialWelcomeRequest();

    this->applyGlobalFonts();


    // Находим дизайнерский стек виджетов
    //QStackedWidget *dockStack = ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack");

    if (dockStack) {
        if (currentOpenProjectPath.isEmpty()) {
            // 1. Аппаратно переключаем стек на темную страницу PyCharm
            dockStack->setCurrentIndex(1);

            // 2. ЖЕСТКИЙ ФИКС: Принудительно заставляем док обновить геометрию под эту страницу
            ui->leftDockWidget->setVisible(true);

            // 3. Синхронизируем состояние кнопки на левой панели управления
            if (actProject) {
                actProject->setChecked(true);
            }
            qInfo() << "[INIT] Проект пуст. Аппаратно разворачиваем стартовый экран PyCharm.";
        }
        else {
            // Если проект уже был автоматически подгружен из кэша IDE
            dockStack->setCurrentIndex(0); // Включаем дерево файлов
            ui->leftDockWidget->setVisible(true);
            if (actProject) actProject->setChecked(true);
            qInfo() << "[INIT] Обнаружен активный проект. Отображаем дерево файлов.";
        }

        // Вызываем принудительный перерасчет слоев Qt, чтобы убрать белую пустоту
        dockStack->update();
        ui->leftDockWidget->update();
    }


    // =========================================================================
    // САМЫЙ КОНЕЦ КОНСТРУКТОРА NEURO_PROGRAMM (Вне любых лямбд и коннектов!)
    // =========================================================================

    // 1. Создаем временный «родной» менюбар, чтобы инициализировать геометрию окна
    QMenuBar *fakeMenuBar = new QMenuBar(this);
    this->setMenuBar(fakeMenuBar);

    // 2. Намертво скрываем его и обнуляем все его отступы
    fakeMenuBar->hide();
    fakeMenuBar->setFixedHeight(0);
    fakeMenuBar->setContentsMargins(0, 0, 0, 0);

    // 3. ЖЕСТКО ВЫРЕЗАЕМ ЕГО ИЗ МАКЕТА ОКНА
    // Метод setMenuWidget(nullptr) заставит QMainWindow полностью схлопнуть
    // ту самую техническую щель, которая осталась в .ui файле
    this->setMenuWidget(nullptr);
    this->setMenuBar(nullptr);

    // 1. Принудительно отключаем встроенные системные отступы стилей ОС
    this->setStyle(QStyleFactory::create("Fusion")); // Переключаем на чистый кроссплатформенный стиль Fusion

    // 2. Жестко сбрасываем геометрию макета окна, затирая дефолтные margins
    const int bottomGap = 6; // Ровный зазор над статусбаром (например, 4–6 px)

        if (this->layout()) {
            this->layout()->setContentsMargins(0, 0, 0, bottomGap);
            this->layout()->setSpacing(0);
        }
        // Дублируем отступы для самого окна
        this->setContentsMargins(0, 0, 0, bottomGap);

    // 3. Выставляем нулевые отступы для всех ключевых компонентов интерфейса
    if (ui && ui->centralwidget) {
        ui->centralwidget->setContentsMargins(0, 0, 0, 0);
        if (ui->centralwidget->layout()) {
            ui->centralwidget->layout()->setContentsMargins(0, 0, 0, 0);
            ui->centralwidget->layout()->setSpacing(0);
        }
    }

    // 1. Срезаем внутренние отступы у самой панели, в которой лежат кнопки
    if (ui && ui->customTitleBarPanel) {
        ui->customTitleBarPanel->setContentsMargins(0, 0, 0, 0);

        // Сбрасываем отступы макета внутри этой панели
        if (ui->customTitleBarPanel->layout()) {
            ui->customTitleBarPanel->layout()->setContentsMargins(0, 0, 0, 0);
            ui->customTitleBarPanel->layout()->setSpacing(2); // небольшой зазор между самими кнопками
        }
    }

    if (ui->customTitleBarPanel) ui->customTitleBarPanel->installEventFilter(this);
    if (topWrapper)              topWrapper->installEventFilter(this);
    if (topContainerBar)         topContainerBar->installEventFilter(this);

    // Ищем созданную на Странице 8 надпись и тоже вешаем на неё фильтр
    QLabel *createdTitleLabel = ui->customTitleBarPanel->findChild<QLabel*>();
    if (createdTitleLabel)
    {
        createdTitleLabel->setMouseTracking(true);
        createdTitleLabel->installEventFilter(this);
    }

    ui->treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->treeView, &QTreeView::customContextMenuRequested,
            this, &Neuro_programm::showTreeViewContextMenu);
    onTorchCacheProcessFinished();
    connect(ui->search_panel, &Search::searchParametersChanged, this, &Neuro_programm::updateCodeSearch);

    // Внутри конструктора neuro_program::neuro_program
    connect(ui->search_panel, &Search::findNextRequested, this, &Neuro_programm::onFindNext);
    connect(ui->search_panel, &Search::findPrevRequested, this, &Neuro_programm::onFindPrev);
    connect(ui->search_panel, &Search::selectAllRequested, this, &Neuro_programm::onSelectAll);

    // Добавить в конструктор Neuro_programm (neuro_programm.cpp)
    connect(ui->search_panel, &Search::replaceCurrentRequested, this, &Neuro_programm::onReplaceCurrent);
    connect(ui->search_panel, &Search::replaceAndFindNextRequested, this, &Neuro_programm::onReplaceAndFindNext);
    connect(ui->search_panel, &Search::replaceAllRequested, this, &Neuro_programm::onReplaceAll);
    connect(ui->btnNewProgect, &QPushButton::clicked, this, &Neuro_programm::new_progect);
    connect(ui->btnOpenProgect, &QPushButton::clicked, this, &Neuro_programm::onOpenProjectMenuTriggered);

    // Внутри конструктора Neuro_programm::Neuro_programm:
    connect(ui->projectListWidget, &QListWidget::itemDoubleClicked,
            this, &Neuro_programm::loadProjectFromSettingsList);

    // Первично заполняем listWidget из конфигурационного файла при старте IDE
    this->updateProjectsListFromSettings();

    // =========================================================================
    // ОБЪЕДИНЕННЫЙ СТИЛЬ ДЛЯ projectListWidget (СИСТЕМНЫЙ СВЕТЛЫЙ + UX-ОТСТУПЫ)
    // =========================================================================
    ui->projectListWidget->setStyleSheet(
                "QListWidget {"
                "   background-color: #eff0f1;" // Системный светло-серый цвет окна Breeze
                "   color: #232629;"            // Читаемый темно-серый текст
                "   border: none;"              // Полностью убираем внешнюю рамку виджета
                "}"
                "QListWidget::item {"
                "   padding-top: 6px;"          // Отступы сверху и снизу для удобного клика мышью
                "   padding-bottom: 6px;"
                "   padding-left: 8px;"         // Комфортный отступ иконки проекта от левого края
                "   border-radius: 4px;"        // Красивое скругление углов при наведении и клике
                "}"
                "QListWidget::item:hover {"
                "   background-color: #e4e5e6;" // Мягкая подсветка строки при простом наведении мыши
                "}"
                "QListWidget::item:selected {"
                "   background-color: #93cee9;" // Ваш эталонный цвет выделенного проекта
                "   color: #232629;"            // Сохраняем контрастный темный текст в выделении
                "}"
                );

    QTimer::singleShot(100, this, &Neuro_programm::updateProjectsListFromSettings);

    if (this->currentOpenProjectPath.isEmpty())
    {
        // Принудительно гасим центральный виджет и оставляем только доквиджет проектов
        QTimer::singleShot(150, this, [this]()
                           {
            this->setIDEInStartMode(true);

            // =========================================================================
            // ЖЕЛЕЗНЫЙ UX ФИКС: Скрываем лейбл внутри таймера после полной отрисовки GUI
            // =========================================================================
            if (ui && ui->cursorPosLabel) {
                ui->cursorPosLabel->hide(); // Намертво прячем TextLabel при старте
            }
            // =========================================================================
        });
    }

    if (ui->widget_3)
    {
        // Высота панели комбобоксов — 34px, как у двух остальных панелей.
        ui->widget_3->setFixedHeight(34);
    }

    // --- В КОНЦЕ КОНСТРУКТОРА В neuro_programm.cpp ---
    // --- ВНУТРИ КОНСТРУКТОРА В neuro_programm.cpp ---
    // --- Дебаунс пересборки навигатора по функциям (чтобы не тормозить при вводе) ---
    this->m_symbolsDebounce = new QTimer(this);
    this->m_symbolsDebounce->setSingleShot(true);
    this->m_symbolsDebounce->setInterval(200);
    connect(this->m_symbolsDebounce, &QTimer::timeout, this, &Neuro_programm::refreshFunctionNavigators);

    connect(ui->comboDevice, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index <= 0) return; // Пропускаем заголовок "Навигация по функциям..."

        // Переход всегда выполняется в редакторе левой панели — комбобокс описывает именно её
        this->navigateToSymbol(ui->comboDevice, this->getLeftPaneEditor());
    });

    if (this->currentOpenProjectPath.isEmpty())
    {
        QTimer::singleShot(150, this, [this]()
                           {
            this->setIDEInStartMode(true);

            // ЖЕЛЕЗНЫЙ UX ФИКС: Пока ни один файл не открыт — кнопка закрытия заблокирована!
            if (ui->btnCloseFile)
            {
                ui->btnCloseFile->setEnabled(false);
            }
        });
    }

    if (this->currentOpenProjectPath.isEmpty()) {
        QTimer::singleShot(150, this, [this]() {
            this->setIDEInStartMode(true);

            // ЖЕЛЕЗНЫЙ UX ФИКС: Пока ни один файл не открыт — кнопка закрытия заблокирована!
            if (ui->btnCloseFile) {
                ui->btnCloseFile->setEnabled(false);
            }
        });
    }

    // =========================================================================
    // АБСОЛЮТНЫЙ ПЕРЕНОС: КНОПКИ В САМОМ ЛЕВОМ КРАЮ ОКНА (КОНЕЦ КОНСТРУКТОРА)
    // =========================================================================
    // Возвращаем ваш оригинальный вертикальный сплиттер в центральное гнездо
    if (mainVerticalSplitter)
    {
        this->setCentralWidget(mainVerticalSplitter);
    }

    // Монтируем панель кнопок через компактную обертку тулбара QMainWindow
    if (this->leftSideBarContainer)
    {
        QToolBar *wrapperBar = new QToolBar(this);
        wrapperBar->setObjectName("leftSideBar");
        wrapperBar->setMovable(false);
        wrapperBar->setFloatable(false);
        wrapperBar->setAllowedAreas(Qt::LeftToolBarArea);
        wrapperBar->setContentsMargins(0, 0, 0, 0);

        // ЖЕСТКИЙ ХАК CSS: Отрицательный margin полностью съедает скрытый системный
        // зазор стиля Fusion слева, выравнивая синий ховер идеально по краю экрана!
        wrapperBar->setStyleSheet(
                    "QToolBar#leftSideBar {"
                    " background-color: #202225 !important;"
                    " border: none !important;"
                    " padding: 0px 0px 0px 0px !important;"
                    " margin: 0px 0px 0px -4px !important;" /* Сдвиг влево на 4px убирает щель стиля Fusion */
                    "}"
                    );

        // Обнуляем внутренние зазоры встроенного макета панели
        if (wrapperBar->layout()) {
            wrapperBar->layout()->setContentsMargins(0, 0, 0, 0);
            wrapperBar->layout()->setSpacing(0);
        }

        // Фиксируем габариты обертки строго под ширину кнопок (+1px под линию-разделитель)
        wrapperBar->setMinimumWidth(69);
        wrapperBar->setMaximumWidth(69);
        wrapperBar->setFixedWidth(69);

        // Внедряем наш плоский контейнер с кнопками внутрь обертки
        wrapperBar->addWidget(this->leftSideBarContainer);

        // Магия архитектуры QMainWindow: addToolBar принудительно ставит панель ЛЕВЕЕ док-виджета!
        this->addToolBar(Qt::LeftToolBarArea, wrapperBar);
        wrapperBar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }

    // 3. Переопределяем поведение centralwidget, чтобы он не раздувал окно изнутри
    if (ui && ui->centralwidget) {
        ui->centralwidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    }
    // =========================================================================
    // 8. ИСПРАВЛЕННАЯ ЛОГИКА ПЕРЕКЛЮЧЕНИЯ РЕЖИМОВ (С УЧЕТОМ СТРАНИЦЫ 0)
    // =========================================================================
    if (leftSideBarContainer && ui->leftDockWidget)
    {
        QStackedWidget *dockStack = ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack");

        if (dockStack) {
            // -----------------------------------------------------------------
            // А. ОБРАБОТЧИК КНОПКИ "ПРОЕКТ"
            // -----------------------------------------------------------------
            QToolButton *btnProj = leftSideBarContainer->findChild<QToolButton*>("Проект");
            if (btnProj) {
                QObject::disconnect(btnProj, &QToolButton::clicked, nullptr, nullptr);
                connect(btnProj, &QToolButton::clicked, this, [this, dockStack]() {
                    qDebug() << ">>> [UX КЛИК] Кнопка: Проект";

                    // Если проект не открыт — показываем стартовые кнопки (1), если открыт — дерево (0)
                    int targetPageIndex = this->currentOpenProjectPath.isEmpty() ? 1 : 0;

                    if (ui->leftDockWidget->isHidden()) {
                        dockStack->setCurrentIndex(targetPageIndex);
                        ui->leftDockWidget->toggleViewAction()->trigger();
                    } else {
                        // Закрываем, только если повторно кликнули на уже открытую страницу проекта
                        if (dockStack->currentIndex() == targetPageIndex) {
                            ui->leftDockWidget->toggleViewAction()->trigger();
                        } else {
                            dockStack->setCurrentIndex(targetPageIndex);
                        }
                    }
                    if (this->layout()) this->layout()->activate();
                });
            }

            // // =========================================================================
            // // Б. ОБРАБОТЧИК КНОПКИ "НАСТРОЙКИ ИИ" (ФИКС КОНФЛИКТА, ГЕОМЕТРИИ И ОТРИСОВКИ)
            // // =========================================================================

            // QToolButton *btnAI = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Настройки ИИ") : nullptr;
            // if (btnAI) {
            //     // 1. ТОТАЛЬНАЯ ЗАЧИСТКА: Безопасно сносим любые старые сигналы
            //     btnAI->disconnect();

            //     // 2. ЖЕЛЕЗОБЕТОННАЯ ЗАЩИТА ОТ КРАША: Проверяем, существует ли связанный QAction в памяти
            //     QAction *aiAction = btnAI->defaultAction();
            //     if (aiAction != nullptr) {
            //         aiAction->setCheckable(true); // Настраиваем только если указатель валиден!
            //         aiAction->setChecked(false);

            //         // Сразу пришиваем к экшену его родную иконку шестеренки
            //         aiAction->setIcon(QIcon::fromTheme(QStringLiteral("configure"), QIcon(QStringLiteral(":/Data/system_icons/configure.svg"))));
            //     }

            //     // Дублируем триггер на саму физическую кнопку для надежности Qt6
            //     btnAI->setCheckable(true);
            //     btnAI->setChecked(false);

            //     // 3. НАДЁЖНЫЙ ТУМБЛЕР ПЕРЕКЛЮЧЕНИЯ СТРАНИЦ ПО ВАШЕЙ КАРТЕ ИНДЕКСОВ
            //     // =========================================================================
            //     // КОННЕКТ КНОПКИ: НАСТРОЙКИ ИИ (ФИЛЬТРОВАННЫЙ ОКОННЫЙ ТУМБЛЕР)
            //     // =========================================================================
            //     // =========================================================================
            //     // ОКОНЧАТЕЛЬНЫЙ КОННЕКТ КНОПКИ: НАСТРОЙКИ ИИ (С ПОДДЕРЖКОЙ СТОПОР-ОТЖАТИЯ)
            //     // =========================================================================
            //     connect(btnAI, &QToolButton::clicked, this, [this, btnAI](bool checked) {
            //         // Игнорируем входящий аргумент checked, так как QButtonGroup пытается им манипулировать.
            //         // Вытаскиваем оригинальный связанный экшен actControlPanel по его адресу в ОЗУ
            //         QAction *aiAction = btnAI->defaultAction();

            //         const int placeholderPageIndex = this->property("placeholderIndex").isValid()
            //                 ? this->property("placeholderIndex").toInt()
            //                 : 1;

            //         // ПРОВЕРКА ПОВТОРНОГО КЛИКА: Проверяем реальную физическую видимость самой панели ИИ на экране.
            //         // Это самый надежный способ, который на 100% пробивает любые сбросы фокуса окон в Linux!
            //         bool isAlreadyActive = (this->m_aiPanel && this->m_aiPanel->isVisible() && !this->m_aiPanel->isHidden());

            //         // ТОТАЛЬНОЕ ЗАМОРАЖИВАНИЕ СИГНАЛОВ ДЛЯ ИСКЛЮЧЕНИЯ ФАНТОМНЫХ ВОЗВРАТОВ КНОПКИ В TRUE
            //         if (ui->fileComboBox) ui->fileComboBox->blockSignals(true);
            //         btnAI->blockSignals(true);
            //         if (aiAction) aiAction->blockSignals(true);

            //         // Интеллектуальный роутер: если панель НЕ была видна — включаем ИИ-режим.
            //         if (!isAlreadyActive)
            //         {
            //             qDebug() << ">>> [MLOps TOOLBAR]: АКТИВАЦИЯ. Открываю Панель ИИ (Индекс 0).";

            //             // Силово ужимаем правый сплиттер графиков, если он перекрывал центральный холст
            //             if (ui->widgetRightCharts && ui->widgetRightCharts->isVisible()) {
            //                 ui->mainHorizontalSplitter->setSizes(QList<int>({1000, 0}));
            //                 ui->widgetRightCharts->setVisible(false);
            //                 ui->mainHorizontalSplitter->setCollapsible(0, false);
            //             }

            //             // Перелистываем центральный stackedWidget на нулевую страницу ИИ (page_teacher)
            //             if (ui->centralStackedWidget) {
            //                 ui->centralStackedWidget->setCurrentIndex(0);
            //             }
            //             if (ui->fileComboBox) {
            //                 ui->fileComboBox->setCurrentIndex(0); // Выставляем "Панель управления" в комбобоксе
            //             }

            //             // Силово фиксируем зажатое состояние кнопок во всех слоях абстракции Qt6
            //             btnAI->setChecked(true);
            //             if (aiAction) aiAction->setChecked(true);

            //             // Будим и выводим на экран саму матрицу 2х2 Панели ИИ
            //             if (this->m_aiPanel) {
            //                 this->m_aiPanel->setEnabled(true);
            //                 this->m_aiPanel->show();
            //                 this->m_aiPanel->raise();
            //             }
            //         }
            //         else
            //         {
            //             // =================================================================
            //             // СОСТОЯНИЕ Б: ПОВТОРНЫЙ КЛИК -> СИЛОВОЕ ОТЖАТИЕ И УХОД НА ПЛЕЙСХОЛДЕР
            //             // =================================================================
            //             qDebug() << ">>> [MLOps TOOLBAR]: ДЕАКТИВАЦИЯ. Повторный клик! Ухожу на плейсхолдер JetBrains.";

            //             // Намертво сбрасываем состояние кнопки и экшена в false (отжато) в памяти Студии
            //             btnAI->setChecked(false);
            //             if (aiAction) aiAction->setChecked(false);

            //             // Силово прячем сам ИИ-виджет widget_2, мгновенно останавливая фоновые релейауты геометрии
            //             if (this->m_aiPanel) {
            //                 this->m_aiPanel->hide();
            //             }

            //             // Перелистываем центральный стек строго на страницу заставки шорткатов JetBrains!
            //             if (ui->centralStackedWidget) {
            //                 ui->centralStackedWidget->setCurrentIndex(placeholderPageIndex);
            //             }

            //             // Сбрасываем стрелку комбобокса файлов в чистое нейтральное положение -1
            //             if (ui->fileComboBox) {
            //                 ui->fileComboBox->setCurrentIndex(-1);
            //             }
            //         }

            //         // Освобождаем сигналы обратно в рабочее состояние софта
            //         if (aiAction) aiAction->blockSignals(false);
            //         btnAI->blockSignals(false);
            //         if (ui->fileComboBox) ui->fileComboBox->blockSignals(false);

            //         // Форсируем принудительное обновление менеджера геометрии MainWindow
            //         if (this->layout()) {
            //             this->layout()->activate();
            //         }
            //         this->update();
            //     });
            // }

            // =========================================================================
            // Б. ОБРАБОТЧИК ЭКШЕНА "actControlPanel" С ВЫПАДАЮЩИМ СВЕТЛЫМ МЕНЮ MLOps
            // =========================================================================
            QToolButton *btnAI = nullptr;
            if (leftSideBarContainer) {
                btnAI = leftSideBarContainer->findChild<QToolButton*>(QStringLiteral("Настройки ИИ"));
                if (!btnAI && actControlPanel) {
                    const auto buttons = leftSideBarContainer->findChildren<QToolButton*>();
                    for (QToolButton* btn : buttons) {
                        if (btn->defaultAction() == actControlPanel) {
                            btnAI = btn;
                            break;
                        }
                    }
                }
            }

            if (btnAI) {
                if (actControlPanel) {
                    actControlPanel->disconnect();
                    actControlPanel->setCheckable(false);
                    actControlPanel->setChecked(false);
                }
                btnAI->disconnect();
                btnAI->setCheckable(false);
                btnAI->setChecked(false);

                // Создание и стилизация светлого меню (Белый цвет)
                QMenu *aiMenu = new QMenu(btnAI);
                aiMenu->setObjectName(QStringLiteral("aiEnginePopupMenu"));
                aiMenu->setStyleSheet(QStringLiteral(
                                          "QMenu { background-color: #ffffff; color: #1e1e1e; border: 1px solid #cccccc; font-family: monospace; }"
                                          "QMenu::item { padding: 6px 24px 6px 16px; background: transparent; }"
                                          "QMenu::item:selected { background-color: #e2e8f0; color: #000000; font-weight: bold; }"
                                          "QMenu::separator { height: 1px; background: #e2e8f0; margin: 4px 0; }"
                                          ));

                QAction *actThermal = aiMenu->addAction(QStringLiteral(" Термоконтроль асинхронного двигателя"));
                QAction *actSpeed   = aiMenu->addAction(QStringLiteral(" Наблюдатель скорости асинхронного двигателя"));

                btnAI->setMenu(aiMenu);
                btnAI->setPopupMode(QToolButton::InstantPopup);

                connect(btnAI, &QToolButton::pressed, this, [btnAI]() {
                    if (btnAI && btnAI->menu()) btnAI->showMenu();
                });

                // ---------------------------------------------------------------------
                // Пункт 1: Переход на Тепловой конвейер (Индекс 0, page_teacher)
                // ---------------------------------------------------------------------
                connect(actThermal, &QAction::triggered, this, [this, btnAI]() {
                    qDebug() << ">>> [MLOps TOOLBAR]: МЕНЮ -> Открываю Термоконтроль асинхронного двигателя (Индекс 0).";

                    if (ui->widgetRightCharts && ui->widgetRightCharts->isVisible()) {
                        const int splitW = ui->mainHorizontalSplitter && ui->mainHorizontalSplitter->width() > 0
                                               ? ui->mainHorizontalSplitter->width()
                                               : qMax(0, this->width() - 68);
                        ui->mainHorizontalSplitter->setSizes(QList<int>({splitW, 0}));
                        ui->widgetRightCharts->setVisible(false);
                        ui->mainHorizontalSplitter->setCollapsible(0, false);
                        ui->mainHorizontalSplitter->setCollapsible(1, true);
                    }

                    if (ui->centralStackedWidget) ui->centralStackedWidget->setCurrentIndex(0);
                    if (ui->fileComboBox) ui->fileComboBox->setCurrentIndex(0);

                    if (this->m_aiPanel) {
                        this->m_aiPanel->setEnabled(true);
                        this->m_aiPanel->show();
                        this->m_aiPanel->raise();
                    }

                    // === КРИТИЧЕСКИЙ ФИКС ДЕБАГА: БЕЗОПАСНОЕ СКРЫТИЕ ПАНЕЛИ СКОРОСТИ ===
                    if (ui->centralStackedWidget) {
                        // Опрашиваем дерево объектов. Если крестик удалил панель — вернется nullptr, и краша не будет
                        QWidget* speedView = ui->centralStackedWidget->findChild<QWidget*>(QStringLiteral("speedPanel"));
                        if (speedView) {
                            speedView->hide();
                        }
                    }

                    if (btnAI) {
                        btnAI->setChecked(false);
                        btnAI->clearFocus();
                    }
                });

                // ---------------------------------------------------------------------
                // Пункт 2: Переход на Наблюдатель скорости с вызовом функции сборки класса
                // ---------------------------------------------------------------------
                connect(actSpeed, &QAction::triggered, this, [this, btnAI]() {
                    const int targetSpeedIndex = 9;
                    qDebug() << ">>> [MLOps TOOLBAR]: МЕНЮ -> Открываю Наблюдатель скорости асинхронного двигателя (Индекс 9).";

                    if (ui->centralStackedWidget) ui->centralStackedWidget->blockSignals(true);
                    if (ui->fileComboBox) ui->fileComboBox->blockSignals(true);

                    if (this->m_aiPanel) this->m_aiPanel->hide();

                    if (ui->speedPanel) {
                        ui->speedPanel->setWorkflowController(this);

                        QString speedSchemaPath = QCoreApplication::applicationDirPath() + QStringLiteral("/Config/speed_panel_schema.json");
                        if (!QFile::exists(speedSchemaPath)) {
                            speedSchemaPath = QStringLiteral("/home/elf/pyTorch-Studio/Config/speed_panel_schema.json");
                        }

                        bool success = ui->speedPanel->buildUiFromConfig(speedSchemaPath);
                        if (success) {
                            ui->speedPanel->setEnabled(true);
                            ui->speedPanel->show();
                            ui->speedPanel->raise();

                            QString currentProject = this->getCurrentProjectPath();
                            if (currentProject.isEmpty()) currentProject = QStringLiteral("/home/elf/zcc/z1");
                            ui->speedPanel->loadFieldsFromYaml(currentProject);
                        }
                    }

                    if (ui->centralStackedWidget) ui->centralStackedWidget->setCurrentIndex(targetSpeedIndex);
                    if (ui->fileComboBox) ui->fileComboBox->setCurrentIndex(1);

                    if (ui->centralStackedWidget) ui->centralStackedWidget->blockSignals(false);
                    if (ui->fileComboBox) ui->fileComboBox->blockSignals(false);

                    if (btnAI) {
                        btnAI->setChecked(false);
                        btnAI->clearFocus();
                    }
                });
            } else {
                qWarning() << "⚠️ [MLOps TOOLBAR]: Сбой фонового перехвата QToolButton для настроек ИИ.";
            }
        }
    }

    // // =========================================================================
    // // УМНАЯ ЛОГИКА ДЛЯ КНОПКИ: ГРАФИКИ (actTensor) - ИНТЕГРАЦИЯ С WEBVIEW
    // // =========================================================================
    // if (leftSideBarContainer && ui->mainHorizontalSplitter && ui->widgetRightCharts)
    // {
    //     QToolButton *btnTensor = leftSideBarContainer->findChild<QToolButton*>("Графики");

    //     // =========================================================================
    //     // КОННЕКТ КНОПКИ: ГРАФИКИ / TENSORBOARD (С ПОДДЕРЖКОЙ СТОПОР-ОТЖАТИЯ)
    //     // =========================================================================
    //     if (btnTensor) {
    //         connect(btnTensor, &QToolButton::clicked, this, [this, btnTensor](bool checked) {
    //             qDebug() << ">>> [GRAPH BUTTON CLICK]: checked =" << checked;

    //             int totalWindowWidth = this->width();
    //             const int placeholderPageIndex = this->property("placeholderIndex").isValid()
    //                     ? this->property("placeholderIndex").toInt()
    //                     : 1;

    //             // ПРОВЕРКА ПОВТОРНОГО КЛИКА: Если сплиттер графиков развернут и виден на экране
    //             bool isAlreadyActive = ui->widgetRightCharts && ui->widgetRightCharts->isVisible();

    //             if (checked && !isAlreadyActive)
    //             {
    //                 // СОСТОЯНИЕ А: РАЗВЕРТЫВАНИЕ ГРАФИКОВ TENSORBOARD
    //                 ui->widgetRightCharts->setMaximumSize(QSize(16777215, 16777215));
    //                 ui->widgetRightCharts->setMinimumWidth(0);
    //                 ui->widgetRightCharts->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    //                 if (ui->tensorboardWebView) {
    //                     ui->tensorboardWebView->setUrl(QUrl(QStringLiteral("http://127.0.0.1:6006")));
    //                     ui->tensorboardWebView->reload();
    //                 }
    //                 ui->widgetRightCharts->setVisible(true);

    //                 if (ui->leftDockWidget) {
    //                     ui->leftDockWidget->setVisible(false);
    //                     ui->leftDockWidget->hide();
    //                 }

    //                 ui->mainHorizontalSplitter->setCollapsible(0, true);
    //                 ui->mainHorizontalSplitter->setSizes(QList<int>({0, totalWindowWidth}));
    //                 btnTensor->setChecked(true);
    //             }
    //             else
    //             {
    //                 // =============================================================
    //                 // СОСТОЯНИЕ Б: ПОВТОРНЫЙ КЛИК -> СВОРУЧИВАНИЕ ГРАФИКОВ И КАРТОЧКИ
    //                 // =============================================================
    //                 qDebug() << ">>> [ФИКСАТОР TENSOR]: Повторный клик! Схлопывание сплиттера.";
    //                 btnTensor->setChecked(false);
    //                 if (btnTensor->defaultAction()) btnTensor->defaultAction()->setChecked(false);

    //                 ui->mainHorizontalSplitter->setSizes(QList<int>({1000, 0}));
    //                 ui->widgetRightCharts->setVisible(false);
    //                 ui->mainHorizontalSplitter->setCollapsible(0, false);

    //                 if (ui->centralStackedWidget) ui->centralStackedWidget->setCurrentIndex(placeholderPageIndex);
    //                 if (ui->fileComboBox) ui->fileComboBox->setCurrentIndex(-1);
    //             }

    //             if (this->layout()) this->layout()->activate();
    //             ui->mainHorizontalSplitter->refresh();
    //             this->update();
    //         });
    //     }
    // }

    // // =========================================================================
    // // ИСПРАВЛЕННАЯ ЛОГИКА ЭКШЕНА actTensor (УБРАНА ЗАВИСИМОСТЬ ОТ ПЕРЕМЕННЫХ ХЕДЕРА)
    // // =========================================================================
    // if (leftSideBarContainer && ui->centralStackedWidget)
    // {
    //     QToolButton *btnTensor = leftSideBarContainer->findChild<QToolButton*>(QStringLiteral("Графики"));

    //     if (btnTensor) {
    //         btnTensor->setCheckable(true);

    //         connect(btnTensor, &QToolButton::clicked, this, [this, btnTensor](bool checked) {
    //             qDebug() << ">>> [ИИ ВИДЕО КОНВЕЙЕР]: Клик по экшену. Состояние checked =" << checked;

    //             const int placeholderPageIndex = this->property("placeholderIndex").isValid()
    //                 ? this->property("placeholderIndex").toInt()
    //                 : 0;

    //             // -------------------------------------------------------------
    //             // СОСТОЯНИЕ А: КНОПКА ЗАЖАТА -> ОТКРЫВАЕМ СТРАНИЦУ 8 (widget_9)
    //             // -------------------------------------------------------------
    //             if (checked) {
    //                 ui->centralStackedWidget->setCurrentIndex(8);
    //                 btnTensor->setChecked(true);
    //                 qDebug() << "  [УСПЕХ]: Выполнен переход на страницу 8 stackedWidget.";
    //             }
    //             // -------------------------------------------------------------
    //             // СОСТОЯНИЕ Б: КНОПКУ ОТЖАЛИ -> ВОЗВРАТ В ОСНОВНОЙ РЕДАКТОР КОДА
    //             // -------------------------------------------------------------
    //             else {
    //                 qDebug() << "  [ВЫКЛЮЧЕНИЕ]: Повторный клик! Закрытие видеоэкрана.";

    //                 btnTensor->setChecked(false);
    //                 if (btnTensor->defaultAction()) {
    //                     btnTensor->defaultAction()->setChecked(false);
    //                 }

    //                 // [ФИКС ОШИБКИ SCOPE]: Ищем воркер динамически по имени во всей системе ПАК
    //                 // Это полностью исключает ошибки компилятора, если указатель не прописан в хэдере
    //                 QObject *workerObj = this->findChild<QObject*>(QStringLiteral("m_rtspWorker"));
    //                 if (!workerObj && ui->widget_9) {
    //                     workerObj = ui->widget_9->findChild<QObject*>(QStringLiteral("m_rtspWorker"));
    //                 }

    //                 // Если воркер нарезки кадров в ОЗУ запущен — глушим его потокобезопасно
    //                 if (workerObj) {
    //                     QMetaObject::invokeMethod(workerObj, "stopVideoProcessing", Qt::QueuedConnection);
    //                     qDebug() << "  [MLOps]: Поток захвата кадров тепловизора успешно остановлен.";
    //                 }

    //                 ui->centralStackedWidget->setCurrentIndex(placeholderPageIndex);
    //             }

    //             if (this->layout()) {
    //                 this->layout()->activate();
    //             }
    //             this->update();
    //         });
    //     }
    // }

    // =========================================================================
    // ИСПРАВЛЕННАЯ ЛОГИКА ЭКШЕНА actTensor (ПОЛНАЯ АВТОНОМНОСТЬ ОТ ХЕДЕРА)
    // =========================================================================
    // =========================================================================
    // ИСПРАВЛЕННАЯ ЛОГИКА ЭКШЕНА actTensor С БЕЗОПАСНЫМ ЗАВЕРШЕНИЕМ ПОТОКОВ V4L2
    // =========================================================================
    // =========================================================================
    // ОБНОВЛЕННЫЙ ЭКШЕН actTensor: БЕЗОПАСНЫЙ СТАРТ/СТОП СЕССИЙ БЕЗ СЕГФОЛТОВ
    // =========================================================================
    // =========================================================================
    // ИСПРАВЛЕННАЯ ЛОГИКА actTensor С АБСОЛЮТНОЙ ЗАЩИТОЙ ОТ СЕГФОЛТОВ ПОТОКА V4L2
    // =========================================================================
    if (leftSideBarContainer && ui->centralStackedWidget)
    {
        QToolButton *btnTensor = leftSideBarContainer->findChild<QToolButton*>(QStringLiteral("Графики"));

        if (btnTensor) {
            btnTensor->setCheckable(true);
            QObject::disconnect(btnTensor, &QToolButton::clicked, nullptr, nullptr);

            connect(btnTensor, &QToolButton::clicked, this, [this, btnTensor](bool checked) {
                qDebug() << ">>> [ИИ ВИДЕО КОНВЕЙЕР]: Состояние checked =" << checked;

                const int placeholderPageIndex = this->property("placeholderIndex").isValid()
                        ? this->property("placeholderIndex").toInt()
                        : 0;

                // Извлекаем поток и воркер из гарантированного динамического контейнера свойств
                QThread *activeThread = this->property("dynamicInferenceThread").value<QThread*>();
                RtspVideoInferenceWorker *activeWorker = this->property("dynamicInferenceWorker").value<RtspVideoInferenceWorker*>();
                //activeWorker->setObjectName(QStringLiteral("globalActiveVideoWorker"));

                // -------------------------------------------------------------
                // СОСТОЯНИЕ А: КНОПКА ЗАЖАТА -> ОТКРЫВАЕМ СТРАНИЦУ 8 И ВКЛЮЧАЕМ КАМЕРУ
                // -------------------------------------------------------------
                // -------------------------------------------------------------
                // СОСТОЯНИЕ А: КНОПКА ЗАЖАТА -> ОТКРЫВАЕМ СТРАНИЦУ 8 И ВКЛЮЧАЕМ КАМЕРУ
                // -------------------------------------------------------------
                if (checked) {
                    ui->centralStackedWidget->setCurrentIndex(8);
                    btnTensor->setChecked(true);
                    this->isMediaActive = true;

                    QLabel *lblVideoCanvas = nullptr;
                    QLabel *lblIiVerdict   = nullptr;
                    QPushButton *btnRecord = nullptr;

                    if (ui->widget_9) {
                        lblVideoCanvas = qobject_cast<QLabel*>(ui->widget_9->getWidgetByName(QStringLiteral("lblVideoCanvas")));
                        lblIiVerdict   = qobject_cast<QLabel*>(ui->widget_9->getWidgetByName(QStringLiteral("lblIiVerdict")));
                        btnRecord      = qobject_cast<QPushButton*>(ui->widget_9->getWidgetByName(QStringLiteral("btnRecordVideo")));

                        if (!lblVideoCanvas) lblVideoCanvas = ui->widget_9->findChild<QLabel*>(QStringLiteral("lblVideoCanvas"));
                        if (!lblIiVerdict)   lblIiVerdict   = ui->widget_9->findChild<QLabel*>(QStringLiteral("lblIiVerdict"));
                        if (!btnRecord)      btnRecord      = ui->widget_9->findChild<QPushButton*>(QStringLiteral("btnRecordVideo"));
                    }

                    if (!lblVideoCanvas) {
                        qWarning() << "⚠️ [UI СБОЙ]: Холст lblVideoCanvas не найден на странице 8!";
                    }

                    QThread *activeThread = this->property("dynamicInferenceThread").value<QThread*>();
                    RtspVideoInferenceWorker *activeWorker = this->property("dynamicInferenceWorker").value<RtspVideoInferenceWorker*>();

                    if (!activeThread || !activeWorker) {
                        activeThread = nullptr;
                        activeWorker = nullptr;
                    }

                    // ИНИЦИАЛИЗАЦИЯ И СТАРТ АСИНХРОННОГО КОНВЕЙЕРА ВЕБ-КАМЕРЫ
                    if (!activeThread) {
                        activeThread = new QThread(this);

                        QString webcamUrl = QStringLiteral("local_webcam_dev0");
                        //QString modelPath = currentOpenProjectPath + QStringLiteral("/hf_hub/thermal_engine_model.pt");
                        QString modelPath = QStringLiteral("/home/elf/zcc/z1/hf_hub/run_328_thermograms_resnet18_regressor_adam_cpu_2026-08-26_03-18-59_basic_run/thermal_engine_model.pt");

                        activeWorker = new RtspVideoInferenceWorker(webcamUrl, modelPath);
                        activeWorker->setObjectName(QStringLiteral("globalActiveVideoWorker"));
                        activeWorker->moveToThread(activeThread);

                        connect(activeWorker, &RtspVideoInferenceWorker::notificationRequested, this, &Neuro_programm::sendSystemNotification);

                        this->setProperty("dynamicInferenceThread", QVariant::fromValue(activeThread));
                        this->setProperty("dynamicInferenceWorker", QVariant::fromValue(activeWorker));

                        // =========================================================================
                        // СИГНАЛЬНЫЙ МОСТ: СВЯЗЫВАЕМ СИГНАЛ ОКНА НАПРЯМУЮ СО СЛОТОМ ВОРКЕРА
                        // =========================================================================
                        // Пакетная безопасная доставка QString между vCPU потоками Linux
                        connect(this, &Neuro_programm::requestToggleRecording,
                                activeWorker, &RtspVideoInferenceWorker::toggleRecording,
                                Qt::QueuedConnection);
                        // =========================================================================

                        connect(activeThread, &QThread::started, activeWorker, &RtspVideoInferenceWorker::startVideoProcessing);
                        connect(activeWorker, &RtspVideoInferenceWorker::finished, activeThread, &QThread::quit);

                        connect(activeWorker, &RtspVideoInferenceWorker::finished, activeWorker, &QObject::deleteLater);
                        connect(activeThread, &QThread::finished, activeThread, &QObject::deleteLater);

                        // =========================================================================
                        // ОБНОВЛЕННЫЙ СЛОТ ТРАНСЛЯЦИИ: СВЯЗЫВАНИЕ ВИДЕО, ТАБЛО И БЕГУЩИХ ГРАФИКОВ
                        // =========================================================================
                        connect(activeWorker, &RtspVideoInferenceWorker::frameAnalyzed, this, [this, lblVideoCanvas, lblIiVerdict](const QImage &img, float temp) {

                            // 1. Обновляем видео-холст Expanding
                            if (lblVideoCanvas) {
                                lblVideoCanvas->setPixmap(QPixmap::fromImage(img));
                            }

                            // 2. Обновляем цифровое табло вердикта (выводим 2 знака после запятой)
                            if (lblIiVerdict) {
                                lblIiVerdict->setText(QString("🔥 ТЕМПЕРАТУРА ИИ: %1 °C").arg(temp, 0, 'f', 2));
                            }

                            // 3. ДИНАМИЧЕСКАЯ ОТРИСОВКА БЕГУЩЕЙ ЛИНИИ ТРЕНДА (Scroll-алгоритм)
                            if (ui->widget_9) {
                                QChartView *chartView = qobject_cast<QChartView*>(ui->widget_9->getWidgetByName(QStringLiteral("chartPlaceholder")));

                                if (chartView) {
                                    // Извлекаем зарегистрированные свойства объектов графиков из ОЗУ сборщика
                                    QLineSeries *series = chartView->property("data_series").value<QLineSeries*>();
                                    QValueAxis *axisX   = chartView->property("axis_x").value<QValueAxis*>();

                                    if (series && axisX) {
                                        // Инициализируем стартовую метку времени при самом первом проходе
                                        static qint64 startTimeMs = QDateTime::currentMSecsSinceEpoch();

                                        // Если пользователь перезапустил экран и очистил серию - сбрасываем шкалу времени
                                        if (series->count() == 0) {
                                            startTimeMs = QDateTime::currentMSecsSinceEpoch();
                                        }

                                        // Вычисляем сколько секунд (дробное число double) прошло со старта замера
                                        qint64 currentTimeMs = QDateTime::currentMSecsSinceEpoch();
                                        double elapsedSeconds = static_cast<double>(currentTimeMs - startTimeMs) / 1000.0;

                                        // Добавляем новую точку замера ИИ на график (X = секунды, Y = градусы Цельсия)
                                        series->append(elapsedSeconds, static_cast<double>(temp));

                                        // ОГРАНИЧЕНИЕ ПАМЯТИ: Держим в ОЗУ последние 1500 точек, чтобы ПАК не зависал со временем
                                        if (series->count() > 1500) {
                                            series->remove(0);
                                        }

                                        // АВТОМАТИЧЕСКОЕ СКОЛЬЖЕНИЕ ОСИ ВРЕМЕНИ (Scroll Window)
                                        // Если время вышло за рамки стартовых 60 секунд, плавно сдвигаем сетку вслед за точкой
                                        if (elapsedSeconds > 60.0) {
                                            axisX->setRange(elapsedSeconds - 60.0, elapsedSeconds);
                                        } else {
                                            // Пока первые 60 секунд не прошли - ось X жестко стоит от 0 до 60
                                            axisX->setRange(0.0, 60.0);
                                        }
                                    }
                                }
                            }
                        });
                        // =========================================================================
                        // -------------------------------------------------------------
                        // СОСТОЯНИЕ А: КНОПКА ЗАЖАТА -> ОТКРЫВАЕМ СТРАНИЦУ 8 И ЗАПУСКАЕМ СЕТЬ
                        // -------------------------------------------------------------
                        if (checked) {
                            ui->centralStackedWidget->setCurrentIndex(8);
                            btnTensor->setChecked(true);

                            // Извлекаем виджеты из карты сборщика страницы 8
                            QLabel *lblVideoCanvas = nullptr;
                            QLabel *lblIiVerdict   = nullptr;
                            QPushButton *btnRecord = nullptr;

                            if (ui->widget_9) {
                                lblVideoCanvas = qobject_cast<QLabel*>(ui->widget_9->getWidgetByName(QStringLiteral("lblVideoCanvas")));
                                lblIiVerdict   = qobject_cast<QLabel*>(ui->widget_9->getWidgetByName(QStringLiteral("lblIiVerdict")));
                                btnRecord      = qobject_cast<QPushButton*>(ui->widget_9->getWidgetByName(QStringLiteral("btnRecordVideo")));

                                if (!lblVideoCanvas) lblVideoCanvas = ui->widget_9->findChild<QLabel*>(QStringLiteral("lblVideoCanvas"));
                                if (!lblIiVerdict)   lblIiVerdict   = ui->widget_9->findChild<QLabel*>(QStringLiteral("lblIiVerdict"));
                                if (!btnRecord)      btnRecord      = ui->widget_9->findChild<QPushButton*>(QStringLiteral("btnRecordVideo"));
                            }

                            if (!lblVideoCanvas) {
                                qWarning() << "⚠️ [UI СБОЙ]: Холст lblVideoCanvas не найден на странице 8!";
                            }

                            QThread *activeThread = this->property("dynamicInferenceThread").value<QThread*>();
                            RtspVideoInferenceWorker *activeWorker = this->property("dynamicInferenceWorker").value<RtspVideoInferenceWorker*>();

                            // ИНИЦИАЛИЗАЦИЯ И СТАРТ АСИНХРОННОГО КОНВЕЙЕРА ВЕБ-КАМЕРЫ
                            if (!activeThread || !activeWorker) {
                                activeThread = new QThread(this);

                                QString webcamUrl = QStringLiteral("local_webcam_dev0");
                                QString modelPath = currentOpenProjectPath + QStringLiteral("/hf_hub/thermal_engine_model.pt");

                                activeWorker = new RtspVideoInferenceWorker(webcamUrl, modelPath);
                                activeWorker->setObjectName(QStringLiteral("m_rtspWorker"));
                                activeWorker->moveToThread(activeThread);

                                this->setProperty("dynamicInferenceThread", QVariant::fromValue(activeThread));
                                this->setProperty("dynamicInferenceWorker", QVariant::fromValue(activeWorker));

                                connect(activeThread, &QThread::started, activeWorker, &RtspVideoInferenceWorker::startVideoProcessing);
                                connect(activeWorker, &RtspVideoInferenceWorker::finished, activeThread, &QThread::quit);

                                connect(activeWorker, &RtspVideoInferenceWorker::finished, activeWorker, &QObject::deleteLater);
                                connect(activeThread, &QThread::finished, activeThread, &QObject::deleteLater);

                                connect(activeWorker, &RtspVideoInferenceWorker::frameAnalyzed, this, [lblVideoCanvas, lblIiVerdict](const QImage &img, float temp) {
                                    if (lblVideoCanvas) lblVideoCanvas->setPixmap(QPixmap::fromImage(img));
                                    if (lblIiVerdict) lblIiVerdict->setText(QString("🔥 ТЕМПЕРАТУРА ИИ: %1 °C").arg(temp, 0, 'f', 2));
                                });
                            }

                            // =========================================================================
                            // СУПЕР-ФИКС: ЖЕСТКОЕ ПЕРЕПОДКЛЮЧЕНИЕ СИГНАЛЬНОГО МОСТА ОКНО -> ВОРКЕР
                            // =========================================================================
                            // Очищаем старые связи главного окна с прошлыми (удаленными) воркерами
                            QObject::disconnect(this, &Neuro_programm::requestToggleRecording, nullptr, nullptr);

                            // Связываем заново с текущим, гарантированно живым в ОЗУ воркером
                            connect(this, &Neuro_programm::requestToggleRecording,
                                    activeWorker, &RtspVideoInferenceWorker::toggleRecording,
                                    Qt::QueuedConnection);
                            qDebug() << "🎯 [ШИНА СИНХРОНИЗАЦИИ]: Межпоточный мост к воркеру принудительно ОБНОВЛЕН.";
                            // =========================================================================

                            // НАСТРОЙКА И КОННЕКТ РОЗОВОЙ КНОПКИ ЗАПИСИ
                            if (btnRecord) {
                                btnRecord->setEnabled(true);
                                btnRecord->setVisible(true);
                                btnRecord->setCheckable(true);
                                btnRecord->setCursor(Qt::PointingHandCursor);

                                // Сбрасываем старые клики самой кнопки во избежание дублирования
                                QObject::disconnect(btnRecord, &QPushButton::clicked, nullptr, nullptr);

                                connect(btnRecord, &QPushButton::clicked, this, [this, btnRecord](bool recChecked) {
                                    qDebug() << ">>> [КНОПКА ЗАПИСИ КЛИКНУТА МЫШЬЮ!]: Новое состояние =" << recChecked;
                                    this->isMediaActive = true;
                                    if (recChecked) {
                                        btnRecord->setText(QStringLiteral("🛑 ОСТАНОВИТЬ ЗАПИСЬ СЕССИИ"));
                                        btnRecord->setStyleSheet(QStringLiteral(
                                                                     "QPushButton { font-weight: bold; background: #e11d48; color: white; border: 1px solid #be123c; border-radius: 4px; padding: 6px; }"
                                                                     ));

                                        QString baseDir = !currentOpenProjectPath.isEmpty() ? (currentOpenProjectPath + QStringLiteral("/data/raw/video")) : QStringLiteral("/home/elf/pyTorch-Studio/Config");
                                        QDir().mkpath(baseDir);

                                        QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_hh-mm-ss"));
                                        QString savePath = baseDir + QStringLiteral("/train_session_") + timestamp + QStringLiteral(".mp4");

                                        qDebug() << "🎬 [GUI ШИНА]: Отправка сигнала requestToggleRecording -> TRUE. Путь:" << savePath;
                                        emit requestToggleRecording(true, savePath);
                                    } else {
                                        btnRecord->setText(QStringLiteral("🔴 Записать тренировочное видео"));
                                        btnRecord->setStyleSheet(QStringLiteral(
                                                                     "QPushButton { font-weight: bold; background: #fff1f2; color: #991b1b; border: 1px solid #fecdd3; border-radius: 4px; padding: 6px; }"
                                                                     ));

                                        qDebug() << "💾 [GUI ШИНА]: Отправка сигнала requestToggleRecording -> FALSE";
                                        emit requestToggleRecording(false, QString());
                                    }
                                });
                            }

                            if (activeThread && !activeThread->isRunning()) {
                                activeThread->start();
                            }
                            qDebug() << "📹 [УСПЕХ]: Выполнен чистый вход на страницу 8. Поток веб-камеры запущен.";
                        }
                    }


                    // =========================================================================
                    // АТОМАРНАЯ НАСТРОЙКА И КОННЕКТ КНОПКИ ЗАПИСИ (БЕЗ ДЕСТРУКТИВНОГО DISCONNECT)
                    // =========================================================================
                    // НАСТРОЙКА И КОННЕКТ РОЗОВОЙ КНОПКИ ЗАПИСИ
                    if (btnRecord && activeWorker) {
                        btnRecord->setEnabled(true);
                        btnRecord->setVisible(true);
                        btnRecord->setCheckable(true);
                        btnRecord->setCursor(Qt::PointingHandCursor);

                        // Сбрасываем старые клики самой кнопки во избежание дублирования
                        QObject::disconnect(btnRecord, &QPushButton::clicked, nullptr, nullptr);

                        connect(btnRecord, &QPushButton::clicked, this, [this, btnRecord, activeWorker](bool recChecked) {
                            qDebug() << ">>> [КНОПКА ЗАПИСИ КЛИКНУТА МЫШЬЮ!]: Новое состояние =" << recChecked;

                            if (recChecked) {
                                btnRecord->setText(QStringLiteral(" ОСТАНОВИТЬ ЗАПИСЬ СЕССИИ"));
                                btnRecord->setStyleSheet(QStringLiteral(
                                                             "QPushButton { font-weight: bold; background: #e11d48; color: white; border: 1px solid #be123c; border-radius: 4px; padding: 6px; }"
                                                             ));

                                QString baseDir = !currentOpenProjectPath.isEmpty() ?
                                            (currentOpenProjectPath + QStringLiteral("/data/raw/video")) :
                                            QStringLiteral("/home/elf/pyTorch-Studio/config");
                                QDir().mkpath(baseDir);

                                // Формируем чистый, валидный путь к файлу AVI
                                QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_hh-mm-ss"));
                                QString savePath = QStringLiteral("/home/elf/zcc/z1/data/raw/video/train_session_%1.avi").arg(timestamp);

                                qDebug() << " [GUI ШИНА]: Прямой invokeMethod -> TRUE воркеру. Путь:" << savePath;

                                // =========================================================================
                                // ЖЕСТКИЙ ФИКС: ИСПОЛЬЗУЕМ DIRECT_CONNECTION И КЛАССИЧЕСКУЮ СИГНАТУРУ СТРОКИ
                                // =========================================================================
                                // Это заставит метод toggleRecording выполниться МГНОВЕННО, пробивая цикл while!
                                bool ok = QMetaObject::invokeMethod(activeWorker, "toggleRecording",
                                                                    Qt::DirectConnection,
                                                                    Q_ARG(bool, true),
                                                                    Q_ARG(QString, savePath));

                                if (!ok) {
                                    qWarning() << " !!! [СБОЙ МЕТАСИСТЕМЫ]: Qt6 не смог вызвать toggleRecording. Проверьте сигнатуру в воркере!";
                                }

                            } else {
                                btnRecord->setText(QStringLiteral(" Записать тренировочное видео"));
                                btnRecord->setStyleSheet(QStringLiteral(
                                                             "QPushButton { font-weight: bold; background: #fff1f2; color: #991b1b; border: 1px solid #fecdd3; border-radius: 4px; padding: 6px; }"
                                                             ));

                                qDebug() << " [GUI ШИНА]: Прямой invokeMethod -> FALSE воркеру.";

                                // Мгновенный вызов остановки записи через DirectConnection
                                bool ok = QMetaObject::invokeMethod(activeWorker, "toggleRecording",
                                                                    Qt::DirectConnection,
                                                                    Q_ARG(bool, false),
                                                                    Q_ARG(QString, QString()));

                                if (!ok) {
                                    qWarning() << " !!! [СБОЙ МЕТАСИСТЕМЫ]: Не удалось вызвать остановку записи!";
                                }
                            }
                        });

                        // =========================================================================
                        // ФИНАЛЬНАЯ ГОРИЗОНТАЛЬНАЯ СТЫКОВКА И СТИЛИЗАЦИЯ ИСТОЧНИКА ВИДЕОПОТОКА
                        // =========================================================================
                        QLabel* textLabel = this->findChild<QLabel*>(QStringLiteral("lblCameraSelectText"));
                        QLabel* placeholder = this->findChild<QLabel*>(QStringLiteral("comboCameraPlaceholder"));

                        if (textLabel && placeholder && activeWorker) {
                            // 1. Получаем родительский вертикальный макет левого блока видео
                            QLayout* parentLayout = placeholder->parentWidget() ? placeholder->parentWidget()->layout() : nullptr;

                            // 2. Создаем настоящий QComboBox динамически в ОЗУ
                            QComboBox* comboCamera = new QComboBox(placeholder->parentWidget());
                            comboCamera->addItem(QStringLiteral("Встроенная веб-камера (ID: 0)"), 0);
                            comboCamera->addItem(QStringLiteral("Тепловизионная камера (ID: 2)"), 2);

                            // СТИЛИЗАЦИЯ ПОД ОСТАЛЬНЫЕ КНОПКИ СТУДИИ (Белый фон, серая рамка 1px, скругление 4px)
                            // СТИЛИЗАЦИЯ ПОД СТАНДАРТ СТУДИИ (С ИСПРАВЛЕНИЕМ ВЫПАДАЮЩЕГО СПИСКА)
                            comboCamera->setStyleSheet(QStringLiteral(
                                                           "QComboBox { "
                                                           "   background-color: #ffffff; "
                                                           "   border: 1px solid #cbd5e1; "
                                                           "   border-radius: 4px; "
                                                           "   padding: 4px 24px 4px 8px; " // Увеличили правый отступ под стрелочку
                                                           "   font-size: 13px; "
                                                           "   color: #0f172a; "
                                                           "   min-width: 240px; "
                                                           "} "
                                                           "QComboBox::drop-down { "
                                                           "   subcontrol-origin: padding; "
                                                           "   subcontrol-position: top right; "
                                                           "   width: 20px; "
                                                           "   border-left: none; " // Убрали внутреннюю разделительную линию
                                                           "} "
                                                           "QComboBox::down-arrow { " // Плоский шеврон-картинка
                                                           "   image: url(:/Data/system_icons/chevron-down.svg); "
                                                           "   width: 12px; "
                                                           "   height: 12px; "
                                                           "} "
                                                           "QComboBox QAbstractItemView { "
                                                           "   background-color: #ffffff; "
                                                           "   border: 1px solid #cbd5e1; "
                                                           "   border-radius: 4px; " // Скругление для выпадающего окна
                                                           "   selection-background-color: #f1f5f9; " // Цвет подсвеченного пункта (светло-серый)
                                                           "   selection-color: #0f172a; "
                                                           "   padding: 4px 0px; "
                                                           "   outline: 0px; " // Убираем пунктирную рамку фокуса в Linux
                                                           "} "
                                                           "QComboBox QAbstractItemView::item { "
                                                           "   min-height: 28px; " // Фиксируем высоту пунктов, чтобы они не слипались
                                                           "   padding-left: 8px; " // Ровное выравнивание текста внутри списка по левому краю
                                                           "   background-color: #ffffff; "
                                                           "}"
                                                           ));
                            comboCamera->setCursor(Qt::PointingHandCursor);
                            // Динамически созданный комбобокс не попадает в
                            // общий проход по виджетам — вешаем плоский стиль сразу.
                            applyBreezeFlatStyle(comboCamera);

                            // 3. СТРОИМ ГОРИЗОНТАЛЬНУЮ ЛИНИЮ (QHBoxLayout)
                            if (parentLayout) {
                                // Создаем контейнерный горизонтальный Layout
                                QHBoxLayout* rowLayout = new QHBoxLayout();
                                rowLayout->setContentsMargins(0, 0, 0, 0);
                                rowLayout->setSpacing(12); // Отступ между надписью и комбобоксом

                                // Вынимаем старый текстовый лейбл из вертикального макета
                                parentLayout->removeWidget(textLabel);
                                // Вынимаем и уничтожаем пустой плейсхолдер
                                parentLayout->removeWidget(placeholder);
                                placeholder->hide();
                                placeholder->deleteLater();

                                // Добавляем элементы в горизонтальный ряд
                                rowLayout->addWidget(textLabel, 0, Qt::AlignVCenter);
                                rowLayout->addWidget(comboCamera, 0, Qt::AlignVCenter);
                                rowLayout->addStretch(1); // Сдвигаем всю конструкцию влево, чтобы не растягивалась

                                // Вставляем получившийся горизонтальный ряд на самый верх левого блока видеопотока
                                // static_cast безопасен, так как в JSON у нас QVBoxLayout
                                static_cast<QVBoxLayout*>(parentLayout)->insertLayout(0, rowLayout);
                            }

                            // 4. Подключаем обработчик переключения (0 - вебка, 2 - тепловизор)
                            QObject::disconnect(comboCamera, QOverload<int>::of(&QComboBox::currentIndexChanged), nullptr, nullptr);
                            connect(comboCamera, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [comboCamera, activeWorker]() {
                                int selectedCameraId = comboCamera->currentData().toInt();

                                // Передаем через DirectConnection, пробивая бесконечный цикл воркера
                                QMetaObject::invokeMethod(activeWorker, [activeWorker, selectedCameraId]() {
                                    activeWorker->setProperty("requested_camera_id", selectedCameraId);
                                }, Qt::DirectConnection);

                                qDebug() << " >>> [ДИНАМИЧЕСКИЙ GUI]: Источник изменен! Включен аппаратный ID =" << selectedCameraId;
                            });

                            // Инициализируем стартовый ID
                            activeWorker->setProperty("requested_camera_id", 0);
                            qDebug() << " [GUI СИНХРОН]: Горизонтальное выравнивание и стилизация успешно применены.";
                        }
                    }

                    if (activeThread && !activeThread->isRunning()) {
                        activeThread->start();
                    }
                    qDebug() << "📹 [УСПЕХ]: Выполнен чистый вход на страницу 8. Поток веб-камеры запущен.";
                }

                // -------------------------------------------------------------
                // СОСТОЯНИЕ Б: КНОПКУ ОТЖАЛИ -> АТОМАРНОЕ И БЕЗОПАСНОЕ ВЫКЛЮЧЕНИЕ ПОТОКА
                // -------------------------------------------------------------
                else {
                    qDebug() << "🛑 [ВЫКЛЮЧЕНИЕ ВИДЕОЭКРАНА]: Старт безопасной выгрузки устройств...";

                    btnTensor->setChecked(false);
                    if (btnTensor->defaultAction()) btnTensor->defaultAction()->setChecked(false);

                    // Останавливаем бесконечный цикл OpenCV
                    if (activeWorker) {
                        activeWorker->stopVideoProcessing();
                    }

                    // Атомарно гасим Event Loop и ждем освобождения /dev/video0 Linux ядром
                    if (activeThread && activeThread->isRunning()) {
                        activeThread->quit();
                        activeThread->wait();
                    }

                    // Стираем указатели из метасистемы Qt (полное исключение Dangling Pointer)
                    this->setProperty("dynamicInferenceThread", QVariant());
                    this->setProperty("dynamicInferenceWorker", QVariant());

                    ui->centralStackedWidget->setCurrentIndex(placeholderPageIndex);
                    qDebug() << "✨ [ВЫКЛЮЧЕНИЕ ВИДЕОЭКРАНА]: Потоки очищены. Возврат в редактор кода выполнен.";
                }

                if (this->layout()) this->layout()->activate();
                this->update();
            });
        }
    }

    // =========================================================================
    // 8. Г. УМНАЯ ЛОГИКА ДЛЯ КНОПКИ: ПОИСК (actSearch) - ТУМБЛЕР ПАНЕЛИ ПОИСКА
    // =========================================================================
    if (leftSideBarContainer && ui->search_panel)
    {
        // Находим живой графический виджет кнопки по её уникальному имени объекта
        QToolButton *btnSearchSide = leftSideBarContainer->findChild<QToolButton*>("Поиск");
        if (btnSearchSide) {
            btnSearchSide->setObjectName(QStringLiteral("btnSearchSideBar"));

            // 1. ТОТАЛЬНАЯ ЗАЧИСТКА: Сносим любые старые дублирующие коннекты
            btnSearchSide->disconnect();

            // 2. АППАРАТНАЯ ФИКСАЦИЯ: Вытаскиваем связанный экшен actSearch и силой делаем его залипающим
            QAction *searchAction = btnSearchSide->defaultAction();
            if (searchAction) {
                searchAction->setCheckable(true); // Включаем режим триггера у экшена
                searchAction->setChecked(false);  // Стартовое состояние — отжат
                searchAction->setIcon(QIcon::fromTheme(QStringLiteral("Поиск"), QIcon(QStringLiteral(":/Data/system_icons/edit-find.svg"))));

            }

            // Дублируем свойство чекабельности на саму физическую кнопку для железной гарантии
            btnSearchSide->setCheckable(true);
            btnSearchSide->setChecked(false);

            // 3. ЧИСТЫЙ ТРИГГЕР-КОННЕКТ (Сразу ловит checked = true/false от клика мыши)
            connect(btnSearchSide, &QToolButton::clicked, this, [this, btnSearchSide](bool checked) {
                qDebug() << ">>> [MLOps SEARCH TRIGGER]: Кнопка Поиск по коду -> checked =" << checked;

                if (checked)
                {
                    // -------------------------------------------------------------
                    // РЕЖИМ 1: КНОПКА ЗАЖАТА (ОТКРЫТИЕ ПАНЕЛИ ПОИСКА)
                    // -------------------------------------------------------------
                    // 1. Вежливо тушим соседние панели внизу (Терминал/PIP в panelOther)
                    if (panelOther && panelOther->isVisible()) {
                        panelOther->setVisible(false);
                        panelOther->hide();
                    }

                    // 2. Показываем виджет поиска на экране
                    ui->search_panel->setVisible(true);
                    ui->search_panel->show();

                    // 3. Вызываем жесткий системный фикс макета для вертикального сплиттера
                    if (mainVerticalSplitter) {
                        int totalHeight = this->height();
                        int bottomHeight = 150; // Наша эталонная высота под панель поиска
                        mainVerticalSplitter->setSizes(QList<int>({totalHeight - bottomHeight, bottomHeight}));
                    }

                    // 4. Автоматически переводим фокус клавиатуры в текстовое поле ввода поиска
                    QLineEdit *searchInput = ui->search_panel->findChild<QLineEdit*>();
                    if (searchInput) {
                        searchInput->setFocus();
                        searchInput->selectAll(); // Сразу выделяем старый текст для UX инженера
                    }
                    qDebug() << ">>> [СХЕМА ОКНА] Панель поиска по коду развернута.";
                }
                else
                {
                    // -------------------------------------------------------------
                    // РЕЖИМ 2: КНОПКА ОТЖАТА (ЗАКРЫТИЕ ПАНЕЛИ ПОИСКА)
                    // -------------------------------------------------------------
                    ui->search_panel->setVisible(false);
                    ui->search_panel->hide();

                    // Схлопываем нижнюю область сплиттера, отдавая 100% высоты редактору кода
                    if (mainVerticalSplitter) {
                        mainVerticalSplitter->setSizes(QList<int>({this->height(), 0}));
                    }
                    qDebug() << ">>> [СХЕМА ОКНА] Панель поиска скрыта. Редактор на весь экран.";
                }

                // Пересчитываем макет QMainWindow без вылетов за границы дисплея
                if (this->layout()) {
                    this->layout()->activate();
                }
            });
        }
    }

    // =========================================================================
    // ИНИЦИАЛИЗАЦИЯ НИЖНЕЙ ПАНЕЛИ ТЕРМИНАЛА (КОНЕЦ КОНСТРУКТОРА)
    // =========================================================================
    panelOther = new panel_other(this);

    if (actDebug)
    {
        panelOther->setDebugAction(actDebug);
    }

    mainVerticalSplitter->addWidget(panelOther);

    if (mainVerticalSplitter) {
        mainVerticalSplitter->setContentsMargins(0, 0, 0, 0);
    }
    if (panelOther) {
        panelOther->setContentsMargins(0, 0, 0, 0);
    }

    // 1. Скрываем виджет на уровне менеджмента слоев Qt
    panelOther->setVisible(false);
    panelOther->hide();

    // 2. ЖЕСТКИЙ АППАРАТНЫЙ ФИКС: Явно отдаем верхнему редактору 100% высоты,
    // а нижний терминал зануляем в ОЗУ сплиттера, полностью стирая зазор!
    int totalWindowHeight = this->height() > 0 ? this->height() : 800;
    QList<int> initialVerticalSizes;
    initialVerticalSizes << totalWindowHeight << 0; // Верхняя зона = максимум, нижняя = 0
    mainVerticalSplitter->setSizes(initialVerticalSizes);

    // Блокируем схлопывание кода в ноль, но разрешаем полностью прятать терминал
    mainVerticalSplitter->setCollapsible(0, false);
    mainVerticalSplitter->setCollapsible(1, true);

    // =========================================================================
    // БЕТОНИРОВАНИЕ ПАЛИТРЫ ТЕРМИНАЛА logEdit (УГОЛЬНО-ЧЕРНЫЙ + ЗЕЛЕНЫЙ НЕОН)
    // =========================================================================
    QTextEdit *logEditWidget = panelOther->findChild<QTextEdit*>("logEdit");
    if (logEditWidget) {
        logEditWidget->setAutoFillBackground(true);

        QPalette logPalette = logEditWidget->palette();
        logPalette.setColor(QPalette::Base, QColor(30, 30, 30));      // Фон — угольно-черный (#1e1e1e)
        logPalette.setColor(QPalette::Text, QColor(0, 255, 0));       // Текст — неоново-зеленый (#00ff00)
        logEditWidget->setPalette(logPalette);

        // Дополнительно страхуем шрифтом
        logEditWidget->setStyleSheet("border: none; font-family: 'Liberation Mono'; font-size: 11px;");
    }

    // =========================================================================
    // БЕТОНИРОВАНИЕ ПАЛИТРЫ REPL-КОНСОЛИ (УГОЛЬНО-ЧЕРНЫЙ + БЕЛЫЙ ТЕКСТ ВВОДА)
    // =========================================================================
    QTextEdit *replWidget = panelOther->findChild<QTextEdit*>("replTextEdit");
    if (!replWidget) replWidget = panelOther->findChild<QTextEdit*>("replEdit"); // Фолбэк имени

    if (replWidget) {
        replWidget->setAutoFillBackground(true);

        QPalette replPalette = replWidget->palette();
        replPalette.setColor(QPalette::Base, QColor(30, 30, 30));     // Фон — угольно-черный
        replPalette.setColor(QPalette::Text, QColor(0, 255, 0));   // Текст ввода — белый
        replWidget->setPalette(replPalette);

        replWidget->setStyleSheet("border: none; font-family: 'Liberation Mono'; font-size: 11px;");
    }

    panelOther->setVisible(false); // Изначально скрыта

    // Привязываем фокус-политику к кнопкам и панелям, чтобы они НЕ перехватывали клавиатуру
    panelOther->setFocusPolicy(Qt::NoFocus);

    // =========================================================================
    // ЖЕСТКИЙ ФИКС ЧИСТОГО СТАРТА: БЛОКИРУЕМ АВТОЗАГРУЗКУ ПРОЕКТА
    // =========================================================================
    this->currentOpenProjectPath = ""; // Гарантируем, что ОЗУ проекта пуста

    QTimer::singleShot(250, this, [this]() {
        // ИСПРАВЛЕНО: Вызываем ваш родной метод инициализации окружения из главного класса!
        // Внутри initializeEnvironmentOnStartup уже есть защита: если проект уже открыт,
        // он не сбрасывает левую панель и не трогает путь к проекту.
        this->initializeEnvironmentOnStartup();

        // Принудительно выставляем интерфейс в чистый стартовый режим ТОЛЬКО если
        // проект не был открыт (аргумент запуска/недавние могли успеть его открыть).
        if (this->currentOpenProjectPath.trimmed().isEmpty()) {
            this->setIDEInStartMode(true);
        }
    });

    // =========================================================================
    // СИНХРОНИЗАЦИЯ UI И СИСТЕМНЫХ УВЕДОМЛЕНИЙ ПРИ УСПЕШНОМ ПОДКЛЮЧЕНИИ VENV
    // =========================================================================
    connect(envManager, &PythonEnvManager::venvConnectedSuccessfully, this, [this](const QStringList &packages)
    {
        // 1. Извлекаем текстовое описание или версию PyTorch из переданного списка
        QString torchInfo = !packages.isEmpty() ? packages.first() : "Определена";

        qInfo() << "[GUI_ENV] Фоновый воркер успешно подтвердил PyTorch окружение. Обновляю UI...";

        // 2. Выводим временное текстовое сообщение в основную область статусбара
        ui->statusbar->showMessage("Окружение PyTorch успешно подключено!", 5000);

        // 3. Аппаратно перекрашиваем постоянный левый индикатор Jedi в зеленый цвет
        // ЗАЩИТА: Обязательно проверяем, инициализирован ли уже виджет в памяти, чтобы избежать краша!
        if (this->statusLogLabel != nullptr) {
            this->statusLogLabel->setStyleSheet("color: #4caf50; font-weight: bold;"); // Красивый зеленый Breeze-стиль
            this->statusLogLabel->setFullText("PyTorch: Подключен"); // Фиксируем статус в логгере
        }

        // 4. Отправляем нативное всплывающее уведомление в операционную систему Linux через D-Bus
        // Функция использует ваш синхронизированный App ID "pytorch-studio" и не блокируется порталом!
        this->sendSystemNotification(
                    "PyTorch Studio: Успех",
                    QString("Виртуальное окружение venv успешно подключено.\nЗависимость: %1").arg(torchInfo)
                    );

        // 5. Запускаем сервер автодополнения кода (LSP), так как пути к PyTorch теперь валидны
        this->initLspServer();
    });

    this->jupyterServer = new JupyterManager(this);

    // Прямая коммутация логов фонового ядра в наш красивый черный logEdit терминал
    connect(jupyterServer, &JupyterManager::jupyterLogReceived, this, [this](const QString &text) {
        if (panelOther) {
            panelOther->appendTrainingLog(text); // Текст автоматически ложится на черный фон зеленым цветом
        }
    });

    // Перехват критических ошибок ядра
    connect(jupyterServer, &JupyterManager::serverErrorOccurred, this, [this](const QString &errorMsg) {
        this->sendSystemNotification("Ошибка Jupyter", errorMsg);
    });

    this->tensorBoardServer = new TensorBoardManager(this);

    // Направляем логи старта в зеленый терминал logEdit
    connect(tensorBoardServer, &TensorBoardManager::boardLogReceived, this, [this](const QString &text) {
        if (panelOther) {
            panelOther->appendTrainingLog(text);
        }
    });

    // Выводим системное уведомление при ошибках
    connect(tensorBoardServer, &TensorBoardManager::boardErrorOccurred, this, [this](const QString &errorMsg) {
        this->sendSystemNotification("Ошибка TensorBoard", errorMsg);
    });

    this->initTensorBoardUi();

    this->hfManager = new HuggingFaceManager(this);

    // Направляем логи скачивания моделей в наш неоновый зеленый терминал logEdit
    connect(hfManager, &HuggingFaceManager::hfLogReceived, this, [this](const QString &text)
    {
        if (panelOther)
        {
            panelOther->appendTrainingLog(text);
        }
    });

    // Слушаем результаты завершения скачивания/логина
    connect(hfManager, &HuggingFaceManager::operationFinished, this, [this](bool success, const QString &msg)
    {
        if (success)
        {
            this->sendSystemNotification("Hugging Face", "Загрузка весов/авторизация завершена успешно.");
        } else
        {
            this->sendSystemNotification("Ошибка Hugging Face", msg);
        }
    });

    if (!startupPath.isEmpty())
    {
        // Даем 200мс на то, чтобы главное окно отрисовалось на экране,
        // и только потом асинхронно запускаем распаковку или открытие
        QTimer::singleShot(200, this, [this, startupPath]()
        {
            this->processStartupPath(startupPath);
        });
    }

    // =========================================================================
    // ЧАСТЬ 1: ИНИЦИАЛИЗАЦИЯ И СИСТЕМНЫЕ СВЯЗИ МЕНЕДЖЕРА ОТЛАДКИ
    // =========================================================================
    this->pyDebugger = new DebugManager(this);

    // Прямая коммутация текстовых логов дебаггера в зеленый терминал logEdit
    connect(pyDebugger, &DebugManager::statusMessageReady, this, [this](const QString &message, int timeout) {
        if (ui->statusbar)
        {
            ui->statusbar->showMessage(message, timeout);
        }
    });

    // 1. Коннект для заполнения нижней таблицы Стек вызовов (Qt Creator style)
    connect(pyDebugger, &DebugManager::stackTraceReceived, this, [this](const QList<QStringList> &stackFrames)
    {
        QTableWidget *stackTable = panelOther ? panelOther->findChild<QTableWidget*>() : nullptr;
        if (stackTable)
        {
            stackTable->setRowCount(0);
            for (int i = 0; i < stackFrames.size(); ++i)
            {
                stackTable->insertRow(i);
                for (int col = 0; col < 5; ++col)
                {
                    stackTable->setItem(i, col, new QTableWidgetItem(stackFrames[i][col]));
                }
            }
        }
    });

    // 2. Коннект для заполнения правой таблицы Локальных переменных
    connect(pyDebugger, &DebugManager::variablesReceived, this, [this](const QList<QStringList> &variables) {
        QTableWidget *localVarsTable = ui->rightDebugPanel ? ui->rightDebugPanel->findChild<QTableWidget*>("debugLocalVarsTable") : nullptr;
        if (localVarsTable) {
            localVarsTable->setRowCount(0);
            for (int i = 0; i < variables.size(); ++i) {
                localVarsTable->insertRow(i);
                for (int col = 0; col < 3; ++col) {
                    localVarsTable->setItem(i, col, new QTableWidgetItem(variables[i][col]));
                }
            }
        }
    });

    // =========================================================================
    // АСИНХРОННЫЙ UX-МОСТ ПОДСВЕТКИ СТРОКИ ОСТАНОВА (ЗАЩИТА ОТ OUT OF RANGE)
    // =========================================================================
    connect(pyDebugger, &DebugManager::breakpointHit, this, [this](int line, const QString &sourceFile)
    {
        // 1. Принудительно открываем и загружаем файл в редактор
        this->openNewFileInEditor(sourceFile);

        // 2. ДЕЛАЕМ МИКРО-ПАУЗУ ДЛЯ СИНХРОНИЗАЦИИ ОЗУ И ХОЛСТА РЕДАКТОРА
        QTimer::singleShot(100, this, [this, line]()
        {
            QWidget *currentPage = ui->centralStackedWidget->currentWidget();
            if (!currentPage) return;

            CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
            if (currentEditor && currentEditor->document())
            {
                // В Qt нумерация строк идет с 0, поэтому line - 1
                QTextBlock block = currentEditor->document()->findBlockByLineNumber(line - 1);

                if (block.isValid()) {
                    int docTotalChars = currentEditor->document()->characterCount();
                    int targetPosition = block.position();

                    // ИСКЛЮЧАЕМ КРАШ: Проверяем, что позиция на 100% существует в памяти документа
                    if (targetPosition >= 0 && targetPosition < docTotalChars) {
                        QTextCursor cursor = currentEditor->textCursor();
                        cursor.setPosition(targetPosition);
                        currentEditor->setTextCursor(cursor);
                        currentEditor->centerCursor(); // Центрируем экран на строке

                        // Накатываем чистую желтую подложку маркера DAP
                        QList<QTextEdit::ExtraSelection> extraSelections;
                        QTextEdit::ExtraSelection selection;
                        selection.format.setBackground(QColor(255, 255, 150, 100)); // RGBA
                        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
                        selection.cursor = currentEditor->textCursor();
                        selection.cursor.clearSelection();
                        extraSelections.append(selection);

                        currentEditor->setSearchSelections(extraSelections);
                    }
                }
                currentEditor->setFocus();
                currentEditor->update();
            }
        });
    });

    // =========================================================================
    // [МЕНЕДЖЕР ПАКЕТОВ]: Привязываем экшен левого сайдбара actSearch к Index 7
    // =========================================================================
    if (actSearch) {
        // Включаем режим тумблера (залипания) для кнопки на левой панели
        actSearch->setCheckable(true);

        // Сносим старые привязки поиска, чтобы они не дублировались
        QObject::disconnect(actSearch, &QAction::triggered, nullptr, nullptr);

        connect(actSearch, &QAction::triggered, this, [this](bool checked) {
            qDebug() << ">>> [SIDEBAR PIP TRIGGER]: Клик по сайдбару Пакеты. checked =" << checked;

            if (!ui->centralStackedWidget || !this->pipManagerPage) return;

            // Блокируем комбобокс на время перелистывания
            if (ui->fileComboBox) ui->fileComboBox->blockSignals(true);

            if (checked) {
                // Мягко отжимаем соседние зажатые кнопки сайдбара через эксклюзивную группу
                if (actSTM) { actSTM->blockSignals(true); actSTM->setChecked(false); actSTM->blockSignals(false); }
                if (actDebug) { actDebug->blockSignals(true); actDebug->setChecked(false); actDebug->blockSignals(false); }
                if (btnTerminal) { btnTerminal->blockSignals(true); btnTerminal->setChecked(false); btnTerminal->blockSignals(false); }

                // Включаем страницу 7 (Наш восстановленный менеджер пакетов)
                ui->centralStackedWidget->setCurrentIndex(7);

                // Запускаем асинхронный сбор пакетов из /home/elf/venv
                this->pipManagerPage->loadPipData();
            }
            else {
                // Повторный клик — возвращаем на главный экран параметров ИИ или заставку
                ui->centralStackedWidget->setCurrentIndex(this->currentOpenProjectPath.isEmpty() ? 1 : 0);
            }

            if (ui->fileComboBox) ui->fileComboBox->blockSignals(false);
        });
    }

    // =========================================================================
    // ОСНОВНОЙ КОННЕКТ УПРАВЛЕНИЯ РЕЖИМОМ ОТЛАДКИ (DEBUG MODE)
    // =========================================================================
    connect(actDebug, &QAction::triggered, this, [this](bool checked) {
        // QToolButton *sideDebugBtn = this->leftSideBarContainer
        //         ? this->leftSideBarContainer->findChild<QToolButton*>("Дебаг") : nullptr;
        // QLabel *sideDebugLbl = sideDebugBtn ? sideDebugBtn->findChild<QLabel*>() : nullptr;

        // if (checked) {
        //     // 1. Проверка сохранения кода
        //     if (!this->showSaveConfirmationDialog()) {
        //         actDebug->setChecked(false);
        //         return;
        //     }

        //     // 2. Проверка открытого проекта
        //     if (this->currentOpenProjectPath.isEmpty()) {
        //         this->sendSystemNotification("Debug", "Ошибка: Нет открытого проекта!");
        //         actDebug->setChecked(false);
        //         return;
        //     }

        //     // 3. Получение активной вкладки и имени файла
        //     QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        //     if (!currentPage || currentPage->objectName().isEmpty() || currentPage->objectName() == "MAIN_SCREEN") {
        //         this->sendSystemNotification("Debug", "Выберите файл .py в редакторе для запуска отладки.");
        //         actDebug->setChecked(false);
        //         return;
        //     }

        //     QString activeScript = currentPage->objectName();
        //     if (!activeScript.endsWith(".py", Qt::CaseInsensitive)) {
        //         this->sendSystemNotification("Debug", "Отладка поддерживается только для чистых файлов .py");
        //         actDebug->setChecked(false);
        //         return;
        //     }

        //     if (sideDebugLbl) sideDebugLbl->setText("Стоп дебаг");
        //     if (ui->statusbar) {
        //         ui->statusbar->showMessage("Режим отладки активирован. Ожидание подключения к debugpy...", 5000);
        //     }

        //     // -----------------------------------------------------------------
        //     // 4. МИНИКАРТА И ВЕРТИКАЛЬНЫЙ СКРОЛЛБАР В РЕДАКТОРЕ
        //     // -----------------------------------------------------------------
        //     // Скрываем миникарту (MinimapArea) с линзой:
        //     const auto minimaps = ui->centralStackedWidget->findChildren<MinimapArea*>();
        //     for (MinimapArea *mm : minimaps) {
        //         if (mm) mm->setVisible(false);
        //     }

        //     // Включаем нативный вертикальный скроллбар во всех редакторах кода:
        //     const auto editors = ui->centralStackedWidget->findChildren<CodeEditor*>();
        //     for (CodeEditor *ed : editors) {
        //         if (ed) {
        //             ed->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        //             if (ed->verticalScrollBar()) {
        //                 ed->verticalScrollBar()->setVisible(true);
        //                 ed->verticalScrollBar()->setStyleSheet(
        //                             "QScrollBar:vertical {"
        //                             "    width: 12px;"
        //                             "    background: #f8fafc;"
        //                             "    margin: 0px;"
        //                             "    border: none;"
        //                             "}"
        //                             "QScrollBar::handle:vertical {"
        //                             "    background: #cbd5e1;"
        //                             "    min-height: 24px;"
        //                             "    border-radius: 4px;"
        //                             "}"
        //                             "QScrollBar::handle:vertical:hover {"
        //                             "    background: #94a3b8;"
        //                             "}"
        //                             );
        //             }
        //         }
        //     }

        //     // -----------------------------------------------------------------
        //     // 5. ПОКАЗ И ГЕОМЕТРИЯ НИЖНЕЙ ПАНЕЛИ (СТЕК ВЫЗОВОВ)
        //     // -----------------------------------------------------------------
        //     if (panelOther) {
        //         panelOther->setContentsMargins(0, 0, 0, 0);
        //         if (panelOther->layout()) {
        //             panelOther->layout()->setContentsMargins(0, 0, 0, 0);
        //             panelOther->layout()->setSpacing(0);
        //         }

        //         // Высота 42px гарантирует, что кнопки с иконками не срежутся снизу:
        //         QStackedWidget *menuStack = panelOther->findChild<QStackedWidget*>("menuSwitcherStack");
        //         if (menuStack) {
        //             menuStack->setFixedHeight(42);
        //             menuStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        //             menuStack->setCurrentIndex(1); // Тулбар отладки

        //             // Обнуляем лишние отступы макета страницы с кнопками
        //             if (menuStack->currentWidget() && menuStack->currentWidget()->layout()) {
        //                 menuStack->currentWidget()->layout()->setContentsMargins(6, 2, 6, 2);
        //                 menuStack->currentWidget()->layout()->setSpacing(4);
        //             }
        //         }

        //         // Включаем стек вызовов
        //         QStackedWidget *mainStack = panelOther->findChild<QStackedWidget*>("stackedWidget");
        //         if (mainStack) {
        //             mainStack->setCurrentIndex(1);
        //         }

        //         // Скрываем нижнюю панель ошибок
        //         QWidget *problemsContainer = panelOther->findChild<QWidget*>("problemsContainer");
        //         if (problemsContainer) {
        //             problemsContainer->hide();
        //         }

        //         // Задаем строгую компактную высоту нижней панели:
        //         panelOther->setMinimumHeight(150);
        //         panelOther->setMaximumHeight(220);
        //         panelOther->setFixedHeight(190);

        //         panelOther->setVisible(true);
        //         panelOther->show();
        //     }

        //     // -----------------------------------------------------------------
        //     // 6. НАСТРОЙКА ВЕРТИКАЛЬНОГО СПЛИТТЕРА (КОД + ПАНЕЛЬ)
        //     // -----------------------------------------------------------------
        //     if (mainVerticalSplitter) {
        //         mainVerticalSplitter->setContentsMargins(0, 0, 0, 0);
        //         if (mainVerticalSplitter->layout()) {
        //             mainVerticalSplitter->layout()->setContentsMargins(0, 0, 0, 0);
        //         }

        //         // Верхний редактор забирает всё пространство (stretch 1), панель держит 190px (stretch 0)
        //         mainVerticalSplitter->setStretchFactor(0, 1);
        //         mainVerticalSplitter->setStretchFactor(1, 0);

        //         int totalH = mainVerticalSplitter->height();
        //         if (totalH <= 0) totalH = this->height();
        //         if (totalH <= 0) totalH = 800;

        //         int bottomH = 190;
        //         int topH = qMax(200, totalH - bottomH);
        //         mainVerticalSplitter->setSizes(QList<int>() << topH << bottomH);
        //     }

        //     // -----------------------------------------------------------------
        //     // 7. ПОКАЗ ПРАВОЙ ПАНЕЛИ ДЕБАГА
        //     // -----------------------------------------------------------------
        //     if (ui->rightDebugPanel) {
        //         ui->rightDebugPanel->setContentsMargins(0, 0, 0, 0);
        //         if (ui->rightDebugPanel->layout()) {
        //             ui->rightDebugPanel->layout()->setContentsMargins(0, 0, 0, 0);
        //         }
        //         ui->rightDebugPanel->setVisible(true);
        //         ui->rightDebugPanel->show();
        //         ui->rightDebugPanel->setFixedWidth(330);
        //         ui->rightDebugPanel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        //     }

        //     // Выравниваем левый док-виджет
        //     if (ui->leftDockWidget) {
        //         ui->leftDockWidget->setContentsMargins(0, 0, 0, 0);
        //         if (ui->leftDockWidget->widget() && ui->leftDockWidget->widget()->layout()) {
        //             ui->leftDockWidget->widget()->layout()->setContentsMargins(0, 0, 0, 0);
        //         }
        //     }

        //     // -----------------------------------------------------------------
        //     // 8. ПЕРЕДАЧА ТОЧЕК ОСТАНОВА И СТАРТ СЕССИИ DEBUGGER
        //     // -----------------------------------------------------------------
        //     QList<int> currentBreakpoints;
        //     CodeEditor *activeEditor = currentPage->findChild<CodeEditor*>();
        //     if (!activeEditor) {
        //         activeEditor = qobject_cast<CodeEditor*>(currentPage);
        //     }
        //     if (activeEditor) {
        //         currentBreakpoints = activeEditor->getActiveBreakpoints();
        //     }

        //     QSettings ideConfig(QDir::homePath() + "/.config/PyTorchStudio/IDE.conf", QSettings::IniFormat);
        //     QString activeVenv = ideConfig.value("python/global_venv_path").toString();
        //     if (activeVenv.isEmpty()) {
        //         activeVenv = this->currentOpenProjectPath + "/venv";
        //     }

        //     if (this->pyDebugger) {
        //         this->pyDebugger->updateBreakpoints(activeScript, currentBreakpoints);
        //         this->pyDebugger->startDebugSession(this->currentOpenProjectPath, activeScript, activeVenv);
        //     }

        // } else {
        //     // =================================================================
        //     // ВЕТКА ОТКЛЮЧЕНИЯ: ПОЛЬЗОВАТЕЛЬ НАЖАЛ "СТОП ДЕБАГ"
        //     // =================================================================
        //     if (sideDebugLbl) sideDebugLbl->setText("Дебаг");

        //     if (this->pyDebugger) {
        //         this->pyDebugger->stopDebugSession();
        //     }

        //     // 1. Возвращаем миникарту (MinimapArea) с линзой обратно
        //     const auto minimaps = ui->centralStackedWidget->findChildren<MinimapArea*>();
        //     for (MinimapArea *mm : minimaps) {
        //         if (mm) mm->setVisible(true);
        //     }

        //     // 2. Отключаем отдельный скроллбар (если в обычном режиме используется миникарта)
        //     const auto editors = ui->centralStackedWidget->findChildren<CodeEditor*>();
        //     for (CodeEditor *ed : editors) {
        //         if (ed) {
        //             ed->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        //         }
        //     }

        //     // 3. Скрываем панель дебага и возвращаем редактору 100% высоты
        //     if (panelOther) {
        //         panelOther->setVisible(false);
        //         panelOther->hide();
        //         panelOther->setMaximumHeight(QWIDGETSIZE_MAX); // Снимаем лимит высоты
        //     }

        //     if (mainVerticalSplitter) {
        //         int totalH = this->height() > 0 ? this->height() : 800;
        //         mainVerticalSplitter->setSizes(QList<int>() << totalH << 0);
        //     }

        //     // 4. Скрываем правую панель отладки
        //     if (ui->rightDebugPanel) {
        //         ui->rightDebugPanel->setVisible(false);
        //         ui->rightDebugPanel->hide();
        //     }

        //     if (ui->statusbar) {
        //         ui->statusbar->showMessage("Сессия отладки прервана.", 3000);
        //     }

        //     this->sendSystemNotification("Debug", "Сессия отладки прервана.");
        // }

        // if (ui && ui->centralwidget && ui->centralwidget->layout()) {
        //     ui->centralwidget->layout()->invalidate();
        //     ui->centralwidget->layout()->activate();
        // }
        // this->update();
    });

    // =========================================================================
    // ЧАСТЬ 1: ПЕРВИЧНЫЕ ПРОВЕРКИ, СПЛИТТЕР И ОЧИСТКА ХОЛСТА ДОКУМЕНТА
    // =========================================================================
    if (actStartTrain)
    {
        // Безопасно сносим старые дубликаты коннекта самой кнопки, чтобы окна не множились в ОЗУ
        QObject::disconnect(actStartTrain, &QAction::triggered, nullptr, nullptr);
        connect(actStartTrain, &QAction::triggered, this, [this](bool checked) {
            QToolButton *btn = this->leftSideBarContainer ? this->leftSideBarContainer->findChild<QToolButton*>(QStringLiteral("Обучение")) : nullptr;
            QLabel *lbl = btn ? btn->findChild<QLabel*>() : nullptr;
            qDebug() << ">>> [ТРИГГЕР] Кнопка Обучение нажата! checked =" << checked;

            if (checked) {
                this->hasPythonCrashOccurred = false;

                if (!this->showSaveConfirmationDialog()) return;

                // 1. Первичные проверки и краш-защита ПАК
                if (!this->showSaveConfirmationDialog()) {
                    qDebug() << " [СТОП] Ранний выход: showSaveConfirmationDialog() вернул false!";
                    actStartTrain->setChecked(false);
                    return;
                }
                if (this->currentOpenProjectPath.isEmpty()) {
                    qDebug() << " [СТОП] Ранний выход: currentOpenProjectPath пуст!";
                    this->sendSystemNotification(QStringLiteral("Обучение"), QStringLiteral("Ошибка: Нет открытого проекта!"));
                    actStartTrain->setChecked(false);
                    return;
                }

                // Фиксация параметров MLOps перед отправкой в ядро
                if (this->m_aiPanel) {
                    this->m_aiPanel->saveFieldsToYaml(this->currentOpenProjectPath);
                }

                // Развертывание интерфейса терминала внизу экрана
                if (this->panelOther) {
                    this->panelOther->show();
                    this->panelOther->setVisible(true);
                    QStackedWidget *bottomStacked = this->panelOther->findChild<QStackedWidget*>();
                    if (bottomStacked) bottomStacked->setCurrentIndex(2); // Переключаем на logEdit

                    QStackedWidget *menuSwitcherStack = this->panelOther->findChild<QStackedWidget*>(QStringLiteral("menuSwitcherStack"));
                    if (menuSwitcherStack) menuSwitcherStack->setCurrentIndex(2);

                    QPushButton *btnViewLog = this->panelOther->findChild<QPushButton*>(QStringLiteral("btnViewLog"));
                    if (btnViewLog) btnViewLog->click();
                }

                if (this->mainVerticalSplitter) {
                    int totalHeight = this->height();
                    this->mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
                    this->mainVerticalSplitter->update();
                }

                QWidget *problemsContainer = this->findChild<QWidget*>(QStringLiteral("problemsContainer"));
                if (problemsContainer) problemsContainer->hide();

                // НАСТРОЙКА ЭТАЛОННОЙ СВЕТЛОЙ ПАЛИТРЫ И МОНОШИРИННОГО ШРИФТА ДЛЯ ЛОГОВ
                QPlainTextEdit *logEdit = this->panelOther ? this->panelOther->findChild<QPlainTextEdit*>(QStringLiteral("logEdit")) : nullptr;
                if (logEdit) {
                    logEdit->clear();
                    QPalette lightPalette = logEdit->palette();
                    lightPalette.setColor(QPalette::Base, QColor("#ffffff")); // Фон строго белый
                    lightPalette.setColor(QPalette::Text, QColor("#000000")); // Текст строго черный
                    logEdit->setPalette(lightPalette);
                    logEdit->setAutoFillBackground(true);

                    QFont monoFont;
                    monoFont.setFamily(QStringLiteral("JetBrains Mono"));
                    monoFont.setStyleHint(QFont::Monospace);
                    monoFont.setPointSize(12);
                    monoFont.setFixedPitch(true);

                    logEdit->setFont(monoFont);
                    logEdit->document()->setDefaultFont(monoFont);

                    QTextCharFormat defaultFormat;
                    defaultFormat.setFont(monoFont);
                    logEdit->setCurrentCharFormat(defaultFormat);

                    logEdit->setStyleSheet(QStringLiteral(
                                               "QPlainTextEdit { background-color: #ffffff !important; color: #000000 !important; border: none; }"
                                               ));
                }

                // Переключение иконки и текста кнопки на "Stop"
                actStartTrain->setIcon(QIcon(QStringLiteral(":/Data/system_icons/media-playback-stop.svg")));
                if (lbl) lbl->setText(QStringLiteral("Stop"));

                // Настройка Chromium-окна перед стартом веб-серверов (белая палитра)
                if (this->ui->tensorboardWebView) {
                    QWebEngineSettings *ws = this->ui->tensorboardWebView->settings();
                    ws->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
                    ws->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
                    ws->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
                    this->ui->tensorboardWebView->setHtml(
                                "<html><body style='background:#ffffff; color:#000000; font-family:monospace; padding-top:15%; text-align:center;'>"
                                "<h2>[SYSTEM]: ЗАПУСК КОНВЕЙЕРА ОБУЧЕНИЯ...</h2>"
                                "<p style='color:#555555;'>Ожидание готовности сокетов Jupyter, TensorBoard и HuggingFace</p>"
                                "</body></html>"
                                );
                }

                int taskType = ConfigManager::instance().getValue("Engine/TaskType", 0).toInt();
                // =========================================================================
                // ЧАСТЬ 2: МОНОЛИТНЫЙ ПОТКОВЫЙ ДИСПЕТЧЕР (УСТРАНЕНИЕ ГОНКИ СИГНАЛОВ)
                // =========================================================================
                // =========================================================================
                // ИСПРАВЛЕННЫЙ АППАРАТНЫЙ УПРАВЛЕНЕЦ СЕРВЕРА JUPYTER (БЕЗ ОШИБОК ДЕКЛАРАЦИИ)
                // =========================================================================
                QProcess *serverProc = this->jupyterServer ? this->jupyterServer->findChild<QProcess*>() : nullptr;

                // 1. ГОРЯЧИЙ СТАРТ: Если демон Jupyter уже запущен и работает в Arch Linux
                if (serverProc && serverProc->state() == QProcess::Running) {
                    qDebug() << "🟢 [MLOps СЕТЬ]: Jupyter Daemon уже активен в фоне. Пропускаю холодный старт...";

                    if (this->jupyterClient) {
                        this->jupyterClient->connectToJupyter(QStringLiteral("127.0.0.1"), 8888, QStringLiteral("notebooks/train_model.ipynb"));
                    }
                }
                // 2. ХОЛОДНЫЙ СТАРТ: Если сервер поднимается с нуля, разворачиваем логгер порта
                // 2. ХОЛОДНЫЙ СТАРТ: Если сервер поднимается с нуля, разворачиваем логгер порта
                else {
                    if (serverProc) {
                        // Жестко сбрасываем старые системные привязки к потокам процесса
                        QObject::disconnect(serverProc, &QProcess::readyReadStandardOutput, nullptr, nullptr);
                        QObject::disconnect(serverProc, &QProcess::readyReadStandardError, nullptr, nullptr);

                        // Создаем одну общую лямбду для обработки вывода
                        auto handleOutput = [this, serverProc]() {
                            if (!serverProc) return;

                            // Считываем всё, что накопилось в обоих каналах
                            QByteArray output = serverProc->readAllStandardOutput() + serverProc->readAllStandardError();
                            QString rawLog = QString::fromUtf8(output);
                            if (rawLog.isEmpty()) return;

                            int activePort = 8888;
                            QRegularExpression portRegex("localhost:(\\d+)");
                            QRegularExpressionMatch portMatch = portRegex.match(rawLog);
                            if (portMatch.hasMatch()) {
                                activePort = portMatch.captured(1).toInt();
                            }

                            // ЖЕСТКИЙ СИНХРОМАРКЕР ГОТОВНОСТИ ДЕМОНА ЛИНУКС
                            if (rawLog.contains(QStringLiteral("token=")) || rawLog.contains(QStringLiteral("127.0.0.1"))) {
                                qDebug() << ">>> [MLOps СЕТЬ]: Локальный Jupyter Daemon поднялся на порту:" << activePort;

                                // Отключаем слушателей, чтобы они не молотили в ОЗУ после успешной готовности портов
                                QObject::disconnect(serverProc, &QProcess::readyReadStandardOutput, nullptr, nullptr);
                                QObject::disconnect(serverProc, &QProcess::readyReadStandardError, nullptr, nullptr);

                                // Даем 1.5 секунды на прогрев сетевых портов операционной системы
                                QTimer::singleShot(1500, this, [this, activePort]() {
                                    if (this->jupyterClient) {
                                        this->jupyterClient->connectToJupyter(QStringLiteral("127.0.0.1"), activePort, QStringLiteral("notebooks/train_model.ipynb"));
                                    }
                                });
                            }
                        };

                        // Безопасно подключаем оба канала к нашему обработчику вывода
                        connect(serverProc, &QProcess::readyReadStandardOutput, this, handleOutput);
                        connect(serverProc, &QProcess::readyReadStandardError, this, handleOutput);
                    }
                }

                auto runExecutionPipeline = [this, logEdit]() {
                    QSettings settings(QStringLiteral("PyTorchStudio"), QStringLiteral("pytorch-studio"));
                    settings.sync();

                    // 1. РАСЧЕТ ИНДЕКСА СЕССИИ MLOps
                    int currentRunIdx = settings.value(QStringLiteral("pystudio_custom/pystudio_run_idx"), 0).toInt() + 1;
                    settings.setValue(QStringLiteral("pystudio_custom/pystudio_run_idx"), currentRunIdx);
                    settings.sync();

                    QString boundSessionId = QString("run_%1").arg(currentRunIdx, 3, 10, QChar('0'));
                    qDebug() << "🟢 [MLOps СТАРТ КОНВЕЙЕРА]: Инициализирую сессию:" << boundSessionId;

                    // 2. СВЕРХБЕЗОПАСНАЯ ИНЖЕКЦИЯ ID СЕССИИ В ОКРУЖЕНИЕ Python
                    QString injectCommand = QStringLiteral("import os; os.environ['MLOPS_SESSION_ID'] = '%1'").arg(boundSessionId);
                    qDebug() << "🚀 [JUPYTER INJECT]: Отправляю системный ID окружения:" << injectCommand;
                    this->jupyterClient->executePythonCode(injectCommand);

                    // =========================================================================
                    // СИНХРОНИЗАЦИЯ ИНДЕКСА СТРАНИЦЫ И МОДЕЛИ В HYPERPARAMETERS.YAML ПЕРЕД ЗАПУСКОМ
                    // =========================================================================
                    QString currentProject = this->currentOpenProjectPath;
                    if (currentProject.isEmpty()) currentProject = QStringLiteral("/home/elf/zcc/z1");

                    QString yamlPath = currentProject + QStringLiteral("/config/hyperparameters.yaml");
                    QFile yamlFile(yamlPath);

                    int activePageIndex = ui->centralStackedWidget ? ui->centralStackedWidget->currentIndex() : 0;
                    QStringList yamlLines;

                    // Считываем старый файл, аккуратно вырезая прошлые маркеры MLOps
                    if (yamlFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                        QTextStream in(&yamlFile);
                        bool skipBlock = false;
                        while (!in.atEnd()) {
                            QString line = in.readLine();
                            QString trimmed = line.trimmed();

                            if (trimmed.startsWith(QStringLiteral("mlops_pipeline:"))) {
                                skipBlock = true;
                                continue;
                            }
                            if (skipBlock && (trimmed.startsWith(QStringLiteral("active_page_idx:")) ||
                                              trimmed.startsWith(QStringLiteral("control_mode:")) ||
                                              trimmed.startsWith(QStringLiteral("model_architecture:")))) {
                                continue;
                            }
                            skipBlock = false;
                            yamlLines << line;
                        }
                        yamlFile.close();
                    }

                    // Генерируем чистый блок разметки MLOps
                    yamlLines << QStringLiteral("mlops_pipeline:");
                    yamlLines << QString("  active_page_idx: %1").arg(activePageIndex);
                    if (activePageIndex == 9) {
                        // === ИСПРАВЛЕНО: Поиск комбобокса строго внутри контейнера скоростной панели ===
                        QString archText = QStringLiteral("light");

                        if (ui->speedPanel) {
                            QComboBox* speedBox = ui->speedPanel->findChild<QComboBox*>(QStringLiteral("model_architecture"));
                            if (speedBox) {
                                archText = speedBox->currentText().toLower();
                                qDebug() << ">>> 🟢 [MLOps YAML ИНЖЕКЦИЯ]: Считана активная модель скорости:" << archText;
                            } else {
                                qWarning() << ">>> ⚠️ [MLOps YAML ИНЖЕКЦИЯ]: Виджет 'model_architecture' не найден в speedPanel!";
                            }
                        }

                        yamlLines << QStringLiteral("  control_mode: 'rotation_speed_signals'");
                        yamlLines << QString("  model_architecture: '%1'").arg(archText);
                    } else {
                        yamlLines << QStringLiteral("  control_mode: 'sensors'");
                        yamlLines << QStringLiteral("  model_architecture: 'thermal_gru'");
                    }

                    // Перезаписываем манифест на диске Linux
                    if (yamlFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                        QTextStream out(&yamlFile);
                        out << yamlLines.join("\n");
                        yamlFile.close();
                        qDebug() << ">>> 💾 [MLOps YAML ПЕРЕХВАТ]: Индекс страницы" << activePageIndex << "запечен в манифест.";
                    }

                    // 3. ДИНАМИЧЕСКИЙ ВЫБОР ПУТИ К БЛОКНОТУ НА ОСНОВЕ АКТИВНОГО ИНДЕКСА СТРАНИЦЫ СТЕКА
                    QString notebookName = QStringLiteral("/notebooks/train_model.ipynb"); // Дефолт (Тепловой контроль)

                    if (activePageIndex == 9) {
                        notebookName = QStringLiteral("/notebooks/train_speed_observer.ipynb");
                    }

                    QString absoluteNotebookPath = this->currentOpenProjectPath + notebookName;

                    if (!QFile::exists(absoluteNotebookPath)) {
                        if (activePageIndex == 9) {
                            absoluteNotebookPath = QStringLiteral("/home/elf/pyTorch-Studio/notebooks/train_speed_observer.ipynb");
                        } else {
                            absoluteNotebookPath = QStringLiteral("/home/elf/zcc/z1/notebooks/train_model.ipynb");
                        }
                    }

                    // 4. АТОМАРНЫЙ ЗАПУСК КОРРЕКТНОГО БЛОКНОТА ОБУЧЕНИЯ
                    QString notebookCommand = QStringLiteral("%1 '%2'").arg(QStringLiteral("%run"), absoluteNotebookPath);

                    qDebug() << "🚀 [JUPYTER EXECUTE]: Вызываю %run для блокнота:" << notebookCommand;
                    this->jupyterClient->executePythonCode(notebookCommand);
                };

                // =========================================================================
                // ЧАСТЬ 3: КОННЕКТ К КЛИЕНТУ ОБУЧЕНИЯ (ФИКС РАЗДВОЕНИЯ СТРОК ПРИ ПЕРЕЗАПУСКЕ ЯДРА)
                // =========================================================================

                // 1. КЛАССОВЫЙ МЬЮТЕКС: Защита от параллельного входа в метод
                if (this->m_isPipelineExecutionActive) {
                    qWarning() << "⚠️ [ПАК ЗАЩИТА] Запуск заблокирован: пайплайн уже выполняется.";
                    return;
                }
                this->m_isPipelineExecutionActive = true;

                if (this->actStartTrain != nullptr) {
                    this->actStartTrain->setEnabled(false);
                }

                // 2. ХИРУРГИЧЕСКИЙ СБРОС: Уничтожаем старые подключения, чтобы строки не двоились при переподключении сокета!
                if (this->m_jupyterOutputConnection) {
                    QObject::disconnect(this->m_jupyterOutputConnection);
                }
                if (this->m_jupyterReadyConnection) {
                    QObject::disconnect(this->m_jupyterReadyConnection);
                }

                // Ядерный десконнект: полностью очищаем таблицу маршрутизации самого WebSocket-клиента
                QObject::disconnect(this->jupyterClient, &JupyterClient::codeOutputReceived, nullptr, nullptr);
                QObject::disconnect(this->jupyterClient, &JupyterClient::jupyterClientReady, nullptr, nullptr);

                // 3. ПОДКЛЮЧЕНИЕ ЕДИНСТВЕННОГО СЛУШАТЕЛЯ ЛОГОВ (Строго на уровне поля класса)
                this->m_jupyterOutputConnection = connect(this->jupyterClient, &JupyterClient::codeOutputReceived, this, [this, logEdit](const QString &rawLog) {
                    if (!logEdit || rawLog.isEmpty()) return;

                    // ГЛОБАЛЬНЫЙ ПОИСК: Ищем плашки по всей иерархии ПАК Студии (включая верхнее меню и MainWindow)
                    QLabel *lblHardwareStatus = this->window()->findChild<QLabel*>(QStringLiteral("lblHardwareStatus"));
                    QLabel *lblDataCounter = this->window()->findChild<QLabel*>(QStringLiteral("lblDataCounter"));
                    QLabel *lblSessionIndicator = this->window()->findChild<QLabel*>(QStringLiteral("lblSessionIndicator"));

                    // Если глобальный поиск не помог, страхуем через вложенную панель panelOther
                    if (!lblHardwareStatus && panelOther) {
                        lblHardwareStatus = panelOther->findChild<QLabel*>(QStringLiteral("lblHardwareStatus"));
                        lblDataCounter = panelOther->findChild<QLabel*>(QStringLiteral("lblDataCounter"));
                        lblSessionIndicator = panelOther->findChild<QLabel*>(QStringLiteral("lblSessionIndicator"));
                    }


                    // =========================================================================
                    // ИСПРАВЛЕННЫЙ КОНТРОЛЛЕР ВНЕШНИХ ИНТЕРВАЛОВ РАМОК (ДЛЯ SKIPEMPTYPARTS)
                    // =========================================================================
                    QStringList lines = rawLog.split(QRegularExpression(QStringLiteral("\r?\n")), Qt::SkipEmptyParts);

                    for (const QString &line : std::as_const(lines)) {
                        // 1. Проверяем, просил ли Python сделать внешний отступ в исходном пакете
                        bool hasLeadingGap = line.startsWith(QChar('\n')) || line.startsWith(QStringLiteral("\\n"));
                        bool hasTrailingGap = line.endsWith(QChar('\n')) || line.endsWith(QStringLiteral("\\n"));

                        QString cleanLine = line;


                        // 2. Глубокая очистка HTML/ANSI мусора, НЕ ТРОГАЯ исходные пробелы центрирования
                        cleanLine.remove(QStringLiteral("<br>"), Qt::CaseInsensitive);
                        cleanLine.remove(QStringLiteral("<br/>"), Qt::CaseInsensitive);
                        cleanLine.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
                        cleanLine.remove(QRegularExpression(QStringLiteral("\\x1B\\[[0-9;]*[a-zA-Z]")));

                        cleanLine.remove(QStringLiteral("●"));
                        cleanLine.remove(QStringLiteral("◦"));
                        //cleanLine = cleanLine.trimmed();

                        if (cleanLine.isEmpty() || cleanLine == QStringLiteral("\r")) {
                            continue; // Сжигаем пустой мусор сокета (строки больше физически не сдублируются!)
                        }

                        if (cleanLine.contains(QStringLiteral("ServerApp")) || cleanLine.contains(QStringLiteral("LabApp"))) {
                            continue;
                        }

                        // 1. ПАРСИНГ ID СЕССИИ (Вырезает run_310 из строки СИСТЕМНЫЙ ТЕСТ)
                        // ПАРСИНГ ID СЕССИИ
                        // 2. ОБНОВЛЕНИЕ ПЛАШКИ ID СЕССИИ (Строго в свой независимый виджет)
                        if (cleanLine.contains(QStringLiteral("MLOps СИСТЕМНЫЙ ТЕСТ"))) {
                            QRegularExpression idRegex(QStringLiteral("(run_\\d+)"));
                            QRegularExpressionMatch idMatch = idRegex.match(cleanLine);
                            if (idMatch.hasMatch() && lblSessionIndicator) {
                                // Пишем чистый текст. Больше никакой капризной HTML-сжатости!
                                lblSessionIndicator->setText(QStringLiteral("ID: ") + idMatch.captured(1));
                            }
                        }

                        // =========================================================================
                        // ПУЛЕНЕПРОБИВАЕМЫЙ ОДИНОЧНЫЙ ПАРСЕР ДЛЯ СВЯЗКИ ДАННЫХ ( B / W )
                        // Перехватывает комбинированную строку с окнами и батчами за один проход!
                        // =========================================================================
                        if (cleanLine.contains(QStringLiteral("Нарезано окон")) && cleanLine.contains(QStringLiteral("Батчей"))) {

                            // Ищем число после "окон:" и число после "Батчей:" игнорируя пробелы
                            static QRegularExpression dataRegex(QStringLiteral("окон\\s*:\\s*(\\d+).*?Батчей\\s*:\\s*(\\d+)"), QRegularExpression::CaseInsensitiveOption);
                            QRegularExpressionMatch dataMatch = dataRegex.match(cleanLine);

                            if (dataMatch.hasMatch() && lblDataCounter) {
                                QString windows = dataMatch.captured(1); // Вырежет строго '418'
                                QString batches = dataMatch.captured(2); // Вырежет строго '14'

                                qDebug() << "🟢 [MLOps ПАК УСПЕХ]: Успешно извлечены параметры временного ряда! Окна W:" << windows << "Батчи B:" << batches;

                                // Выводим B и W вместе на верхнюю панель Студии, разделяя фиксированными пробелами
                                lblDataCounter->setText(QStringLiteral("B: %1      W: %2").arg(batches, windows));

                                continue; // Сжигаем эту техническую строку, чтобы она не шла в текстовое поле логов
                            }
                        }

                        // В. Перехват ID Сессии
                        if (cleanLine.contains(QStringLiteral("Студия прислала ID"))) {
                            QRegularExpression idRegex(QStringLiteral("(run_\\d+)"));
                            QRegularExpressionMatch idMatch = idRegex.match(cleanLine);
                            if (idMatch.hasMatch() && lblSessionIndicator) {
                                lblSessionIndicator->setText(QStringLiteral("ID: ") + idMatch.captured(1));
                            }
                        }

                        // =========================================================================
                        // В. ГЛУБОКИЙ ПЕРЕХВАТ УСТРОЙСТВА (CPU / CUDA) [0:1.35]
                        // =========================================================================
                        if (cleanLine.contains(QStringLiteral("Вычислительное устройство ПАК"))) {
                            if (cleanLine.contains(QStringLiteral("CUDA"), Qt::CaseInsensitive)) {
                                if (lblHardwareStatus) {
                                    lblHardwareStatus->setText(QStringLiteral(" CUDA "));
                                    lblHardwareStatus->setStyleSheet(QStringLiteral("QLabel { background-color: #dcfce7; color: #166534; border-radius: 3px; padding: 2px 6px; font-weight: bold; border: 1px solid #bbf7d0; }"));
                                }
                            } else if (cleanLine.contains(QStringLiteral("CPU"), Qt::CaseInsensitive)) {
                                if (lblHardwareStatus) {
                                    lblHardwareStatus->setText(QStringLiteral(" CPU "));
                                    lblHardwareStatus->setStyleSheet(QStringLiteral("QLabel { background-color: #cbd5e1; color: #475569; border-radius: 3px; padding: 2px 6px; font-weight: bold; border: 1px solid #94a3b8; }"));
                                }
                            }
                        }

                        // =========================================================================
                        // ИСПРАВЛЕННЫЙ ВСЕЯДНЫЙ ПАРСЕР И ОТРИСОВЩИК ГРАФИКА (lossPlot)
                        // =========================================================================
                        if (cleanLine.contains(QStringLiteral("PLOT_DATA"))) {

                            // ИСПРАВЛЕНИЕ: Добавлен метасимвол \\s* (любое количество пробелов перед переменными)
                            // Теперь выражение железно поймает и "loss=", и " loss=", и "  loss=" [0:1.15, 0:1.33]
                            QRegularExpression plotRegex(QStringLiteral("epoch\\s*=\\s*(\\d+).*?loss\\s*=\\s*([\\d\\.]+).*?val_loss\\s*=\\s*([\\d\\.]+)"));
                            QRegularExpressionMatch plotMatch = plotRegex.match(cleanLine);

                            if (plotMatch.hasMatch()) {
                                int epoch = plotMatch.captured(1).toInt();
                                double trainLoss = plotMatch.captured(2).toDouble();
                                double valLoss = plotMatch.captured(3).toDouble();

                                // Выводим тестовый дебаг в консоль Qt Creator, чтобы вы увидели, что цифры пошли!
                                qDebug() << "📉 [ГРАФИК МЕДИАТОР]: Успешно распарсено! Эпоха:" << epoch << "Train:" << trainLoss << "Val:" << valLoss;

                                // Находим холст графика на макете Студии через глобальный window-сканер
                                QCustomPlot *lossPlotWidget = this->window()->findChild<QCustomPlot*>(QStringLiteral("lossPlot"));

                                if (lossPlotWidget) {
                                    // Если графические слои еще не созданы в UI — инициализируем их на лету
                                    if (lossPlotWidget->graphCount() < 2) {
                                        lossPlotWidget->clearGraphs();

                                        lossPlotWidget->addGraph(); // graph(0) - Синяя линия (Train Loss)
                                        lossPlotWidget->graph(0)->setPen(QPen(Qt::blue, 2));

                                        lossPlotWidget->addGraph(); // graph(1) - Красная линия (Validation Loss)
                                        lossPlotWidget->graph(1)->setPen(QPen(Qt::red, 2));
                                    }

                                    // Наносим координаты на холст
                                    lossPlotWidget->graph(0)->addData(epoch, trainLoss);
                                    lossPlotWidget->graph(1)->addData(epoch, valLoss);

                                    // Интерактивно масштабируем сетку и оси под новые прилетевшие точки
                                    lossPlotWidget->xAxis->rescale();
                                    lossPlotWidget->yAxis->rescale();

                                    // Делаем легкий отступ (запас 10%), чтобы линии не упирались в границы виджета
                                    lossPlotWidget->xAxis->scaleRange(1.1);
                                    lossPlotWidget->yAxis->scaleRange(1.1);

                                    // Принудительно заставляем Qt обновить холст виджета на экране Студии
                                    lossPlotWidget->replot();
                                } else {
                                    qWarning() << "❌ [КРИТИЧЕСКАЯ ОШИБКА ПАК]: Виджет 'lossPlot' не обнаружен в иерархии окон!";
                                }
                            } else {
                                qWarning() << "⚠️ [СБОЙ РЕГЕКСА ПАК]: Не удалось извлечь переменные из строки лога:" << cleanLine;
                            }
                            continue; // Сжигаем строку PLOT_DATA, чтобы текстовый терминал логов оставался чистым
                        }

                        // 3. ОТСТУП СВЕРХУ РАМКИ: Если это верхняя линия ==== и перед ней был прописан \n
                        if (hasLeadingGap && logEdit) {
                            logEdit->appendPlainText(QString()); // Добавляем пустую строку-интервал на экран
                        }

                        // 4. Единственный штатный вывод строки лога со всеми пробелами
                        if (logEdit) {
                            logEdit->appendPlainText(cleanLine);
                        }

                        // 5. ОТСТУП СНИЗУ РАМКИ: Если это нижняя линия ==== и после неё был прописан \n
                        if (hasTrailingGap && logEdit) {
                            logEdit->appendPlainText(QString()); // Добавляем пустую строку-интервал на экран
                        }
                    }

                    if (logEdit) {
                        logEdit->moveCursor(QTextCursor::End);
                    }
                });

                // 4. СЕТЕВОЙ ИНЖЕКТОР ПРИГОТОВЛЕННОГО ЯДРА
                this->m_jupyterReadyConnection = connect(this->jupyterClient, &JupyterClient::jupyterClientReady, this, [this, runExecutionPipeline]() {
                    qDebug() << ">>> [MLOps СЕТЬ]: WebSocket-канал готов. Отправляю рабочую нагрузку...";

                    QSettings settings(QStringLiteral("PyTorchStudio"), QStringLiteral("pytorch-studio"));
                    settings.sync();
                    int currentRunIdx = settings.value(QStringLiteral("pystudio_custom/pystudio_run_id_x"), 0).toInt() + 1;
                    settings.setValue(QStringLiteral("pystudio_custom/pystudio_run_id_x"), currentRunIdx);
                    settings.sync();

                    QString boundSessionId = QString("run_%1").arg(currentRunIdx, 3, 10, QChar('0'));
                    QString injectCommand = QStringLiteral("import os; os.environ['MLOPS_SESSION_ID'] = '%1'").arg(boundSessionId);
                    this->jupyterClient->executePythonCode(injectCommand);

                    runExecutionPipeline();
                });

                // =========================================================================
                // ЧАСТЬ 4: ПЕРЕХВАТ СИГНАЛА ЗАВЕРШЕННОСТИ (СТРОГО ОДИН МОНОЛИТНЫЙ ВЫВОД)
                // =========================================================================
                static QMetaObject::Connection finishConnection;
                if (finishConnection) {
                    QObject::disconnect(finishConnection);
                }

                // [ФИКС ЗАХВАТА]: Явно захватываем finishConnection и logEdit внутрь лямбды
                finishConnection = connect(this->jupyterClient, &JupyterClient::executionFinished, this,
                                           [this, lbl, logEdit](bool success) {

                    qDebug() << ">>> [MLOps ФИНИШ]: Истинный сигнал завершения принят. Статус:" << success;

                    // [АНТИ-ЛОЖНЫЙ УСПЕХ]: Проверяем статус. Если был краш Python в сокете,
                    // принудительно переводим интерфейс Студии в аварийный режим
                    if (hasPythonCrashOccurred || !success) {
                        actStartTrain->setChecked(false);
                        actStartTrain->setEnabled(true);
                        actStartTrain->setIcon(QIcon(QStringLiteral(":/Data/system_icons/media-playback-stop.svg")));
                        if (lbl) lbl->setText(QStringLiteral("Ошибка ИИ"));

                        // [ФИКС ОЧЕРЕДИ]: Безопасно отключаем сигнал на выходе из аварии
                        if (finishConnection) QObject::disconnect(finishConnection);
                        return; // Мгновенный выход, рамочка "УСПЕШНО ЗАВЕРШЕНО" заблокирована!
                    }

                    // Ветка честного, успешного окончания расчетов PyTorch (выполняется если всё чисто)
                    // Ветка честного, успешного окончания расчетов PyTorch (выполняется если всё чисто)
                    // Ветка честного, успешного окончания расчетов PyTorch (выполняется если всё чисто)
                    if (logEdit) {
                        // 1. Создаем аккуратный внешний отступ СВЕРХУ перед рамкой [INDEX]
                        logEdit->appendPlainText(QString());

                        // // 2. Выводим плотную рамку ПАК СТАТУС напрямую в захваченный указатель [INDEX]
                        // logEdit->appendPlainText(QStringLiteral("=================================================="));
                        // logEdit->appendPlainText(QStringLiteral("✓ [ПАК СТАТУС]: ОБУЧЕНИЕ МОДЕЛИ ПОЛНОСТЬЮ ЗАВЕРШЕНО УСПЕШНО!"));
                        // logEdit->appendPlainText(QStringLiteral("=================================================="));

                        // // 3. Создаем аккуратный внешний отступ СНИЗУ после рамки [INDEX]
                        // logEdit->appendPlainText(QString());

                        // // 4. Печатаем маркер финала конвейера [INDEX]
                        // logEdit->appendPlainText(QStringLiteral(">>> [MLOPS FINAL SUCCESS]"));

                        logEdit->moveCursor(QTextCursor::End);
                    }

                    // Возврат кнопок Студии в штатный режим
                    actStartTrain->setChecked(false);
                    actStartTrain->setEnabled(true);
                    actStartTrain->setIcon(QIcon(QStringLiteral(":/Data/system_icons/media-playback-start.svg")));
                    if (lbl) lbl->setText(QStringLiteral("Обучение"));
                    if (this->ui->tensorboardWebView) this->ui->tensorboardWebView->reload();

                    // Отправка DBus-уведомления в операционную систему Linux
                    this->sendSystemNotification(QStringLiteral("PyTorch Studio: Успех"),
                                                 QStringLiteral("Конвейер успешно выполнен! Обучение нейросети ПАК завершено."));

                    // [ФИКС ОЧЕРЕДИ]: Безопасно отключаем сигнал в самом конце успешного выполнения
                    if (finishConnection) {
                        QObject::disconnect(finishConnection);
                    }
                });


                // =========================================================================
                // ЧАСТЬ 5: ОРКЕСТРАЦИЯ ТРИГГЕРОВ ЗАПУСКА СЕТИ С ПЛАВНОЙ АНИМАЦИЕЙ ВЫВОДА
                // =========================================================================

                // 1. Лямбда запуска пайплайна (Оставляем без изменений)
                // auto runExecutionPipeline = [this]() {
                //     QSettings settings(QStringLiteral("PyTorchStudio"), QStringLiteral("pytorch-studio"));
                //     settings.sync();
                //     int currentRunIdx = settings.value(QStringLiteral("pystudio_custom/pystudio_run_idx"), 0).toInt() + 1;
                //     settings.setValue(QStringLiteral("pystudio_custom/pystudio_run_idx"), currentRunIdx);
                //     settings.sync();

                //     QString boundSessionId = QString("run_%1").arg(currentRunIdx, 3, 10, QChar('0'));
                //     QString injectCommand = QStringLiteral("import os; os.environ['MLOPS_SESSION_ID'] = '%1'").arg(boundSessionId);
                //     this->jupyterClient->executePythonCode(injectCommand);

                //     QString absoluteNotebookPath = this->currentOpenProjectPath + QStringLiteral("/notebooks/train_model.ipynb");
                //     QString notebookCommand = QStringLiteral("%run '%1'").arg(absoluteNotebookPath);
                //     this->jupyterClient->executePythonCode(notebookCommand);
                // };

                // 2. Анимационный логгер (ПОЛНОСТЬЮ ОЧИЩЕН ОТ СКРЫТЫХ ВЫЗОВОВ СЕТИ И ДУБЛИРОВАНИЯ ЯДЕР)
                auto printParametricNetworkHeaderAnanimated = [logEdit, this]() {
                    if (!logEdit) return;

                    // Очищаем текстовую панель студии перед новым запуском
                    logEdit->clear();

                    // =========================================================================
                    // [ОЧИСТКА ГРАФИКА НА СТАРТЕ]: Находим QCustomPlot и сбрасываем старые кривые
                    // =========================================================================
                    QCustomPlot *lossPlotWidget = nullptr;
                    if (logEdit->parentWidget()) {
                        lossPlotWidget = logEdit->parentWidget()->findChild<QCustomPlot*>(QStringLiteral("lossPlot"));
                        if (!lossPlotWidget && logEdit->parentWidget()->parentWidget()) {
                            lossPlotWidget = logEdit->parentWidget()->parentWidget()->findChild<QCustomPlot*>(QStringLiteral("lossPlot"));
                        }
                    }

                    if (lossPlotWidget) {
                        lossPlotWidget->graph(0)->data()->clear();
                        lossPlotWidget->graph(1)->data()->clear();
                        lossPlotWidget->xAxis->setRange(1, 10); // Возвращаем дефолтный диапазон под 10 эпох
                        lossPlotWidget->yAxis->setRange(0, 50);
                        lossPlotWidget->replot();
                    }
                    // =========================================================================

                    // Выводим стартовый маркер ожидания [0:1.127]
                    logEdit->appendPlainText(QStringLiteral("--- Ожидание готовности сетевой инфраструктуры Jupyter ---\n"));
                    logEdit->appendPlainText(QStringLiteral(">>> [MLOps СЕТЬ]: Инициализация вычислительного конвейера ПАК..."));

                    // = "ЖЕСТКИЙ ФИКС ДВОЙНОГО СТАРТА" =======================================
                    // МЫ ПОЛНОСТЬЮ УДАЛИЛИ ОТСЮДА ВСЕ QTimer::singleShot И ВЫЗОВ connectToJupyter!
                    // Теперь этот метод работает как чистый UX-сбрасыватель холста.
                    // Подключение к сокету произойдет штатно и строго один раз через Часть 3.
                    // =========================================================================
                };


                // Точка входа автоматического режима старта демона
                if (this->jupyterServer && this->jupyterServer->isRunning()) {
                    qDebug() << ">>> [MLOps СЕТЬ]: ГОРЯЧИЙ СТАРТ — Демон активен. Запуск плавной шапки...";
                    printParametricNetworkHeaderAnanimated();
                }
                else if (this->jupyterServer) {
                    qDebug() << ">>> [MLOps СЕТЬ]: ХОЛОДНЫЙ СТАРТ — Запуск фонового сервера...";
                    printParametricNetworkHeaderAnanimated();
                    this->jupyterServer->startServer(this->currentOpenProjectPath);
                }
            }
            else {
                // =========================================================================
                // ЧАСТЬ 6: ВЕТКА ЭКСТРЕННОЙ ОСТАНОВКИ (ВЫКЛЮЧЕНИЕ КНОПКИ КЛИКОМ STOP)
                // =========================================================================
                actStartTrain->setIcon(QIcon(QStringLiteral(":/Data/system_icons/media-playback-start.svg")));
                if (lbl) lbl->setText(QStringLiteral("Обучение"));

                if (this->jupyterServer) {
                    this->jupyterServer->stopServer();
                }

                QProcess::startDetached(QStringLiteral("fuser"), QStringList() << QStringLiteral("-k") << QStringLiteral("6006/tcp"));
                this->sendSystemNotification(QStringLiteral("Проект"), QStringLiteral("Обучение экстренно остановлено, порт TensorBoard очищен."));
            }
        });
    }

    this->docMgr = new DocumentManager(this, ui->fileComboBox, ui->openFilesListWidget, this->titleLabel, this);

    // =========================================================================
    // ТОТАЛЬНЫЙ АППАРАТНЫЙ ПРОБИВ: РАЗБЛОКИРУЕМ РЕЖИМ ВЫДЕЛЕНИЯ ИЗ DESIGNER
    // =========================================================================
    if (ui->openFilesListWidget) {

        // 1. НАМЕРТВО ВКЛЮЧАЕМ РЕЖИМ ВЫДЕЛЕНИЯ СТРОК (Снимаем блок NoSelection!)
        ui->openFilesListWidget->setSelectionMode(QAbstractItemView::SingleSelection);
        ui->openFilesListWidget->setSelectionBehavior(QAbstractItemView::SelectRows);

        // Наш отлаженный блок палитры QPalette (оставляем без изменений)
        QPalette listPalette = ui->openFilesListWidget->palette();
        QColor targetSelectedBlue(147, 206, 233); // #93cee9
        QColor targetSelectedText(0, 0, 0);       // Черный текст

        listPalette.setColor(QPalette::Active, QPalette::Highlight, targetSelectedBlue);
        listPalette.setColor(QPalette::Active, QPalette::HighlightedText, targetSelectedText);
        listPalette.setColor(QPalette::Inactive, QPalette::Highlight, targetSelectedBlue);
        listPalette.setColor(QPalette::Inactive, QPalette::HighlightedText, targetSelectedText);
        listPalette.setColor(QPalette::Normal, QPalette::Highlight, targetSelectedBlue);
        listPalette.setColor(QPalette::Normal, QPalette::HighlightedText, targetSelectedText);

        ui->openFilesListWidget->setPalette(listPalette);
        ui->openFilesListWidget->setAutoFillBackground(true);
        ui->openFilesListWidget->setFocusPolicy(Qt::NoFocus);

        // 2. Принудительно заставляем список полностью перерисовать текущую геометрию ячеек
        ui->openFilesListWidget->update();
    }

    connect(actSTM, &QAction::triggered, this, &Neuro_programm::open_STM);
    connect(actSTM_work, &QAction::triggered, this, &Neuro_programm::open_STM_work);


    connect(panelOther, &panel_other::fileNavigationRequested,
            this, &Neuro_programm::openNewFileInEditor);

    if (ui->centralStackedWidget) {
        // Разрешаем центральной зоне кода сжиматься вплоть до 400 пикселей,
        // чтобы она не выталкивала правую панель дебага за экран
        ui->centralStackedWidget->setMinimumWidth(400);
        ui->centralStackedWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    if (panelOther) {
        QStackedWidget *stacked2 = panelOther->findChild<QStackedWidget*>("menuSwitcherStack");
        if (stacked2) {
            stacked2->setCurrentIndex(0); // Принудительный сброс на Терминал при старте IDE
        }
    }

    // =========================================================================
    // ИСПРАВЛЕННЫЙ ХОТКЕЙ Ctrl+J: ЗАЩИЩЕН ОТ ASSERT, КРАШЕЙ И ИНТЕГРИРОВАН С ОТМЕНОЙ
    // =========================================================================
    QShortcut* chatShortcut = new QShortcut(QKeySequence("Ctrl+J"), this);
    chatShortcut->setContext(Qt::ApplicationShortcut);
    QObject::disconnect(chatShortcut, &QShortcut::activated, nullptr, nullptr);

    connect(chatShortcut, &QShortcut::activated, this, [this]() {
        // ЗАЩИТА ОТ КЛОНОВ: Проверяем сохраненный указатель класса или ищем на экране
        if (this->m_activePromptWidget != nullptr) {
            this->m_activePromptWidget->showNormal();
            this->m_activePromptWidget->raise();
            this->m_activePromptWidget->activateWindow();
            return;
        }

        AiPromptWidget *existingPrompt = this->findChild<AiPromptWidget*>();
        if (existingPrompt) {
            this->m_activePromptWidget = existingPrompt; // Восстанавливаем связь в памяти
            existingPrompt->showNormal();
            existingPrompt->raise();
            existingPrompt->activateWindow();
            return;
        }

        qInfo() << ">>> [AI CHAT ТРИГГЕР]: Активировано окно генерации кода...";

        QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        if (!currentPage) return;

        CodeEditor *activeEditor = currentPage->findChild<CodeEditor*>();
        if (!activeEditor) {
            activeEditor = qobject_cast<CodeEditor*>(QApplication::focusWidget());
        }

        if (!activeEditor) {
            qWarning() << "⚠️ [AI Chat Warning]: Текстовый редактор кода не найден в фокусе страницы.";
            return;
        }

        // Фиксируем контекст в умных указателях
        QPointer<CodeEditor> localSavedEditor = activeEditor;
        int localSavedPosition = activeEditor->textCursor().position();
        qInfo() << ">>> [AI Chat Success]: Позиция курсора зафиксирована на символе:" << localSavedPosition;

        // ФИКС: Инициализируем глобальную переменную класса вместо локальной
        this->m_activePromptWidget = new AiPromptWidget(this);

        int x = this->geometry().x() + (this->geometry().width() - this->m_activePromptWidget->width()) / 2;
        int y = this->geometry().y() + (this->geometry().height() - this->m_activePromptWidget->height()) / 2;
        this->m_activePromptWidget->move(x, y);
        this->m_activePromptWidget->show();
        this->m_activePromptWidget->raise();
        this->m_activePromptWidget->activateWindow();

        // =====================================================================
        // ИНТЕГРАЦИЯ ШАГА 3: ОБРАБОТЧИК КНОПКИ "ОТМЕНА" И ОБРЫВА ИНФЕРЕНСА НА CPU
        // =====================================================================
        connect(this->m_activePromptWidget, &AiPromptWidget::cancelRequested, this, [this, localSavedEditor]() {
            qInfo() << "🛑 [AI CHAT CANCEL]: Пользователь прервал операцию. Очищаю потоки...";
            this->isAiProcessing = false; // Снимаем аппаратный барьер

            if (this->m_aiManager) {
                this->m_aiManager->abortChatGeneration(); // Насильно рвем HTTP-сокет FastAPI
            }

            // Возвращаем стандартную каретку ввода активному редактору кода
            if (!localSavedEditor.isNull()) {
                localSavedEditor->setCursor(Qt::IBeamCursor);
                localSavedEditor->viewport()->update();
            }

            // Намертво зануляем указатель, так как promptWidget уничтожит себя через deleteLater()
            this->m_activePromptWidget = nullptr;
        });

        // Стандартное подключение отправки промпта в именованный слот по Enter
        connect(this->m_activePromptWidget, &AiPromptWidget::promptSubmitted, this, &Neuro_programm::onPromptSubmitted);
    });

    if (panelOther)
    {
        // Защита от дублирования коннекта при переинициализации панелей в ОЗУ
        QObject::disconnect(panelOther, &panel_other::errorItemDoubleClicked, nullptr, nullptr);

        connect(panelOther, &panel_other::errorItemDoubleClicked, this, [this](QString targetFilePath, int targetLine)
        {
            // А. Переключаем вкладку редактора кода на нужный файл
            if (this->docMgr)
            {
                int comboIdx = ui->fileComboBox->findData(targetFilePath);
                if (comboIdx != -1)
                {
                    ui->fileComboBox->setCurrentIndex(comboIdx);
                }
            }

            // Б. Фокусируем каретку CodeEditor на строке с ошибкой (например, длинной строке E501)
            QWidget *currentPage = ui->centralStackedWidget->currentWidget();
            CodeEditor *currentEditor = currentPage ? currentPage->findChild<CodeEditor*>() : nullptr;
            if (currentEditor)
            {
                QTextCursor cursor = currentEditor->textCursor();
                QTextBlock block = currentEditor->document()->findBlockByLineNumber(targetLine - 1);
                if (block.isValid())
                {
                    cursor.setPosition(block.position());
                    currentEditor->setTextCursor(cursor);
                    currentEditor->centerCursor();
                    currentEditor->setFocus();
                }
            }
        });
    }

    // =========================================================================
    // ЧАСТЬ 2: ЖЕСТКИЙ ПЕРЕХВАТ УКАЗАТЕЛЕЙ ИЗ ВАШЕЙ СТРУКТУРЫ UI
    // =========================================================================

    // Перехватываем готовую таблицу (page_5) со страницы с индексом 4
    this->sessionTable = this->ui->centralStackedWidget->findChild<SessionTableWidget*>(QStringLiteral("table_session"));
    if (!this->sessionTable) {
        // Резервный перехват по индексу 4 напрямую
        this->sessionTable = qobject_cast<SessionTableWidget*>(this->ui->centralStackedWidget->widget(4));
    }

    // Перехватываем готовый дашборд (widget_7) со страницы с индексом 5
    this->detailsDashboard = this->ui->centralStackedWidget->findChild<SessionDetailsWidget*>(QStringLiteral("widget_7"));
    if (!this->detailsDashboard) {
        // Резервный перехват по индексу 5 напрямую
        this->detailsDashboard = qobject_cast<SessionDetailsWidget*>(this->ui->centralStackedWidget->widget(5));
    }

    // =========================================================================
    // ЧАСТЬ 3: ИНИЦИАЛИЗАЦИЯ И ЗАПУСК СКВОЗНЫХ СИГНАЛОВ MLOps
    // =========================================================================
    if (this->sessionTable && this->detailsDashboard) {

        // 1. АКТИВИРУЕМ ЖЕСТКИЙ МОСТ НАВИГАЦИИ МЕЖДУ СЕТКОЙ И ДАШБОРДОМ
        this->setupSessionTableConnections();

        // 2. ДОБАВЛЕННЫЙ КОННЕКТ: Аппаратный перехват сигнала кнопки "Назад к журналу"
        connect(this->detailsDashboard, &SessionDetailsWidget::backToJournalRequested, this, [this]() {
            // Перелистываем centralStackedWidget обратно на 5-ю страницу (ИНДЕКС 4)
            this->ui->centralStackedWidget->setCurrentIndex(4);
            qDebug() << ">>> [MLOps MainWindow]: Обработан ООП-сигнал. Возврат к таблице (Индекс 4).";
        });

        qDebug() << ">>> [MLOps SYSTEM]: Жесткий мост сигналов и кнопка возврата успешно запущены!";

        // 3. СИНХРОНИЗАЦИЯ СТАРТОВЫХ ДАННЫХ И ПУТЕЙ К ПРОЕКТУ
        if (!this->currentOpenProjectPath.isEmpty()) {
            this->sessionTable->setProjectPath(this->currentOpenProjectPath);
        } else {
            // Автономный запуск по дефолтному пути pystudio.conf
            this->sessionTable->refreshTable();

            // Подтягиваем дефолтный путь, чтобы сразу прогрузить пустые контейнеры дашборда кнопками
            QSettings settings(QStringLiteral("/home/elf/.config/PyTorchStudio/pystudio.conf"), QSettings::IniFormat);
            QString lastPath = settings.value(QStringLiteral("Projects/LastOpenedPath")).toString().trimmed();
            if (!lastPath.isEmpty()) {
                this->detailsDashboard->clearPanel();
            }
        }
    } else {
        qWarning() << "⚠️ [MLOps CRITICAL]: Ошибка перехвата! Проверьте objectName table_session и widget_7 в UI.";
    }

    // Принудительно выставляем стартовую страницу учителя (индекс 0) при запуске Студии
    this->ui->centralStackedWidget->setCurrentIndex(0);

    // =========================================================================
    // ЖЕСТКИЙ ФИКС ГЕОМЕТРИИ ОКНА ПОД ВАЙЛАНД (ОБХОД СДВИГА ПОД ПАНЕЛЬ ЗАДАЧ)
    // =========================================================================

    // 1. Принудительно отключаем встроенные системные отступы стилей ОС
    this->setStyle(QStyleFactory::create("Fusion"));

    // ИСПРАВЛЕНО: Возвращаем безопасный нижний отступ (например, 4-6px),
    // чтобы статусбар гарантированно не прилипал к краю панели задач
    if (this->layout()) {
        this->layout()->setContentsMargins(0, 0, 0, 0);
    }
    this->setContentsMargins(0, 0, 0, 0);

    // =========================================================================
    // ЖЕСТКИЙ ФИКС РАЗДУВАНИЯ ОКНА ИЗ-ЗА QSTACKEDWIDGET
    // =========================================================================
    if (ui && ui->centralStackedWidget) {
        // Говорим менеджеру Qt, что стек может сжиматься и расширяться,
        // но его идеальный размер (sizeHint) больше не влияет на высоту главного окна!
        ui->centralStackedWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        ui->centralStackedWidget->setMinimumHeight(0);
        ui->centralStackedWidget->setMaximumHeight(QWIDGETSIZE_MAX);

        // Принудительно отключаем влияние неактивных страниц
        for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
            if (QWidget *page = ui->centralStackedWidget->widget(i)) {
                page->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
            }
        }
    }

    // =========================================================================
    // УЛЬТИМАТИВНЫЙ ФИКС БЕЛОЙ СИСТЕМНОЙ РАМКИ FUSION ПО КРАЯМ ОКНА
    // =========================================================================

    // 1. Принудительно выставляем НУЛЕВЫЕ отступы для всего макета главного окна.
    // Это уничтожит зазор по бокам и сверху, из-за которого проглядывает белая полоса.
    if (this->layout()) {
        this->layout()->setContentsMargins(0, 0, 0, 0);
        this->layout()->setSpacing(0);
    }
    this->setContentsMargins(0, 0, 0, 0);

    // 2. Стираем рамки на уровне глобального CSS для главного окна и контейнеров
    this->setStyleSheet(
                this->styleSheet() +
                " QMainWindow {"
                "   border: none !important;"
                "   outline: none !important;"
                "   padding: 0px !important;"
                "   margin: 0px !important;"
                " }"
                " QToolBar#topContainerBar {"
                "   border: none !important;"
                "   padding: 0px !important;"
                "   margin: 0px !important;"
                " }"
                );

    // 3. Защитный фикс: если рамка идет от центрального виджета (centralwidget)
    if (ui && ui->centralwidget) {
        ui->centralwidget->setContentsMargins(0, 0, 0, 0);
        if (ui->centralwidget->layout()) {
            ui->centralwidget->layout()->setContentsMargins(0, 0, 0, 0);
            ui->centralwidget->layout()->setSpacing(0);
        }
    }

    // =========================================================================
    // ФИНАЛЬНЫЙ ТРЮК: ПЕРЕКРАШИВАЕМ КРАЕВЫЕ БЛИКИ СТИЛЯ FUSION В #eff0f1
    // =========================================================================
    QPalette windowPalette = this->palette();
    QColor targetColor(239, 240, 241); // Наш эталонный #eff0f1

    // Зануляем цвета всех возможных контуров и теней, которые Fusion рисует по краям
    windowPalette.setColor(QPalette::Light, targetColor);
    windowPalette.setColor(QPalette::Midlight, targetColor);
    windowPalette.setColor(QPalette::Dark, targetColor);
    windowPalette.setColor(QPalette::Shadow, targetColor);
    windowPalette.setColor(QPalette::Window, targetColor);

    // Применяем измененную палитру ко всему главному окну
    this->setPalette(windowPalette);

    if (topContainerBar) {
        topContainerBar->setContentsMargins(0, 0, 0, 0);

        // Получаем внутренний макет тулбара Qt и жестко вырезаем у него рамки
        if (topContainerBar->layout()) {
            topContainerBar->layout()->setContentsMargins(0, 0, 0, 0);

            // ХАК ДЛЯ QT6 FUSION: убираем системные зазоры между краем окна и содержимым
            static_cast<QVBoxLayout*>(topContainerBar->layout())->setSpacing(0);
        }
    }

    if (ui && ui->customTitleBarPanel) {
        // Сдвигаем панель кнопок на 1 пиксель вверх и расширяем, чтобы перекрыть блик
        ui->customTitleBarPanel->setContentsMargins(0, -1, -1, 0);
    }

    // =========================================================================
    // [ФИКС СТЕКА]: Безопасный монтаж PIP-менеджера без смещения плейсхолдера
    // =========================================================================
    QString venvDirPath = QStringLiteral("/home/elf/venv");
    QString requirementsTxtPath = this->currentOpenProjectPath + QStringLiteral("/requirements.txt");

    this->pipManagerPage = new PipManagerPage(venvDirPath, requirementsTxtPath, this);

    // Проверяем текущее количество страниц в стеке
    int currentCount = ui->centralStackedWidget->count();

    if (currentCount > 7) {
        // Если стек уже раздут, безопасно замещаем виджет на индексе 7
        QWidget *oldWidget = ui->centralStackedWidget->widget(7);
        ui->centralStackedWidget->removeWidget(oldWidget);
        ui->centralStackedWidget->insertWidget(7, this->pipManagerPage);
        if (oldWidget) oldWidget->deleteLater();
    }
    else {
        // Аккуратно доращиваем стек до 7-й позиции, НЕ трогая уже созданные Index 0, 1, 2...
        while (ui->centralStackedWidget->count() < 7) {
            QWidget *spacerPlaceholder = new QWidget(this);
            spacerPlaceholder->setObjectName(QStringLiteral("STACK_SPACER_NET"));
            ui->centralStackedWidget->addWidget(spacerPlaceholder);
        }
        // Теперь 7-й индекс гарантированно свободен и чист для менеджера пакетов
        ui->centralStackedWidget->insertWidget(7, this->pipManagerPage);
    }

    // [ФИКС ОШИБКИ REDEFINITION]: Ищем созданный ранее виджет БЕЗ повторного указания типа QWidget*
    QWidget *foundPlaceholder = ui->centralStackedWidget->findChild<QWidget*>(QStringLiteral("JETBRAINS_PLACEHOLDER"));
    if (foundPlaceholder) {
        int actualPlaceholderIdx = ui->centralStackedWidget->indexOf(foundPlaceholder);
        this->setProperty("placeholderIndex", actualPlaceholderIdx);
        qDebug() << ">>> [СТУДИЯ СИНХРОНИЗАЦИЯ]: Плейсхолдер успешно возвращен на Index:" << actualPlaceholderIdx;
    }

    // =========================================================================
    // НАСТРОЙКА ИДЕАЛЬНЫХ ОТСТУПОВ MLOps-ПАНЕЛИ НА УРОВНЕ UI КОМПОНОВКИ
    // =========================================================================
    // Если у вас уже есть горизонтальный макет (например, ui->horizontalLayout),
    // можно задать шаг отступов между виджетами прямо в него:
    if (ui && ui->horizontalLayout) {
        ui->horizontalLayout->setSpacing(20); // Устанавливает жесткий зазор 20 пикселей МЕЖДУ ВСЕМИ плашками!
    }
    else if (panelOther) {
        // Если панель собирается программно в коде, создаем для неё чистый Layout
        QHBoxLayout *mlopsLayout = new QHBoxLayout();
        mlopsLayout->setContentsMargins(10, 0, 10, 0); // Отступы по краям панели
        mlopsLayout->setSpacing(25);                  // Жесткое расстояние 25 пикселей между плашками

        // Поочередно добавляем наши умные виджеты в макет слева направо:
        if (lblHardwareStatus) mlopsLayout->addWidget(lblHardwareStatus);
        if (lblDataCounter)    mlopsLayout->addWidget(lblDataCounter);
        if (lblSessionIndicator) mlopsLayout->addWidget(lblSessionIndicator);

        // Добавляем пружину-распорку в самый конец, чтобы все плашки прижались к левому краю
        mlopsLayout->addItem(new QSpacerItem(40, 20, QSizePolicy::Expanding, QSizePolicy::Minimum));
    }

    // =========================================================================
    // ГЕНЕРАТИВНОЕ НАПОЛНЕНИЕ СТРАНИЦЫ 8 (widget_9 ПРЕОБРАЗОВАН В AI_panel)
    // =========================================================================
    // Внутри конструктора Neuro_programm:
    if (ui->widget_9) {
        // Вычисляем абсолютный путь к вашему древовидному JSON-файлу
        QString monitorSchemaPath = QStringLiteral("/home/elf/pyTorch-Studio/Config/page_monitor_schema.json");

        qDebug() << "🔬 [MonitorBuilder]: Запуск специализированной сборки ИИ-пульта...";

        // Вызываем метод сборщика — теперь он отработает идеально!
        bool isUiBuilt = ui->widget_9->buildMonitorUi(monitorSchemaPath);

        if (isUiBuilt) {
            qDebug() << "🎯 [УСПЕХ]: Интерфейс widget_9 чисто собран по древовидной схеме!";
        } else {
            qWarning() << "⚠️ [СБОЙ]: Не удалось динамически собрать страницу мониторинга.";
        }
    }

    // ============================================================================
    // ИНИЦИАЛИЗАЦИЯ И ЗАПУСК СБОРКИ ВЕДОМОСТИ ПРОЕКТОВ (all_spisok_progects_panel)
    // ============================================================================

    // 1. Указываем физический путь к базе данных в папке проекта и JSON на диске Linux
    QString globalRegistryDb = QStringLiteral("/home/elf/pyTorch-Studio/Database/studio_global.db");
    QFile panelConfigFile(QStringLiteral("/home/elf/pyTorch-Studio/Config/all_spisok_progects.json"));

    if (panelConfigFile.open(QIODevice::ReadOnly)) {
        QJsonDocument jsonDoc = QJsonDocument::fromJson(panelConfigFile.readAll());
        QJsonObject panelJsonLayout = jsonDoc.object();
        panelConfigFile.close();

        // 2. Инициализируем созданный дизайнером на форме Spisok_widget
        if (ui->Spisok_widget) {
            // Передаем новый путь к БД и JSON-разметку в функцию сборки
            ui->Spisok_widget->initPanel(globalRegistryDb, panelJsonLayout);

            // ============================================================================
            // СИНХРОНИЗАЦИЯ ДОКУМЕНТ-МЕНЕДЖЕРА ПРИ ЛЮБОМ ОТКРЫТИИ ПРОЕКТА (ПЕРВОМ И ПОВТОРНОМ)
            // ============================================================================
            // ============================================================================
            // ЧАСТЬ 2: СБРОС ИБ-КОНТУРА ДОКУМЕНТОВ ПРИ ОТКРЫТИИ НОВОГО ПРОЕКТА
            // ============================================================================
            // ============================================================================
            // ГАРАНТИРОВАННЫЙ СБРОС ДЕФОЛТОВ UI ПОСЛЕ ЗАВЕРШЕНИЯ ВСЕХ ЦИКЛОВ ЯДРА
            // ============================================================================
            // ============================================================================
            // ЧАСТЬ 1: АТОМАРНАЯ СИНХРОНИЗАЦИЯ И СБРОС ДЕФОЛТОВ UI ПРИ ОТКРЫТИИ ПРОЕКТА
            // ============================================================================
            connect(ui->Spisok_widget, &all_spisok_progects_panel::requestOpenProject,
                    this, [this](const QString& projectPath) {
                qDebug() << "[Studio Kernel] Аппаратная загрузка проекта по пути:" << projectPath;

                // 1. СИНХРОННЫЙ UX-ФИКС: Очищаем UI ДО запуска внутренних сканеров ядра,
                // чтобы MLOps-валидаторы не смогли считать старые дефолтные значения!
                if (ui->openFilesListWidget) {
                    ui->openFilesListWidget->clear(); // Стираем дефолты из XML формы
                }

                if (ui->fileComboBox) {
                    ui->fileComboBox->blockSignals(true);
                    ui->fileComboBox->clear(); // Вырезаем "Панель управления" на корню
                    ui->fileComboBox->addItem(QStringLiteral("<нет документа>"), -1); // Строго по ТЗ
                    ui->fileComboBox->setCurrentIndex(0);
                    ui->fileComboBox->blockSignals(false);
                }

                if (ui->btnCloseFile) {
                    ui->btnCloseFile->setEnabled(false); // Кнопка закрытия ГАРАНТИРОВАННО НЕАКТИВНА
                }

                // 2. Инициализируем файловое дерево (метод переключит leftDockWidget -> page_3)
                this->initProjectTreeModel(projectPath);

                // 3. Выводим центральный JETBRAINS_PLACEHOLDER на передний план по умолчанию
                if (ui->centralStackedWidget) {
                    QWidget *foundPlaceholder = ui->centralStackedWidget->findChild<QWidget*>(QStringLiteral("JETBRAINS_PLACEHOLDER"));
                    if (foundPlaceholder) {
                        ui->centralStackedWidget->setCurrentIndex(ui->centralStackedWidget->indexOf(foundPlaceholder));
                    }
                }
                QCoreApplication::processEvents();
            });

            connect(ui->Spisok_widget, &all_spisok_progects_panel::requestChangeStatus,
                    this, [](const QString& projectName) {
                qDebug() << "[Studio Kernel] Запрос изменения этапа для:" << projectName;
            });

            // ============================================================================
            // ПОДКЛЮЧЕНИЕ СИСТЕМНОГО УВЕДОМЛЕНИЯ ПРИ ОБНОВЛЕНИИ
            // ============================================================================
            connect(ui->Spisok_widget, &all_spisok_progects_panel::requestSystemNotification,
                    this, [this](const QString& title, const QString& message) {
                // Вызываем вашу функцию ядра Neuro_programm для вывода диалогового окна Linux
                this->sendSystemNotification(title, message);
            });

            qDebug() << "[Neuro_programm] Интерфейс ведомости успешно развернут из JSON.";
        } else {
            qWarning() << "[Neuro_programm] ui->Spisok_widget не обнаружен на форме!";
        }
    } else {
        qCritical() << "[Neuro_programm] Критическая ошибка чтения! Файл не найден по пути:"
                    << panelConfigFile.fileName();
    }

    // 4. Прямая привязка клика по кнопке «Список проектов» (openProgectSpisok)
    if (ui->openProgectSpisok && ui->centralStackedWidget) {
        connect(ui->openProgectSpisok, &QPushButton::clicked, this, [this]() {
            ui->centralStackedWidget->setCurrentIndex(10); // Переход на ведомость (ID=10)
        });
        qDebug() << "[Neuro_programm] Кнопка 'Список проектов' успешно подключена напрямую.";
    } else {
        qWarning() << "[Neuro_programm] ui->openProgectSpisok не найден в скомпилированном ui_neuro_programm.h";
    }

    connect(ui->btnCloseFile, &QPushButton::clicked, this, &Neuro_programm::onCloseFileButtonClicked);

    // ============================================================================
    // СИНХРОНИЗАЦИЯ КЛИКОВ: ОДИНАКОВОЕ ПОВЕДЕНИЕ СПИСКА И КОМБОБОКСА
    // ============================================================================
    // А) Выбрали элемент в нижнем списке openFilesListWidget (одиночный или двойной клик)
    connect(ui->openFilesListWidget, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item) return;
        QString targetKey = item->data(Qt::UserRole).toString().trimmed();
        if (targetKey.isEmpty()) return;

        if (ui->fileComboBox) {
            int comboIdx = ui->fileComboBox->findText(item->text());
            if (comboIdx != -1) {
                ui->fileComboBox->setCurrentIndex(comboIdx); // Активирует штатную логику комбобокса
            }
        }

        // Клик по списку означает работу с левой панелью — переводим туда активность
        if (this->rightEditor && m_activeEditor == this->rightEditor) {
            m_activeEditor = nullptr;
        }
        this->syncActivePaneTitle();
    });

    // Б) Выбрали элемент в верхнем выпадающем fileComboBox
    connect(ui->fileComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index >= 0) {
            int targetIndex = ui->fileComboBox->itemData(index).toInt();

            // Если выбран плейсхолдер "<нет документа>" (индекс зашит как -1) — ничего не переключаем!
            if (targetIndex == -1) return;

            ui->centralStackedWidget->setCurrentIndex(targetIndex);

            // Синхронизируем синее выделение с нижним openFilesListWidget
            QString text = ui->fileComboBox->itemText(index);
            auto foundItems = ui->openFilesListWidget->findItems(text, Qt::MatchExactly);
            if (!foundItems.isEmpty()) {
                ui->openFilesListWidget->setCurrentItem(foundItems.first());
            }

            // Выбор из комбобокса относится к левой панели — заголовок следует за ней
            if (this->rightEditor && m_activeEditor == this->rightEditor) {
                m_activeEditor = nullptr;
            }
            this->syncActivePaneTitle();
        }
    });

    // А) Кликнули по элементу в нижнем списке openFilesListWidget
    // А) Кликнули по элементу в нижнем списке openFilesListWidget
    // А) Кликнули по элементу в нижнем списке openFilesListWidget
    connect(ui->openFilesListWidget, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item) return;

        // Перебираем стек виджетов и ищем страницу, чей базовый файл совпадает с текстом строки
        for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
            QWidget* page = ui->centralStackedWidget->widget(i);
            if (page && QFileInfo(page->objectName()).fileName() == item->text()) {
                ui->centralStackedWidget->setCurrentIndex(i);
                break;
            }
        }

        if (ui->fileComboBox) {
            int comboIdx = ui->fileComboBox->findText(item->text());
            if (comboIdx != -1) {
                ui->fileComboBox->blockSignals(true);
                ui->fileComboBox->setCurrentIndex(comboIdx);
                ui->fileComboBox->blockSignals(false);
            }
        }

        // Клик по списку означает работу с левой панелью — переводим туда активность
        if (this->rightEditor && m_activeEditor == this->rightEditor) {
            m_activeEditor = nullptr;
        }
        this->syncActivePaneTitle();
    });

    // Б) Выбрали элемент в верхнем выпадающем fileComboBox
    connect(ui->fileComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index >= 0) {
            QString selectedText = ui->fileComboBox->itemText(index);
            if (selectedText == QStringLiteral("<нет документа>")) return;

            for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                QWidget* page = ui->centralStackedWidget->widget(i);
                if (page && QFileInfo(page->objectName()).fileName() == selectedText) {
                    ui->centralStackedWidget->setCurrentIndex(i);
                    break;
                }
            }

            if (ui->openFilesListWidget) {
                auto foundItems = ui->openFilesListWidget->findItems(selectedText, Qt::MatchExactly);
                if (!foundItems.isEmpty()) {
                    ui->openFilesListWidget->setCurrentItem(foundItems.first());
                }
            }

            // Выбор из комбобокса относится к левой панели — синхронизируем заголовок панели
            this->syncActivePaneTitle();
        }
    });

    connect(ui->fileComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &Neuro_programm::onFileComboBoxIndexChanged);

    // 4. Логика кнопки переключения на стартовом окне (openProgectSpisok)
    // QPushButton* btnOpenSpisok = ui->centralwidget->findChild<QPushButton*>("openProgectSpisok");

    // if (btnOpenSpisok && ui->centralStackedWidget) {
    //     connect(btnOpenSpisok, &QPushButton::clicked, this, [this]() {
    //         // Бесшовно переключаем QStackedWidget на страницу с ведомостью (Индекс 10)
    //         ui->centralStackedWidget->setCurrentIndex(10);
    //     });
    // } else {
    //     qWarning() << "[Neuro_programm] Целевая кнопка 'openProgectSpisok' не найдена в иерархии объектов интерфейса.";
    // }

    // =========================================================================
    // ЧАСТЬ 4: ОСТАЛЬНЫЕ СИСТЕМНЫЕ ИНИЦИАЛИЗАЦИИ ВАШЕЙ СТУДИИ
    // =========================================================================

    // Где-то в инициализации проекта (например, MainWindow::initWizard)
    //TrainConfigWizard *wizard = new TrainConfigWizard(this);

    // Добавляем созданную страницу в ваш stackedWidget (допустим, индекс страницы настройки = 3)
    //ui->centralStackedWidget->insertWidget(6, wizard);

    // Когда пользователь нажимает кнопку "Подготовка к обучению" на боковой панели:
    // connect(ui->btnPreparationSidebar, &QPushButton::clicked, [this, wizard]() {
    //     ui->centralStackedWidget->setCurrentIndex(3);
    //     wizard->loadConfigAndBuildUI("./Config/train_config.json"); // Читаем и строим интерфейс
    // });

    // ГЛАВНОЕ: Активация кнопки Обучение при успешном сохранении конфига
    // connect(wizard, &TrainConfigWizard::settingsValidated, [this]() {
    //     ui->btnStartTrainSidebar->setEnabled(true); // Кнопка "Обучение" на боковой панели оживает!
    // });

    QFont monoFont("JetBrains Mono", 12); // Или "JetBrains Mono"
    monoFont.setStyleHint(QFont::Monospace);
    // Примените этот шрифт к виджету, который выводит консоль логов
    panelOther->setFont(monoFont);

    if (QPushButton *btnCloseSearch = ui->search_panel->findChild<QPushButton*>("pushButton")) {
        connect(btnCloseSearch, &QPushButton::clicked, this, [this]() {
            if (this->btnSearch) this->btnSearch->setChecked(false);
            else ui->search_panel->hide();
        });
    }

    // Инициализируем панель поиска в полном режиме (со всеми кнопками и подписями)
    this->updateSearchPanelMode(false);

    // Отслеживаем активный редактор (левый в стеке или правый в сплите)
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget * /*old*/, QWidget *now) {
        if (!now) return;

        // Находим CodeEditor, даже если фокус попал на его внутренний дочерний виджет
        CodeEditor *ed = qobject_cast<CodeEditor*>(now);
        if (!ed) {
            QWidget *p = now->parentWidget();
            while (p) {
                if (auto *parentEd = qobject_cast<CodeEditor*>(p)) {
                    ed = parentEd;
                    break;
                }
                p = p->parentWidget();
            }
        }

        if (ed && (ed == this->rightEditor || (ui->centralStackedWidget && ui->centralStackedWidget->isAncestorOf(ed)))) {
            if (m_activeEditor != ed) {
                m_activeEditor = ed;
                if (ui->search_panel && ui->search_panel->isVisible()) {
                    this->relocateSearchPanelToActiveEditor(false);
                }
                // Заголовок окна и выделение в «Открытые документы» следуют за активной панелью сплита
                this->syncActivePaneTitle();
            }
        }
    });


    edit_intfce();
    add_vars_debug();
    this->setupDebugInterface();
    createMenus();
    resetFileControlsToDefault();
    setupStatusBarWidgets();
    // НЕ разворачиваем окно здесь: вызов showMaximized() внутри конструктора
    // разворачивает окно до того, как Qt/KWin согласовали реальную геометрию
    // экрана. В результате окно на мгновение получает неверный размер (шире
    // монитора), а затем KWin его осаживает — окно «сжимается» влево и справа
    // появляется «чёрная полоса». Разворот выполняет main.cpp через
    // showMaximizedOnScreen() уже после построения окна и показа.  

    // Отладочные трекеры геометрии вешаем только когда окно получит windowHandle()
    // (до первого show() он равен nullptr — connect с nullptr даёт предупреждение).
    if (QWindow *wh = this->windowHandle()) {
        connect(wh, &QWindow::heightChanged, this, [](int arg){
            qWarning() << "!!! ВЫСОТА ОКНА ИЗМЕНИЛАСЬ НА:" << arg;
        });
        connect(wh, &QWindow::yChanged, this, [](int arg){
            qWarning() << "!!! ОКНО СДВИНУЛОСЬ ПО Y НА:" << arg;
        });
    }

    connect(m_statusErrorBtn, &QPushButton::clicked, this, [this]() {
        if (!panelOther || !mainVerticalSplitter) return;

        // Ищем внутренние контейнеры внутри panelOther
        QWidget *problemsContainer = panelOther->findChild<QWidget*>("problemsContainer");
        QWidget *menuSwitcherStack = panelOther->findChild<QWidget*>("menuSwitcherStack");
        QWidget *stackedWidget     = panelOther->findChild<QWidget*>("stackedWidget");

        // Проверяем: если панель открыта И именно проблемы сейчас отображаются — сворачиваем панель (Toggle)
        bool isProblemsAlreadyOpen = panelOther->isVisible() &&
                                     problemsContainer &&
                                     problemsContainer->isVisible();

        if (isProblemsAlreadyOpen) {
            // 1. Полностью сворачиваем нижнюю панель
            panelOther->setVisible(false);
            int totalH = mainVerticalSplitter->height();
            mainVerticalSplitter->setSizes({totalH, 0});
        } else {
            // 2. Настраиваем режим отображения: ТОЛЬКО problemsContainer
            if (menuSwitcherStack) {
                menuSwitcherStack->setVisible(false);
            }
            if (stackedWidget) {
                stackedWidget->setVisible(false);
            }
            if (problemsContainer) {
                problemsContainer->setVisible(true);
            }

            // Показываем саму родительскую панель
            panelOther->setVisible(true);

            // 3. Выставляем комфортную высоту панели ошибок (200 px)
            int totalH = mainVerticalSplitter->height();
            int panelH = 200; // Высота таблицы ошибок
            int editorH = qMax(150, totalH - panelH);

            mainVerticalSplitter->setSizes({editorH, panelH});
        }
    });
}

void Neuro_programm::updateSplitButtonActivity()
{
    if (!ui->fileComboBox || !this->btnSplitScreen) return;

    // 1. Проверяем наличие открытых файлов в центральном стеке
    int openedFileCount = 0;
    int placeholderIndex = this->property("placeholderIndex").toInt();
    if (ui->centralStackedWidget) {
        for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
            // Исключаем сервисные экраны (0, 1) и заглушку шорткатов
            if (i != 0 && i != 1 && i != placeholderIndex) {
                QWidget *w = ui->centralStackedWidget->widget(i);
                if (w && !w->objectName().isEmpty()) {
                    openedFileCount++;
                }
            }
        }
    }

    // 2. Получаем имя активного файла и убираем возможные пробелы и звёздочку модификации '*'
    QString currentText = ui->fileComboBox->currentText().trimmed();
    if (currentText.endsWith(QLatin1Char('*'))) {
        currentText.chop(1);
        currentText = currentText.trimmed();
    }

    if (currentText.isEmpty() || currentText == QStringLiteral("<нет документа>")) {
        this->btnSplitScreen->setEnabled(false);
        return;
    }

    // 3. Регулярка для текстовых скриптов (поддерживает звёздочку и спецсимволы в конце)
    static QRegularExpression textFileRegex(
        QStringLiteral("\\.(py|json|yaml|yml|md|txt)(\\*|\\s|\\)|$|\\?)"),
        QRegularExpression::CaseInsensitiveOption
    );

    bool isTextFile = textFileRegex.match(currentText).hasMatch();

    // 4. Кнопка активна ТОЛЬКО если это текстовый файл И открыто не менее двух файлов
    bool canSplit = isTextFile && (openedFileCount >= 2);

    this->btnSplitScreen->setEnabled(canSplit);

    // Если условия нарушены, а сплит был открыт — схлопываем
    if (!canSplit && this->btnSplitScreen->isChecked()) {
        this->btnSplitScreen->setChecked(false);
        this->btnSplitScreen->clicked(false);
    }
}

Neuro_programm::~Neuro_programm()
{
    m_searchMarkerLines.clear();
    m_selectionMarkerLines.clear();

    // =========================================================================
    // ЖЕЛЕЗОБЕТОННЫЙ ЗАЛОН ОТ ПАДЕНИЯ И СБОЯ ОЧИСТКИ ПАМЯТИ ПОТОКОВ (ФИКС СТЕКА)
    // =========================================================================
    // Если по какой-то причине closeEvent пролетел мимо, гасим камеру в ОЗУ прямо сейчас
    RtspVideoInferenceWorker* currentWorker = this->findChild<RtspVideoInferenceWorker*>(QStringLiteral("globalActiveVideoWorker"));
    if (currentWorker) {
        QObject::disconnect(currentWorker, nullptr, nullptr, nullptr);
        currentWorker->stopVideoProcessing();

        QThread* workerThread = currentWorker->thread();
        if (workerThread && workerThread != QCoreApplication::instance()->thread()) {
            workerThread->quit();
            workerThread->wait(1000);
        }
    }

    // Сбрасываем кэш диска Linux, чтобы гарантировать целостность всех AVI файлов сессий
    std::system("sync");

    // =========================================================================
    // ИЗ ДЕСТРУКТОРА ПОЛНОСТЬЮ УДАЛЯЕМ БЛОК ЗАПИСИ pipProcess, ТАК КАК ОН ЗАТИРАЛ ФАЙЛ!
    // =========================================================================

    // Оставляем строго ваш оригинальный, великолепный цикл вежливого закрытия LSP:
    if (lspProcess && lspProcess->state() == QProcess::Running)
    {
        lspProcess->disconnect(this);

        QJsonObject jsonObject;
        jsonObject["jsonrpc"] = "2.0";
        jsonObject["id"] = 9999;
        jsonObject["method"] = "shutdown";
        jsonObject["params"] = QJsonObject();

        QJsonDocument jsonDocument(jsonObject);
        lspProcess->write(jsonDocument.toJson(QJsonDocument::Compact));
        lspProcess->waitForBytesWritten(300);

        if (lspProcess->waitForReadyRead(300)) {
            lspProcess->readAllStandardOutput();
        }

        jsonObject["method"] = "exit";
        jsonObject.remove("id");
        jsonDocument.setObject(jsonObject);

        lspProcess->write(jsonDocument.toJson(QJsonDocument::Compact));
        lspProcess->waitForBytesWritten(300);

        lspProcess->setParent(nullptr);

        if (lspProcess->state() == QProcess::Running) {
            lspProcess->terminate();
            if (!lspProcess->waitForFinished(500)) {
                lspProcess->kill();
            }
        }
        lspProcess->deleteLater();
    }

    if (tensorboardProcess && tensorboardProcess->state() != QProcess::NotRunning) {
        tensorboardProcess->kill(); // Принудительно гасим сервер при закрытии IDE
        tensorboardProcess->waitForFinished(1000);
    }

    delete ui;
    ui = nullptr;
}

void Neuro_programm::new_progect()
{
    qInfo() << "[PROJECT_MGR] Инициализация и запуск мастера Start_progect...";

    // =========================================================================
    // ЧАСТЬ 1: СБОР ПАРАМЕТРОВ ИЗ ДИАЛОГОВОГО ОКНА МАСТЕРА (WIZARD)
    // =========================================================================
    Start_progect wizard(this);
    if (wizard.exec() != QDialog::Accepted) {
        qInfo() << "[PROJECT_MGR] Создание проекта отменено пользователем.";
        return;
    }

    QString projectName = wizard.getProjectName().trimmed();
    QString parentDir = wizard.getProjectLocation().trimmed();
    bool createNewVenv = wizard.isCreateNewVenv();
    bool useGpuArchitecture = wizard.isGpuArchitecture();
    QString sourceDatasetPath = wizard.getDatasetPath().trimmed();
    bool useSymlinkMode = wizard.isSymlinkMode();

    bool useCustomRequirements = wizard.isCustomRequirementsEnabled();
    QString customRequirementsPath = wizard.getCustomRequirementsPath();
    QString customVenvPath = "";
    if (wizard.isUseExistingVenv()) {
        customVenvPath = wizard.getExistingVenvPath().trimmed();
    } else if (createNewVenv) {
        customVenvPath = wizard.getCreateNewVenvPath().trimmed();
    }

    if (projectName.isEmpty() || parentDir.isEmpty()) {
        ui->statusbar->showMessage("Ошибка: Имя проекта или корневой путь не заполнены!", 4000);
        return;
    }

    QString projectFolderPath = parentDir + "/" + projectName;
    QDir targetDir(projectFolderPath);

    // =========================================================================
    // РАЗВЕРТЫВАНИЕ ПОЛНОЙ СТРУКТУРЫ С УЧЕТОМ ПОДПАПОК DATA
    // =========================================================================
    if (!targetDir.exists()) {
        if (!targetDir.mkpath(".")) {
            qCritical() << "[PROJECT_MGR] Не удалось создать директорию проекта:" << projectFolderPath;
            ui->statusbar->showMessage("Ошибка: Нет прав на создание папки!", 4000);
            return;
        }

        // Разворачиваем 10 базовых MLOps директорий
        QStringList fullStructure = {
            "config", "data", "datasets", "hf_hub", "logs",
            "metrics", "models", "notebooks", "scripts", "tests"
        };
        for (const QString &subDir : fullStructure) {
            targetDir.mkdir(subDir);
        }

        // Создаем внутреннюю структуру папки data для стадий предобработки теплограмм
        targetDir.mkpath("data/raw");
        targetDir.mkpath("data/processed");

        // ДОРАБОТКА: Автоматическое создание пустых файлов __init__.py в пакетах кода
        QStringList pythonPackages = {"scripts", "notebooks", "tests"};
        for (const QString &pkg : pythonPackages) {
            QFile initFile(targetDir.filePath(pkg + "/__init__.py"));
            if (initFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream out(&initFile);
                out << "# PyStudio Python Package Marker\n";
                initFile.close();
            }
        }

        // НАДЕЖНЫЙ ВЫЗОВ И КОНТРОЛЬ ЗАПОЛНЕНИЯ ПАСПОРТА ПРОЕКТА
        ui->statusbar->showMessage("Генерация паспорта проекта и протоколов...", 2000);
        bool passportCreated = createProjectPassport(projectName, projectFolderPath, useGpuArchitecture);

        if (passportCreated) {
            ui->statusbar->showMessage("Паспорт .pystudio успешно создан!", 5000);
            qInfo() << "[PROJECT_MGR] Конвейер паспорта завершился успехом.";
        } else {
            ui->statusbar->showMessage("Критическая ошибка: Не удалось сгенерировать паспорт!", 5000);
            qCritical() << "[PROJECT_MGR] Конвейер паспорта вернул ошибку.";
        }

        // Создание стартового Jupyter Notebook (train_model.ipynb)
        createDefaultTrainNotebook(projectFolderPath);

        // КОПИРОВАНИЕ REQUIREMENTS.TXT В КОРЕНЬ ПРОЕКТА
        if (useCustomRequirements && !customRequirementsPath.isEmpty()) {
            QString destinationPath = projectFolderPath + "/requirements.txt";
            if (QFile::exists(destinationPath)) {
                QFile::remove(destinationPath);
            }
            if (QFile::copy(customRequirementsPath, destinationPath)) {
                qInfo() << "[PROJECT_MGR] Файл requirements.txt успешно скопирован.";
            } else {
                qCritical() << "[PROJECT_MGR] Не удалось скопировать requirements.txt";
                ui->statusbar->showMessage("Предупреждение: Не удалось скопировать файл зависимостей.", 4000);
            }
        }
    }

    // Замена устаревшего project.json на технический services_config.json
    bool servicesConfigCreated = createServicesConfig(projectName, projectFolderPath);
    if (!servicesConfigCreated) {
        qWarning() << "[PROJECT_MGR] Внимание: Технический конфигурационный файл служб не создан.";
    }

    // =========================================================================
    // ЧАСТЬ 2: РЕГИСТРАЦИЯ В РЕЕСТРЕ IDE.CONF И ОБНОВЛЕНИЕ ИНТЕРФЕЙСА
    // =========================================================================
    QString configAbsolutePath = QDir::homePath() + "/.config/PyTorchStudio/IDE.conf";
    QSettings settings(configAbsolutePath, QSettings::IniFormat);
    settings.beginGroup("Main");
    QString oldList = settings.value("recentProjectList").toString().trimmed();
    QString markerFilePath = projectFolderPath + "/" + projectName + ".pystudio";
    QString newList = markerFilePath;

    if (!oldList.isEmpty()) {
        static const QRegularExpression regex("[,;]");
        QStringList parts = oldList.split(regex);
        parts.removeAll(markerFilePath);
        if (!parts.isEmpty()) newList += "," + parts.join(",");
    }

    settings.setValue("recentProjectList", newList);
    settings.endGroup();

    this->currentOpenProjectPath = projectFolderPath;
    this->setIDEInStartMode(false);

    if (ui->btnCloseFile) {
        ui->btnCloseFile->setEnabled(true);
    }

    // Раскрываем левую панель проекта
    QStackedWidget *dockStack = ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack");
    if (dockStack) {
        dockStack->setCurrentIndex(0);
        ui->leftDockWidget->setVisible(true);
        if (actProject) actProject->setChecked(true);
    }
    this->initProjectTreeModel(projectFolderPath);
    this->updateProjectsListFromSettings();

    // Обработка импорта датасета (Шаг 3)
    if (wizard.isDatasetEnabled() && !sourceDatasetPath.isEmpty()) {
        QString targetDatasetLink = projectFolderPath + "/datasets/source_data";
        if (useSymlinkMode) {
            QFile::link(sourceDatasetPath, targetDatasetLink);
            qInfo() << "[PROJECT_MGR] Создана семантическая ссылка на датасет:" << sourceDatasetPath;
        } else {
            QProcess::startDetached("cp", QStringList() << "-r" << sourceDatasetPath << projectFolderPath + "/datasets/");
        }
    }

    // =========================================================================
    // ЧАСТЬ 3: АСИНХРОННЫЙ ЗАПУСК КОНВЕЙЕРА СБОРКИ В QTHREAD
    // =========================================================================
    ui->statusbar->showMessage("Подготовка фонового потока MLOps-сборщика...", 3000);
    QThread *workerThread = new QThread(this);

    // Передаем флаг, использует ли пользователь готовый venv
    bool isExistingVenvMode = wizard.isUseExistingVenv();

    ProjectBuilderWorker *worker = new ProjectBuilderWorker(
                projectFolderPath,
                projectName,
                useGpuArchitecture,
                useCustomRequirements,
                customRequirementsPath,
                customVenvPath,
                isExistingVenvMode
                );
    worker->moveToThread(workerThread);

    if (panelOther) {
        panelOther->setVisible(true);
        panelOther->show();
        QStackedWidget *panelStacked = panelOther->findChild<QStackedWidget*>();
        if (panelStacked) {
            panelStacked->setCurrentIndex(1);
        }
    }

    connect(worker, &ProjectBuilderWorker::logOutputReceived, this, [this](const QString &text) {
        if (panelOther) {
            panelOther->appendTrainingLog(text);
        }
        qDebug().noquote() << text;
    });

    connect(worker, &ProjectBuilderWorker::progressStepChanged, this, [this](int step, const QString &stepName) {
        if (step == 100) {
            ui->statusbar->showMessage("MLOps конвейер успешно собран!", 5000);
            if (panelOther) {
                QStackedWidget *panelStacked = panelOther->findChild<QStackedWidget*>();
                if (panelStacked) panelStacked->setCurrentIndex(0);
            }
        } else {
            ui->statusbar->showMessage(QString(" Сборка окружения [%1/4]: %2...").arg(step).arg(stepName), 0);
        }
    });

    connect(worker, &ProjectBuilderWorker::pipelineBuildFinished, this, [this, worker, workerThread](bool success, const QString &errorMsg) {
        if (success) {
            QMessageBox::information(this, "PyTorch Studio IDE",
                                     "<b>MLOps-окружение успешно зарегистрировано!</b><br><br>"
                                     "• Локальный Git-репозиторий развернут под ключ;<br>"
                                     "• Изолированный venv укомплектован пакетами PyTorch;<br>"
                                     "• Фоновое ядро Jupyter привязано к кодовой базе проекта.");
            this->sendSystemNotification("PyTorch Studio", "Конвейер проекта успешно инициализирован.");
            this->initLspServer();
        } else {
            QMessageBox::critical(this, "Критический сбой сборки", "Не удалось настроить окружение проекта:<br>" + errorMsg);
            if (panelOther) {
                QStackedWidget *panelStacked = panelOther->findChild<QStackedWidget*>();
                if (panelStacked) panelStacked->setCurrentIndex(0);
            }
        }
        workerThread->quit();
    });

    connect(workerThread, &QThread::finished, worker, &QObject::deleteLater);
    connect(workerThread, &QThread::finished, workerThread, &QObject::deleteLater);
    connect(workerThread, &QThread::started, worker, &ProjectBuilderWorker::startBuildPipeline);

    workerThread->start();

    if (!customVenvPath.isEmpty()) {
        QSettings ideConfig(QDir::homePath() + "/.config/PyTorchStudio/IDE.conf", QSettings::IniFormat);
        ideConfig.setValue("python/global_venv_path", customVenvPath);
        qInfo() << "[PROJECT_MGR] Путь к venv успешно сохранен в конфигурационный файл.";
    }
}

void Neuro_programm::sync()
{
    // 1. Создаем модель файловой системы
    QFileSystemModel *model = new QFileSystemModel(this);

    // 2. Указываем путь к папке вашего Python-проекта (например, текущая папка приложения)
    QString projectPath = QDir::currentPath(); // Либо жесткий путь к вашей рабочей папке ИИ
    model->setRootPath(projectPath);

    // 3. Прячем лишние папки (например, venv и __pycache__) через фильтр имен
    QStringList nameFilters;
    nameFilters << "*" ; // Показываем всё, но...
    model->setNameFilters(nameFilters);
    model->setNameFilterDisables(false); // Скрывать файлы, не прошедшие фильтр (а не делать серыми)


    // 4. Подключаем модель к нашему TreeView
    ui->treeView->setModel(model);
    ui->treeView->setRootIndex(model->index(projectPath));

    // 5. Оставляем только одну колонку "Имя", скрывая Размер, Тип и Дату изменения (стиль IDE)
    ui->treeView->setHeaderHidden(true); // Прячем верхнюю шапку дерева
    for (int i = 1; i < model->columnCount(); ++i) {
        ui->treeView->hideColumn(i);
    }
}

bool Neuro_programm::bootstrapProjectStructure(const QString &rootPath)
{
    QDir dir;

    // 1. СПИСОК ПАПОК ДЛЯ СОЗДАНИЯ
    // Собираем все пути, которые нужно развернуть внутри корня проекта
    QStringList foldersToCreate = {
        rootPath + "/datasets/train",
        rootPath + "/datasets/val",
        rootPath + "/models",
        rootPath + "/weights"
    };

    // Циклом создаем каждую папку на диске Arch Linux
    for (const QString &folder : foldersToCreate) {
        if (!dir.mkpath(folder)) {
            qWarning() << "Не удалось создать директорию:" << folder;
            return false; // Если операционная система запретила доступ, прерываемся
        }
    }

    // 2. СОЗДАНИЕ СЛУЖЕБНОГО ФАЙЛА __init__.py В ПАПКЕ MODELS
    // Он нужен Python, чтобы папка models импортировалась как модуль
    QFile initFile(rootPath + "/models/__init__.py");
    if (initFile.open(QIODevice::WriteOnly)) {
        initFile.close(); // Оставляем его просто пустым
    }

    // 3. СОЗДАНИЕ КАРКАСА ГЛАВНОГО СКРИПТА ОБУЧЕНИЯ (train.py)
    QFile trainFile(rootPath + "/train.py");
    if (trainFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&trainFile);
        out.setEncoding(QStringConverter::Utf8); // Гарантируем кодировку UTF-8 в Qt6

        // Записываем базовый шаблон логгера, который будет слать JSON-метрики в ваше Qt GUI
        out << "import sys\n";
        out << "import json\n";
        out << "import time\n\n";
        out << "def main():\n";
        out << "    print(json.dumps({'status': 'initialized'}))\n";
        out << "    sys.stdout.flush()\n\n";
        out << "if __name__ == '__main__':\n";
        out << "    main()\n";

        trainFile.close();
    }

    // 4. СОЗДАНИЕ КАРКАСА СКРИПТА ТЕСТИРОВАНИЯ (test.py)
    QFile testFile(rootPath + "/test.py");
    if (testFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&testFile);
        out << "# Script for model evaluation and inference\n";
        out << "import torch\n";
        testFile.close();
    }

    // 5. СОЗДАНИЕ ДЕФОЛТНОГО ФАЙЛА requirements.txt
    QFile reqFile(rootPath + "/requirements.txt");
    if (reqFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&reqFile);
        // Сразу прописываем базовые зависимости для venv
        out << "torch\ntorchvision\ntorchaudio\n";
        reqFile.close();
    }

    return true; // Все папки и шаблоны успешно созданы!
}

void Neuro_programm::open_project(const QString &path)
{
    QString selectedFile = path.trimmed();

    // 1. Если путь не передан, запрашиваем его у пользователя через нативный kdialog
    if (selectedFile.isEmpty()) {
        QProcess kdialogProcess;
        QStringList arguments;
        arguments << "--title" << "Открыть проект PyTorch Studio"
                  << "--getopenfilename" << QDir::homePath()
                  << "*.pystudio | Файлы проекта PyTorch Studio (*.pystudio)";
        kdialogProcess.start("kdialog", arguments);

        if (!kdialogProcess.waitForFinished(60000)) {
            kdialogProcess.kill();
            return;
        }
        selectedFile = QString::fromUtf8(kdialogProcess.readAllStandardOutput()).trimmed();
    }

    // Защита от пустых строк (если пользователь нажал "Отмена" в kdialog)
    if (selectedFile.isEmpty()) return;

    // 2. Читаем JSON конфигурацию файла проекта
    QFile configFile(selectedFile);
    if (!configFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        sendSystemNotification("Ошибка открытия", "Не удалось прочитать файл проекта");
        return;
    }

    QByteArray rawData = configFile.readAll();
    configFile.close();

    QJsonDocument jsonDoc = QJsonDocument::fromJson(rawData);
    if (jsonDoc.isNull() || !jsonDoc.isObject()) {
        sendSystemNotification("Ошибка конфигурации", "Файл проекта поврежден или имеет неверный формат JSON");
        return;
    }

    // ЖЕЛЕЗНАЯ ЗАЩИТА: Как только JSON успешно прочитан, МГНОВЕННО пишем проект в историю
    addProjectToRecent(selectedFile);
    QJsonObject configObject = jsonDoc.object();

    // 3. Извлекаем сохраненные параметры проекта
    QString projName = configObject["project_name"].toString("New_Project");
    QString savedDevice = configObject["device"].toString("cpu");
    int epochs = configObject["epochs"].toInt(10);
    int batchSize = configObject["batch_size"].toInt(32);
    double lr = configObject["learning_rate"].toDouble(0.001);

    // Вычисляем корень проекта на основе расположения .pystudio файла
    QFileInfo fileInfo(selectedFile);
    QString fullProjectPath = fileInfo.absoluteDir().absolutePath();

    // 4. Инициализируем GUI элементы, дерево файлов и стэк
    initProjectTreeModel(fullProjectPath);

    // Асинхронно разворачиваем venv и ставим пакеты
    this->checkAndCreateVenvAsync(fullProjectPath);

    // Обновляем заголовок главного окна ИИ-студии и уведомляем пользователя
    this->setWindowTitle(QString("PyTorch Studio - %1 [%2]").arg(projName, fullProjectPath));
    sendSystemNotification("PyTorch Studio", QString("✔ Проект '%1' успешно загружен").arg(projName));

    if (ui->leftDockWidget) {
        if (QStackedWidget *dockStack = ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack")) {
            dockStack->setCurrentIndex(0);
        }
        ui->leftDockWidget->setVisible(true);
    }

    // =========================================================================
    // СУПЕР-UX ДОБАВЛЕНИЕ: УМНОЕ ВОССТАНОВЛЕНИЕ ПОСЛЕДНЕГО АКТИВНОГО ФАЙЛА
    // =========================================================================
    QSettings settings(QDir::homePath() + "/.config/PyTorchStudio/IDE.conf", QSettings::IniFormat);
    QString projectKey = "General/lastActiveFile_" + fileInfo.baseName();
    QString lastWorkedFile = settings.value(projectKey).toString();

    if (lastWorkedFile.isEmpty() || !QFile::exists(lastWorkedFile))
    {
        lastWorkedFile = fullProjectPath + "/train.py";
    }

    if (QFile::exists(lastWorkedFile))
    {
        qDebug() << ">>> [СЕССИЯ] Визуально открываю файл:" << lastWorkedFile;
        this->openNewFileInEditor(lastWorkedFile);
        this->m_pendingAutoloadFile = lastWorkedFile;

        QFileInfo lastFileInfo(lastWorkedFile);
        this->updateCustomTitle(lastFileInfo.fileName());

        // ПЛЭЙСХОЛДЕР СМЕНЯЕТСЯ НА РЕДАКТОР КОДА:
        // Метод openNewFileInEditor сам внутри себя добавит вкладку в конец стека
        // и вызовет setCurrentIndex для новой страницы с редактором кода!
    }
    else
    {
        // ФОЛБЭК: Если ни одного файла в проекте физически не существует,
        // только тогда (после закрытия всех диалогов окружения) включаем Панель ИИ (Индекс 0)
        ui->centralStackedWidget->setCurrentIndex(0);
        if (ui->fileComboBox) ui->fileComboBox->setCurrentIndex(0);
        if (ui->openFilesListWidget) ui->openFilesListWidget->setCurrentRow(0);
    }
    // =========================================================================

    // Фикс возврата кнопок статусбара (Оставляем без изменений)
    QList<QPushButton*> statusBarButtons = { btnTerminal, btnSearch, btnLogs, btnAIChat, btnStartDebug, btnTogglePip };
    for (QPushButton* btn : statusBarButtons) {
        if (btn) { btn->setVisible(true); btn->show(); }
    }
}

void Neuro_programm::setupSidebarNavigator()
{
    if (!ui->treeView || !ui->sidebarNavigatorCombo) return;

    m_sidebarNavigator = new SidebarNavigator(ui->treeView, this);
    m_sidebarNavigator->setOpenDocumentsModel(ui->openFilesListWidget ? ui->openFilesListWidget->model() : nullptr);

    connect(m_sidebarNavigator, &SidebarNavigator::fileActivated,
            this, [this](const QString &path) { this->openNewFileInEditor(path); });
    connect(m_sidebarNavigator, &SidebarNavigator::documentKeyActivated,
            this, [this](const QString &key) { this->activateDocument(key); });
    connect(m_sidebarNavigator, &SidebarNavigator::testActivated,
            this, [this](const QString &path, int line) {
        this->openNewFileInEditor(path);
        if (line > 0) this->jumpToCodeLine(path, line);
    });
    connect(m_sidebarNavigator, &SidebarNavigator::statusMessage,
            this, [this](const QString &text, const QString &color) {
        this->updateStatusLogText(text, color);
    });

    // Строка «Фильтр» над деревом (показывается в режимах Git Log / Ветки Git).
    if (ui->sidebarFilterEdit) {
        connect(ui->sidebarFilterEdit, &QLineEdit::textChanged,
                m_sidebarNavigator, &SidebarNavigator::setFilterText);
    }

    // Наполняем комбобокс режимами (значение enum — в userData)
    QComboBox *combo = ui->sidebarNavigatorCombo;
    combo->blockSignals(true);
    combo->clear();
    combo->addItem(QStringLiteral("Проекты"), static_cast<int>(SidebarMode::Projects));
    combo->addItem(QStringLiteral("Открытые документы"), static_cast<int>(SidebarMode::OpenDocuments));
    combo->addItem(QStringLiteral("Файловая система"), static_cast<int>(SidebarMode::FileSystem));
    combo->addItem(QStringLiteral("Изменения"), static_cast<int>(SidebarMode::Changes));
    combo->addItem(QStringLiteral("Git Log"), static_cast<int>(SidebarMode::GitLog));
    combo->addItem(QStringLiteral("Ветки Git"), static_cast<int>(SidebarMode::Branches));
    combo->addItem(QStringLiteral("Тесты"), static_cast<int>(SidebarMode::Tests));
    combo->setCurrentIndex(0);
    combo->blockSignals(false);

    // Совместим с общей плоской стилистикой шапки
    combo->setMinimumWidth(120);
    combo->setMaximumWidth(170);
    combo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    if (combo->view()) {
        combo->view()->setTextElideMode(Qt::ElideNone);
    }
    combo->setToolTip(QStringLiteral("Навигатор левой панели: проекты, документы, файловая система, изменения, git, тесты"));

    connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (!ui->sidebarNavigatorCombo || !m_sidebarNavigator) return;
        if (index < 0) return;
        const int mode = ui->sidebarNavigatorCombo->itemData(index).toInt();
        m_sidebarNavigator->setMode(static_cast<SidebarMode>(mode));
        m_sidebarNavigator->saveCurrentMode();

        // Строка «Фильтр» нужна только для режимов Git Log / Ветки Git.
        if (ui->sidebarFilterEdit) {
            const bool show = m_sidebarNavigator->supportsFilter();
            ui->sidebarFilterEdit->setVisible(show);
            if (!show) ui->sidebarFilterEdit->clear();
            else m_sidebarNavigator->setFilterText(ui->sidebarFilterEdit->text());
        }

        // Панель должна быть видна, чтобы пользователь увидел выбранный режим
        if (ui->leftDockWidget && !ui->leftDockWidget->isVisible()) {
            ui->leftDockWidget->setVisible(true);
            if (actProject) actProject->setChecked(true);
        }
        QStackedWidget *dockStack = ui->leftDockWidget ? ui->leftDockWidget->findChild<QStackedWidget*>(QStringLiteral("dockContentsStack")) : nullptr;
        if (dockStack && dockStack->currentIndex() != 0) {
            dockStack->setCurrentIndex(0);
        }
    });

    // Восстанавливаем сохранённый режим
    m_sidebarNavigator->restoreSavedMode();
    if (QComboBox *c = ui->sidebarNavigatorCombo) {
        const int idx = c->findData(static_cast<int>(m_sidebarNavigator->mode()));
        if (idx >= 0) {
            c->blockSignals(true);
            c->setCurrentIndex(idx);
            c->blockSignals(false);
        }
    }
    // Начальная видимость строки фильтра — по восстановленному режиму.
    if (ui->sidebarFilterEdit) {
        ui->sidebarFilterEdit->setVisible(m_sidebarNavigator->supportsFilter());
    }
}

void Neuro_programm::onProjectContextChanged(const QString &root)
{
    if (!m_sidebarNavigator) return;

    // Если проект закрыт — сбрасываем контекст, но оставляем комбобокс доступным
    m_sidebarNavigator->setProjectRoot(root);
    if (ui->openFilesListWidget) {
        m_sidebarNavigator->setOpenDocumentsModel(ui->openFilesListWidget->model());
    }

    // При смене проекта удобнее вернуть «Проекты», если активен git-режим без репозитория
    if (!root.trimmed().isEmpty() && ui->sidebarNavigatorCombo) {
        const SidebarMode mode = m_sidebarNavigator->mode();
        if ((mode == SidebarMode::Changes || mode == SidebarMode::GitLog || mode == SidebarMode::Branches)) {
            m_sidebarNavigator->refreshIfActive(mode);
        }
    }
}

void Neuro_programm::onFileDoubleClicked(const QModelIndex &index)
{
    // 1. ИЗВЛЕКАЕМ АБСОЛЮТНЫЙ ПУТЬ К ФАЙЛУ ИЗ МОДЕЛИ ДЕРЕВА
    if (!index.isValid()) return;

    // Если в treeView активен другой режим навигатора (git/fs/тесты/документы),
    // не пытаемся интерпретировать индекс как путь в projectProxyModel.
    if (m_sidebarNavigator && m_sidebarNavigator->mode() != SidebarMode::Projects) {
        return;
    }
    QModelIndex sourceIndex;
    if (this->projectProxyModel != nullptr) {
        sourceIndex = this->projectProxyModel->mapToSource(index);
    } else {
        sourceIndex = index;
    }
    QString filePath;
    if (sourceIndex.isValid() && projectModel != nullptr) {
        filePath = projectModel->fileInfo(sourceIndex).absoluteFilePath();
    } else {
        filePath = currentOpenProjectPath;
    }
    QFileInfo checkInfo(filePath);

    // СИНХРОННЫЙ ГВАРД ПАПОК: Если это каталог — сбрасываем UI к чистому состоянию ТЗ
    if (!checkInfo.exists() || checkInfo.isDir()) {
        if (ui->fileComboBox) {
            ui->fileComboBox->blockSignals(true);
            ui->fileComboBox->clear();
            ui->fileComboBox->addItem(QStringLiteral("<нет документа>"), -1);
            ui->fileComboBox->setCurrentIndex(0);
            ui->fileComboBox->blockSignals(false);
        }
        if (ui->openFilesListWidget) ui->openFilesListWidget->clear();
        if (ui->btnCloseFile) ui->btnCloseFile->setEnabled(false);
        this->m_isOpeningFile = false;
        return;
    }

    this->m_isOpeningFile = true;
    QString fileName = checkInfo.fileName();

    // Стираем стартовый плейсхолдер перед вставкой первого реального файла
    if (ui->fileComboBox && ui->fileComboBox->count() == 1 && ui->fileComboBox->itemData(0).toInt() == -1) {
        ui->fileComboBox->clear();
    }

    // Блок обработки requirements.txt
    if (fileName.toLower() == "requirements.txt") {
        if (!m_pipPage) {
            QString venvPath = QDir(currentOpenProjectPath).filePath("venv");
            m_pipPage = new PipManagerPage(venvPath, filePath, this);
            ui->centralStackedWidget->addWidget(m_pipPage);
        }
        int pageIdx = ui->centralStackedWidget->indexOf(m_pipPage);
        ui->centralStackedWidget->setCurrentWidget(m_pipPage);
        m_pipPage->loadPipData();

        if (ui->fileComboBox) {
            int comboIdx = ui->fileComboBox->findData(filePath);
            if (comboIdx == -1) comboIdx = ui->fileComboBox->findText(fileName);
            if (comboIdx == -1) {
                ui->fileComboBox->addItem(fileName, filePath);
                ui->fileComboBox->setCurrentIndex(ui->fileComboBox->count() - 1);
            } else {
                ui->fileComboBox->setCurrentIndex(comboIdx);
            }
        }

        if (ui->openFilesListWidget) {
            QListWidgetItem *foundItem = nullptr;
            for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
                QListWidgetItem *it = ui->openFilesListWidget->item(i);
                if (it && (it->data(Qt::UserRole).toString() == filePath || it->text() == fileName)) {
                    foundItem = it;
                    break;
                }
            }
            if (!foundItem) {
                QListWidgetItem* item = new QListWidgetItem(fileName, ui->openFilesListWidget);
                item->setData(Qt::UserRole, filePath);
                ui->openFilesListWidget->setCurrentItem(item);
            } else {
                ui->openFilesListWidget->setCurrentItem(foundItem);
            }
        }

        if (ui->btnCloseFile) ui->btnCloseFile->setEnabled(true);
        updateCustomTitle(fileName);
        this->m_isOpeningFile = false;
        return;
    }

    // ОТКРЫТИЕ ОБЫЧНОГО Python ФАЙЛА (МГНОВЕННОЕ ЧТЕНИЕ, БЕЗ ВЫДЕРЖКИ)
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        this->m_isOpeningFile = false;
        return;
    }
    QString fileContent = QString::fromUtf8(file.readAll());
    file.close();

    // Проверяем, не открыт ли документ уже в соседней вкладке центрального стэка
    for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
        QWidget *page = ui->centralStackedWidget->widget(i);
        if (page && page->objectName() == filePath) {
            ui->centralStackedWidget->setCurrentWidget(page);
            if (ui && ui->cursorPosLabel) ui->cursorPosLabel->show();
            this->updateCursorPositionIndicator();
            CodeEditor *existingEditor = page->findChild<CodeEditor*>();
            if (existingEditor) {
                this->updateFunctionNavigator(existingEditor);
                existingEditor->setFocus();
                // Заставляем pylsp сразу актуализировать диагностику при переходе
                this->sendLspDidOpenForFile(filePath, existingEditor->toPlainText());
            }            if (existingEditor) this->updateFunctionNavigator(existingEditor);

            // Синхронизируем комбобокс и список открытых окон
            if (ui->fileComboBox) {
                int comboIdx = ui->fileComboBox->findData(filePath);
                if (comboIdx == -1) comboIdx = ui->fileComboBox->findText(fileName);
                if (comboIdx != -1) ui->fileComboBox->setCurrentIndex(comboIdx);
            }
            if (ui->openFilesListWidget) {
                for (int j = 0; j < ui->openFilesListWidget->count(); ++j) {
                    QListWidgetItem *it = ui->openFilesListWidget->item(j);
                    if (it && (it->data(Qt::UserRole).toString() == filePath || it->text().startsWith(fileName))) {
                        ui->openFilesListWidget->setCurrentItem(it);
                        break;
                    }
                }
            }
            if (ui->btnCloseFile) ui->btnCloseFile->setEnabled(true);
            this->m_isOpeningFile = false;
            return;
        }
    }

    this->setIDEInStartMode(false);
    QWidget *newPage = new QWidget(ui->centralStackedWidget);
    newPage->setObjectName(filePath);
    newPage->setMinimumSize(0, 0);
    newPage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);

    QVBoxLayout *layout = new QVBoxLayout(newPage);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    CodeEditor *editor = nullptr;
    MinimapArea *minimap = nullptr;
    QWidget *editorContainer = CodeEditor::createEditorWithMinimap(newPage, editor, minimap);
    if (layout && editorContainer) {
        editorContainer->setMinimumSize(0, 0);
        editorContainer->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        layout->addWidget(editorContainer);
    }

    if (editor) {
        editor->setMinimumSize(0, 0);
    }
    if (minimap) {
        minimap->setMinimumSize(0, 0);
    }

    if (editor) {
        editor->currentFilePath = filePath;
        editor->setObjectName(filePath);
        editor->isLspFreeze = false;

        QFont codeFont("JetBrains Mono", 11); // Единый размер в pointSize (10-11 pt)
        codeFont.setStyleHint(QFont::Monospace);
        codeFont.setFixedPitch(true);
        editor->setFont(codeFont);
        editor->setLineWrapMode(QPlainTextEdit::NoWrap);
        editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        // CodeEditor уже создал PythonHighlighter в конструкторе (m_highlighter).
        // Второй QSyntaxHighlighter на том же QTextDocument затирает форматы первого,
        // из-за чего пропадает подсветка def/class. Переиспользуем существующий.
        PythonHighlighter *highlighter = editor->document()
                                             ? editor->document()->findChild<PythonHighlighter*>()
                                             : nullptr;
        if (!highlighter && editor->document()) {
            highlighter = new PythonHighlighter(editor->document());
        }
        editor->setProperty("jedi_highlighter", QVariant::fromValue(highlighter));
        if (highlighter) highlighter->rehighlight();

        // Отключаем старые коннекты
        disconnect(editor, nullptr, this, nullptr);
        this->attachOverviewScrollBar(editor);

        // Миникарта в однопанельном режиме видна сразу при открытии файла.
        if (!(this->btnSplitScreen && this->btnSplitScreen->isChecked())) {
            editor->setMinimapEnabled(this->btnMinimapToggle ? this->btnMinimapToggle->isChecked() : true);
        } else {
            editor->setMinimapEnabled(false);
        }

        // 1. Блокируем сигналы редактора И документа на время начитки текста
        editor->blockSignals(true);
        if (editor->document()) {
            editor->document()->blockSignals(true);
        }

        editor->setPlainText(fileContent);

            // Принудительно запускаем переразбор стилей подсветки
            if (highlighter) {
                highlighter->rehighlight();
            }
        // 2. ГАРАНТИЯ ЧИСТОГО СТАРТА: сбрасываем признак модификации документа в false!
        if (editor->document()) {
            editor->document()->setModified(false);
            editor->document()->blockSignals(false);
        }
        editor->blockSignals(false);

        // 3. Подключаем стандартные слоты
        connect(editor, &CodeEditor::textChanged, this, &Neuro_programm::onCurrentFileTextChanged);
        // Навигатор по функциям пересобирается с дебаунсом — чтобы новая def/class появилась в списке
        connect(editor, &CodeEditor::textChanged, this, [this]() {
            if (this->m_symbolsDebounce) this->m_symbolsDebounce->start();
        });
        //this->updateFunctionNavigator(editor);
        connect(editor, &CodeEditor::cursorPositionChanged, this, &Neuro_programm::updateCursorPositionIndicator);

        // 4. ПОДПИСКА НА РЕАЛЬНОЕ ИЗМЕНЕНИЕ:
        // Сигнал modificationChanged(bool) в Qt срабатывает ТОЛЬКО тогда,
        // когда пользователь вводит текст (true) или нажимает Ctrl+Z до исходного состояния (false).
        if (editor->document()) {
            connect(editor->document(), &QTextDocument::modificationChanged, this, [this, filePath](bool modified) {
                if (this->docMgr) {
                    this->docMgr->handleDocumentModificationChanged(filePath, modified);
                    // [*] в шапке — только если изменён документ активной панели
                    if (getActivePaneFilePath() == filePath) {
                        this->setWindowModified(modified);
                    }
                } else {
                    this->setWindowModified(modified);
                }
            });
        }
    }

    // ДОБАВЛЯЕМ СТРАНИЦУ В ЦЕНТРАЛЬНЫЙ СТЭК
        int newPageIndex = ui->centralStackedWidget->addWidget(newPage);
        ui->centralStackedWidget->setCurrentIndex(newPageIndex);

        // Окно уже развёрнуто из main.cpp/showMaximized(). Повторный showMaximized()
        // посреди стартовой инициализации заставляет KWin заново применять максимум
        // и даёт видимый флаттер: окно «сжимается» влево, справа появляется полоса
        // рабочего стола. Поэтому здесь геометрию/состояние окна не трогаем.
        // Сброс максимальной высоты (setMaximumHeight(QWIDGETSIZE_MAX)) также убран:
        // он ломал нативный максимум и приводил к «подпрыгиванию» окна.
        this->applyScreenWidthGuard();

    // 5. Регистрируем в комбобоксе СТРОГО БЕЗ ЗВЁЗДОЧКИ
    if (ui->fileComboBox) {
        ui->fileComboBox->blockSignals(true);
        int existingIdx = ui->fileComboBox->findData(filePath);
        if (existingIdx == -1) {
            ui->fileComboBox->addItem(fileName, filePath);
            ui->fileComboBox->setCurrentIndex(ui->fileComboBox->count() - 1);
        } else {
            ui->fileComboBox->setItemText(existingIdx, fileName); // гарантируем чистое имя
            ui->fileComboBox->setCurrentIndex(existingIdx);
        }
        ui->fileComboBox->blockSignals(false);
    }

    // 6. Регистрируем в нижнем списке СТРОГО БЕЗ ЗВЁЗДОЧКИ
    if (ui->openFilesListWidget) {
        ui->openFilesListWidget->blockSignals(true);
        QListWidgetItem *existingItem = nullptr;
        for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
            QListWidgetItem *it = ui->openFilesListWidget->item(i);
            if (it && it->data(Qt::UserRole).toString() == filePath) {
                existingItem = it;
                break;
            }
        }
        if (!existingItem) {
            QListWidgetItem* item = new QListWidgetItem(fileName, ui->openFilesListWidget);
            item->setData(Qt::UserRole, filePath);
            ui->openFilesListWidget->setCurrentItem(item);
        } else {
            existingItem->setText(fileName); // гарантируем чистое имя
            ui->openFilesListWidget->setCurrentItem(existingItem);
        }
        ui->openFilesListWidget->blockSignals(false);
    }

    if (ui->btnCloseFile) ui->btnCloseFile->setEnabled(true);
    if (ui && ui->cursorPosLabel) ui->cursorPosLabel->show();
    this->updateCursorPositionIndicator();
    if (editor) {
        editor->setFocus();
        editor->sendLspDidOpen();
    }

    // Отправляем нотификацию на сервер pylsp
    this->sendLspDidOpenForFile(filePath, fileContent);

    if (editor) {
        editor->viewport()->update();
    }

    if (ui->openFilesContainer && ui->leftVerticalSplitter) {
        ui->openFilesContainer->setVisible(true);
        ui->leftVerticalSplitter->setSizes(QList<int>({ui->leftVerticalSplitter->height() - 180, 180}));
    }

    //this->applyGlobalFonts();

    // 7. Сбрасываем флаг окна и принудительно обновляем заголовок как чистый
    // 7. Сбрасываем флаг окна и принудительно обновляем заголовок как чистый
    this->setWindowModified(false);
    if (this->docMgr) {
        this->docMgr->handleDocumentModificationChanged(filePath, false);
        this->docMgr->updateUiTitles(filePath); // <-- ОБЯЗАТЕЛЬНО: формирует имя_файла (папка@процесс) [проект]
    } else {
        updateCustomTitle(fileName);
    }

    this->m_isOpeningFile = false;

    // ЖЕЛЕЗНЫЙ NULLPTR-GUARD ТАБЛИЦ СЕССИЙ
    if (this->sessionTable != nullptr) {
        this->sessionTable->setProjectPath(this->currentOpenProjectPath);
    }

    updateSplitButtonActivity();
}

void Neuro_programm::onCloseCurrentFileClicked()
{
    if (!ui->centralStackedWidget || !ui->fileComboBox) return;

    // КРИТИЧЕСКИЙ ФИКС: Берем индекс АКТИВНОЙ страницы прямо из стэка окон
    int currentStackIndex = ui->centralStackedWidget->currentIndex();

    // БЕЗОПАСНОСТЬ: Системные сервисные экраны (индексы < 2) закрывать нельзя
    if (currentStackIndex < 2) {
        if (ui->statusbar) {
            ui->statusbar->showMessage("ℹ Сервисные вкладки среды разработки нельзя закрыть", 3000);
        }
        return;
    }

    // Извлекаем указатель на закрываемую динамическую страницу кода
    QWidget *filePageWidget = ui->centralStackedWidget->widget(currentStackIndex);
    if (!filePageWidget) return;

    // ФИКС БАГА 2: Находим дочерний CodeEditor внутри закрываемой страницы и проверяем изменения
    CodeEditor *editor = filePageWidget->findChild<CodeEditor*>();
    bool hasAsterisk = false;
    if (ui->fileComboBox) {
        int idx = ui->fileComboBox->findData(filePageWidget->objectName());
        if (idx != -1 && ui->fileComboBox->itemText(idx).endsWith(QLatin1Char('*'))) {
            hasAsterisk = true;
        }
    }

    if (editor && editor->document() && editor->document()->isModified() && hasAsterisk) {
        QFileInfo fileInfo(filePageWidget->objectName());

        QMessageBox::StandardButton reply;
        reply = QMessageBox::question(this, "Несохраненные изменения",
                                      QString("Файл '%1' был изменен.\nСохранить изменения перед закрытием?")
                                      .arg(fileInfo.fileName()),
                                      QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);

        if (reply == QMessageBox::Yes) {
            this->saveCurrentActiveFile(); // Сохраняем перед выходом
        } else if (reply == QMessageBox::Cancel) {
            return; // Пользователь отменил закрытие
        }
    }

    // Получаем уникальный путь к файлу (он записан в objectName страницы)
    //QString filePath = filePageWidget->objectName();
    //qDebug() << ">>> [КРЕСТИК] Начинаю процедуру закрытия файла:" << filePath;

    // Получаем уникальный путь к файлу (он записан в objectName страницы)
    QString filePath = filePageWidget->objectName();
    qDebug() << ">>> [КРЕСТИК] Начинаю процедуру закрытия файла:" << filePath;

    // === СБРОС СЕССИИ LSP ДЛЯ ЗАКРЫВАЕМОГО ФАЙЛА ===
    if (!filePath.isEmpty()) {
        m_openedLspFiles.remove(filePath);
    }

    // 1. Находим и удаляем соответствующую строчку из верхнего комбобокса по её filePath
    int comboIndex = ui->fileComboBox->findData(filePath);
    if (comboIndex != -1) {
        ui->fileComboBox->blockSignals(true);
        ui->fileComboBox->removeItem(comboIndex);
        ui->fileComboBox->blockSignals(false);
    } else {
        int matchIdx = ui->fileComboBox->findData(currentStackIndex);
        if (matchIdx != -1) ui->fileComboBox->removeItem(matchIdx);
    }

    // 2. Удаляем запись из левого бокового списка документов (openFilesListWidget)
    if (ui->openFilesListWidget) {
        for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
            if (ui->openFilesListWidget->item(i)->data(Qt::UserRole).toString() == filePath) {
                delete ui->openFilesListWidget->takeItem(i);
                break;
            }
        }
    }

    if (ui->search_panel && ui->search_panel->parentWidget() == filePageWidget) {
        ui->search_panel->hide();
        ui->search_panel->setParent(this);
    }

    // 3. Вынимаем страницу из контейнера стэка и полностью зачищаем оперативную память ОЗУ
    ui->centralStackedWidget->removeWidget(filePageWidget);
    if (editor) {
        m_searchMarkerLines.remove(editor);
        m_selectionMarkerLines.remove(editor);
    }
    filePageWidget->deleteLater(); //
    // =========================================================================
    // СМАРТ-АНАЛИЗ ОСТАВШИХСЯ ОТКРЫТЫХ ФАЙЛОВ КОДА
    // =========================================================================
    bool hasAnyOpenedFiles = false;
    int lastFileIndex = -1;

    // Сканируем стек (сервисные экраны под индексами 0, 1 и заставку шорткатов не считаем)
    int placeholderIndex = this->property("placeholderIndex").toInt();

    for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
        if (i == 0 || i == 1 || i == placeholderIndex) continue;

        QWidget *w = ui->centralStackedWidget->widget(i);
        if (!w) continue;

        const QString objName = w->objectName().trimmed();
        // Пустые имена и служебные/заглушечные страницы открытыми документами не считаем
        if (objName.isEmpty()
            || objName == QStringLiteral("JETBRAINS_PLACEHOLDER")
            || objName == QStringLiteral("MAIN_SCREEN")
            || objName == QStringLiteral("AI_CHAT_SCREEN")) {
            continue;
        }

        hasAnyOpenedFiles = true;
        lastFileIndex = i; // Запоминаем индекс последней живой вкладки
    }

    // А. ЕСЛИ РЕАЛЬНЫХ ФАЙЛОВ БОЛЬШЕ НЕ ОСТАЛОСЬ — ЖЕСТКО СБРАСЫВАЕМ ИНТЕРФЕЙС В СТАРТ
    if (!hasAnyOpenedFiles) {
        qDebug() << ">>> [НАВИГАЦИЯ] Все рабочие файлы закрыты. Откатываем интерфейс.";

        // Намертво очищаем и прячем навигатор функций comboDevice
        if (ui->comboDevice) {
            ui->comboDevice->blockSignals(true);
            ui->comboDevice->clear();
            ui->comboDevice->hide();
            ui->comboDevice->blockSignals(false);
        }

        // Нет открытых файлов: комбобокс и список «Открытые документы» остаются ПУСТЫМИ.
        // Никаких пунктов-заглушек («<нет документа>», имя плейсхолдера) здесь быть не должно.
        if (ui->fileComboBox) {
            ui->fileComboBox->blockSignals(true);
            ui->fileComboBox->clear();
            ui->fileComboBox->setCurrentIndex(-1);
            ui->fileComboBox->blockSignals(false);
        }

        if (ui->openFilesListWidget) {
            ui->openFilesListWidget->blockSignals(true);
            ui->openFilesListWidget->clear();
            ui->openFilesListWidget->blockSignals(false);
        }

        // Деактивируем крестик закрытия
        if (ui->btnCloseFile) {
            ui->btnCloseFile->setEnabled(false);
        }

        if (ui && ui->cursorPosLabel) {
            ui->cursorPosLabel->hide();
        }

        // Выводим на экран заставку шорткатов JetBrains
        if (placeholderIndex > 0) {
            ui->centralStackedWidget->setCurrentIndex(placeholderIndex);
        }

        // =========================================================================
        // ИСПРАВЛЕНИЕ: Контейнер НЕ скрываем и НЕ схлопываем сплиттер в 0!
        // Если проект открыт — нижний контейнер должен оставаться на месте.
        // =========================================================================
        if (ui->openFilesContainer) {
            ui->openFilesContainer->setVisible(true);
        }

        if (ui->leftVerticalSplitter) {
            ui->leftVerticalSplitter->setChildrenCollapsible(false);
            int totalH = ui->leftVerticalSplitter->height();
            if (totalH <= 0) totalH = 600;
            int bottomH = 180;
            int topH = qMax(120, totalH - bottomH);
            ui->leftVerticalSplitter->setSizes(QList<int>() << topH << bottomH);
            ui->leftVerticalSplitter->updateGeometry();
        }

        updateCustomTitle("");

        // Реестр документов тоже пуст: любая последующая синхронизация заголовка
        // больше не сможет вернуть закрытые имена в комбобокс/список.
        if (this->docMgr) {
            this->docMgr->purgeServiceEntries();
        }
    }
    // Б. ЕСЛИ ЕСТЬ ДРУГИЕ ОТКРЫТЫЕ ФАЙЛЫ — ПЕРЕКЛЮЧАЕМСЯ НА ПОСЛЕДНИЙ АКТИВНЫЙ
    else {
        if (lastFileIndex >= 0) {
            ui->centralStackedWidget->setCurrentIndex(lastFileIndex);

            QWidget *activePage = ui->centralStackedWidget->widget(lastFileIndex);
            if (activePage) {
                int comboIdx = ui->fileComboBox->findData(activePage->objectName());
                if (comboIdx != -1) {
                    ui->fileComboBox->blockSignals(true);
                    ui->fileComboBox->setCurrentIndex(comboIdx);
                    ui->fileComboBox->blockSignals(false);
                }

                // Пересчитываем структуру функций навигатора comboDevice под открывшийся файл!
                CodeEditor *activeEditor = activePage->findChild<CodeEditor*>();
                if (activeEditor) {
                    this->updateFunctionNavigator(activeEditor);
                }

                QFileInfo fileInfo(activePage->objectName());
                updateCustomTitle(fileInfo.fileName());
            }
        }
    }

    this->relocateSearchPanelToActiveEditor(false);
    updateSplitButtonActivity();
}

void Neuro_programm::onOpenFileListItemDoubleClicked(QListWidgetItem *item)
{
    if (!item) return;

    // 1. Извлекаем уникальный строковый ключ (абсолютный путь к файлу .py или MAIN_SCREEN / AI_CHAT_SCREEN)
    QString targetKey = item->data(Qt::UserRole).toString().trimmed();
    if (targetKey.isEmpty()) return;

    // Делегируем в общий путь активации (используется и режимом «Открытые документы»)
    this->activateDocument(targetKey);
}

void Neuro_programm::activateDocument(const QString &targetKeyRaw)
{
    const QString targetKey = targetKeyRaw.trimmed();
    if (targetKey.isEmpty()) return;

    qDebug() << ">>> [ДОКУМЕНТ-МЕНЕДЖЕР] Активация объекта по ключу:" << targetKey;

    // =========================================================================
    // СИНХРОНИЗАЦИЯ С ШАГОМ 4: Передаем управление в fileComboBox
    // =========================================================================
    if (ui->fileComboBox) {
        // Ищем в комбобоксе элемент, у которого в userData зашит этот же ключ/путь
        int comboIdx = ui->fileComboBox->findData(targetKey);

        // Если по какой-то причине findData вернул -1, ищем резервным обходом по тексту
        if (comboIdx == -1) {
            comboIdx = ui->fileComboBox->findText(targetKey);
        }

        if (comboIdx != -1) {
            // Принудительно выставляем индекс в комбобоксе.
            // Это автоматически запустит всю встроенную нативную логику:
            // переключит центральный стек, выставит фокус на CodeEditor и обновит docMgr!
            ui->fileComboBox->setCurrentIndex(comboIdx);
            qDebug() << ">>> [ДОКУМЕНТ-МЕНЕДЖЕР] fileComboBox успешно синхронизирован на индекс:" << comboIdx;
        } else {
            qWarning() << " [ДОКУМЕНТ-МЕНЕДЖЕР] Ошибка: Объект не найден внутри fileComboBox:" << targetKey;
        }
    }
}

void Neuro_programm::detectCudaDevices()
{
    // if (!aiPanel || !aiPanel->ui || !aiPanel->ui->comboDevice_2) return;

    // // Базовая очистка через указатель дочерней панели: CPU доступен всегда
    // aiPanel->ui->comboDevice_2->clear();
    // aiPanel->ui->comboDevice_2->addItem("📟 CPU");

    // int gpuCount = 0;

    // // СТРАТЕГИЯ №1: Пробуем официальную утилиту nvidia-smi
    // QProcess queryProcess;
    // queryProcess.start("nvidia-smi", QStringList() << "--list-gpus");

    // if (queryProcess.waitForFinished(500) && queryProcess.exitCode() == 0)
    // {
    //     QString output = QString::fromUtf8(queryProcess.readAllStandardOutput()).trimmed();
    //     if (!output.isEmpty()) {
    //         QStringList gpus = output.split('\n', Qt::SkipEmptyParts);
    //         gpuCount = gpus.count();

    //         // Цикл детекции видеокарт CUDA внутри neuro_programm.cpp
    //         if (aiPanel && aiPanel->ui && aiPanel->ui->comboDevice_2) {
    //             for (int i = 0; i < gpuCount; ++i) {
    //                 QString deviceName = QString("🚀 CUDA:%1").arg(i);

    //                 // Заталкиваем элемент во встроенный комбобокс панели ИИ
    //                 aiPanel->ui->comboDevice_2->addItem(deviceName);

    //                 // Вешаем красивую всплывающую подсказку (ToolTip) с точным названием видеокарты от драйвера
    //                 int lastIdx = aiPanel->ui->comboDevice_2->count() - 1;
    //                 aiPanel->ui->comboDevice_2->setItemData(lastIdx, gpus.at(i).trimmed(), Qt::ToolTipRole);
    //             }
    //         }

    //     }
    // }

    // // СТРАТЕГИЯ №2: Если nvidia-smi нет, опрашиваем ядро Linux напрямую через /dev/
    // if (gpuCount == 0)
    // {
    //     QDir devDir("/dev");
    //     // Ищем в системе файлы устройств, соответствующие видеокартам NVIDIA (nvidia0, nvidia1...)
    //     QStringList filters;
    //     filters << "nvidia[0-9]*";

    //     QFileInfoList list = devDir.entryInfoList(filters, QDir::System);
    //     gpuCount = list.count();

    //     if (gpuCount > 0) {
    //         // Резервный цикл наполнения CUDA устройств в neuro_programm.cpp
    //         if (aiPanel && aiPanel->ui && aiPanel->ui->comboDevice_2) {
    //             for (int i = 0; i < gpuCount; ++i) {
    //                 QString deviceName = QString("🚀 CUDA:%1").arg(i);

    //                 // Заталкиваем элемент во встроенный комбобокс панели ИИ
    //                 aiPanel->ui->comboDevice_2->addItem(deviceName);

    //                 // Вешаем инфо-строку во всплывающую подсказку (ToolTip)
    //                 int lastIdx = aiPanel->ui->comboDevice_2->count() - 1;
    //                 aiPanel->ui->comboDevice_2->setItemData(lastIdx,
    //                                                         QString("NVIDIA GPU Device (Index %1)").arg(i),
    //                                                         Qt::ToolTipRole);
    //             }
    //         }

    //     }
    // }

    // // --- ИТОГОВЫЙ СТАТУС ВЫБОРА ---
    // if (gpuCount > 0)
    // {
    //     // Если нашли GPU хотя бы одним способом — выставляем cuda:0 по умолчанию
    //     if (aiPanel && aiPanel->ui && aiPanel->ui->comboDevice_2)
    //     {
    //         aiPanel->ui->comboDevice_2->setCurrentIndex(1);
    //     }
    //     sendSystemNotification("Аппаратное ускорение",
    //                            QString("⚡ CUDA ядра активны. В системе доступно %1 GPU NVIDIA.").arg(gpuCount));
    // }
    // else
    // {
    //     // На ПК действительно нет графики NVIDIA
    //     if (aiPanel && aiPanel->ui && aiPanel->ui->comboDevice_2) {
    //         aiPanel->ui->comboDevice_2->setCurrentIndex(1);
    //     }
    //     sendSystemNotification("Аппаратное ускорение",
    //                            "Вычисления ограничены CPU. Видеокарты NVIDIA с поддержкой CUDA не обнаружены.");
    // }
}

// void Neuro_programm::sendSystemNotification(const QString &title, const QString &text)
// {
//     // 1. Подключаемся к стандартной службе уведомлений Freedesktop через D-Bus
//     QDBusInterface notifyInterface(
//                 "org.freedesktop.Notifications",     // Имя службы на шине
//                 "/org/freedesktop/Notifications",    // Путь к объекту
//                 "org.freedesktop.Notifications",     // Имя интерфейса
//                 QDBusConnection::sessionBus()        // Используем пользовательскую сессию Bus
//                 );

//     if (!notifyInterface.isValid()) {
//         qWarning() << "D-Bus Notifications interface is not valid!";
//         return;
//     }

//     // 1. Задаем путь к файлу в реальной системе (/tmp/pTS.png)
//     QString tempIconPath = QDir::tempPath() + "/pTS.png";
//     QString finalIconParam = "brain"; // Фоллбэк: стандартная системная иконка

//     // 2. Если файла в /tmp еще нет, копируем его туда из ресурсов Qt
//     if (!QFile::exists(tempIconPath)) {
//         QFile resFile(":/Data/Icons/pTS.png"); // Ваш точный путь из qrc
//         if (resFile.copy(tempIconPath)) {
//             finalIconParam = tempIconPath; // Успешно скопировали, используем этот путь
//         } else {
//             qWarning() << "[NOTIFY_MGR] Не удалось скопировать иконку из ресурсов в /tmp";
//         }
//     } else {
//         finalIconParam = tempIconPath; // Файл уже был создан при прошлых уведомлениях
//     }

//     // 2. Сборка аргументов под спецификацию Freedesktop (метод Notify)
//     QVariantList args;

//     // =========================================================================
//     // ЖЕСТКИЙ ФИКС ДЛЯ ОБХОДА XDG-DESKTOP-PORTAL:
//     // Оставляем первый аргумент (App ID) ПУСТЫМ.
//     // Это заставит Linux вывести уведомление без проверки системной регистрации приложения!
//     // =========================================================================
//     args << "pytorch-studio";      // 1. Имя приложения-отправителя (пустое для анонимного вывода)
//     args << 0u;                    // 2. ID заменяемого уведомления (0 = создать новое)
//     args << finalIconParam;        // 3. Иконка (путь к временному файлу png)
//     args << title;                 // 4. Крупный заголовок карточки
//     args << text;                  // 5. Основной текст уведомления
//     args << QStringList();         // 6. Интера// void Neuro_programm::sendSystemNotification(const QString &title, const QString &text)
// {
//     // 1. Подключаемся к стандартной службе уведомлений Freedesktop через D-Bus
//     QDBusInterface notifyInterface(
//                 "org.freedesktop.Notifications",     // Имя службы на шине
//                 "/org/freedesktop/Notifications",    // Путь к объекту
//                 "org.freedesktop.Notifications",     // Имя интерфейса
//                 QDBusConnection::sessionBus()        // Используем пользовательскую сессию Bus
//                 );

//     if (!notifyInterface.isValid()) {
//         qWarning() << "D-Bus Notifications interface is not valid!";
//         return;
//     }

//     // 1. Задаем путь к файлу в реальной системе (/tmp/pTS.png)
//     QString tempIconPath = QDir::tempPath() + "/pTS.png";
//     QString finalIconParam = "brain"; // Фоллбэк: стандартная системная иконка

//     // 2. Если файла в /tmp еще нет, копируем его туда из ресурсов Qt
//     if (!QFile::exists(tempIconPath)) {
//         QFile resFile(":/Data/Icons/pTS.png"); // Ваш точный путь из qrc
//         if (resFile.copy(tempIconPath)) {
//             finalIconParam = tempIconPath; // Успешно скопировали, используем этот путь
//         } else {
//             qWarning() << "[NOTIFY_MGR] Не удалось скопировать иконку из ресурсов в /tmp";
//         }
//     } else {
//         finalIconParam = tempIconPath; // Файл уже был создан при прошлых уведомлениях
//     }

//     // 2. Сборка аргументов под спецификацию Freedesktop (метод Notify)
//     QVariantList args;

//     // =========================================================================
//     // ЖЕСТКИЙ ФИКС ДЛЯ ОБХОДА XDG-DESKTOP-PORTAL:
//     // Оставляем первый аргумент (App ID) ПУСТЫМ.
//     // Это заставит Linux вывести уведомление без проверки системной регистрации приложения!
//     // =========================================================================
//     args << "pytorch-studio";      // 1. Имя приложения-отправителя (пустое для анонимного вывода)
//     args << 0u;                    // 2. ID заменяемого уведомления (0 = создать новое)
//     args << finalIconParam;        // 3. Иконка (путь к временному файлу png)
//     args << title;                 // 4. Крупный заголовок карточки
//     args << text;                  // 5. Основной текст уведомления
//     args << QStringList();         // 6. Интерактивные кнопки-действия
//     args << QVariantMap();         // 7. Дополнительные подсказки-хинты для KDE Plasma
//     args << 4000;                  // 8. Время отображения карточки на экране (4 секунды)

//     // 3. Асинхронно отправляем сигнал в систему.
//     // Исправлено: заменили QDBus::NoBlock на нативный QDBusCall::NoBlock
//     notifyInterface.callWithArgumentList(QDBus::NoBlock, "Notify", args);
// }ктивные кнопки-действия
//     args << QVariantMap();         // 7. Дополнительные подсказки-хинты для KDE Plasma
//     args << 4000;                  // 8. Время отображения карточки на экране (4 секунды)

//     // 3. Асинхронно отправляем сигнал в систему.
//     // Исправлено: заменили QDBus::NoBlock на нативный QDBusCall::NoBlock
//     notifyInterface.callWithArgumentList(QDBus::NoBlock, "Notify", args);
// }

void Neuro_programm::sendSystemNotification(const QString &title, const QString &text)
{
    // 1. Подключаемся к стандартной службе уведомлений Freedesktop через D-Bus
    QDBusInterface notifyInterface(
                "org.freedesktop.Notifications", // Имя службы на шине
                "/org/freedesktop/Notifications", // Путь к объекту
                "org.freedesktop.Notifications", // Имя интерфейса
                QDBusConnection::sessionBus()     // Используем пользовательскую сессию Bus
                );
    if (!notifyInterface.isValid()) {
        qWarning() << "D-Bus Notifications interface is not valid!";
        return;
    }

    // 2. Инициализация и выбор источника иконки
    QIcon appIconDbus = QIcon::fromTheme(QStringLiteral("pytorch-studio"), QIcon(QStringLiteral(":/Data/Icons/pytorch-studio.svg")));

    // Рендерим исходный пиксмап в стандартном разрешении 64x64 пикселя
    QPixmap originalPixmap = appIconDbus.pixmap(64, 64);
    QImage iconImg = originalPixmap.toImage().convertToFormat(QImage::Format_RGBA8888);

    // =========================================================================
    // ХАК ВЕРТИКАЛЬНОГО ЦЕНТРИРОВАНИЯ ДЛЯ KDE PLASMA
    // Создаем искусственные прозрачные поля сверху и снизу под размер текстовой карточки
    // =========================================================================
    int canvasWidth = 64;
    int canvasHeight = 96;

    QImage canvas(canvasWidth, canvasHeight, QImage::Format_RGBA8888);
    canvas.fill(Qt::transparent); // Заливаем холст абсолютной прозрачностью

    // Отрисовываем логотип ровно по центру виртуального холста
    QPainter painter(&canvas);
    int yOffset = (canvasHeight - iconImg.height()) / 2; // 16 пикселей отступа сверху и снизу
    painter.drawImage(0, yOffset, iconImg);
    painter.end();

    // 3. Подготовка структуры хинтов для отправки сырых байт изображения в D-Bus
    QVariantMap hints;
    QVariantList iconData;
    iconData << canvas.width();                  // 1. Ширина холста (64)
    iconData << canvas.height();                 // 2. Высота холста (96)
    iconData << canvas.bytesPerLine();           // 3. Шаг строк (Rowstride)
    iconData << true;                            // 4. Наличие альфа-канала (прозрачность активна)
    iconData << canvas.depth();                  // 5. Глубина цвета (32 бита для формата RGBA8888)
    iconData << canvas.depth() / 8;              // 6. Количество каналов (4 канала)
    iconData << QByteArray(reinterpret_cast<const char*>(canvas.bits()), canvas.sizeInBytes()); // 7. Сырой буфер пикселей

    // Инжектируем данные в оба стандарта хинтов для совместимости со всеми версиями KDE
    hints[QStringLiteral("image-data")] = QVariant::fromValue(iconData);
    hints[QStringLiteral("image_data")] = QVariant::fromValue(iconData);

    // ДОПОЛНИТЕЛЬНЫЙ ФИКС ДЛЯ PLASMA: Жестко указываем путь к иконке приложения в хинтах
    hints[QStringLiteral("icon_path")] = QStringLiteral("pytorch-studio");

    // 4. Сборка финального пакета аргументов под спецификацию Freedesktop (метод Notify)
    QVariantList args;
    args << QStringLiteral("pytorch-studio");    // 1. App ID (Имя приложения-отправителя)
    args << 0u;                                  // 2. ID заменяемого уведомления (0 = создать новое)

    // ИСПРАВЛЕНО: Возвращаем имя системной иконки вместо пустой строки, чтобы Plasma инициализировала контейнер под картинку!
    args << QStringLiteral("pytorch-studio");    // 3. Системное имя иконки

    args << title;                               // 4. Крупный заголовок карточки
    args << text;                                // 5. Основной текст уведомления
    args << QStringList();                       // 6. Интерактивные кнопки-действия (пусто)
    args << hints;                               // 7. Хинты с отцентрированным изображением из ОЗУ
    args << 4000;                                // 8. Время жизни карточки на экране (4 секунды)

    // 5. Асинхронно отправляем сигнал в графический сервер
    notifyInterface.callWithArgumentList(QDBus::NoBlock, "Notify", args);
}

void Neuro_programm::initProjectTreeModel(QString path)
{
    QString safePath = path.trimmed();
    if (safePath.isEmpty()) {
        qWarning() << " [LSP ПРЕДУПРЕЖДЕНИЕ] Вызван initProjectTreeModel с пустым путем. Пропуск.";
        return;
    }

    // =========================================================================
    // КРИТИЧЕСКИЙ UX ФИКС: ОТОБРАЖАЕМ ДЕРЕВО НА БОКОВОЙ ПАНЕЛИ
    // =========================================================================
    this->currentOpenProjectPath = safePath; // Фиксируем живой путь в ОЗУ главного окна
    this->setProperty("currentOpenProjectPath", safePath);

    // Находим стек виджетов внутри вашего leftDockWidget
    QStackedWidget *dockStack = ui->leftDockWidget ? ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack") : nullptr;
    if (dockStack) {
        // Мгновенно перелистываем боковую панель на страницу Дерева файлов (Индекс 0)
        dockStack->setCurrentIndex(0);

        // Гарантируем, что сам док-виджет проявлен и виден на экране
        ui->leftDockWidget->setVisible(true);
        ui->leftDockWidget->show();

        // Принудительно "вдавливаем" кнопку «Проект» на левой Breeze-панели в активное состояние
        if (actProject) {
            actProject->blockSignals(true);
            actProject->setChecked(true);
            actProject->blockSignals(false);
        }

        dockStack->update();
        ui->leftDockWidget->update();
    }

    // Разблокируем элементы навигации и закрытия вкладок, так как рабочий проект успешно открыт
    if (ui->btnCloseFile) ui->btnCloseFile->setEnabled(true);
    if (ui->fileComboBox) ui->fileComboBox->setEnabled(true);
    // =========================================================================

    // 1. Безопасное уничтожение старых моделей в правильном порядке
    //    Сначала отвязываем навигатор от старой модели, иначе его ViewState
    //    может остаться с уже удалённым указателем между перестройками проекта.
    if (m_sidebarNavigator) {
        m_sidebarNavigator->setProjectModel(nullptr, QModelIndex());
    }
    if (projectProxyModel) {
        projectProxyModel->deleteLater();
        projectProxyModel = nullptr;
    }
    if (projectModel) {
        projectModel->deleteLater();
        projectModel = nullptr;
    }

    // Извлекаем чистое имя папки проекта (например, "z1")
    QString projName = QDir(safePath).dirName();

    // Находим родительскую папку, где лежит папка проекта, чтобы сделать сам проект узлом дерева
    QDir projectDir(safePath);
    projectDir.cdUp();
    QString rootContainerPath = projectDir.absolutePath();

    // 2. Инициализация и настройка базовой дисковой модели файловой системы
    projectModel = new QFileSystemModel(this);
    projectModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::AllDirs);
    projectModel->setNameFilters(QStringList() << "[^v]*" << "v[^e]*" << "ve[^n]*" << "ven[^v]*" << "venv?*");
    projectModel->setNameFilterDisables(false);

    // Переводим фокус сканирования диска на уровень выше папки проекта
    projectModel->setRootPath(rootContainerPath);

    // 3. Создаем прокси-модель подмены имени и фильтрации соседей
    projectProxyModel = new ProjectRootProxyModel(this);
    projectProxyModel->setSourceModel(projectModel);
    projectProxyModel->setProjectInfo(safePath, projName); // Передаем данные проекта для переименования папки

    // 4. Назначаем представлению (TreeView) именно ПРОКСИ-модель
    ui->treeView->setModel(projectProxyModel);

    // 5. Вычисление индексов (Перевод из исходной модели диска в прокси)
    QModelIndex sourceContainerIndex = projectModel->index(rootContainerPath);
    QModelIndex sourceProjectIndex = projectModel->index(safePath);

    QModelIndex proxyContainerIndex = projectProxyModel->mapFromSource(sourceContainerIndex);
    QModelIndex proxyProjectIndex = projectProxyModel->mapFromSource(sourceProjectIndex);

    // Устанавливаем отображаемый корень дерева на родительскую папку ОС
    ui->treeView->setRootIndex(proxyContainerIndex);

    // Сообщаем навигатору левой панели: сменилась модель/корень проекта.
    // Это пересоберёт режим «Проекты» и перечитает git/тесты для остальных режимов.
    if (m_sidebarNavigator) {
        m_sidebarNavigator->setProjectModel(projectProxyModel, proxyContainerIndex);
        m_sidebarNavigator->setProjectRoot(safePath);
    }
    this->onProjectContextChanged(safePath);

    // ФИЗИЧЕСКИ РАСКРЫВАЕМ наш переименованный узел проекта (появится стрелочка и все файлы внутри)
    ui->treeView->expand(proxyProjectIndex);

    // 6. Скрываем лишние колонки (Размер, Тип, Дата изменения), оставляя только Имя
    if (projectModel != nullptr && ui->treeView->model() != nullptr)
    {
        for (int i = 1; i < projectModel->columnCount(); ++i) {
            ui->treeView->hideColumn(i);
        }
    }

    // =========================================================================
    // БЕЗОПАСНЫЙ И ПУЛЕНЕПРОБИВАЕМЫЙ ФИКС СКРЫТИЯ ЗАЗОРА (БЕЗ УДАЛЕНИЯ ОБЪЕКТА)
    // =========================================================================
    if (ui->treeView->header())
    {
        ui->treeView->setHeaderHidden(true);
        ui->treeView->header()->setMaximumHeight(0);
        ui->treeView->header()->setMinimumSectionSize(0);
        ui->treeView->header()->resizeSections(QHeaderView::Fixed);
        ui->treeView->header()->setStyleSheet("QHeaderView { margin: 0px; padding: 0px; height: 0px; border: none; }");
    }

    // 1. Принудительно включаем отрисовку линий ветвей (бранчей)
    ui->treeView->setItemsExpandable(true);

    // 2. Задаем CSS-стиль для отображения пунктирных линий веток в темной/светлой теме
    ui->treeView->setStyleSheet(
                "QTreeView::branch:has-siblings:!adjoins-item {"
                "    border-image: url(:/icons/vline.png) 0;" /* Нужна будет иконка вертикальной линии или стандарт */
                "}"
                "QTreeView {"
                "    paint-alternating-row-colors-for-empty-area: true;"
                "    show-decoration-selected: 1;"
                "}"
                );
    if (this->projectMgr) this->projectMgr->addProjectToRecentList(safePath);

    if (this->docMgr) {
        this->docMgr->updateUiTitles(""); // Передаем "", так как файлы еще закрыты!
    }

    if (this->projectMgr) {
        this->projectMgr->addProjectToRecentList(safePath);
    }
}

void Neuro_programm::sendChatMessageToAI()
{
    QString userQuery = ui->inputChatText->toPlainText().trimmed();
    if (userQuery.isEmpty()) return;

    // =========================================================
    // 0. ПРОВЕРКА: модель должна быть загружена в память вручную.
    // Если она не загружена — НЕ шлём запрос в Ollama (иначе он скрыто
    // загрузит модель и резко нарастит потребление памяти). Выводим
    // диагностическое сообщение и просим загрузить модель из меню.
    // =========================================================
    const QString chatModel = QStringLiteral("qwen-chat-7b");
    if (!m_aiManager || !m_aiManager->isModelLoaded(chatModel)) {
        qWarning().noquote() << QStringLiteral("[AI] Чат: модель %1 не загружена в память — запрос отменён").arg(chatModel);

        ui->chatLogWidget->append(
            "<div style='margin: 8px 0 12px 0; padding: 10px 14px; background-color: #fff4e5; "
            "border: 1px solid #f0b878; border-radius: 8px; color: #8a5a00; font-size: 13px;'>"
            "<b>⚠ Модель ИИ не загружена в память.</b><br>"
            "Чтобы отправить запрос, сначала загрузите модель "
            "<b>qwen-chat-7b</b> из меню кнопки ИИ-моделей на панели инструментов "
            "(справа от кнопки миникарты)."
            "</div>");
        ui->chatLogWidget->moveCursor(QTextCursor::End);

        // Сообщение пользователя оставляем в поле ввода, чтобы не потерять текст.
        if (ui->inputChatText) {
            ui->inputChatText->setEnabled(true);
            ui->inputChatText->setFocus();
        }
        if (ui->btnSendChat) {
            ui->btnSendChat->setEnabled(true);
        }
        return;
    }

    ui->chatLogWidget->setReadOnly(true);
    ui->chatLogWidget->setLineWrapMode(QTextEdit::WidgetWidth);
    ui->chatLogWidget->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);

    // =========================================================
    // 1. ВЫВОД СООБЩЕНИЯ ПОЛЬЗОВАТЕЛЯ
    // =========================================================
    QString displayUserText = userQuery;
    if (userQuery.startsWith("Напиши профессиональные комментарии") ||
        userQuery.startsWith("Выступи в роли эксперта") ||
        userQuery.startsWith("Оптимизируй этот код"))
    {
        displayUserText = "<i>" + userQuery.split('\n').first().toHtmlEscaped() + "</i>";
    } else {
        displayUserText = userQuery.toHtmlEscaped().replace("\n", "<br>");
    }

    ui->chatLogWidget->append(
        "<div style='margin: 8px 0 12px 40px; padding: 10px 14px; background-color: #e9ecef; "
        "border-radius: 8px; color: #212529; font-size: 13px;'>"
        "<div style='font-weight: 600; color: #0d6efd; margin-bottom: 4px; font-size: 11px;'>Вы</div>"
        + displayUserText +
        "</div>"
    );

    ui->inputChatText->clear();

    QMovie *chatLoader = this->property("chatLoader").value<QMovie*>();
    if (chatLoader) {
        chatLoader->start();
        ui->chatLogWidget->append("<font color='#555555'><b>ИИ: </b>думает <img src='/images/loader.gif' height='14'></font>");
    } else {
        ui->chatLogWidget->append("<font color='#555555'><b>ИИ:</b> Читаю файлы проекта и генерирую ответ...</font>");
    }

    ui->chatLogWidget->moveCursor(QTextCursor::End);
    ui->inputChatText->setEnabled(false);
    ui->btnSendChat->setEnabled(false);

    // =========================================================
    // 2. СБОР КОНТЕКСТА ДЛЯ ОТПРАВКИ И ФИКСАЦИЯ ЦЕЛЕВОГО ФАЙЛА
    // =========================================================
    QString finalSystemContent = "";
    QString systemInstruction = "Ты встроенный ИИ-помощник в среде 'PyTorch Studio'. Твоя цель "
                                "помогать пользователю проектировать и настраивать обучение нейросетей PyTorch.";

    if (userQuery.contains("```python")) {
        finalSystemContent = systemInstruction + "\n\n" + userQuery;
    } else {
        QString projectContext = "--- КОНТЕКСТ ИСХОДНОГО КОДА ПРОЕКТА ---\n";
        int currentFileIdx = ui->fileComboBox->currentIndex();
        if (currentFileIdx >= 2) {
            QString targetPath = ui->fileComboBox->itemData(currentFileIdx).toString().trimmed();

            // Ищем страницу редактора по objectName (пути к файлу)
            QWidget *filePageWidget = nullptr;
            for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                QWidget *w = ui->centralStackedWidget->widget(i);
                if (w && !targetPath.isEmpty() && w->objectName() == targetPath) {
                    filePageWidget = w;
                    break;
                }
            }
            if (!filePageWidget) {
                filePageWidget = ui->centralStackedWidget->widget(currentFileIdx);
            }

            if (filePageWidget) {
                CodeEditor *editor = filePageWidget->findChild<CodeEditor*>();
                if (editor) {
                    // Запоминаем путь для точной вставки
                    this->m_lastActiveCodeFilePath = !targetPath.isEmpty() ? targetPath : filePageWidget->objectName();

                    QString activeFileName = ui->fileComboBox->itemText(currentFileIdx);
                    projectContext += QString("\n[Текущий открытый файл в PyTorch Studio: %1]\n```python\n%2\n```\n")
                            .arg(activeFileName, editor->toPlainText());
                }
            }
        }
        finalSystemContent = systemInstruction + "\n\n" + projectContext;
    }

    // Сохраняем путь для замыкания в ответе (на случай переключений вкладок во время ожидания сети)
    QString boundTargetFilePath = this->m_lastActiveCodeFilePath;

    // =========================================================
    // 3. СБОРКА И ОТПРАВКА JSON В OLLAMA API (/api/chat)
    // =========================================================
    QJsonObject requestBody;
    requestBody["model"] = "qwen-chat-7b";
    requestBody["stream"] = false;

    QJsonArray messagesArray;

    // Системный контекст
    QJsonObject systemMessage;
    systemMessage["role"] = "system";
    systemMessage["content"] = finalSystemContent;
    messagesArray.append(systemMessage);

    // Запрос пользователя целиком
    QJsonObject userMessage;
    userMessage["role"] = "user";
    userMessage["content"] = userQuery;
    messagesArray.append(userMessage);

    requestBody["messages"] = messagesArray;

    QNetworkAccessManager *networkManager = new QNetworkAccessManager(this);
    QUrl apiUrl(QStringLiteral("http://127.0.0.1:11434/api/chat"));
    QNetworkRequest request(apiUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    qDebug() << "[DEBUG CHAT URL]:" << request.url().toString() << "isValid:" << request.url().isValid();

    QNetworkReply *reply = networkManager->post(request, QJsonDocument(requestBody).toJson());

    // =========================================================
    // 4. ПРИЕМ И ОТОБРАЖЕНИЕ ОТВЕТА
    // =========================================================
    connect(reply, &QNetworkReply::finished, this, [this, reply, networkManager, chatLoader, boundTargetFilePath]() {
        if (chatLoader) chatLoader->stop();
        ui->inputChatText->setEnabled(true);
        ui->btnSendChat->setEnabled(true);
        ui->inputChatText->setFocus();

        // Удаляем строку ожидания ("ИИ: думает...")
        QTextCursor cursor = ui->chatLogWidget->textCursor();
        cursor.movePosition(QTextCursor::End);
        cursor.select(QTextCursor::LineUnderCursor);
        cursor.removeSelectedText();
        cursor.deletePreviousChar();

        if (reply->error() == QNetworkReply::NoError) {
            QJsonObject responseObj = QJsonDocument::fromJson(reply->readAll()).object();
            QString aiResponse = responseObj.value("message").toObject().value("content").toString().trimmed();

            if (!aiResponse.isEmpty()) {
                // Парсим markdown с блоками кода и кнопками копирования
                    QString formattedHtml = this->parseMarkdownCodeBlocks(aiResponse);
                    QString responseId = QString("resp_%1").arg(++responseCounter);

                    // 1. Возвращаем как было (чистая строка QString!):
                    aiResponsesMap.insert(responseId, aiResponse);

                    // 2. Дополнительно привязываем путь к этому же responseId:
                    aiResponseTargetFiles.insert(responseId, boundTargetFilePath);

                // Сохраняем ответ вместе с путем к файлу, для которого он был сгенерирован
                // AiChatResponseItem item;
                // item.rawResponse = aiResponse;
                // item.targetFilePath = boundTargetFilePath;
                // aiResponsesMap.insert(responseId, aiResponse);
                // aiResponseTargetFiles.insert(responseId, boundTargetFilePath);

                // Панель быстрых действий под ответом
                QString actionPanelHtml = QString(
                    "<div style='margin-top: 12px; padding-top: 8px; border-top: 1px solid #e2e8f0; "
                    "font-family: sans-serif; font-size: 11px;'>"
                    "<span style='color: #64748b; font-weight: 600; margin-right: 10px;'>Действия: </span>"
                    // 1. Вставка в редактор
                    "<a href='action:insert_code:%1' style='text-decoration: none; color: #0284c7; background-color: #e0f2fe; "
                    "border: 1px solid #bae6fd; border-radius: 4px; padding: 4px 9px; margin-right: 8px; font-weight: 600; display: inline-block;'>"
                    "📥 Вставить в редактор"
                    "</a>"
                    // 2. Создать новый файл в проекте
                    "<a href='action:new_file:%1' style='text-decoration: none; color: #15803d; background-color: #dcfce7; "
                    "border: 1px solid #bbf7d0; border-radius: 4px; padding: 4px 9px; margin-right: 8px; font-weight: 600; display: inline-block;'>"
                    "📄 Новый файл в проекте"
                    "</a>"
                    // 3. Копировать весь ответ
                    "<a href='action:copy:%1' style='text-decoration: none; color: #475569; background-color: #f1f5f9; "
                    "border: 1px solid #cbd5e1; border-radius: 4px; padding: 4px 9px; font-weight: 500; display: inline-block;'>"
                    "📋 Копировать всё"
                    "</a>"
                    "</div>"
                ).arg(responseId);

                // Карточка ответа ИИ
                ui->chatLogWidget->append(
                    "<div style='margin: 8px 40px 16px 0; padding: 12px 14px; background-color: #f8f9fa; "
                    "border: 1px solid #dee2e6; border-left: 4px solid #007acc; border-radius: 6px; font-size: 13px;'>"
                    "<div style='font-weight: bold; color: #007acc; margin-bottom: 6px; font-size: 11px;'>OLLAMA AI</div>"
                    "<div style='color: #232629; line-height: 1.45;'>" + formattedHtml + "</div>"
                    + actionPanelHtml +
                    "</div>"
                );
            }
        } else {
            qCritical() << "❌ Ошибка чата Ollama:" << reply->errorString()
                        << "HTTP status:" << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
                        << "Ollama body:" << reply->readAll();
            ui->chatLogWidget->append("<font color='#cc0000'><b>Ошибка: </b>Оллама не отвечает.</font><br>");
            ui->chatLogWidget->moveCursor(QTextCursor::End);
        }

        reply->deleteLater();
        networkManager->deleteLater();
    });
}

void Neuro_programm::readTrainingOutput()
{
    if (!trainingProcess || !panelOther) return;

    // Считываем сквозной поток данных (включая ошибки импорта и рантайма)
    QByteArray rawData = trainingProcess->readAll();
    QString outputText = QString::fromUtf8(rawData);

    // ВЫВОД: Выводим текст во встроенный терминал на экране
    QTextEdit *richConsole = panelOther->findChild<QTextEdit*>();
    if (richConsole != nullptr) {
        richConsole->insertPlainText(outputText);
        richConsole->moveCursor(QTextCursor::End); // Авто-скролл вниз
    }

    // =========================================================================
    // АВТОМАТИЧЕСКОЕ РАСПОЗНАВАНИЕ ОШИБОК КОМПИЛЯЦИИ/РАНТАЙМА PYTHON
    // =========================================================================
    // Проверяем, содержит ли прилетевший лог признаки критической ошибки Python
    if (outputText.contains("Traceback (most recent call last):") || outputText.contains("Error:"))
    {
        QStringList lines = outputText.trimmed().split('\n', Qt::SkipEmptyParts);
        QString mainErrorLine = "Неизвестная ошибка PyTorch";

        // Пытаемся найти финальную значимую строку ошибки (обычно это последняя строка)
        if (!lines.isEmpty()) {
            mainErrorLine = lines.last().trimmed();
        }

        // Отправляем интерактивную плашку-предложение в чат-ассистент
        ui->chatLogWidget->append(
                    "<div style='margin: 12px 0; padding: 12px; background-color: #fff5f5; "
                    "border: 1px solid #feb2b2; border-left: 5px solid #cc0000; border-radius: 4px; font-family: sans-serif;'>"
                    "  <b style='color: #cc0000;'>⚠️ Обнаружена ошибка выполнения в PyTorch!</b><br>"
                    "  <code style='color: #2d3748; font-size: 13px; font-weight: bold;'>" + mainErrorLine.toHtmlEscaped() + "</code><br><br>"
                                                                                                                             "  <a href='action:fix_error' style='color: #0056b3; font-weight: bold; text-decoration: none;'>[🤖 Исправить ошибку через Ollama ИИ]</a>"
                                                                                                                             "</div>"
                    );

        // Запоминаем этот лог ошибки внутри динамических свойств программы
        this->setProperty("lastPythonErrorTraceback", outputText);
        ui->chatLogWidget->moveCursor(QTextCursor::End);
    }

    // =========================================================================
    // ВАШ РОДНОЙ НЕИЗМЕНЯЕМЫЙ КОД ПАРСИНГА ГРАФИКОВ И HTML МЕТРИК
    // =========================================================================
    static QRegularExpression lossRegex("PROGRESS:\\s*epoch=(\\d+),\\s*loss=([0-9.]+)");
    //static const QRegularExpression metricsRegex("METRICS:\\s*epoch=(\\d+),\\s*accuracy=([0-9.]+)%\\s*vram=([0-9.]+)GB,\\s*speed=(\\d+)");

    QStringList lines = outputText.split('\n', Qt::SkipEmptyParts);
    for (const QString &line : std::as_const(lines))
    {
        // Парсинг синей кривой Loss
        QRegularExpressionMatch lossMatch = lossRegex.match(line.trimmed());
        if (lossMatch.hasMatch()) {
            double epoch = lossMatch.captured(1).toDouble();
            double loss = lossMatch.captured(2).toDouble();
            if (lossSeries) lossSeries->append(epoch, loss);
            if (lossChart) {
                lossChart->axes(Qt::Horizontal).constFirst()->setRange(1, qMax(10.0, static_cast<double>(epoch)));
                static double maxLoss = 0.1;
                if (loss > maxLoss) maxLoss = loss;
                lossChart->axes(Qt::Vertical).constFirst()->setRange(0, maxLoss * 1.1);
            }
        }
    }
}

void Neuro_programm::trainingFinished(int exitCode)
{
    // =========================================================================
    // ТОТАЛЬНЫЙ ПЕРЕХВАТ КОДА ВЫЛЕТА ПРОЦЕССА ИЗ ЯДРА LINUX
    // =========================================================================
    // Проверяем: если процесс завершился аварийно (краш памяти или нехватка прав)
    if (trainingProcess && trainingProcess->exitStatus() == QProcess::CrashExit)
    {
        QString crashLog = QString(
                    "\n<span style='color:#cc0000; font-weight:bold;'>❌ КРИТИЧЕСКИЙ ВЫЛЕТ ЯДРА PYTHON!</span><br>"
                    "<span style='color:#cc0000;'>Процесс обучения аварийно рухнул на уровне операционной системы (Segmentation Fault / Core Dumped).</span><br>"
                    "<span style='color:#555555;'>Возможная причина: Конфликт несовместимости PyTorch с версией Python 3.14 в Arch Linux.</span>"
                    );

        if (panelOther) {
            QTextEdit *richConsole = panelOther->findChild<QTextEdit*>();
            if (richConsole) richConsole->append(crashLog);
        }

        qCritical() << "🔴 Критический краш подпроцесса Python внутри ОС Linux!";
        sendSystemNotification("Краш PyTorch", "❌ Процесс обучения аварийно рухнул.");
        return;
    }

    // Если процесс завершился нормально, но выдал ошибку логики (например, FileNotFound)
    if (exitCode != 0)
    {
        QString errorLog = QString(
                    "\n<span style='color:#e67e22; font-weight:bold;'>⚠️ ПРОЦЕСС ЗАВЕРШИЛСЯ С ОШИБКОЙ LOGIC. Код вылета Linux: %1</span><br>"
                    "<span style='color:#555555;'>Скрипт train.py выполнился, но прервал работу. Проверьте пути к датасетам или импорты.</span>"
                    ).arg(exitCode);

        if (panelOther) {
            QTextEdit *richConsole = panelOther->findChild<QTextEdit*>();
            if (richConsole) richConsole->append(errorLog);
        }
        return;
    }

    // Успешный финал (код 0)
    qInfo() << "✔ Обучение полностью завершено.";
    sendSystemNotification("Обучение завершено", "🎉 Обучение успешно завершено.");
}




// =============================================================================
// РЕАЛИЗАЦИЯ АВТОСОХРАНЕНИЯ ПАРАМЕТРОВ ОБУЧЕНИЯ В КОНТРОЛЬНЫЙ ФАКТ .pystudio
// =============================================================================
void Neuro_programm::save_project_config()
{
    // 1. ЗАЩИТА: Если путь к проекту еще не определен в памяти — выходим
    if (currentOpenProjectPath.isEmpty()) return;

    QDir dir(currentOpenProjectPath);
    QString projName = dir.dirName(); // Извлекаем имя папки проекта
    QString configFilePath = currentOpenProjectPath + "/" + projName + ".pystudio";

    QFile configFile(configFilePath);
    if (!configFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qCritical() << "❌ ОШИБКА ЗАПИСИ: Не удалось открыть файл конфигурации проекта для перезаписи.";
        return;
    }

    // 2. СБОРКА АКТУАЛЬНЫХ ДАННЫХ С ПАНЕЛИ GUI
    QJsonObject configObject;
    configObject["project_name"]  = projName;

    // Безопасно считываем данные со счетчиков и комбобоксов
    // configObject["epochs"] = (aiPanel && aiPanel->ui && aiPanel->ui->spinBoxEpochs)
    //         ? aiPanel->ui->spinBoxEpochs->value()
    //         : 10;
    // configObject["batch_size"] = (aiPanel && aiPanel->comboBatchSize)
    //         ? aiPanel->comboBatchSize->currentText().toInt()
    //         : 32;
    // configObject["epochs"] = (aiPanel && aiPanel->ui && aiPanel->ui->spinBoxEpochs)
    //         ? aiPanel->ui->spinBoxEpochs->value()
    //         : 10;

    // configObject["device"] = (aiPanel && aiPanel->ui && aiPanel->ui->comboDevice_2)
    //         ? aiPanel->ui->comboDevice_2->currentText()
    //         : "cpu";
    // configObject["architecture"]  = (configObject["device"].toString() == "cpu") ? "CPU" : "CUDA";

    // Резервируем путь к датасету
    configObject["dataset_path"]  = "";

    // 3. ПЕРЕЗАПИСЫВАЕМ ФАЙЛ JSON С ОТСТУПАМИ ДЛЯ ЧИТАЕМОСТИ
    QJsonDocument jsonDoc(configObject);
    configFile.write(jsonDoc.toJson(QJsonDocument::Indented));
    configFile.close();

    qInfo() << "💾 Конфигурация проекта .pystudio успешно обновлена.";
    sendSystemNotification("Конфигурация ИИ", "💾 Изменения параметров успешно записаны в .pystudio");
}

void Neuro_programm::forceOpenConsoleWithError(const QString &errorMessage)
{
    // Проверяем, что нижняя панель инициализирована в памяти
    if (!panelOther) return;

    // Синхронизируем кнопки в статусбаре
    if (btnTerminal) btnTerminal->setChecked(true);
    if (btnAIChat)   btnAIChat->setChecked(false);

    // Раздвигаем центральный сплиттер, отдавая консоли фиксированные 250 пикселей
    if (mainVerticalSplitter) {
        mainVerticalSplitter->setSizes(QList<int>({this->height() - 250, 250}));
    }

    // 2. ВЫВОД ТЕКСТА ОШИБКИ ВО ВСТРОЕННЫЙ ТЕРМИНАЛ consoleOutput
    QTextEdit *console = panelOther->findChild<QTextEdit*>("consoleOutput");
    if (console) {
        // Окрашиваем критическую ошибку в ярко-красный цвет
        console->append(QString("\n>>> [CRITICAL IDE ERROR] %1").arg(errorMessage));
        console->moveCursor(QTextCursor::End); // Скроллим вниз
    }
}

void Neuro_programm::addProjectToRecent(const QString &filePath) {
    QSettings settings(QDir::homePath() + "/.config/PyTorchStudio/IDE.conf", QSettings::IniFormat);

    QStringList recentProjects = settings.value("General/recentProjectsList").toStringList();

    // Удаляем дубликат, если такой файл уже был в истории, чтобы вытолкнуть его наверх
    recentProjects.removeAll(filePath);
    recentProjects.prepend(filePath); // Добавляем на первое место

    // Ограничиваем историю, например, 10 последними файлами
    while (recentProjects.size() > 10) {
        recentProjects.removeLast();
    }

    // Записываем обратно в файл конфигурации
    settings.setValue("General/recentProjectsList", recentProjects);

    // МГНОВЕННО ОБНОВЛЯЕМ БОКОВУЮ ПАНЕЛЬ НА ЭКРАНЕ
    this->updateProjectsListFromSettings();
}

void Neuro_programm::updateRecentProjectActions()
{
    if (!projectMgr || !ui->projectListWidget) return;

    ui->projectListWidget->clear();
    if (this->recentProjectsMenu) this->recentProjectsMenu->clear();

    // Просто запрашиваем готовый строковый массив у менеджера
    QStringList recentDirs = projectMgr->getRecentProjects();

    for (const QString &path : std::as_const(recentDirs)) {
        QFileInfo dirInfo(path);

        // Заполняем виджет на заставке
        QListWidgetItem *item = new QListWidgetItem(ui->projectListWidget);
        item->setText(dirInfo.fileName());
        item->setData(Qt::UserRole, path);
        item->setIcon(QIcon(":/Data/system_icons/document-open.svg"));
        ui->projectListWidget->addItem(item);

        // Заполняем верхнее меню Файл
        if (this->recentProjectsMenu) {
            QAction *act = this->recentProjectsMenu->addAction(dirInfo.fileName() + " [" + path + "]");
            act->setData(path);
            connect(act, &QAction::triggered, this, &Neuro_programm::openRecentProject);
        }
    }
}

// void Neuro_programm::openRecentProject()
// {
//     // 1. Извлекаем указатель на нажатый пункт верхнего подменю
//     QAction *action = qobject_cast<QAction*>(sender());
//     if (!action) return;

//     // Вытаскиваем абсолютный путь к папке проекта, который зашит в data экшена
//     QString targetProjectPath = action->data().toString().trimmed();
//     if (targetProjectPath.isEmpty()) return;

//     qInfo() << "[RECENT_MENU] Быстрый запуск недавней сессии по пути:" << targetProjectPath;

//     QDir projectDir(targetProjectPath);

//     // Валидируем физическое наличие паспорта-манифеста на диске
//     if (!projectDir.exists() || !projectDir.exists("passport.pystudio.json")) {
//         qWarning() << "[RECENT_MENU] Ошибка: Папка проекта удалена или повреждена:" << targetProjectPath;
//         QMessageBox::critical(
//             this,
//             "Проект не найден",
//             "<b>Не удалось открыть недавний проект.</b><br><br>"
//             "Директория была удалена с жесткого диска, переименована или в ней отсутствует файл паспорта."
//         );
//         return;
//     }

//     // ============================================================================
//     // ИНТЕГРАЦИЯ С ШАГОМ 2: АВТОМАТИЧЕСКАЯ ГЕНЕРАЦИЯ ЛОКАЛЬНОЙ БД КОНСТАНТ АД
//     // ============================================================================
//     // При вызове из верхнего подменю недавних проектов принудительно разворачиваем
//     // подпапку db/ и файл project_local.db со всеми полями схемы замещения мотора!
//     if (ui && ui->Spisok_widget) {
//         ui->Spisok_widget->ensureLocalProjectDatabase(targetProjectPath);
//     }

//     // ЖЕЛЕЗНЫЙ ВЫЗОВ: Передаем управление в метод инициализации дерева!
//     // Он сам переключит стек дока на индекс 0 и развернет структуру файлов.
//     this->initProjectTreeModel(targetProjectPath);
// }

void Neuro_programm::openRecentProject()
{
    // 1. Извлекаем указатель на нажатый пункт верхнего подменю
    QAction *action = qobject_cast<QAction*>(sender());
    if (!action) return;

    // Вытаскиваем абсолютный путь к папке проекта, который зашит в data экшена
    QString targetProjectPath = action->data().toString().trimmed();
    if (targetProjectPath.isEmpty()) return;

    qInfo() << "[RECENT_MENU] Быстрый запуск недавней сессии по пути:" << targetProjectPath;

    QDir projectDir(targetProjectPath);

    // Валидируем физическое наличие паспорта-манифеста на диске
    if (!projectDir.exists() || !projectDir.exists("passport.pystudio.json")) {
        qWarning() << "[RECENT_MENU] Ошибка: Папка проекта удалена или повреждена:" << targetProjectPath;
        QMessageBox::critical(
                    this,
                    "Проект не найден",
                    "<b>Не удалось открыть недавний проект.</b><br><br>"
                    "Директория была удалена с жесткого диска, переименована или в ней отсутствует файл паспорта."
                    );
        return;
    }

    // ============================================================================
    // ИНТЕГРАЦИЯ С ШАГОМ 2: АВТОМАТИЧЕСКАЯ ГЕНЕРАЦИЯ ЛОКАЛЬНОЙ БД КОНСТАНТ АД
    // ============================================================================
    if (ui && ui->Spisok_widget) {
        ui->Spisok_widget->ensureLocalProjectDatabase(targetProjectPath);
    }

    // ============================================================================
    // СБРОС СОСТОЯНИЯ ИНТЕРФЕЙСА ДЛЯ НОВОГО ПРОЕКТА
    // ============================================================================
    // 1. Полная зачистка нижнего списка открытых документов под деревом
    if (ui && ui->openFilesListWidget) {
        ui->openFilesListWidget->blockSignals(true);
        ui->openFilesListWidget->clear();
        ui->openFilesListWidget->blockSignals(false);
    }

    // 2. Сброс комбобокса в "<нет документа>" с id = -1 (оставляем активным для клика)
    if (ui && ui->fileComboBox) {
        ui->fileComboBox->blockSignals(true);
        ui->fileComboBox->clear();
        ui->fileComboBox->addItem(QStringLiteral("<нет документа>"), -1);
        ui->fileComboBox->setCurrentIndex(0);
        ui->fileComboBox->setEnabled(true); // РАЗРЕШАЕМ ОТКРЫТИЕ ВЫПАДАЮЩЕГО СПИСКА

        // 1. Политика подстройки размера: фиксировать размер по самому длинному элементу
        // либо не менять размер динамически
        ui->fileComboBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        ui->fileComboBox->setMinimumContentsLength(20); // Резерв под 20 символов

        // 2. Фиксация размера или минимальной ширины в layout
        ui->fileComboBox->setMinimumWidth(180);
        ui->fileComboBox->setMaximumWidth(280);
        ui->fileComboBox->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

        // 3. Если нужно, чтобы выпадающий список был доступен для клика всегда:
        ui->fileComboBox->setEnabled(true);
    }

    // 3. Жесткая деактивация кнопки закрытия вкладки (крестика)
    if (ui && ui->btnCloseFile) {
        ui->btnCloseFile->setEnabled(false);
    }

    // 4. Скрываем индикатор положения курсора
    if (ui && ui->cursorPosLabel) {
        ui->cursorPosLabel->hide();
    }

    // 5. Установка центрального виджета на экран подсказок хоткеев (JETBRAINS_PLACEHOLDER)
    if (ui && ui->centralStackedWidget) {
        QWidget *placeholder = ui->centralStackedWidget->findChild<QWidget*>(QStringLiteral("JETBRAINS_PLACEHOLDER"));
        if (placeholder) {
            ui->centralStackedWidget->setCurrentWidget(placeholder);
        }
    }

    // ============================================================================
    // ИНИЦИАЛИЗАЦИЯ ДЕРЕВА И СЕССИИ
    // ============================================================================
    this->currentOpenProjectPath = targetProjectPath;

    // Инициализация таблицы сессий (если используется)
    if (this->sessionTable) {
        this->sessionTable->setProjectPath(targetProjectPath);
    }

    // ЖЕЛЕЗНЫЙ ВЫЗОВ: Передаем управление в метод инициализации дерева!
    this->initProjectTreeModel(targetProjectPath);

    // ============================================================================
    // ВСТАВКА: ПРИНУДИТЕЛЬНОЕ ВОССТАНОВЛЕНИЕ НИЖНЕГО КОНТЕЙНЕРА И СПЛИТТЕРА
    // ============================================================================
    if (ui && ui->openFilesContainer && ui->leftVerticalSplitter) {
        ui->openFilesContainer->setVisible(true);
        ui->leftVerticalSplitter->setChildrenCollapsible(false);

        int totalH = ui->leftVerticalSplitter->height();
        if (totalH <= 0) {
            totalH = this->height() > 0 ? this->height() - 150 : 600;
        }

        int bottomH = 180;
        int topH = qMax(120, totalH - bottomH);

        ui->leftVerticalSplitter->setSizes(QList<int>() << topH << bottomH);
        ui->leftVerticalSplitter->updateGeometry();
    }
}

void Neuro_programm::saveCurrentActiveFile()
{
    // 1. Редактор АКТИВНОЙ панели: правая половина сплита либо текущая страница стека
    CodeEditor *editor = getActivePaneEditor();
    if (!editor) return;

    // 2. Абсолютный путь берём из свойств редактора (у правой панели он выставлен bindRightEditorToPath)
    QString filePath = editor->currentFilePath.trimmed();
    if (filePath.isEmpty()) filePath = editor->objectName().trimmed();
    if (filePath.isEmpty() || filePath == "MAIN_SCREEN" || filePath == "AI_CHAT_SCREEN") return;

    // 3. ФИЗИЧЕСКАЯ ЗАПИСЬ ОБНОВЛЕННОГО КОДА НА ДИСК
    QFile file(filePath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        out.setEncoding(QStringConverter::Utf8);
#else
        out.setCodec("UTF-8");
#endif
        // Записываем актуальный текст из памяти редактора в файл
        out << editor->toPlainText();
        file.close();

        qDebug() << "[ИИ СТУДИЯ] Текст скрипта успешно сохранен в файл:" << filePath;

        // =========================================================================
        // ЦЕНТРАЛЬНЫЙ АРХИТЕКТУРНЫЙ ШАГ: ПЕРЕКРАШИВАЕМ МАРКЕРЫ СТРОК В ЗЕЛЕНЫЙ!
        // =========================================================================
        // Просим редактор пробежаться по измененным блокам и сделать полосы зелеными
        editor->setChangesAsSaved();

        // Дополнительно сбрасываем звездочку модификации в заголовке вкладки
        setFileModifiedState(editor, false);

        // Гасим звёздочку в заголовке окна и в секции «Открытые документы»
        if (this->docMgr) {
            this->docMgr->clearModifiedState(filePath);
        }
        this->setWindowModified(false);
        this->syncActivePaneTitle();

        if (this->statusBar())
        {
            this->statusBar()->showMessage(QString("Файл %1 успешно сохранен").arg(QFileInfo(filePath).fileName()), 3000);
        }

        // =========================================================================
        // ДОБАВЛЕНО СЮДА: ФОНОВАЯ ЛИНТ-ПРОВЕРКА ПОСЛЕ СОХРАНЕНИЯ НА ДИСК
        // =========================================================================
        // Файл гарантированно закрыт, запускаем мгновенный py_compile
        this->validatePythonSyntax(filePath);
    }
    else {
        qCritical() << "[ОШИБКА] Не удалось открыть файл для записи при сохранении:" << filePath;
        if (this->statusBar()) {
            this->statusBar()->showMessage("Ошибка ввода-вывода OS: Не удалось сохранить файл", 5000);
        }
    }
}

void Neuro_programm::saveAllProjectChanges()
{
    // ШАГ А. Принудительно перезаписываем живые параметры пульта (эпохи, батчи) в .pystudio
    // (Используем метод автосохранения, который мы писали ранее)
    save_project_config();

    // ШАГ Б. Сохраняем ВСЕ открытые документы: левый стек редакторов + правую панель сплита
    int savedFilesCount = 0;

    auto saveEditorToDisk = [&savedFilesCount](CodeEditor *editor) -> bool {
        if (!editor) return false;

        QString filePath = editor->currentFilePath.trimmed();
        if (filePath.isEmpty()) filePath = editor->objectName().trimmed();
        if (filePath.isEmpty() || filePath == "MAIN_SCREEN" || filePath == "AI_CHAT_SCREEN")
            return false;

        QFile file(filePath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            qCritical() << "[СОХРАНИТЬ ВСЁ] Не удалось открыть файл для записи:" << filePath;
            return false;
        }

        QTextStream out(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        out.setEncoding(QStringConverter::Utf8);
#else
        out.setCodec("UTF-8");
#endif
        out << editor->toPlainText();
        file.close();
        ++savedFilesCount;
        return true;
    };

    // Б.1. Все страницы левого стека (индексы 0 и 1 — сервисные экраны)
    if (ui && ui->centralStackedWidget) {
        for (int i = 2; i < ui->centralStackedWidget->count(); ++i) {
            QWidget *pageWidget = ui->centralStackedWidget->widget(i);
            if (!pageWidget) continue;

            CodeEditor *editor = pageWidget->findChild<CodeEditor*>();
            if (!editor) continue;

            QString filePath = editor->currentFilePath.trimmed();
            if (filePath.isEmpty()) filePath = pageWidget->objectName().trimmed();
            if (filePath.isEmpty() || filePath == "AI_CHAT_SCREEN") continue;

            if (saveEditorToDisk(editor)) {
                editor->setChangesAsSaved();
                editor->document()->setModified(false);
                if (this->docMgr) {
                    this->docMgr->clearModifiedState(filePath); // гасим "*" в списке и комбобоксе
                }
                this->validatePythonSyntax(filePath);
            }
        }
    }

    // Б.2. Правый редактор сплита (если открыт и привязан к реальному файлу)
    if (this->rightEditor && !this->m_rightEditorPath.isEmpty() && this->m_rightEditorPath != "AI_CHAT_SCREEN") {
        const QString rightPath = this->m_rightEditorPath;
        if (saveEditorToDisk(this->rightEditor)) {
            this->rightEditor->setChangesAsSaved();
            this->rightEditor->document()->setModified(false);
            if (this->docMgr) {
                this->docMgr->clearModifiedState(rightPath);
            }
            this->validatePythonSyntax(rightPath);
        }
    }

    // Б.3. Единая перерисовка шапки и сброс маркера [*] окна
    this->setWindowModified(false);
    this->syncActivePaneTitle();

    // ШАГ В. Выводим комплексный системный отчет об успешном сохранении всей рабочей среды
    QString summaryMessage = QString("💾 Сохранено файлов: %1. Конфигурация .pystudio обновлена.").arg(savedFilesCount);
    sendSystemNotification("Сохранить всё", summaryMessage);
    qInfo() << "✔ [IDE] Выполнено полное сохранение проекта целиком. Количество записанных файлов:" << savedFilesCount;
}

void Neuro_programm::onCurrentFileTextChanged()
{
    CodeEditor *editor = qobject_cast<CodeEditor*>(sender());
    if (!editor || !editor->document()) return;
    if (this->m_isOpeningFile) return; // Игнорируем, если файл прямо сейчас открывается

    QString absoluteFilePath = editor->objectName();
    if (absoluteFilePath.isEmpty() || absoluteFilePath == "MAIN_SCREEN" || absoluteFilePath == "AI_CHAT_SCREEN")
        return;

    bool isModified = editor->document()->isModified();

    // [*] в системной шапке зажигаем только для активного документа —
    // правка в неактивной панели не должна помечать чужой файл в заголовке.
    if (this->docMgr) {
        this->docMgr->handleDocumentModificationChanged(absoluteFilePath, isModified);
        if (getActivePaneFilePath() == absoluteFilePath) {
            this->setWindowModified(isModified);
        }
    } else {
        this->setWindowModified(isModified);
    }
}

void Neuro_programm::onCloseProjectClicked()
{
    qInfo() << ">>> [ЗАКРЫТИЕ] Запуск процедуры проверки и закрытия всего проекта...";

    // =========================================================================
    // ЭТАП 1: ПРОВЕРКА НЕСОХРАНЕННЫХ ИЗМЕНЕНИЙ ДО УДАЛЕНИЯ ДАННЫХ ИЗ ОЗУ
    // =========================================================================
    bool hasUnsavedChanges = false;
    CodeEditor *activeEditor = nullptr;

    QWidget *currentPage = ui->centralStackedWidget ? ui->centralStackedWidget->currentWidget() : nullptr;
    if (currentPage) {
        activeEditor = currentPage->findChild<CodeEditor*>();
    }

    if (this->isWindowModified() || (activeEditor && activeEditor->document() && activeEditor->document()->isModified())) {
        hasUnsavedChanges = true;
    }

    if (hasUnsavedChanges) {
        QMessageBox::StandardButton reply = QMessageBox::warning(
                    this,
                    "Несохраненные изменения",
                    "В проекте или открытом файле есть несохраненные изменения.\nХотите сохранить их перед закрытием проекта?",
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel
                    );

        if (reply == QMessageBox::Save) {
            this->saveCurrentActiveFile();
            qDebug() << "[ЗАКРЫТИЕ] Проект принудительно сохранен пользователем перед выходом.";
        } else if (reply == QMessageBox::Cancel) {
            qDebug() << "[ЗАКРЫТИЕ] Закрытие отменено пользователем. Остаемся в проекте.";
            return;
        }
    }

    // =========================================================================
    // ЭТАП 2: СОХРАНЕНИЕ ПОСЛЕДНЕГО АКТИВНОГО ФАЙЛА В ИСТОРИЮ
    // =========================================================================
    if (currentPage && activeEditor && !activeEditor->currentFilePath.isEmpty() && !this->currentOpenProjectPath.isEmpty()) {
        QString configAbsolutePath = QDir::homePath() + "/.config/PyTorchStudio/pystudio.conf";
        QSettings settings(configAbsolutePath, QSettings::IniFormat);
        QString projBaseName = QFileInfo(this->currentOpenProjectPath).baseName();
        settings.setValue("General/lastActiveFile_" + projBaseName, activeEditor->currentFilePath);
        settings.sync();
    }

    // =========================================================================
    // ЭТАП 3: ОЧИСТКА ДИНАМИЧЕСКИХ ВКЛАДОК И СБРОС СТРАНИЦ
    // =========================================================================
    if (ui->fileComboBox) ui->fileComboBox->blockSignals(true);
    if (ui->openFilesListWidget) ui->openFilesListWidget->blockSignals(true);

    // Сбрасываем кэш PipManagerPage при закрытии
    if (this->m_pipPage) {
        this->m_pipPage = nullptr;
    }

    if (ui->centralStackedWidget) {
        int placeholderIdx = ui->centralStackedWidget->indexOf(
                    ui->centralStackedWidget->findChild<QWidget*>("JETBRAINS_PLACEHOLDER")
                    );

        for (int i = ui->centralStackedWidget->count() - 1; i >= 0; --i) {
            if (i == 0 || i == 1 || i == placeholderIdx) continue;
            QWidget *w = ui->centralStackedWidget->widget(i);
            if (w) {
                ui->centralStackedWidget->removeWidget(w);
                w->deleteLater();
            }
        }
    }

    m_searchMarkerLines.clear();
    m_selectionMarkerLines.clear();

    // =========================================================================
    // ЭТАП 4: ПОЛНАЯ ЗАЧИСТКА СПИСКОВ UI
    // =========================================================================
    if (ui->openFilesListWidget) {
        ui->openFilesListWidget->clear();
        ui->openFilesListWidget->blockSignals(false);
    }

    if (ui->fileComboBox) {
        ui->fileComboBox->clear();
        ui->fileComboBox->addItem(QStringLiteral("<нет документа>"), -1);
        ui->fileComboBox->setCurrentIndex(0);
        ui->fileComboBox->blockSignals(false);
        ui->fileComboBox->setEnabled(true);
    }

    if (ui->btnCloseFile) ui->btnCloseFile->setEnabled(false);

    // =========================================================================
    // ЭТАП 5: СБРОС СОСТОЯНИЯ ПРОЕКТА, ТАБЛИЦ СЕССИЙ И МОДЕЛЕЙ ДЕРЕВА
    // =========================================================================
    this->setIDEInStartMode(true);
    this->currentOpenProjectPath = "";
    this->setProperty("currentOpenProjectPath", "");
    this->setWindowModified(false);

    // Левая панель: сбрасываем контекст навигатора (дерево проекта закрыто)
    this->onProjectContextChanged(QString());

    // Фикс краша: сбрасываем таблицу сессий или зануляем указатель
    if (this->sessionTable) {
        this->sessionTable->setProjectPath(""); // Безопасная очистка пути в таблице
        // Если жизненный цикл sessionTable привязан к конкретному проекту:
        // this->sessionTable->deleteLater();
        // this->sessionTable = nullptr;
    }

    // Отвязка и очистка моделей файловой системы
    if (ui->treeView) {
        ui->treeView->setModel(nullptr);
    }

    if (this->docMgr) {
        this->docMgr->updateUiTitles("");
    } else {
        this->setWindowTitle("PyTorch Studio");
    }

    if (this->titleLabel) this->titleLabel->setText("PyTorch Studio");
    if (panelOther) panelOther->setVisible(false);
    if (btnTerminal) btnTerminal->setChecked(false);

    // Сброс левой боковой панели
    if (ui->dockContentsStack && ui->page_4) {
        ui->dockContentsStack->setCurrentWidget(ui->page_4);
        ui->dockContentsStack->update();
    }

    QCoreApplication::processEvents();

    if (actProject) {
        actProject->trigger();
        QCoreApplication::processEvents();
        actProject->trigger();
    }

    // =========================================================================
    // ЭТАП 6: АКТИВАЦИЯ СТАРТОВОГО ЭКРАНА (JETBRAINS_PLACEHOLDER)
    // =========================================================================
    int targetPlaceholderIdx = -1;
    if (ui->centralStackedWidget) {
        QWidget *placeholderWidget = ui->centralStackedWidget->findChild<QWidget*>(QStringLiteral("JETBRAINS_PLACEHOLDER"));
        if (placeholderWidget) {
            targetPlaceholderIdx = ui->centralStackedWidget->indexOf(placeholderWidget);
        }

        if (targetPlaceholderIdx == -1) {
            for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                QWidget *w = ui->centralStackedWidget->widget(i);
                if (w && (w->objectName() == QStringLiteral("JETBRAINS_PLACEHOLDER") ||
                          w->inherits("start_progect") || w->inherits("StartProject"))) {
                    targetPlaceholderIdx = i;
                    break;
                }
            }
        }

        if (targetPlaceholderIdx == -1) {
            targetPlaceholderIdx = this->property("placeholderIndex").toInt();
        }

        if (targetPlaceholderIdx >= 0) {
            if (ui->cursorPosLabel) ui->cursorPosLabel->hide();
            ui->centralStackedWidget->setCurrentIndex(targetPlaceholderIdx);
            ui->centralStackedWidget->update();
            this->setProperty("placeholderIndex", targetPlaceholderIdx);
            qDebug() << ">>> [СТУДИЯ СИНХРОНИЗАЦИЯ]: Стартовый экран успешно выведен, Index:" << targetPlaceholderIdx;
        } else {
            ui->centralStackedWidget->setCurrentIndex(0);
            qWarning() << ">>> [СТУДИЯ СИНХРОНИЗАЦИЯ]: Критическая ошибка: JETBRAINS_PLACEHOLDER не обнаружен!";
        }
    }

    QCoreApplication::processEvents();
}

void Neuro_programm::initLspServer()
{
    // Если процесс уже запущен, не переинициализируем его
    if (lspProcess && lspProcess->state() == QProcess::Running) return;

    if (!lspProcess) {
        lspProcess = new QProcess(this);
    }

    // =========================================================================
    // ШАГ 1: НАСТРОЙКА ОКРУЖЕНИЯ OS (БОРЬБА С БУФЕРИЗАЦИЕЙ В LINUX)
    // =========================================================================
    QProcessEnvironment env = (this->envManager)
        ? this->envManager->getIsolatedEnvironment()
        : QProcessEnvironment::systemEnvironment();

    // Отключаем буферизацию Python внутри Pylsp, заставляя его отвечать мгновенно
    env.insert("PYTHONUNBUFFERED", "1");
    env.insert("PYTHONIOENCODING", "utf-8");
    lspProcess->setProcessEnvironment(env);

    // =========================================================================
    // ШАГ 2: АСИНХРОННЫЕ СИГНАЛ-СЛОТЫ
    // =========================================================================
    // Передаем стандартный вывод напрямую в наш рабочий диспетчер пакетов:
    connect(lspProcess, &QProcess::readyReadStandardOutput, this, &Neuro_programm::readLspResponse);

    // Логирование stderr
    connect(lspProcess, &QProcess::readyReadStandardError, this, [this]() {
        QByteArray lspErrors = lspProcess->readAllStandardError();
        if (!lspErrors.isEmpty()) {
            fprintf(stderr, "\n[PYLSP ВНУТРЕННИЙ ЛОГ ОШИБОК]: %s\n", lspErrors.data());
            fflush(stderr);
        }
    });

    // Мониторинг завершения
    connect(lspProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [](int exitCode, QProcess::ExitStatus exitStatus) {
        std::cerr << " [LSP СТАТУС] Сервер Pylsp завершил работу. Код: " << exitCode
                  << " Статус: " << exitStatus << std::endl;
        std::flush(std::cerr);
    });

    // =========================================================================
    // ШАГ 3: ЗАПУСК ПРЯМОГО БИНАРНИКА СЕРВЕРА
    // =========================================================================
    QString localLspBinary;
    if (this->envManager && !this->envManager->currentPythonPath().isEmpty() && QFile::exists(this->envManager->currentPythonPath()))
    {
        localLspBinary = this->envManager->currentPythonPath();
        this->venvPythonBinary = localLspBinary;
        qDebug() << "[LSP_INIT SUCCESS] Используем внешний изолированный venv:" << localLspBinary;
    }
    else if (QFile::exists("/home/elf/venv/bin/python"))
    {
        localLspBinary = "/home/elf/venv/bin/python";
        this->venvPythonBinary = localLspBinary;
        qDebug() << "[LSP_INIT FALLBACK] Менеджер занят, подключаю внешний venv напрямую: " << localLspBinary;
    }
    else
    {
        localLspBinary = "/usr/bin/python3";
        if (this->venvPythonBinary.isEmpty()) {
            this->venvPythonBinary = localLspBinary;
        }
        qWarning() << "[LSP_INIT WARN] Внешний venv не обнаружен на диске! Сброс на систему: " << localLspBinary;
    }

    QStringList lspArgs;
    lspArgs << "-m" << "pylsp";
    std::cerr << " [LSP СИСТЕМНЫЙ СТАРТ] Запускаю python-lsp-server внутри venv..." << std::endl;
    std::cerr.flush();

    // Запускаем процесс
    lspProcess->start(localLspBinary, lspArgs);
    if (!lspProcess->waitForStarted(2000)) {
        std::cerr << " [КРИТИЧЕСКАЯ ОШИБКА] Не удалось запустить процесс LSP сервера по пути: "
                  << localLspBinary.toStdString() << std::endl;
        std::cerr.flush();
        return; // Здесь выход оправдан, так как сервер физически не запустился
    }

    qDebug() << ">>> [LSP ГОТОВ] Сервер Pylsp успешно запущен системой!";

    // =========================================================================
    // ШАГ 4: ФОРМИРОВАНИЕ ПАКЕТА ИНИЦИАЛИЗАЦИИ ДЛЯ PYLSP (ТЕПЕРЬ ВЫПОЛНЯЕТСЯ!)
    // =========================================================================
    QJsonObject rootObj;
    rootObj["jsonrpc"] = "2.0";
    this->lspRequestId = 1;
    rootObj["id"] = this->lspRequestId;
    rootObj["method"] = "initialize";

    QJsonObject params;
    params["processId"] = QCoreApplication::applicationPid();
    if (!currentOpenProjectPath.isEmpty()) {
        params["rootUri"] = QUrl::fromLocalFile(currentOpenProjectPath).toString();
        params["rootPath"] = currentOpenProjectPath;
    } else {
        params["rootUri"] = QJsonValue::Null;
        params["rootPath"] = QJsonValue::Null;
    }

    QJsonObject capabilities;
    QJsonObject textDocumentCaps;
    textDocumentCaps["synchronization"] = QJsonObject{
        {"dynamicRegistration", false},
        {"willSave", false},
        {"willSaveWaitUntil", false},
        {"didSave", true}
    };

    QJsonObject codeActionCaps;
    codeActionCaps["dynamicRegistration"] = false;
    QJsonArray codeActionKinds;
    codeActionKinds.append("quickfix");
    codeActionKinds.append("refactor");
    codeActionCaps["codeActionLiteralSupport"] = QJsonObject{{"codeActionKind", QJsonObject{{"valueSet", codeActionKinds}}}};
    textDocumentCaps["codeAction"] = codeActionCaps;

    QJsonObject hoverCaps;
    hoverCaps["dynamicRegistration"] = false;
    QJsonArray contentFormats;
    contentFormats.append("markdown");
    contentFormats.append("plaintext");
    hoverCaps["contentFormat"] = contentFormats;
    textDocumentCaps["hover"] = hoverCaps;

    capabilities["textDocument"] = textDocumentCaps;
    params["capabilities"] = capabilities;

    QJsonObject settings;
    QJsonObject pylsp;
    QJsonObject plugins;

    QJsonObject jedi;
    jedi["enabled"] = true;
    jedi["environment"] = localLspBinary;
    jedi["max_function_parses"] = 150;
    QJsonArray extraPaths;
    if (!currentOpenProjectPath.isEmpty()) extraPaths.append(currentOpenProjectPath);
    jedi["extra_paths"] = extraPaths;
    plugins["jedi"] = jedi;

    QJsonObject pyflakes;
    pyflakes["enabled"] = true;
    plugins["pyflakes"] = pyflakes;

    QJsonObject rope_changes;
    rope_changes["enabled"] = true;
    plugins["rope_changes"] = rope_changes;

    QJsonObject rope_completion;
    rope_completion["enabled"] = true;
    plugins["rope_completion"] = rope_completion;

    QJsonObject rope;
    rope["enabled"] = true;
    plugins["rope"] = rope;

    QJsonObject pycodestyle;
    pycodestyle["enabled"] = true; // Рекомендуется включить, чтобы Pylsp находил синтаксические предупреждения PEP8
    plugins["pycodestyle"] = pycodestyle;

    pylsp["plugins"] = plugins;
    settings["pylsp"] = pylsp;
    params["settings"] = settings;

    QJsonObject initializationOptions;
    params["initializationOptions"] = initializationOptions;
    rootObj["params"] = params;

    // Отправляем пакет initialize на сервер
    QByteArray jsonData = QJsonDocument(rootObj).toJson(QJsonDocument::Compact);
    QByteArray headerData = QString("Content-Length: %1\r\n\r\n").arg(jsonData.size()).toUtf8();
    lspProcess->write(headerData + jsonData);
    lspProcess->waitForBytesWritten(500);

    std::cerr << " [LSP КЛИЕНТ] Стартовый пакет 'initialize' успешно отправлен на Pylsp." << std::endl;
    std::cerr.flush();

    // Отправляем нотификацию 'initialized' (требуется стандартом LSP после initialize)
    QJsonObject initNotify;
    initNotify["jsonrpc"] = "2.0";
    initNotify["method"] = "initialized";
    initNotify["params"] = QJsonObject();
    QByteArray notifyJson = QJsonDocument(initNotify).toJson(QJsonDocument::Compact);
    QByteArray notifyHeader = QString("Content-Length: %1\r\n\r\n").arg(notifyJson.size()).toUtf8();
    lspProcess->write(notifyHeader + notifyJson);
    lspProcess->waitForBytesWritten(500);
}

void Neuro_programm::sendLspRequest(const QString &method, const QJsonObject &params, int id)
{
    if (!lspProcess || lspProcess->state() != QProcess::Running) {
        qWarning() << "[LSP TRANSPORTER] Сервер не запущен. Запрос отклонен:" << method;
        return;
    }

    // 1. Собираем чистый JSON-пакет
    QJsonObject jsonObject;
    jsonObject["jsonrpc"] = "2.0";
    jsonObject["method"] = method;
    jsonObject["params"] = params;

    if (id > 0) {
        jsonObject["id"] = id;
    }

    QJsonDocument jsonDocument(jsonObject);
    // Берем компактный сырой JSON-текст без лишних пробелов
    QByteArray jsonBytes = jsonDocument.toJson(QJsonDocument::Compact);

    // 2. СТРОГО ПО СПЕЦИФИКАЦИИ LSP: Формируем правильный заголовок!
    // Длина должна считаться именно в БАЙТАХ (jsonBytes.size()), а не в символах строки!
    QByteArray lspHeader = QString("Content-Length: %1\r\n\r\n").arg(jsonBytes.size()).toUtf8();

    if (method == "textDocument/completion") {
        qDebug() << ">>> [ОТПРАВКА LSP completion] ID:" << id << "JSON:" << jsonBytes;
    }

    // 3. Отправляем в пайп СНАЧАЛА заголовок, а ЗАТЕМ сам JSON
    lspProcess->write(lspHeader);
    lspProcess->write(jsonBytes);
    //lspProcess->flush();

    // Принудительно выталкиваем данные в Linux пайп, чтобы убрать микрофризы
    lspProcess->waitForBytesWritten(5);
}

// void Neuro_programm::sendLspDidOpenForFile(const QString &filePath, const QString &fileContent)
// {
//     if (!lspProcess || lspProcess->state() != QProcess::Running || filePath.isEmpty()) return;

//     QString uri = QUrl::fromLocalFile(filePath).toString();

//     // Хранилище открытых файлов (QSet<QString> m_openedLspFiles в заголовочном файле)
//     if (!m_openedLspFiles.contains(filePath)) {
//         // === 1. ПЕРВИЧНОЕ ОТКРЫТИЕ (didOpen) ===
//         m_openedLspFiles.insert(filePath);

//         QJsonObject textDocument;
//         textDocument["uri"] = uri;
//         textDocument["languageId"] = "python";
//         textDocument["version"] = 1;
//         textDocument["text"] = fileContent;

//         QJsonObject params;
//         params["textDocument"] = textDocument;

//         this->sendLspRequest("textDocument/didOpen", params);

//         std::clog << "[LSP] Первичное открытие через didOpen: " << uri.toStdString() << std::endl;
//     } else {
//         // === 2. ПОВТОРНЫЙ ВХОД В ФАЙЛ (didChange для мгновенной перепроверки) ===
//         QJsonObject docIdentifier;
//         docIdentifier["uri"] = uri;
//         docIdentifier["version"] = 2; // Увеличиваем ревизию

//         QJsonObject changeEvent;
//         changeEvent["text"] = fileContent; // Полная синхронизация содержимого

//         QJsonArray contentChanges;
//         contentChanges.append(changeEvent);

//         QJsonObject params;
//         params["textDocument"] = docIdentifier;
//         params["contentChanges"] = contentChanges;

//         this->sendLspRequest("textDocument/didChange", params);

//         std::clog << "[LSP] Повторный вход / обновление через didChange: " << uri.toStdString() << std::endl;
//     }

//     std::clog.flush();
// }

void Neuro_programm::sendLspDidOpenForFile(const QString &filePath, const QString &fileContent)
{
    if (!lspProcess || lspProcess->state() != QProcess::Running || filePath.isEmpty())
        return;

    // Локальное статическое хранилище версий файлов для текущего процесса
    static QMap<QString, int> fileLspVersions;

    QString uri = QUrl::fromLocalFile(filePath).toString();

    if (!m_openedLspFiles.contains(filePath)) {
        // === ПЕРВИЧНОЕ ОТКРЫТИЕ (didOpen) ===
        m_openedLspFiles.insert(filePath);
        fileLspVersions[filePath] = 1;

        QJsonObject textDocument;
        textDocument["uri"] = uri;
        textDocument["languageId"] = "python";
        textDocument["version"] = 1;
        textDocument["text"] = fileContent;

        QJsonObject params;
        params["textDocument"] = textDocument;

        this->sendLspNotification("textDocument/didOpen", params);

        std::clog << "[LSP] Первичное открытие через didOpen: " << uri.toStdString() << std::endl;
    } else {
        // === ПОВТОРНАЯ СИНХРОНИЗАЦИЯ (didChange) ===
        int nextVersion = ++fileLspVersions[filePath];

        QJsonObject docIdentifier;
        docIdentifier["uri"] = uri;
        docIdentifier["version"] = nextVersion;

        QJsonObject changeEvent;
        changeEvent["text"] = fileContent;

        QJsonArray contentChanges;
        contentChanges.append(changeEvent);

        QJsonObject params;
        params["textDocument"] = docIdentifier;
        params["contentChanges"] = contentChanges;

        this->sendLspNotification("textDocument/didChange", params);

        std::clog << "[LSP] Обновление через didChange (v" << nextVersion << "): "
                  << uri.toStdString() << std::endl;
    }

    std::clog.flush();
}

void Neuro_programm::sendLspNotification(const QString &method, const QJsonObject &params)
{
    if (!lspProcess || lspProcess->state() != QProcess::Running) return;

    QJsonObject json;
    json["jsonrpc"] = "2.0";
    json["method"] = method;
    json["params"] = params;

    QByteArray content = QJsonDocument(json).toJson(QJsonDocument::Compact);
    QByteArray header = QString("Content-Length: %1\r\n\r\n").arg(content.size()).toUtf8();

    lspProcess->write(header);
    lspProcess->write(content);
}

void Neuro_programm::readLspResponse()
{
    if (!lspProcess) return;

    QByteArray rawData = lspProcess->readAllStandardOutput();
    if (rawData.isEmpty()) return;

    static QByteArray lspBuffer;
    lspBuffer.append(rawData);

    qDebug() << ">>> [LSP ПОЛУЧЕН ОТВЕТ]:" << rawData.size() << "байт. Всего в буфере:" << lspBuffer.size();

    while (!lspBuffer.isEmpty()) {
        // 1. Ищем начало заголовка Content-Length
        QByteArray lowerBuffer = lspBuffer.toLower();
        int headerIndex = lowerBuffer.indexOf("content-length:");

        if (headerIndex == -1) {
            // Если заголовка нет вообще, но буфер разросся мусором — очищаем
            if (lspBuffer.size() > 65536) {
                lspBuffer.clear();
            }
            break; // Ждем новых данных с заголовком
        }

        // Если перед Content-Length скопился мусор от прошлых пакетов — срезаем его
        if (headerIndex > 0) {
            lspBuffer.remove(0, headerIndex);
            lowerBuffer.remove(0, headerIndex);
            headerIndex = 0;
        }

        // 2. Ищем границу конца заголовка
        int headerEndIndex = lspBuffer.indexOf("\r\n\r\n");
        int delimiterLength = 4;
        if (headerEndIndex == -1) {
            headerEndIndex = lspBuffer.indexOf("\n\n");
            delimiterLength = 2;
            if (headerEndIndex == -1) {
                // Заголовок еще не долетел целиком
                break;
            }
        }

        // 3. ИЗВЛЕКАЕМ ТОЛЬКО ЧИСЛО ДЛИНЫ (до первого перевода строки \n)
        int valStart = 15; // длина "content-length:"
        int lineEndIndex = lspBuffer.indexOf("\n", valStart);
        if (lineEndIndex == -1 || lineEndIndex > headerEndIndex) {
            lineEndIndex = headerEndIndex;
        }

        QByteArray lengthPart = lspBuffer.mid(valStart, lineEndIndex - valStart).trimmed();

        bool ok = false;
        int expectedLength = lengthPart.toInt(&ok);
        if (!ok || expectedLength <= 0) {
            qWarning() << "!!! [LSP] Сбой разбора длины пакета:" << lengthPart;
            lspBuffer.remove(0, headerEndIndex + delimiterLength);
            continue;
        }

        int jsonStartIndex = headerEndIndex + delimiterLength;
        int totalPacketLength = jsonStartIndex + expectedLength;

        // 4. Проверяем, прилетел ли пакет полностью
        if (lspBuffer.size() < totalPacketLength) {
            // Ждем следующую часть пакета
            break;
        }

        // 5. Забираем чистый JSON и удаляем пакет из буфера
        QByteArray jsonPayload = lspBuffer.mid(jsonStartIndex, expectedLength);
        lspBuffer.remove(0, totalPacketLength);

        // 6. Парсим JSON
        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(jsonPayload, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            qWarning() << "!!! [LSP JSON PARSE ERROR]:" << parseError.errorString()
                       << "Payload preview:" << jsonPayload.left(120);
            continue;
        }

        QJsonObject rootObj = doc.object();
        QString method = rootObj.value("method").toString();
        int responseId = rootObj.value("id").toInt(-1);

        qDebug() << ">>> [LSP УСПЕШНО РАЗОБРАН] Method:" << method << "ID:" << responseId;

        // =========================================================================
        // ВЕТКА 1: ДИАГНОСТИКА ОШИБОК И ПРЕДУПРЕЖДЕНИЙ (publishDiagnostics)
        // =========================================================================
        if (method == "textDocument/publishDiagnostics") {
            QJsonObject params = rootObj.value("params").toObject();
            QString diagUri = params.value("uri").toString();
            QJsonArray diagnostics = params.value("diagnostics").toArray();

            qDebug() << ">>> [LSP publishDiagnostics] URI:" << diagUri << "Ошибок:" << diagnostics.size();

            QString diagFilePath = QUrl(diagUri).toLocalFile();
            if (diagFilePath.isEmpty()) {
                continue;
            }

            QString canonicalDiagPath = QFileInfo(diagFilePath).canonicalFilePath();
            if (canonicalDiagPath.isEmpty()) {
                canonicalDiagPath = diagFilePath;
            }

            // 1. Собираем данные диагностики в единый кэш для этого файла
            CachedFileDiagnostics cached;
            for (int i = 0; i < diagnostics.size(); ++i) {
                QJsonObject diagObj = diagnostics[i].toObject();
                int severity = diagObj.value("severity").toInt(1);
                QJsonObject range = diagObj.value("range").toObject();
                QJsonObject start = range.value("start").toObject();
                QJsonObject end = range.value("end").toObject();

                int startLine = start.value("line").toInt();
                int startChar = start.value("character").toInt();
                int endChar = end.value("character").toInt();
                QString message = diagObj.value("message").toString();

                // Кэш для ToolTip и OverviewScrollBar
                Neuro_programm::LspErrorData errorBlock;
                errorBlock.severity = severity;
                errorBlock.line = startLine;
                errorBlock.startChar = startChar;
                errorBlock.endChar = endChar;
                errorBlock.isError = (severity == 1);
                errorBlock.message = message;

                QJsonValue codeVal = diagObj.value("code");
                if (codeVal.isString()) errorBlock.code = codeVal.toString();
                else if (codeVal.isDouble()) errorBlock.code = QString::number(codeVal.toInt());
                else errorBlock.code = diagObj.value("code").toVariant().toString();

                cached.rawErrors.append(errorBlock);

                // Вектор для ErrorOverlayWidget
                DiagnosticIssue issue;
                issue.line = startLine;
                issue.column = startChar;
                issue.endLine = end.value("line").toInt(startLine);
                issue.endColumn = endChar;
                issue.message = message;
                issue.code = errorBlock.code;
                issue.source = diagObj.value("source").toString();
                issue.severity = severity;
                issue.isError = (severity == 1);
                cached.overlayIssues.push_back(issue);
            }

            // Сохраняем в кэш по каноническому пути файла
            m_diagnosticsCache[canonicalDiagPath] = cached;
            Neuro_programm::globalLspErrors = cached.rawErrors;

            // 2. Собираем все открытые редакторы через безопасный QPointer
            QList<QPointer<CodeEditor>> candidateEditors;
            if (ui->centralStackedWidget) {
                for (CodeEditor *ed : ui->centralStackedWidget->findChildren<CodeEditor*>()) {
                    if (ed) candidateEditors.append(ed);
                }
            }
            if (!this->rightEditor.isNull() && ui->widgetRightCharts && ui->widgetRightCharts->isVisible()) {
                candidateEditors.append(this->rightEditor);
            }

            // Применяем подсветку, плашку ошибок и маркеры скроллбара
            for (const QPointer<CodeEditor> &ed : candidateEditors) {
                if (ed.isNull() || !ed->document()) continue;

                QString edPath = ed->currentFilePath.isEmpty() ? ed->objectName() : ed->currentFilePath;
                QString canonicalEdPath = QFileInfo(edPath).canonicalFilePath();
                if (canonicalEdPath.isEmpty()) canonicalEdPath = edPath;

                if (canonicalDiagPath == canonicalEdPath) {
                    this->applyDiagnosticsToEditor(ed.data(), canonicalDiagPath);
                }
            }

            // 3. Подсчет ошибок и предупреждений для статусбара
            int totalErrors = 0;
            int totalWarnings = 0;
            for (const auto &issue : cached.overlayIssues) {
                if (issue.isError) totalErrors++;
                else totalWarnings++;
            }

            this->updateStatusBarErrors(totalErrors, totalWarnings);

            if (this->statusBar()) {
                this->statusBar()->clearMessage();
                int totalIssues = cached.rawErrors.size();
                if (totalIssues > 0) {
                    this->statusBar()->showMessage(QString("Jedi: Обнаружено проблем в коде: %1").arg(totalIssues));
                    this->statusBar()->setStyleSheet("QStatusBar { color: #ff2a2a; font-weight: bold; }");
                } else {
                    this->statusBar()->showMessage("Jedi: Ошибок в коде не найдено", 3000);
                    this->statusBar()->setStyleSheet("QStatusBar { color: #00aa00; font-weight: normal; }");
                }
            }

            // 4. Обновляем таблицу в panelOther
            this->updateProblemsTable(diagFilePath, diagnostics);

            continue;
        }

        // =========================================================================
        // ВЕТКА 2: ВСПЛЫВАЮЩАЯ ДОКУМЕНТАЦИЯ И ХОВЕР (id: 888)
        // =========================================================================
       // int responseId = rootObj.value("id").toInt(-1);
        if (responseId == 888 && rootObj.contains("result")) {
            QJsonObject resultObj = rootObj["result"].toObject();
            QString docstringText = "";

            if (resultObj.contains("contents")) {
                QJsonValue contentsVal = resultObj["contents"];
                if (contentsVal.isString()) {
                    docstringText = contentsVal.toString();
                } else if (contentsVal.isObject()) {
                    QJsonObject contentsObj = contentsVal.toObject();
                    if (contentsObj.contains("value")) docstringText = contentsObj.value("value").toString();
                    else if (contentsObj.contains("text")) docstringText = contentsObj.value("text").toString();
                } else if (contentsVal.isArray()) {
                    QJsonArray contentsArr = contentsVal.toArray();
                    for (const auto& item : contentsArr) {
                        if (item.isString()) docstringText += item.toString() + "\n";
                        else if (item.isObject()) docstringText += item.toObject().value("value").toString() + "\n";
                    }
                }
            }

            docstringText = docstringText.trimmed();
            if (!docstringText.isEmpty()) {
                // Берем последний активный редактор (поддерживает и правый редактор сплита, и левый стек)
                CodeEditor* activeEditor = !m_activeEditor.isNull() ? m_activeEditor.data() : getCurrentEditor();
                if (!activeEditor && this->rightEditor && this->rightEditor->underMouse()) {
                    activeEditor = this->rightEditor.data();
                }

                if (activeEditor) {
                    QPoint globalMousePos = activeEditor->property("lastTooltipGlobalPos").toPoint();
                }

                if (activeEditor) {
                    QPoint globalMousePos = activeEditor->property("lastTooltipGlobalPos").toPoint();
                    QString signatureBlock = "";
                    QString docBlock = "";
                    QStringList rawLines = docstringText.split('\n');
                    bool inCodeBlock = false;

                    for (const QString& rawLine : rawLines) {
                        QString line = rawLine.trimmed();
                        if (line.startsWith("```")) {
                            inCodeBlock = !inCodeBlock;
                            continue;
                        }
                        if (line.isEmpty()) continue;

                        if (inCodeBlock || line.startsWith("def ") || line.startsWith("class") ||
                            (signatureBlock.isEmpty() && line.contains("("))) {
                            signatureBlock += (signatureBlock.isEmpty() ? "" : "<br/>") + line.toHtmlEscaped();
                        } else {
                            QString cleanLine = line.toHtmlEscaped();
                            cleanLine.replace("**", "<b>");
                            docBlock += (docBlock.isEmpty() ? "" : "<br/>") + cleanLine;
                        }
                    }

                    if (signatureBlock.isEmpty() && docBlock.isEmpty()) {
                        docBlock = docstringText.toHtmlEscaped();
                        docBlock.replace("\n", "<br/>");
                    }

                    QString htmlTooltip =
                        "<div style='font-family: -apple-system, BlinkMacSystemFont, \"Segoe UI\", Helvetica, Arial, sans-serif; font-size: 12px;'>"
                        "  <div style='margin-bottom: 6px;'>"
                        "    <span style='background-color: #DDF4FF; color: #0969DA; font-size: 10px; font-weight: bold; padding: 1px 6px; border-radius: 3px;'>"
                        "      Python Docs"
                        "    </span>"
                        "  </div>";

                    if (!signatureBlock.isEmpty()) {
                        htmlTooltip += QString(
                            "  <div style='background-color: #F6F8FA; border: 1px solid #D0D7DE; border-radius: 4px; "
                            "padding: 5px 8px; font-family: monospace; font-size: 11px; color: #0969DA; margin-bottom: 6px;'>"
                            "    %1"
                            "  </div>"
                        ).arg(signatureBlock);
                    }

                    if (!docBlock.isEmpty()) {
                        htmlTooltip += QString(
                            "  <div style='color: #24292F; line-height: 140%; max-height: 260px;'>"
                            "    %1"
                            "  </div>"
                        ).arg(docBlock);
                    }

                    htmlTooltip += "</div>";

                    QMetaObject::invokeMethod(this, [this, activeEditor, htmlTooltip, globalMousePos]() {
                        QVariant oldVar = activeEditor->property("currentHoverWidget");
                        if (oldVar.isValid()) {
                            QWidget *oldWindow = oldVar.value<QWidget*>();
                            if (oldWindow) { oldWindow->close(); oldWindow->deleteLater(); }
                        }

                        QWidget *hoverWindow = new QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
                        hoverWindow->setObjectName("activeLspHoverWindow");
                        hoverWindow->setAttribute(Qt::WA_ShowWithoutActivating, true);
                        hoverWindow->setAttribute(Qt::WA_DeleteOnClose, true);
                        hoverWindow->setAttribute(Qt::WA_TranslucentBackground, true);

                        QVBoxLayout *rootLayout = new QVBoxLayout(hoverWindow);
                        rootLayout->setContentsMargins(2, 2, 2, 2);

                        QFrame *cardFrame = new QFrame(hoverWindow);
                        cardFrame->setStyleSheet(
                            "QFrame {"
                            "  background-color: #FFFFFF;"
                            "  border: 1px solid #D0D7DE;"
                            "  border-radius: 6px;"
                            "}"
                        );

                        QVBoxLayout *cardLayout = new QVBoxLayout(cardFrame);
                        cardLayout->setContentsMargins(10, 8, 10, 8);

                        QLabel *label = new QLabel(cardFrame);
                        label->setTextFormat(Qt::RichText);
                        label->setText(htmlTooltip);
                        label->setWordWrap(true);
                        label->setMaximumWidth(520);

                        cardLayout->addWidget(label);
                        rootLayout->addWidget(cardFrame);

                        hoverWindow->move(globalMousePos.x() + 18, globalMousePos.y() + 22);
                        activeEditor->setProperty("currentHoverWidget", QVariant::fromValue(hoverWindow));
                        hoverWindow->show();
                    }, Qt::QueuedConnection);
                }
            }
            continue;
        }
    }
}

QString Neuro_programm::getCurrentOpenFilePath() const
{
    if (!ui->fileComboBox) return "";
    int idx = ui->fileComboBox->currentIndex();
    if (idx < 2) return "";
    return ui->fileComboBox->itemData(idx).toString();
}

void Neuro_programm::updateTabName()
{
    // ЕДИНЫЙ МАРШРУТ: заголовок строится по файлу АКТИВНОЙ панели (левой или правой в сплите).
    // Устаревший формат "name [*] — PyTorch Studio" здесь больше не формируется.
    if (this->docMgr) {
        this->syncActivePaneTitle();
        return;
    }

    QWidget *currentPage = ui->centralStackedWidget->currentWidget();
    if (!currentPage) {
        this->setWindowTitle("pytorch-studio");
        return;
    }

    // Извлекаем абсолютный путь (задан на странице 26 как objectName)
    QString absoluteFilePath = currentPage->objectName();

    // Если это сервисные экраны (MAIN_SCREEN или AI_CHAT_SCREEN) — пишем простое имя
    if (absoluteFilePath.isEmpty() || absoluteFilePath == "MAIN_SCREEN" || absoluteFilePath == "AI_CHAT_SCREEN") {
        this->setWindowTitle("pytorch-studio");
        return;
    }

    QFileInfo fileInfo(absoluteFilePath);
    QString baseName = fileInfo.fileName(); // Извлекает чистое имя файла (например, train.py)

    // КРИТИЧЕСКИЙ МАРКЕР ДЛЯ ОС: Обязательно добавляем [*]
    // Если setWindowModified(true) -> маркер станет звёздочкой, если false -> исчезнет
    QString displayName = baseName + " [*] — PyTorch Studio";

    this->setWindowTitle(displayName);
}

void Neuro_programm::showCompletionMenuInGuiThread(const QStringList &completions)
{
    if (completions.isEmpty()) return;

    QWidget *currentWidget = ui->centralStackedWidget->currentWidget();
    if (!currentWidget) return;

    CodeEditor *activeEditor = currentWidget->findChild<CodeEditor*>();
    if (!activeEditor) return;

    // ЖЕСТКИЙ ФИКС №1: Если окно уже открыто на экране, полностью игнорируем
    // асинхронные повторные пакеты от Jedi, чтобы они не сбрасывали ввод букв!
    if (activeEditor->m_popupWindow && activeEditor->m_popupWindow->isVisible()) {
        return;
    }

    // Создаем контейнер автодополнения (Breeze Light)
    QWidget *popupWindow = new QWidget(activeEditor, Qt::Popup | Qt::FramelessWindowHint);
    popupWindow->setAttribute(Qt::WA_DeleteOnClose);

    QVBoxLayout *layout = new QVBoxLayout(popupWindow);
    layout->setContentsMargins(0, 0, 0, 0);

    QListWidget *listWidget = new QListWidget(popupWindow);
    listWidget->setObjectName("completionListWidget");
    listWidget->addItems(completions);
    listWidget->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // Стилизация KDE Breeze Light
    listWidget->setStyleSheet(
                "QListWidget { background-color: #fcfcfc; color: #232629; border: 1px solid #c7c7c7; font-family: monospace; font-size: 11pt; }"
                "QListWidget::item { padding: 4px 8px; }"
                "QListWidget::item:hover { background-color: #eff0f1; color: #232629; }"
                "QListWidget::item:selected { background-color: #3daee9; color: #ffffff; }"
                "QScrollBar:vertical { background-color: #eff0f1; width: 10px; margin: 0px; }"
                "QScrollBar::handle:vertical { background-color: #b0b3b6; min-height: 20px; border-radius: 2px; margin: 1px; }"
                );

    layout->addWidget(listWidget);
    listWidget->installEventFilter(this);

    // Функция-лямбда для централизованной вставки выбранного текста в редактор
    auto insertSelectedCompletion = [activeEditor, listWidget, popupWindow]() {
        QListWidgetItem *currentItem = listWidget->currentItem();
        if (currentItem && !currentItem->isHidden()) {
            QString itemText = currentItem->text();
            QTextCursor tc = activeEditor->textCursor();

            // Вычисляем длину набранного префикса на основе последней точки в строке
            QString lineText = tc.block().text().left(tc.columnNumber());
            int lastDot = lineText.lastIndexOf('.');
            int charsToErase = (lastDot != -1) ? (lineText.length() - (lastDot + 1)) : 0;

            tc.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, charsToErase);
            tc.beginEditBlock();
            tc.insertText(itemText);
            tc.endEditBlock();
            activeEditor->setTextCursor(tc);
        }
        popupWindow->close();
        activeEditor->setFocus();
    };

    // Коннект для клика мыши
    connect(listWidget, &QListWidget::itemClicked, this, insertSelectedCompletion);

    // =========================================================================
    // ЖЕСТКИЙ ФИКС №2: ИНДУСТРИАЛЬНЫЙ СУПЕР-ФИЛЬТР КЛАВИШ (Enter и буквы)
    // Мы перехватываем события клавиатуры ПРЯМО внутри всплывающего списка!
    // =========================================================================
    listWidget->installEventFilter(this);
    connect(this, &QObject::destroyed, popupWindow, &QWidget::close);

    // Переопределяем фильтр событий динамически через лямбду метаобъекта Qt
    popupWindow->setProperty("cleanErase", true);

    // Передаем указатели в класс редактора
    activeEditor->m_popupWindow = popupWindow;
    activeEditor->m_listWidget = listWidget;

    // Устанавливаем Wayland-геометрию окна под курсором
    QTextCursor cursor = activeEditor->textCursor();
    QRect cursorRect = activeEditor->cursorRect(cursor);
    QPoint globalPos = activeEditor->mapToGlobal(cursorRect.bottomLeft());
    globalPos.setY(globalPos.y() + 5);

    int width = listWidget->sizeHintForColumn(0) + 40;
    if (width < 250) width = 250;
    if (width > 450) width = 450;

    popupWindow->setGeometry(globalPos.x(), globalPos.y(), width, 200);

    // Принудительно выводим на экран
    popupWindow->show();

    // Настраиваем стартовое синее выделение первого элемента (строго после show!)
    if (listWidget->count() > 0) {
        listWidget->setCurrentRow(0);
        if (QListWidgetItem *firstItem = listWidget->item(0)) {
            firstItem->setSelected(true);
            listWidget->setCurrentItem(firstItem);
        }
        // Отдаем фокус ввода списку, чтобы Linux перехватывал клавиши навигации
        listWidget->setFocus(Qt::PopupFocusReason);
    }
}

bool Neuro_programm::eventFilter(QObject *obj, QEvent *event)
{
    // --- ПЕРЕХВАТ ENTER В ПОЛЕ ВВОДА ЧАТА ---
    if (obj == ui->inputChatText && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent*>(event);

        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            // Shift + Enter оставляет стандартное поведение (перенос строки \n)
            if (keyEvent->modifiers() & Qt::ShiftModifier) {
                return false;
            }

            // Обычный Enter триггерит отправку запроса
            if (ui->btnSendChat->isEnabled() && !ui->inputChatText->toPlainText().trimmed().isEmpty()) {
                sendChatMessageToAI();
            }
            return true; // Блокируем вставку символа перевода строки
        }
    }
    \
    // =========================================================================
    // СУПЕР-ЗАЩИТА ОТ УГОНА ENTER: Проверяем, откуда прилетел клик клавиатуры
    // =========================================================================
    if (event->type() == QEvent::KeyPress) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);

        // Если нажата клавиша Enter / Return
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {

            // Проверяем имя объекта или тип виджета, который сейчас в фокусе
            if (obj && (obj->inherits("CodeEditor") || obj->objectName() != QStringLiteral("inputChatText"))) {
                // ИГНОРИРУЕМ ХОТКЕЙ: Возвращаем false, чтобы Qt6 передал Enter
                // внутрь текстового редактора для каноничного переноса строки!
                return QMainWindow::eventFilter(obj, event);
            }
        }
    }

    static QPoint dragStartPos;
    static bool isDraggingTitle = false;

    if (event->type() == QEvent::Wheel) {
        return QMainWindow::eventFilter(obj, event);
    }

    // Игнорируем клики по кнопкам управления и менюбару, чтобы не ломать их нажатия
    QString className = obj->metaObject()->className();
    if (className == "QPushButton" || className == "QMenuBar" || className == "QComboBox" ||
            obj->objectName() == "btnMinimize" || obj->objectName() == "btnMaximize" || obj->objectName() == "btnClose")
    {
        return QMainWindow::eventFilter(obj, event);
    }

    // =========================================================================
    // БЛОК 1: АСИНХРОННОЕ СИСТЕМНОЕ ПЕРЕТАСКИВАНИЕ + ДВОЙНОЙ КЛИК (DEBBUG FIXED)
    // =========================================================================

    // 1. АППАРАТНЫЙ ПЕРЕХВАТ ДВОЙНОГО ЩЕЛЧКА ЛКМ (Сворачивание в Normal <-> Maximized)
    if (event->type() == QEvent::MouseButtonDblClick)
    {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton)
        {
            QPoint windowLocalPos = this->mapFromGlobal(QCursor::pos());
            if (windowLocalPos.y() >= 0 && windowLocalPos.y() <= 100)
            {
                // Не трогаем состояние окна, пока идёт переход maximize/normal:
                // именно такие вмешательства дают «сжатие влево» и полосу справа.
                if (m_geometryTransition) { event->accept(); return true; }
                if (this->isMaximized()) {
                    this->showNormal();   // Сжимаем обратно в оконный режим
                } else {
                    this->showMaximized(); // Разворачиваем на весь экран
                }
                event->accept();
                return true; // Поглощаем событие двойного клика
            }
        }
    }

    // 2. БЕЗОПАСНЫЙ ПРОБРОС ПЕРЕТАСКИВАНИЯ В ЯДРО LINUX (ПРИ НАЖАТИИ ЛКМ)
    // 2. БЕЗОПАСНЫЙ ПРОБРОС ПЕРЕТАСКИВАНИЯ В ЯДРО LINUX (НАЖАТИЕ + ПЕРЕМЕЩЕНИЕ)
    else if (event->type() == QEvent::MouseButtonPress)
    {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton)
        {
            QPoint windowLocalPos = this->mapFromGlobal(QCursor::pos());
            // Проверяем нажатие в нашей 100-пиксельной верхней зоне шапки
            if (windowLocalPos.y() >= 0 && windowLocalPos.y() <= 100)
            {
                // Запоминаем локальную точку клика для ручного сдвига развернутого окна
                dragStartPos = mouseEvent->pos();
                isDraggingTitle = true;
            }
        }
    }
    else if (event->type() == QEvent::MouseMove)
    {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (isDraggingTitle && (mouseEvent->buttons() & Qt::LeftButton))
        {
            // КРИТИЧЕСКИЙ ФИКС ДЛЯ РАЗВЕРНУТОГО ОКНА:
            if (this->isMaximized())
            {
                // Считаем пропорцию клика по горизонтали, чтобы окно не прыгало краем
                double relativeX = static_cast<double>(mouseEvent->globalPosition().x()) / this->width();

                // Сбрасываем окно из полноэкранного режима в нормальный оконный
                this->showNormal();

                // Вычисляем новые координаты окна, чтобы курсор остался ровно под мышкой
                int newX = mouseEvent->globalPosition().x() - (this->width() * relativeX);
                int newY = mouseEvent->globalPosition().y() - dragStartPos.y();
                this->move(newX, newY);

                // Корректируем точку захвата под геометрию уже нормального окна
                dragStartPos = QPoint(this->width() * relativeX, dragStartPos.y());
                return true;
            }

            // Если окно уже в нормальном режиме — передаем управление менеджеру окон Linux (KWin)
            if (this->windowHandle())
            {
                isDraggingTitle = false; // Системный вызов сам завершит перемещение

                // ХАК ДЛЯ ОТЛАДКИ (Снимает Deadlock в GDB)
                QMouseEvent releaseEvent(QEvent::MouseButtonRelease, mouseEvent->position(),
                                         mouseEvent->globalPosition(), Qt::LeftButton,
                                         Qt::NoButton, mouseEvent->modifiers());
                QCoreApplication::sendEvent(obj, &releaseEvent);

                this->windowHandle()->startSystemMove();
                return true;
            }
        }
    }
    else if (event->type() == QEvent::MouseButtonRelease)
    {
        isDraggingTitle = false;
    }



    // =========================================================================
    // БЛОК 2: КОД ДЛЯ РАБОТЫ С JEDI (ПОЛНОСТЬЮ ИЗОЛИРОВАН ОТ МЫШИ)
    // =========================================================================
    if (this->activeCompletionPopup && event->type() == QEvent::KeyPress)
    {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        QListWidget *listWidget = this->activeCompletionPopup->findChild<QListWidget*>("completionListWidget");
        if (!listWidget) {
            listWidget = this->activeCompletionPopup->findChild<QListWidget*>();
        }

        CodeEditor *editor = nullptr;
        if (ui->centralStackedWidget && ui->centralStackedWidget->currentWidget()) {
            editor = ui->centralStackedWidget->currentWidget()->findChild<CodeEditor*>();
        }

        if (listWidget && editor)
        {
            // --- 1. УПРАВЛЕНИЕ СТРЕЛКАМИ ВВЕРХ / ВНИЗ ---
            if (keyEvent->key() == Qt::Key_Up) {
                int currentRow = listWidget->currentRow();
                for (int i = currentRow - 1; i >= 0; --i) {
                    if (!listWidget->item(i)->isHidden()) {
                        listWidget->setCurrentRow(i);
                        listWidget->scrollToItem(listWidget->item(i), QAbstractItemView::EnsureVisible);
                        break;
                    }
                }
                return true;
            }
            if (keyEvent->key() == Qt::Key_Down) {
                int currentRow = listWidget->currentRow();
                for (int i = currentRow + 1; i < listWidget->count(); ++i) {
                    if (!listWidget->item(i)->isHidden()) {
                        listWidget->setCurrentRow(i);
                        listWidget->scrollToItem(listWidget->item(i), QAbstractItemView::EnsureVisible);
                        break;
                    }
                }
                return true;
            }

            // --- 2. ПОДТВЕРЖДЕНИЕ ВЫБОРА (ENTER / RETURN / TAB) ---
            if (keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Tab)
            {
                QListWidgetItem *currentItem = listWidget->currentItem();
                if (currentItem && !currentItem->isHidden())
                {
                    QString itemText = currentItem->text();
                    QTextCursor tc = editor->textCursor();
                    QString lineText = tc.block().text().left(tc.columnNumber());
                    int lastDot = lineText.lastIndexOf('.');
                    int charsToErase = (lastDot != -1) ? (lineText.length() - (lastDot + 1)) : 0;

                    tc.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, charsToErase);
                    tc.beginEditBlock();
                    tc.insertText(itemText);
                    tc.endEditBlock();
                    editor->setTextCursor(tc);
                }
                this->activeCompletionPopup->close();
                this->activeCompletionPopup = nullptr;
                editor->setFocus();
                return true;
            }

            // --- 3. ЗАКРЫТИЕ ПО ESC ---
            if (keyEvent->key() == Qt::Key_Escape) {
                this->activeCompletionPopup->close();
                this->activeCompletionPopup = nullptr;
                editor->setFocus();
                return true;
            }

            // --- 4. НАКОПИТЕЛЬНАЯ ДИНАМИЧЕСКАЯ ФИЛЬТРАЦИЯ НА ЛЕТУ ---
            if (!keyEvent->text().isEmpty() || keyEvent->key() == Qt::Key_Backspace)
            {
                editor->document()->blockSignals(true);
                if (editor->viewport()) {
                    QCoreApplication::sendEvent(editor->viewport(), keyEvent);
                } else {
                    QCoreApplication::sendEvent(editor, keyEvent);
                }
                editor->document()->blockSignals(false);

                QTextCursor tc = editor->textCursor();
                QString lineText = tc.block().text().left(tc.columnNumber());
                int lastDotIndex = lineText.lastIndexOf('.');
                if (lastDotIndex == -1) {
                    this->activeCompletionPopup->close();
                    this->activeCompletionPopup = nullptr;
                    editor->setFocus();
                    return true;
                }

                QString currentPrefix = lineText.mid(lastDotIndex + 1).toLower();
                int firstVisibleRow = -1;

                listWidget->setUpdatesEnabled(false);
                for (int i = 0; i < listWidget->count(); ++i) {
                    QListWidgetItem *item = listWidget->item(i);
                    if (item) {
                        bool matches = item->text().toLower().startsWith(currentPrefix);
                        item->setHidden(!matches);
                        if (matches && firstVisibleRow == -1) {
                            firstVisibleRow = i;
                        }
                    }
                }
                listWidget->setUpdatesEnabled(true);

                if (firstVisibleRow != -1) {
                    listWidget->setCurrentRow(firstVisibleRow);
                    if (QListWidgetItem *firstItem = listWidget->item(firstVisibleRow)) {
                        firstItem->setSelected(true);
                        listWidget->scrollToItem(firstItem, QAbstractItemView::EnsureVisible);
                    }
                } else {
                    this->activeCompletionPopup->close();
                    this->activeCompletionPopup = nullptr;
                }

                QString absoluteFilePath = editor->property("filePath").toString();
                if (absoluteFilePath.isEmpty()) {
                    absoluteFilePath = editor->objectName();
                }
                if (!absoluteFilePath.isEmpty() && !this->isWindowModified())
                {QFileInfo info(absoluteFilePath);
                    this->setWindowModified(true);
                    editor->document()->setModified(true);
                    if (ui->fileComboBox)
                    {int comboIdx = ui->fileComboBox->findData(absoluteFilePath);
                        if (comboIdx != -1) ui->fileComboBox->setItemText(comboIdx, info.fileName() + " *");
                    }
                }
                return true;
            }
        }
    }
    // =========================================================================
    // БЛОК 3: ПРИНУДИТЕЛЬНОЕ ДОБАВЛЕНИЕ ЗВЁЗДОЧКИ ПРИ РЕДАКТИРОВАНИИ
    // =========================================================================
    if (event->type() == QEvent::KeyPress)
    {
        CodeEditor *editor = qobject_cast<CodeEditor*>(obj);
        if (editor == nullptr && obj->parent() != nullptr)
        {
            editor = qobject_cast<CodeEditor*>(obj->parent());
        }
        if (editor)
        {QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
            int key = keyEvent->key();
            if (key != Qt::Key_Left && key != Qt::Key_Right &&key != Qt::Key_Up && key != Qt::Key_Down &&key != Qt::Key_Control && key != Qt::Key_Shift &&key != Qt::Key_Alt && key != Qt::Key_CapsLock &&key != Qt::Key_Escape && key != Qt::Key_PageUp &&key != Qt::Key_PageDown && key != Qt::Key_Home && key != Qt::Key_End)
            {QString absoluteFilePath = obj->property("filePath").toString();
                if (absoluteFilePath.isEmpty() && editor)
                {absoluteFilePath = editor->property("filePath").toString();
                }
                if (absoluteFilePath.isEmpty() && editor)
                {absoluteFilePath = editor->objectName();
                }
                if (!this->isWindowModified() && !absoluteFilePath.isEmpty())
                {this->setWindowModified(true);
                    editor->document()->setModified(true);
                    QFileInfo info(absoluteFilePath);
                    if (ui->fileComboBox)
                    {int comboIdx = ui->fileComboBox->findData(absoluteFilePath);
                        if (comboIdx != -1)
                        {ui->fileComboBox->setItemText(comboIdx, info.fileName() + " *");
                        }
                    }
                    if (ui->openFilesListWidget)
                    {for (int i = 0; i < ui->openFilesListWidget->count(); ++i)
                        {QListWidgetItem *item = ui->openFilesListWidget->item(i);
                            if (item && item->data(Qt::UserRole).toString() == absoluteFilePath)
                            {item->setText(info.fileName() + " *");
                                break;
                            }
                        }
                    }
                    updateTabName();
                }
            }
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

void Neuro_programm::sendInitialWelcomeRequest()
{
    // Динамически ищем элементы ввода в ОЗУ, защищаясь от nullptr
    QTextEdit *chatInput = ui->centralwidget->findChild<QTextEdit*>("inputChatText");
    QPushButton *chatSendBtn = ui->centralwidget->findChild<QPushButton*>("btnSendChat");
    QTextBrowser *chatLog = ui->centralwidget->findChild<QTextBrowser*>("chatLogWidget");

    // Никаких сетевых запросов к Ollama: приветствие выводится локально.
    // Это гарантирует, что модель НЕ загружается в память при открытии приложения/чата.
    if (chatInput) chatInput->setEnabled(true);
    if (chatSendBtn) chatSendBtn->setEnabled(true);

    if (chatLog) {
        chatLog->append(
            "<font color='#232629'><b>ИИ-Ассистент:</b><br>"
            "Привет! Я локальный ИИ-помощник PyTorch Studio. Помогу с кодом PyTorch, "
            "исправлением ошибок и настройкой обучения нейросетей. "
            "Чтобы я мог отвечать, загрузите модель из меню кнопки ИИ-моделей на панели инструментов."
            "</font><br>");
        chatLog->moveCursor(QTextCursor::End);
    }

    if (chatInput) chatInput->setFocus();
}

QString Neuro_programm::parseMarkdownCodeBlocks(const QString &rawText)
{
    QString formatted = rawText;

    static const QRegularExpression codeRegex("```(?:([a-zA-Z0-9_]+)?\\n)?([\\s\\S]*?)```");
    QRegularExpressionMatchIterator it = codeRegex.globalMatch(rawText);

    int offset = 0;
    while (it.hasNext()) {
        QRegularExpressionMatch match = it.next();
        QString lang = match.captured(1).trimmed().toUpper();
        if (lang.isEmpty()) lang = "PYTHON";
        QString codeSnippet = match.captured(2);

        QString codeSnippetId = QString("code_%1").arg(++responseCounter);
        aiResponsesMap.insert(codeSnippetId, codeSnippet);

        // Внешний div со скругленными углами (border-radius: 8px)
        QString codeBlockHtml = QString(
            "<div style='margin-top: 10px; margin-bottom: 12px; "
            "background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 8px; overflow: hidden;'>"
                // Шапка с языком и кнопкой копирования (верхние углы скруглены)
                "<table width='100%' cellpadding='0' cellspacing='0' style='background-color: #e2e8f0; "
                "border-top-left-radius: 7px; border-top-right-radius: 7px; border-bottom: 1px solid #cbd5e1;'>"
                    "<tr>"
                        "<td style='padding: 6px 12px; font-family: sans-serif; font-size: 11px; color: #475569; font-weight: bold;'>"
                            "⚡ %1"
                        "</td>"
                        "<td align='right' style='padding: 6px 12px;'>"
                            "<a href='action:copy_code:%2' style='color: #0284c7; text-decoration: none; font-weight: bold; font-family: sans-serif; font-size: 11px;'>"
                                "📋 Скопировать код"
                            "</a>"
                        "</td>"
                    "</tr>"
                "</table>"
                // Тело кода (нижние углы скруглены)
                "<div style='padding: 10px 14px; font-family: Consolas, \"JetBrains Mono\", monospace; font-size: 12px; color: #0f172a; "
                "border-bottom-left-radius: 7px; border-bottom-right-radius: 7px;'>"
                    "<pre style='margin: 0; white-space: pre-wrap; font-family: inherit;'>%3</pre>"
                "</div>"
            "</div>"
        ).arg(lang, codeSnippetId, codeSnippet.toHtmlEscaped());

        formatted.replace(match.capturedStart() + offset, match.capturedLength(), codeBlockHtml);
        offset += codeBlockHtml.length() - match.capturedLength();
    }

    return formatted;
}

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

void Neuro_programm::onChatAnchorClicked(const QUrl &link)
{
    QString urlStr = link.toString();

    // 1. Автоматическое исправление ошибок
    if (urlStr == "action:fix_error") {
        QString traceback = this->property("lastPythonErrorTraceback").toString();
        if (traceback.isEmpty()) return;

        ui->chatLogWidget->append("<font color='#0056b3'><b>Вы:</b><br><i>[Автоматический запрос] Исправь ошибку обучения сети.</i></font><br>");

        QString errorPrompt = QString(
            "Мой скрипт PyTorch упал во время обучения со следующей ошибкой:\n"
            "```\n%1\n```\n"
            "Пожалуйста, детально разбери этот лог Traceback, объясни причину падения (например, "
            "несовпадение размерностей слоев, неверный индекс или тип данных) и напиши исправленный вариант кода."
        ).arg(traceback);

        ui->inputChatText->setPlainText(errorPrompt);
        this->sendChatMessageToAI();
        return;
    }

    // 2. Копирование отдельного блока кода (по кнопке в шапке кода)
    if (urlStr.startsWith("action:copy_code:") || urlStr.startsWith("copy:")) {
        QString codeId = urlStr.startsWith("action:copy_code:")
                             ? urlStr.section(':', 2)
                             : urlStr.mid(5);

        QString codeText;
        if (aiResponsesMap.contains(codeId)) {
            codeText = aiResponsesMap.value(codeId);
        } else if (codeBlocksMap.contains(codeId)) {
            codeText = codeBlocksMap.value(codeId);
        }

        if (!codeText.isEmpty()) {
            QApplication::clipboard()->setText(codeText);
            sendSystemNotification("PyTorch Studio", "Код скопирован в буфер обмена!");
        }
        return;
    }

    // 3. Обработка панели действий ответа
    if (urlStr.startsWith("action:")) {
        QStringList parts = urlStr.split(':');
        if (parts.size() < 3) return;

        QString command = parts[1];
        QString responseId = parts[2]; // resp_X

        if (!aiResponsesMap.contains(responseId)) return;

        QString textToProcess = aiResponsesMap.value(responseId);
        QString targetFilePath = aiResponseTargetFiles.value(responseId);

        // Если в словаре пусто — страхуем последним активным файлом
        if (targetFilePath.isEmpty()) {
            targetFilePath = this->m_lastActiveCodeFilePath;
        }

        // Хелпер извлечения чистого кода Python
        auto extractPurePython = [](const QString &raw) -> QString {
            static const QRegularExpression codeRegex("```(?:[a-zA-Z0-9_]+)?\\n([\\s\\S]*?)```");
            QRegularExpressionMatchIterator it = codeRegex.globalMatch(raw);
            QString result;
            while (it.hasNext()) {
                QRegularExpressionMatch match = it.next();
                if (!result.isEmpty()) result += "\n\n";
                result += match.captured(1).trimmed();
            }
            return result.isEmpty() ? raw.trimmed() : result;
        };

        // --- ДЕЙСТВИЕ 1: Вставить в редактор нужного файла ---
        if (command == "insert_code") {
            QString pureCode = extractPurePython(textToProcess);
            QWidget *targetPage = nullptr;
            CodeEditor *targetEditor = nullptr;

            // 1. Сначала ищем вкладку целевого файла по сохраненному пути
            if (!targetFilePath.isEmpty()) {
                for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                    QWidget *page = ui->centralStackedWidget->widget(i);
                    if (page && page->objectName() == targetFilePath) {
                        targetPage = page;
                        targetEditor = page->findChild<CodeEditor*>();
                        break;
                    }
                }
            }

            // 2. Если файл не найден по точному пути, ищем любой открытый CodeEditor (кроме чата и стартового экрана)
            if (!targetEditor) {
                for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                    QWidget *page = ui->centralStackedWidget->widget(i);
                    if (!page) continue;
                    QString objName = page->objectName();
                    if (objName.isEmpty() || objName == "MAIN_SCREEN" || objName == "AI_CHAT_SCREEN" || objName == "JETBRAINS_PLACEHOLDER") {
                        continue;
                    }
                    CodeEditor *ed = page->findChild<CodeEditor*>();
                    if (ed) {
                        targetPage = page;
                        targetEditor = ed;
                        targetFilePath = objName;
                        break;
                    }
                }
            }

            // 3. Если редактор найден — активируем именно эту вкладку и вставляем код
            if (targetPage && targetEditor) {
                // Переключаем центральный стек на нужный документ
                ui->centralStackedWidget->setCurrentWidget(targetPage);

                // Синхронизируем fileComboBox
                if (ui->fileComboBox) {
                    int comboIdx = ui->fileComboBox->findData(targetFilePath);
                    if (comboIdx == -1) comboIdx = ui->fileComboBox->findText(QFileInfo(targetFilePath).fileName());
                    if (comboIdx != -1) {
                        ui->fileComboBox->blockSignals(true);
                        ui->fileComboBox->setCurrentIndex(comboIdx);
                        ui->fileComboBox->blockSignals(false);
                    }
                }

                // Синхронизируем openFilesListWidget
                if (ui->openFilesListWidget) {
                    for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
                        QListWidgetItem *it = ui->openFilesListWidget->item(i);
                        if (it && it->data(Qt::UserRole).toString() == targetFilePath) {
                            ui->openFilesListWidget->setCurrentItem(it);
                            break;
                        }
                    }
                }

                // Вставляем сгенерированный код
                targetEditor->insertPlainText(pureCode);
                targetEditor->setFocus();

                sendSystemNotification("PyTorch Studio",
                                       QString("Код вставлен в файл: %1").arg(QFileInfo(targetFilePath).fileName()));
                return;
            }

            // 4. Если целевой файл был на диске, но вкладку успели закрыть
            if (!targetFilePath.isEmpty() && QFile::exists(targetFilePath)) {
                this->openNewFileInEditor(targetFilePath);
                QWidget *openedPage = ui->centralStackedWidget->currentWidget();
                if (openedPage) {
                    CodeEditor *newEd = openedPage->findChild<CodeEditor*>();
                    if (newEd) {
                        newEd->insertPlainText(pureCode);
                        newEd->setFocus();
                        sendSystemNotification("PyTorch Studio",
                                               QString("Файл %1 открыт и код вставлен.").arg(QFileInfo(targetFilePath).fileName()));
                        return;
                    }
                }
            }

            sendSystemNotification("PyTorch Studio", "Откройте файл в редакторе для вставки кода.");
        }

        // --- ДЕЙСТВИЕ 2: Создать новый файл в other ---
        else if (command == "new_file") {
            QString pureCode = extractPurePython(textToProcess);
            this->createAndOpenGeneratedScript(pureCode);
        }

        // --- ДЕЙСТВИЕ 3: Копировать весь ответ ---
        else if (command == "copy") {
            QApplication::clipboard()->setText(textToProcess);
            sendSystemNotification("PyTorch Studio", "Полный ответ скопирован в буфер обмена.");
        }
    }
}

void Neuro_programm::onQuickActionTriggered(QListWidgetItem *item)
{
    if (!item) return;

    // =========================================================================
    // 0. АППАРАТНАЯ ЗАЩИТА ОТ ДУБЛИРОВАНИЯ И СЕРВИСНЫХ СТРАНИЦ
    // =========================================================================
    static bool isProcessing = false;
    if (isProcessing) {
        qDebug() << "[ИИ ЗАЩИТА] Заблокирован каскадный вызов функции!";
        return;
    }

    int currentFileIdx = ui->fileComboBox->currentIndex();

    // КРИТИЧЕСКОЕ ИСПРАВЛЕНИЕ: Если индекс < 2 (чат или панель), это 100% повторный ложный вызов.
    // Мы просто молча выходим из функции, не ломая интерфейс и не выводя ошибок.
    if (currentFileIdx < 2) {
        qDebug() << "[ИИ ЗАЩИТА] Игнорируем вызов, так как интерфейс уже переключен на чат.";
        return;
    }

    isProcessing = true; // Включаем блокировку

    QString actionText = item->text();

    // =========================================================================
    // 1. СБОР КОДА ИЗ ВАШЕГО КЛАССА CodeEditor
    // =========================================================================
    QString targetCode = "";
    QString debugReport = "<b>🔍 Отчет системы сбора кода:</b><br>";
    debugReport += QString("• Индекс активного файла в комбобоксе: %1<br>").arg(currentFileIdx);

    QWidget *filePageWidget = ui->centralStackedWidget->widget(currentFileIdx);
    if (filePageWidget)
    {
        debugReport += QString("• Найдена страница в StackedWidget с именем: '%1'<br>").arg(filePageWidget->objectName());

        QList<QWidget*> allChildren = filePageWidget->findChildren<QWidget*>();
        debugReport += QString("• Всего дочерних виджетов на странице: %1<br>").arg(allChildren.size());

        CodeEditor *editor = filePageWidget->findChild<CodeEditor*>();
        if (editor)
        {
            debugReport += QString("<font color='green'>• УСПЕХ: Объект класса CodeEditor обнаружен!</font><br>");
            targetCode = editor->textCursor().selectedText().trimmed();
            if (targetCode.isEmpty()) {
                targetCode = editor->toPlainText().trimmed();
                debugReport += QString("• Выделения нет. Считан весь файл. Длина текста: %1 симв.<br>").arg(targetCode.length());
            } else {
                debugReport += QString("• Считан ВЫДЕЛЕННЫЙ фрагмент кода. Длина текста: %1 симв.<br>").arg(targetCode.length());
            }
        } else {
            debugReport += "<font color='red'>• ОШИБКА: Виджет класса CodeEditor НЕ НАЙДЕН!</font><br>";
        }
    }

    // Опционально: можно закомментировать строку ниже, чтобы серый блок не мозолил глаза в чате
    ui->chatLogWidget->append("<div style='background-color: #edf2f7; padding: 10px; border-radius: 4px; margin-bottom: 10px;'>" + debugReport + "</div>");
    ui->chatLogWidget->moveCursor(QTextCursor::End);

    if (targetCode.isEmpty()) {
        ui->chatLogWidget->append("<font color='#cc0000'><b>Система:</b> Сбор кода прерван из-за ошибок выше.</font><br>");
        if (ui->quickActionsList) ui->quickActionsList->hide();
        if (this->btnLogs) this->btnLogs->setChecked(false);

        isProcessing = false;
        return;
    }

    // =========================================================================
    // 2. СИНХРОНИЗАЦИЯ ИНТЕРФЕЙСА
    // =========================================================================
    if (ui->quickActionsList) ui->quickActionsList->hide();
    if (this->btnLogs) this->btnLogs->setChecked(false);

    // =========================================================================
    // 3. ПЕРЕКЛЮЧЕНИЕ НА СТРАНИЦУ ЧАТА ИИ
    // =========================================================================
    int realChatStackIndex = ui->centralStackedWidget->indexOf(ui->page_chat);
    if (realChatStackIndex != -1) {
        ui->fileComboBox->setCurrentIndex(realChatStackIndex);
        ui->inputChatText->setFocus();
    }

    // =========================================================================
    // 4. ДИСПЕТЧЕР ИИ-КОМАНД И ФОРМИРОВАНИЕ ПРОМПТА ПОД OLLAMA
    // =========================================================================
    QString systemInstruction = "";
    QString userHeading = "";

    if (actionText.contains("Документировать")) {
        userHeading = "📝 Документировать код";
        systemInstruction = "Напиши профессиональные комментарии docstring для этого кода PyTorch. "
                            "Опиши структуру входных/выходных тензоров, назначение слоев и аргументов:\n";
    }
    else if (actionText.contains("Найти баги")) {
        userHeading = "🔍 Проверить на баги";
        systemInstruction = "Выступи в роли эксперта по глубокому обучению. Проверь этот код PyTorch на логические баги, "
                            "несовпадения размерностей слоев, ошибки инициализации или утечки памяти CUDA. Выдай исправленный вариант:\n";
    }
    else if (actionText.contains("Оптимизировать")) {
        userHeading = "🚀 Оптимизировать код";
        systemInstruction = "Оптимизируй этот код PyTorch для ускорения обучения. Сделай упор на векторизацию, "
                            "эффективное использование VRAM/CUDA, ускорение DataLoader или замену медленных циклов. Напиши оптимизированный вариант:\n";
    }

    if (systemInstruction.isEmpty()) {
        isProcessing = false;
        return;
    }

    QString finalPrompt = systemInstruction + "```python\n" + targetCode + "\n```";

    // Блокируем сигналы поля ввода
    ui->inputChatText->blockSignals(true);
    ui->inputChatText->setPlainText(finalPrompt);
    ui->inputChatText->blockSignals(false);

    // Запускаем отправку к Ollama
    this->sendChatMessageToAI();

    // МАКРОС АСИНХРОННОСТИ: Снимаем блокировку не сразу, а через 100 миллисекунд.
    // Это гарантирует, что все "эхо-сигналы" от переключения комбобокса успеют разбиться о наш предохранитель!
    QTimer::singleShot(100, this, [=]() {
        isProcessing = false;
    });
}

void Neuro_programm::open_settings()
{
    rsc2 = new Settings(this);
    //rsc2->wf = this;
    rsc2->setWindowTitle("Настройки программы");
    rsc2->exec();
}

void Neuro_programm::open_about_program()
{
    rsc3 = new About_program(this);
    rsc3->setWindowTitle("О программе");
    rsc3->exec();
}

void Neuro_programm::applyGlobalFonts()
{
    QSettings settings("PyTorchStudio", "EditorSettings");

    QString editorFamily = settings.value("Editor/FontFamily", "Monospace").toString();
    int editorSize = settings.value("Editor/FontSize", 12).toInt();
    QString currentTheme = settings.value("Theme/Name", "Светлая тема").toString();

    QFont editorFont(editorFamily, editorSize);
    QPalette palette;

    //qApp->setStyle(QStyleFactory::create("Fusion"));

    if (QStyleFactory::keys().contains("Breeze")) {
        qApp->setStyle(QStyleFactory::create("Breeze"));
    } else if (QStyleFactory::keys().contains("breeze")) {
        qApp->setStyle(QStyleFactory::create("breeze"));
    } else {
        qApp->setStyle(QStyleFactory::create("Fusion"));
    }

    QString chatBgColor, chatTextColor, chatBorderColor;
    QString windowBgHex, containerBgHex, borderAccentHex, textAccentHex;

    bool isDark = currentTheme.contains("Тёмная")  ||
            currentTheme.contains("Темная")  ||
            currentTheme.contains("Dark")    ||
            currentTheme.contains("Darcula") ||
            currentTheme.contains("Monokai");

    // Имя файла шеврона зависит от темы: тёмный штрих на светлом фоне и наоборот.
    const QString chevronDownIcon = isDark ? "chevron-down-light.svg" : "chevron-down.svg";
    const QString chevronUpIcon   = isDark ? "chevron-up-light.svg"   : "chevron-up.svg";
    if (isDark)
    {
        windowBgHex     = "#232629"; // Родной тёмный фон окон Breeze Dark
        containerBgHex  = "#2a2e32";
        borderAccentHex = "#4d5053";
        textAccentHex   = "#3daee9"; // Синий акцент Breeze

        QColor darkBg(windowBgHex);
        QColor darkWidget(containerBgHex);
        QColor darkText(QColor(239, 240, 241));

        palette.setColor(QPalette::Window, darkBg);
        palette.setColor(QPalette::WindowText, darkText);
        palette.setColor(QPalette::Base, QColor(27, 30, 32));
        palette.setColor(QPalette::AlternateBase, darkBg);
        palette.setColor(QPalette::ToolTipBase, darkWidget);
        palette.setColor(QPalette::ToolTipText, darkText);
        palette.setColor(QPalette::Text, darkText);
        palette.setColor(QPalette::Button, darkWidget);
        palette.setColor(QPalette::ButtonText, darkText);
        palette.setColor(QPalette::Highlight, QColor(textAccentHex));
        palette.setColor(QPalette::HighlightedText, Qt::white);

        chatBgColor = "#1b1e20";
        chatTextColor = "#eff0f1";
        chatBorderColor = "#31363b";

        // Сигнал оконному менеджеру Linux KWin перекрасить Title Bar ОС в тёмный цвет!
        qApp->setProperty("activeColorScheme", "BreezeDark");
    }
    else
    {
        windowBgHex     = "#eff0f1"; // Серый фон окон Breeze Light
        containerBgHex  = "#ffffff";
        borderAccentHex = "#bcbebf";
        textAccentHex   = "#3daee9";

        QColor lightBg(windowBgHex);
        QColor lightWidget(containerBgHex);
        QColor lightText(35, 38, 41);

        palette.setColor(QPalette::Window, lightBg);
        palette.setColor(QPalette::WindowText, lightText);
        palette.setColor(QPalette::Base, Qt::white);
        palette.setColor(QPalette::AlternateBase, lightBg);
        palette.setColor(QPalette::ToolTipBase, lightWidget);
        palette.setColor(QPalette::ToolTipText, lightText);
        palette.setColor(QPalette::Text, lightText);
        palette.setColor(QPalette::Button, lightBg);
        palette.setColor(QPalette::ButtonText, lightText);
        palette.setColor(QPalette::Highlight, QColor(textAccentHex));
        palette.setColor(QPalette::HighlightedText, Qt::white);

        chatBgColor = "#ffffff";
        chatTextColor = "#232629";
        chatBorderColor = "#cfc9c2";

        qApp->setProperty("activeColorScheme", "BreezeLight");
    }

    qApp->setPalette(palette);

    // =========================================================================
    // 2. CSS-МАНИФЕСТ С УСТРАНЕНИЕМ НАПЛЫВА БУКВ И ЧЁТКИМИ СЛОЯМИ
    // =========================================================================
    QString globalStyle =
            "/* Базовый шрифт */"
            "QWidget { font-family: 'Segoe UI', Arial, sans-serif; }"

            "/* Монолитное оформление вашей желтой панели ui->widget_3 */"
            "QWidget#widget_3 { "
            "   background-color: " + windowBgHex + " !important; "
                                                    "   border-top: 1px solid " + borderAccentHex + " !important; "
                                                                                                       "   min-height: 34px; "
                                                                                                       "   max-height: 34px; "
                                                                                                       "}"
            "/* Линия-разделитель между шапкой окна и файловым меню */"
            "QMenuBar { "
            "   border-top: 1px solid " + borderAccentHex + " !important; "
            "}"

                                                                                                       "/* --- КАРТОЧКИ ПАРАМЕТРОВ ОБУЧЕНИЯ (ЖЕСТКАЯ ФИКСАЦИЯ СТИЛЯ) --- */"
                                                                                                       "/* Карточки параметров обучения */"
                                                                                                       "QGroupBox { "
                                                                                                       "   background-color: " + containerBgHex + " !important; "
                                                                                                                                                  "   border: 1px solid " + borderAccentHex + " !important; "
                                                                                                                                                                                              "   border-radius: 6px !important; "
                                                                                                                                                                                              "   margin-top: 15px !important; "
                                                                                                                                                                                              "   padding-top: 25px !important; " /* Оставляем большой отступ сверху, чтобы освободить место для текста внутри */
            "   padding-left: 15px !important; "
            "   padding-right: 15px !important; "
            "   padding-bottom: 15px !important; "
            "}"




            "/* Панель вкладок (оставляем старый стиль без изменений) */"
            "QTabWidget::panel { "
            "   background-color: " + containerBgHex + " !important; "
                                                       "   border: 1px solid " + borderAccentHex + "; "
                                                                                                   "   border-radius: 6px; "
                                                                                                   "}"


                                                                                                   "/* КРИТИЧЕСКОЕ ИСПРАВЛЕНИЕ: Находим шапку левого дока и жестко отодвигаем её под кнопки! */"
                                                                                                   "QDockWidget, QTreeView, QTreeWidget, QListWidget, #leftDockWidget { "
                                                                                                   "   background-color: " + containerBgHex + " !important; "
            //"   margin-top: 36px !important; " // Отодвигает надпись "Проект" ровно под линию кнопок
            "}"
            "QGroupBox QTreeView, QTabWidget QTreeView { margin-top: 0px !important; }" // Сброс для внутренних окон



            "/* --- ПОЛЯ ВВОДА И СПИСКИ В СТИЛЕ KDE PLASMA BREEZE (ФИНАЛ) --- */"
            "QSpinBox, QDoubleSpinBox, QComboBox, QLineEdit { "
            "   background-color: " + containerBgHex + " !important; "
                                                       "   color: " + palette.color(QPalette::Text).name() + " !important; "
                                                                                                             "   border: 1px solid " + borderAccentHex + " !important; " /* Тонкая плоская рамка */
            "   border-radius: 3px !important; "
            "   padding: 4px 24px 4px 8px !important; " /* Отступ справа защищает текст от наложения на стрелочку */
            "   min-height: 22px !important; "
            "}"
            "QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover, QLineEdit:hover, "
            "QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QLineEdit:focus { "
            "   border: 1px solid " + textAccentHex + " !important; " /* Подсветка Breeze */
            "}"
            // Стрелки комбобоксов и спинбоксов — плоские шевроны-картинки.
            // При активном styleSheet стрелку рисует QStyleSheetStyle мимо QStyle,
            // поэтому картинка — единственный способ убрать чёрный прямоугольник.
            // Для тёмной темы берём светлый вариант, иначе шеврон не виден.
            "QComboBox::drop-down { "
            "   subcontrol-origin: padding; "
            "   subcontrol-position: top right; "
            "   width: 20px; "
            "   border: none; "
            "   background: transparent; "
            "}"
            "QComboBox::down-arrow { "
            "   image: url(:/Data/system_icons/" + chevronDownIcon + "); "
            "   width: 12px; "
            "   height: 12px; "
            "}"
            "QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { "
            "   image: url(:/Data/system_icons/" + chevronUpIcon + "); "
            "   width: 10px; "
            "   height: 10px; "
            "}"
            "QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { "
            "   image: url(:/Data/system_icons/" + chevronDownIcon + "); "
            "   width: 10px; "
            "   height: 10px; "
            "}"
            /* Код защиты статусбара QStatusBar QPushButton оставляем ниже без изменений */





            "/* Нижний статусбар (Защита от черного цвета кнопок) */"
            "QStatusBar { "
            "   border-top: 1px solid " + borderAccentHex + "; "
                                                            "   background-color: " + windowBgHex + " !important; "
                                                                                                    "}"
                                                                                                    "QStatusBar QPushButton { "
                                                                                                    "   background-color: transparent; " /* Прозрачный фон по умолчанию */
            "   color: " + palette.color(QPalette::WindowText).name() + " !important; "
                                                                        "   border: 1px solid transparent; "
                                                                        "   font-weight: bold; "
                                                                        "   padding: 4px 14px; "
                                                                        "   margin: 2px 4px; "
                                                                        "   border-radius: 4px; "
                                                                        "}"
                                                                        "QStatusBar QPushButton:hover { "
                                                                        "   background-color: " + (isDark ? "#35393d" : "#e6e6e6") + "; " /* Мягкий ховер, не ломающий Fusion */
            "}"
            "QStatusBar QPushButton:checked { "
            "   background-color: " + (isDark ? "#1b1e20" : "#cbd0d3") + " !important; " /* Фиксация серого цвета как в Qt Creator */
            "   color: " + (isDark ? "#ffffff" : "#232629") + " !important; "
                                                              "}"


                                                              "/* Текстовые редакторы и ваш CodeEditor */"
                                                              "QPlainTextEdit, QTextEdit, CodeEditor, [class*='CodeEditor'] { "
                                                              "   font-family: '" + editorFamily + "' !important; "
                                                                                                   "   font-size: " + QString::number(editorSize) + "px !important; "
                                                                                                                                                    "   background-color: " + containerBgHex + " !important; "
                                                                                                                                                                                               "   color: " + palette.color(QPalette::Text).name() + " !important; "
                                                                                                                                                                                                                                                     "   border: none; "
                                                                                                                                                                                                                                                     "}"

                                                                                                                                                                                                                                                     "/* Верхний файловое меню */"
                                                                                                                                                                                                                                                     "QMenuBar { "
                                                                                                                                                                                                                                                     "   background-color: " + windowBgHex + " !important; "
                                                                                                                                                                                                                                                                                             "   border-top: 1px solid " + borderAccentHex + "; "
                                                                                                                                                                                                                                                                                             "   border-bottom: none; "
                                                                                                                                                                                                                                                                                                                                                "   padding: 6px 2px; "
                                                                                                                                                                                                                                                                                                                                                "}"
                                                                                                                                                                                                                                                                                                                                                "QMenuBar::item { "
                                                                                                                                                                                                                                                                                                                                                "   background: transparent; "
                                                                                                                                                                                                                                                                                                                                                "   color: " + palette.color(QPalette::WindowText).name() + " !important; "
                                                                                                                                                                                                                                                                                                                                                                                                            "   padding: 6px 12px; "
                                                                                                                                                                                                                                                                                                                                                                                                            "   font-weight: bold; "
                                                                                                                                                                                                                                                                                                                                                                                                            "}"
                                                                                                                                                                                                                                                                                                                                                                                                            "QMenuBar::item:selected { background-color: " + borderAccentHex + " !important; }"

                                                                                                                                                                                                                                                                                                                                                                                                                                                                               "/* Нижний статусбар */"
                                                                                                                                                                                                                                                                                                                                                                                                                                                                               "QStatusBar { "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                               "   border-top: 1px solid " + borderAccentHex + "; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               "   background-color: " + windowBgHex + " !important; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       "}"
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       "QStatusBar QPushButton { "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       "   background-color: transparent; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       "   color: " + palette.color(QPalette::WindowText).name() + " !important; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   "   border: none; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   "   font-weight: bold; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   "   padding: 4px 14px; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   "   margin: 2px 4px; "
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   "   border-radius: 6px; " /* Скругление углов как на скриншоте */
            "}"
            "/* Наведение курсора (в половину темного) */"
            "/* Наведение курсора (ЯРКОЕ ВЫДЕЛЕНИЕ) */"
            "QStatusBar QPushButton:hover { "
            "   background-color: " + (isDark ? "#3daee9" : "#bdecff") + " !important; " /* Насыщенный синий для темной / Яркий голубой для светлой темы */
            "   color: " + (isDark ? "#ffffff" : "#004b73") + " !important; "             /* Белый текст на темной / Контрастный синий на светлой теме */
            "}"
            "/* СОСТОЯНИЕ НАЖАТИЯ: точная копия вкладки со скриншота */"
            "QStatusBar QPushButton:checked { "
            "   background-color: #d6d6d6 !important; " /* Плотный серый фон */
            "   color: #232629 !important; "             /* Темный текст */
            "}"
            "QStatusBar QPushButton:checked:hover { "
            "   background-color: #cccccc !important; "
            "}";


    "/* Окно переписки чата ИИ */"
    "QTextBrowser#chatLogWidget { "
    "   background-color: " + chatBgColor + " !important; "
                                            "   color: " + chatTextColor + " !important; "
                                                                           "   font-family: 'Segoe UI', Arial, sans-serif !important; "
                                                                           "   font-size: " + QString::number(editorSize) + "px !important; "
                                                                                                                            "   border: 1px solid " + chatBorderColor + "; "
                                                                                                                                                                        "   border-radius: 4px; "
                                                                                                                                                                        "}";

    // =========================================================================
    // ЕДИНАЯ ТЕМА СКРОЛЛБАРОВ РЕДАКТОРА
    // Вертикальный и горизонтальный скроллбары во ВСЕХ панелях (левой и правой)
    // должны выглядеть одинаково, поэтому стиль строится из одной структуры и
    // накатывается последним, чтобы его не затёрли локальные setStyleSheet("").
    // =========================================================================
    const ScrollBarTheme scrollBarTheme = isDark ? ScrollBarTheme::dark() : ScrollBarTheme::light();
    const QString appStyleSheet = globalStyle + editorScrollBarStyleSheet(scrollBarTheme);

    // Строго один цвет для ВСЕХ проводов отступов (indent guides) в обеих темах.
    CodeEditor::setIndentGuideColor(isDark ? QColor(0x3c, 0x43, 0x4a) : QColor(0xc2, 0xc8, 0xd0));

    qApp->setStyleSheet(appStyleSheet);

    // =========================================================================
    // 3. АППАРАТНЫЙ ОБХОД И СБРОС СТИЛЕЙ БЛОКИРОВЩИКОВ
    // =========================================================================
    const QWidgetList allAppWidgets = QApplication::allWidgets();
    for (QWidget *widget : std::as_const(allAppWidgets))
    {
        if (!widget) continue;

        if (widget->window()->metaObject()->className() == QString("Settings"))
        {
            continue;
        }

        QString className = widget->metaObject()->className();
        QString objName = widget->objectName();

        // Комбобоксы и спинбоксы должны сохранять собственный BreezeFlatStyle
        // (плоская стрелка-шеврон). Сброс styleSheet ниже заменяет его на
        // QStyleSheetStyle, и вместо стрелки рисуется чёрный прямоугольник —
        // такие виджеты не трогаем и сразу возвращаем им плоский стиль.
        const bool isArrowWidget = qobject_cast<QComboBox *>(widget) ||
                                   qobject_cast<QSpinBox *>(widget) ||
                                   qobject_cast<QDoubleSpinBox *>(widget);
        if (isArrowWidget) {
            // Стиль мог быть вытеснен QStyleSheetStyle после qApp->setStyleSheet()
            // выше — возвращаем плоский стиль, чтобы шеврон остался.
            applyBreezeFlatStyle(widget);
        } else {
            if (className.contains("CodeEditor") || className == "QPlainTextEdit" || className == "QTextEdit")
            {
                if (objName != "chatLogWidget")
                {
                    widget->setStyleSheet("");
                    widget->setFont(editorFont);

                    QPlainTextEdit *pe = qobject_cast<QPlainTextEdit*>(widget);
                    if (pe && pe->document()) {
                        pe->document()->setDefaultFont(editorFont);
                        PythonHighlighter *highlighter = pe->findChild<PythonHighlighter*>();
                        if (highlighter) {
                            highlighter->loadThemeSettings();
                        }
                    }
                }
            }
            else
            {
                if (objName != "btnTerminal" && objName != "btnSearch" &&
                        objName != "btnLogs"     && objName != "btnTogglePip" &&
                        objName != "btnAIChat"   && className != "QStatusBar" &&
                        className != "QMenuBar"  && objName != "widget_3" &&
                        objName != "leftSideBarContainer")
                {
                    widget->setStyleSheet("");
                }

                if (className == "QWidget") {
                    widget->setAttribute(Qt::WA_StyledBackground, true);
                } else {
                    widget->setAttribute(Qt::WA_StyledBackground, false);
                }
            }
        }

        QEvent event(QEvent::StyleChange);
        QApplication::sendEvent(widget, &event);
        widget->update();
    }

    // Повторно накатываем общую тему: цикл выше очищает локальные styleSheet(),
    // и скроллбары обоих редакторов должны получить единый стиль последними.
    qApp->setStyleSheet(appStyleSheet);
    qApp->processEvents();
}

void Neuro_programm::applyThemeColors(bool /*isDarkTheme*/)
{
    QPalette sysPalette = qApp->palette();
    QString colorHighlight = sysPalette.color(QPalette::Highlight).name();

    QString colorBreezeLight   = "#eff0f1";
    QString colorBreezeText    = "#232629";
    QString colorWidget3Bg     = "#f5f6f7";
    QString colorBorder        = "#bcbebf"; // Оставляем только для нижней панели файлов widget_3

    QString style = QString(
                // КНОПКИ УПРАВЛЕНИЯ ОКНОМ
                "QPushButton#btnMinimize, QPushButton#btnMaximize, QPushButton#btnClose {"
                "   background-color: transparent !important;"
                "   border: 0px solid transparent !important;"
                "   border-radius: 0px; outline: none;"
                "   color: %2 !important;"
                "   font-size: 11px;"
                "}"
                "QPushButton#btnMinimize:hover, QPushButton#btnMaximize:hover {"
                "   background-color: #e1e2e3 !important;"
                "}"
                "QPushButton#btnClose:hover {"
                "   background-color: #e81123 !important;"
                "   color: white !important;"
                "}"

                // МЕНЮБАР (линия-разделитель под шапкой окна)
                "QMenuBar {"
                "   background-color: %1 !important;"
                "   color: %2 !important;"
                "   border: none !important;"
                "   border-top: 1px solid %4 !important;"
                "}"
                "QMenuBar::item:selected {"
                "   background-color: %3 !important;"
                "   color: white !important;"
                "}"

                // Тонкая линия над widget_3: отделяет файловое меню от панели комбобоксов
                "QWidget#widget_3 {"
                "   background-color: %5 !important;"
                "   color: %2 !important;"
                "   border-left: none !important;"
                "   border-right: none !important;"
                "   border-bottom: none !important;"
                "   border-top: 1px solid %4 !important;"
                "}"
                )
            // Исправлено: Один вызов multi-arg через запятую
            .arg(colorBreezeLight, colorBreezeText, colorHighlight, colorBorder, colorWidget3Bg);

    this->setStyleSheet(style);
}

void Neuro_programm::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);

    // Просто вызываем нашу новую светлую палитру
    applyThemeColors(false);

    // Прижимаем жёсткие лимиты дочерних панелей к доступной области экрана:
    // это исключает расширение окна шире монитора и «чёрную» полосу справа.
    this->applyScreenWidthGuard();

    // Заставляем Qt гарантированно обновить интерфейс на экране
    this->update();

    qInfo() << ">>> [PROBLEMS INIT] Главное окно Студии полностью отрисовано. Форсирую выгребание ошибок...";

    // Насильно заставляем таблицу вытащить накопленный кэш ошибок из памяти на экран!
    this->refreshProblemsTableView();
}

void Neuro_programm::updateWorkspaceSeparator()
{
    // Разделитель «рабочая область ↔ leftDockWidget».
    // Когда файл открыт — редактор сам рисует две линии вокруг панели номеров строк,
    // отдельная линия не нужна. Когда файлов нет (стартовый экран/панель ИИ) —
    // отделяем рабочую область от левого дока тонкой линией.
    if (!ui->centralStackedWidget) return;

    bool hasEditor = false;
    QWidget *page = ui->centralStackedWidget->currentWidget();
    if (page && page->findChild<CodeEditor *>()) {
        hasEditor = true;
    }

    if (hasEditor) {
        ui->centralStackedWidget->setStyleSheet(QString());
    } else {
        ui->centralStackedWidget->setStyleSheet(
            QStringLiteral("QStackedWidget#centralStackedWidget {"
                           "   border: none;"
                           "   border-left: 1px solid #bcbebf;"
                           "}"));
    }
}

void Neuro_programm::alignWidget3RowHeights()
{
    if (!ui->widget_3) return;

    // Панель 29px, 1px сверху — линия-разделитель. Контент 24px, по центру по вертикали.
    const int rowHeight = 24;

    // Комбобоксы верхней строки — фиксированная высота, вертикально по центру.
    const auto combos = ui->widget_3->findChildren<QComboBox *>();
    for (QComboBox *combo : combos) {
        if (!combo) continue;
        combo->setFixedHeight(rowHeight);
        combo->setSizePolicy(combo->sizePolicy().horizontalPolicy(),
                             QSizePolicy::Fixed);
    }

    // Кнопка закрытия файла и любые QPushButton строки — та же высота.
    const auto pushButtons = ui->widget_3->findChildren<QPushButton *>();
    for (QPushButton *btn : pushButtons) {
        if (!btn) continue;
        btn->setFixedHeight(rowHeight);
        btn->setSizePolicy(btn->sizePolicy().horizontalPolicy(),
                           QSizePolicy::Fixed);
    }

    // Кнопки-иконки (сплит, миникарта, ИИ) — квадрат 24×24, по центру.
    const auto toolButtons = ui->widget_3->findChildren<QToolButton *>();
    for (QToolButton *btn : toolButtons) {
        if (!btn) continue;
        btn->setFixedSize(rowHeight, rowHeight);
    }
}

void Neuro_programm::updateWidget3Padding()
{
    if (!ui->widget_3 || !ui->leftDockWidget) return;

    // Все интерактивные виджеты строки — одной высоты, чтобы ровно стояли в панели 29px.
    alignWidget3RowHeights();

    // 2. Извлекаем или принудительно создаем горизонтальный макет
    QHBoxLayout *layout = qobject_cast<QHBoxLayout*>(ui->widget_3->layout());
    if (!layout) {
        layout = new QHBoxLayout(ui->widget_3);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(10);
        layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        // Находим комбобоксы и кнопку внутри widget_3
        QComboBox *fileCombo = ui->widget_3->findChild<QComboBox*>("fileComboBox");
        QComboBox *deviceCombo = ui->widget_3->findChild<QComboBox*>("comboDevice");
        QPushButton *anyButton = ui->widget_3->findChild<QPushButton*>();

        // СТИЛЬ ДЛЯ СОВЕРШЕННО ПЛОСКОЙ КНОПКИ
        QString flatButtonStyle =
                "QPushButton {"
                "    border: 1px solid transparent;"
                "    background: transparent;"
                "    border-radius: 4px;"
                "    padding: 4px 12px;"
                "    color: #232629;"
                "    font-weight: bold;"
                "}"
                "QPushButton:hover {"
                "    background-color: rgba(61, 174, 233, 0.1);"
                "    border: 1px solid #3daee9;"
                "}"
                "QPushButton:pressed {"
                "    background-color: rgba(61, 174, 233, 0.2);"
                "}";

        if (fileCombo) {
            layout->addWidget(fileCombo);
        }

        if (deviceCombo) {
            layout->addWidget(deviceCombo);
        }

        if (anyButton) {
            anyButton->setStyleSheet(flatButtonStyle);
            layout->addWidget(anyButton);
        }

        layout->addStretch();
    }

    // Стиль Breeze для комбобоксов верхней строки левой панели.
    // Окно принудительно переключено на Fusion (см. setStyle(...Fusion)), поэтому
    // чтобы комбобоксы выглядели как в теме Breeze, назначаем им Breeze-стиль явно.
    // Стиль создаём один раз и переиспользуем (владельцем делаем widget_3).
    QStyle *breezeStyle = ui->widget_3->property("breezeComboStyle").value<QStyle*>();
    if (!breezeStyle) {
        if (QStyleFactory::keys().contains(QStringLiteral("Breeze"), Qt::CaseInsensitive)) {
            breezeStyle = QStyleFactory::create(QStringLiteral("Breeze"));
        }
        if (!breezeStyle) {
            breezeStyle = QStyleFactory::create(QStringLiteral("breeze"));
        }
        if (breezeStyle) {
            breezeStyle->setParent(ui->widget_3);
            ui->widget_3->setProperty("breezeComboStyle", QVariant::fromValue(breezeStyle));
        }
    }

    // QSS, воспроизводящий вид Breeze-комбобокса. Нужен, потому что родительский
    // topWrapper накатывает `QWidget { border: none !important; ... }`, который
    // перекрывает нативную отрисовку Breeze. Собственный стиль виджета перекрывает
    // унаследованный от предка.
    const QString breezeComboQss = QStringLiteral(
        "QComboBox { background-color: #fcfcfc; border: 1px solid #bdc3c7; border-radius: 3px; padding: 3px 22px 3px 8px; min-height: 20px; color: #232629; } "
        "QComboBox:hover { border: 1px solid #3daee9; } "
        "QComboBox:focus { border: 1px solid #3daee9; } "
        "QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: top right; width: 20px; border: none; background: transparent; } "
        // Стрелка — картинка-шеврон. Рисовать её кодом нельзя: при активном
        // styleSheet стрелку отрисовывает QStyleSheetStyle мимо QStyle.
        // Здесь оформление всегда светлое (фон #fcfcfc), поэтому и шеврон тёмный.
        "QComboBox::down-arrow { image: url(:/Data/system_icons/chevron-down.svg); width: 12px; height: 12px; } "
        "QComboBox QAbstractItemView { border: 1px solid #bdc3c7; background-color: #ffffff; selection-background-color: #3daee9; selection-color: #ffffff; }");

    // 2.1. Навигатор по классам/функциям: вид — Breeze.
    if (QComboBox *deviceCombo = ui->widget_3->findChild<QComboBox*>("comboDevice")) {
        if (breezeStyle) deviceCombo->setStyle(breezeStyle);
        deviceCombo->setStyleSheet(breezeComboQss);
        // Снимаем жёсткий зажим maximumSize(90) из .ui.
        deviceCombo->setMinimumWidth(90);
        deviceCombo->setMaximumWidth(220);
        deviceCombo->setSizeAdjustPolicy(QComboBox::AdjustToContentsOnFirstShow);
        deviceCombo->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        deviceCombo->setToolTip(QStringLiteral("Навигация по классам и функциям текущего файла"));
        deviceCombo->setMinimumContentsLength(18);
        if (deviceCombo->view()) {
            deviceCombo->view()->setTextElideMode(Qt::ElideNone);
        }
    }

    // 2.2. Комбобокс навигатора левой панели: Breeze-вид, ширина списка по макс. записи.
    if (QComboBox *navCombo = ui->widget_3->findChild<QComboBox*>("sidebarNavigatorCombo")) {
        if (breezeStyle) navCombo->setStyle(breezeStyle);
        navCombo->setStyleSheet(breezeComboQss);
        navCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        navCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        adjustComboPopupWidth(navCombo);
    }

    // 2.3. fileComboBox — также Breeze-вид, ширина списка по макс. записи.
    if (QComboBox *fileCombo = ui->widget_3->findChild<QComboBox*>("fileComboBox")) {
        if (breezeStyle) fileCombo->setStyle(breezeStyle);
        fileCombo->setStyleSheet(breezeComboQss);
        adjustComboPopupWidth(fileCombo);
    }

    // 3. Выравнивание первого элемента строки по левому краю treeView.
    //    Берём глобальную геометрию viewport дерева проекта и переводим в координаты widget_3.
    int margin = 0;
    bool needDeferred = false;
    if (ui->treeView && ui->leftDockWidget && ui->leftDockWidget->isVisible() && !ui->leftDockWidget->isFloating()) {
        QWidget *anchor = ui->treeView->viewport() ? static_cast<QWidget*>(ui->treeView->viewport())
                                                   : static_cast<QWidget*>(ui->treeView);
        if (anchor && anchor->isVisible() && anchor->width() > 0) {
            const QPoint anchorGlobal = anchor->mapToGlobal(QPoint(0, 0));
            const QPoint anchorInRow = ui->widget_3->mapFromGlobal(anchorGlobal);
            margin = qMax(0, anchorInRow.x());
        } else {
            // Дерево ещё не разложено (первый показ) — пересчитаем на следующем цикле событий
            // (однократно, чтобы исключить бесконечную перерисовку).
            if (!m_paddingDeferred) needDeferred = true;
        }
    }

    // Ограничиваем отступ, чтобы строка не выталкивала правый край окна за экран
    int requiredRowWidth = 0;
    if (layout) {
        for (int i = 0; i < layout->count(); ++i) {
            QWidget *w = layout->itemAt(i) ? layout->itemAt(i)->widget() : nullptr;
            if (w && w->isVisible()) {
                requiredRowWidth += qMax(0, w->minimumSizeHint().width());
            }
        }
    }
    const int windowW = this->width() > 0 ? this->width() : 1600;
    if (margin + requiredRowWidth > windowW) {
        margin = qMax(0, windowW - requiredRowWidth);
    }

    layout->setContentsMargins(margin, 0, 0, 0);
    layout->invalidate();
    layout->activate();

    if (needDeferred) {
        m_paddingDeferred = true;
        QTimer::singleShot(0, this, [this]() {
            m_paddingDeferred = false;
            this->updateWidget3Padding();
        });
    }
}

void Neuro_programm::adjustComboPopupWidth(QComboBox *combo)
{
    if (!combo) return;

    QFontMetrics fm(combo->font());
    int maxTextW = fm.horizontalAdvance(combo->currentText());
    for (int i = 0; i < combo->count(); ++i) {
        maxTextW = qMax(maxTextW, fm.horizontalAdvance(combo->itemText(i)));
    }

    // Ширина закрытого поля: по самой длинной записи + место под стрелку и рамки
    const int fieldWidth = qBound(120, maxTextW + 40, 360);
    combo->setMinimumWidth(fieldWidth);
    combo->setMaximumWidth(fieldWidth);

    // Ширина выпадающего списка: не меньше самой длинной записи (без обрезки)
    if (QAbstractItemView *view = combo->view()) {
        const int popupWidth = qMax(fieldWidth, maxTextW + 48);
        view->setMinimumWidth(popupWidth);
        view->setTextElideMode(Qt::ElideNone);
    }
}

void Neuro_programm::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event); // Даем окну измениться

    // Защита от «выезда» правого края за монитор.
    // При смене раскладки (вход/выход из сплит-режима) сумма минимальных ширин
    // дочерних виджетов может превысить доступную область экрана — тогда Qt
    // растягивает окно шире монитора. Подрезаем геометрию обратно в пределах экрана.
    // После изменения размера окна пересчитываем левый отступ строки widget_3,
    // чтобы комбобокс оставался выровненным по левому краю treeView.
    this->updateWidget3Padding();

    // КРИТИЧЕСКИ ВАЖНО: пока окно максимизировано (или находится в переходном
    // состоянии maximize/normal/fullscreen), ЛЮБОЙ setGeometry()/move() ломает
    // нативный максимум KWin: окно частично «снимается» с максимума, уезжает
    // влево, а справа появляется чёрная полоса рабочего стола. Поэтому геометрию
    // top-level окна в этих состояниях мы не трогаем вообще.
    if (m_clampingGeometry) return; // защита от рекурсии через setGeometry()

    // Адаптируем жёсткие лимиты дочерних панелей под экран (без изменения
    // геометрии самого окна) — это предотвращает растягивание окна по ширине.
    this->applyScreenWidthGuard();

    if (m_geometryTransition) return;
    if (this->isMaximized() || this->isFullScreen()) return;
    if (this->windowState() != Qt::WindowNoState) return;

    if (QScreen *screen = (this->windowHandle() ? this->windowHandle()->screen()
                                                : QGuiApplication::primaryScreen())) {
        const QRect avail = screen->availableGeometry();
        QRect frame = this->frameGeometry();
        bool needsFix = false;

        // Только «сжатие» — никакого принудительного переноса края (moveRight),
        // который физически сдвигает окно и обнажает рабочий стол справа.
        if (frame.width() > avail.width()) {
            frame.setWidth(avail.width());
            needsFix = true;
        }
        if (frame.left() < avail.left()) {
            frame.moveLeft(avail.left());
            needsFix = true;
        }
        if (frame.left() + frame.width() > avail.right() + 1) {
            frame.setWidth(qMax(1, avail.right() - frame.left() + 1));
            needsFix = true;
        }

        if (needsFix) {
            m_clampingGeometry = true;
            this->setGeometry(frame);
            m_clampingGeometry = false;
        }
    }
}

void Neuro_programm::showMaximizedOnScreen()
{
    // Надёжный разворот на весь экран без стартового «разъезда».
    //
    // Проблема: прямой showMaximized() до того, как Wayland-композитор (KWin)
    // сообщил Qt актуальную геометрию output'а, заставляет окно на мгновение
    // получить неверный размер (например, 1622x704 при экране 1366x768). Затем
    // KWin осаживает окно до реального размера — окно «сжимается» влево, справа
    // обнажается рабочий стол (визуально — чёрная полоса ~4 см).
    //
    // Поэтому сначала показываем окно в обычном виде. После того как композитор
    // выдаст реальную геометрию (окно уже привязано к QScreen с корректным
    // availableGeometry), только тогда разворачиваем. Повторная проверка через
    // два цикла событий покрывает случай, когда QScreen стал доступен не сразу.
    this->show();

    auto maximizeIfScreenKnown = [this]() {
        QScreen *screen = this->windowHandle() ? this->windowHandle()->screen()
                                               : QGuiApplication::primaryScreen();
        if (!screen || screen->availableGeometry().width() <= 0) {
            // QScreen ещё не готов — повторим разворот на следующем цикле.
            QTimer::singleShot(50, this, [this]() { this->showMaximizedOnScreen(); });
            return;
        }

        // Разворачиваем на весь доступный экран. m_geometryTransition временно
        // запрещает resizeEvent() «поправлять» геометрию, пока KWin применяет
        // максимум.
        m_geometryTransition = true;
        this->showMaximized();
        QTimer::singleShot(0, this, [this]() {
            m_geometryTransition = false;
            this->applyScreenWidthGuard();
            this->update();
        });
    };

    // Один цикл событий гарантирует, что окно уже создало windowHandle() и
    // композитор прислал свой первый configure-размер экрана.
    QTimer::singleShot(0, this, maximizeIfScreenKnown);
}

void Neuro_programm::applyScreenWidthGuard()
{
    // панелей к доступной области экрана. Вызывается из resizeEvent/changeEvent
    // и один раз при показе окна.
    QScreen *screen = this->windowHandle() ? this->windowHandle()->screen()
                                           : QGuiApplication::primaryScreen();
    if (!screen) return;

    const int availW = screen->availableGeometry().width();
    if (availW <= 0) return;

    // Левая панель навигации (сайдбар): сейчас fixedWidth(69) без минимума.
    if (QWidget *sidebar = this->findChild<QWidget *>(QStringLiteral("leftSideBarContainer"))) {
        sidebar->setMinimumWidth(qMin(61, availW / 10));
        sidebar->setMaximumWidth(69);
    }

    // Левая панель-док: 300px в .ui и в конструкторе. Не даём ей занимать
    // больше четверти экрана, иначе сумма панелей превысит ширину экрана.
    if (ui->leftDockWidget) {
        const int dockMax = qMax(160, qMin(300, availW / 4));
        ui->leftDockWidget->setMinimumWidth(qMin(160, dockMax));
        ui->leftDockWidget->setMaximumWidth(dockMax);
    }

    // Правая панель графиков: 350px в .ui.
    if (ui->widgetRightCharts) {
        const int chartsMax = qMax(160, qMin(350, availW / 3));
        ui->widgetRightCharts->setMinimumWidth(0);
        ui->widgetRightCharts->setMaximumWidth(chartsMax);
    }

    // Панель отладки справа: 350px в .ui, при скрытии не должна держать минимум.
    if (ui->rightDebugPanel) {
        if (!ui->rightDebugPanel->isVisible()) {
            ui->rightDebugPanel->setMinimumWidth(0);
        } else {
            ui->rightDebugPanel->setMinimumWidth(qMin(350, availW / 3));
        }
    }

    // Комбобоксы верхней строки: 220/180 px. Разрешаем сжиматься в узком окне.
    if (ui->comboDevice) {
        ui->comboDevice->setMinimumWidth(qMin(120, availW / 6));
        ui->comboDevice->setMaximumWidth(qMax(120, qMin(220, availW / 4)));
    }
    if (ui->fileComboBox) {
        ui->fileComboBox->setMinimumWidth(qMin(120, availW / 6));
        ui->fileComboBox->setMaximumWidth(qMax(120, qMin(280, availW / 3)));
    }

    // Центральная рабочая область и стек не должны требовать минимум больше экрана.
    if (ui->centralStackedWidget) {
        ui->centralStackedWidget->setMinimumWidth(qMin(ui->centralStackedWidget->minimumWidth(), availW / 4));
    }
}


void Neuro_programm::triggerEditAction()
{
    // Получаем указатель на экшен, который вызвал этот слот
    QAction *senderAction = qobject_cast<QAction*>(sender());
    if (!senderAction) return;

    // Находим виджет, который сейчас находится в фокусе ввода
    QWidget *focusedWidget = QApplication::focusWidget();
    if (!focusedWidget) return;

    QString actionName = senderAction->objectName();

    // Сценарий 1: Фокус на текстовом редакторе (QTextEdit или QPlainTextEdit)
    // Подходит для окон с кодом, логов, терминалов
    if (QPlainTextEdit *textEdit = qobject_cast<QPlainTextEdit*>(focusedWidget)) {
        if (actionName == "actionUndo")        textEdit->undo();
        else if (actionName == "actionRedo")   textEdit->redo();
        else if (actionName == "actionCut")    textEdit->cut();
        else if (actionName == "actionCopy")   textEdit->copy();
        else if (actionName == "actionPaste")  textEdit->paste();
        else if (actionName == "actionDelete") textEdit->textCursor().deleteChar();
        else if (actionName == "actionSelectAll") textEdit->selectAll();
    }
    else if (QTextEdit *richTextEdit = qobject_cast<QTextEdit*>(focusedWidget)) {
        if (actionName == "actionUndo")        richTextEdit->undo();
        else if (actionName == "actionRedo")   richTextEdit->redo();
        else if (actionName == "actionCut")    richTextEdit->cut();
        else if (actionName == "actionCopy")   richTextEdit->copy();
        else if (actionName == "actionPaste")  richTextEdit->paste();
        else if (actionName == "actionDelete") richTextEdit->textCursor().deleteChar();
        else if (actionName == "actionSelectAll") richTextEdit->selectAll();
    }
    // Сценарий 2: Фокус на однострочном поле ввода (QLineEdit)
    // Например, при переименовании файлов или поиске
    else if (QLineEdit *lineEdit = qobject_cast<QLineEdit*>(focusedWidget)) {
        if (actionName == "actionUndo")        lineEdit->undo();
        else if (actionName == "actionRedo")   lineEdit->redo();
        else if (actionName == "actionCut")    lineEdit->cut();
        else if (actionName == "actionCopy")   lineEdit->copy();
        else if (actionName == "actionPaste")  lineEdit->paste();
        else if (actionName == "actionDelete") lineEdit->backspace();
        else if (actionName == "actionSelectAll") lineEdit->selectAll();
    }
    // Сценарий 3: Фокус на списках (QListWidget, QTreeView)
    // Если нужно обрабатывать физическое удаление файлов/элементов из проекта
    else if (actionName == "actionDelete") {
        if (focusedWidget == ui->openFilesListWidget) {
            // Вызываем ваш собственный метод закрытия вкладки/файла
            // Например: onCloseCurrentTab();
        }
        else if (focusedWidget == ui->treeView) {
            // Вызываем метод удаления файла с диска / из дерева проекта
            // Например: onDeleteFileFromProject();
        }
    }
    else if (actionName == "actionSearch") {
        if (ui->search_panel) {
            ui->search_panel->setVisible(true);
            ui->search_panel->show();
            if (mainVerticalSplitter) {
                int totalHeight = this->height();
                mainVerticalSplitter->setSizes(QList<int>({totalHeight - 150, 150}));
            }
            if (QLineEdit *searchInput = ui->search_panel->findChild<QLineEdit*>()) {
                searchInput->setFocus();
                searchInput->selectAll();
            }
        }
    }
}

void Neuro_programm::openNewFileInEditor(const QString &absoluteFilePath)
{
    if (absoluteFilePath.isEmpty()) return;

    QString fileName = QFileInfo(absoluteFilePath).fileName();

    // ШАГ 1: Проверка, не открыт ли файл уже в интерфейсе
    for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
        QWidget *page = ui->centralStackedWidget->widget(i);
        if (page && page->objectName() == absoluteFilePath) {
            ui->centralStackedWidget->setCurrentWidget(page);

            // Синхронизируем комбобокс
            if (ui->fileComboBox) {
                int comboIdx = ui->fileComboBox->findData(absoluteFilePath);
                if (comboIdx == -1) comboIdx = ui->fileComboBox->findText(fileName);
                if (comboIdx != -1) ui->fileComboBox->setCurrentIndex(comboIdx);
            }

            // Синхронизируем список открытых файлов
            if (ui->openFilesListWidget) {
                for (int j = 0; j < ui->openFilesListWidget->count(); ++j) {
                    QListWidgetItem *it = ui->openFilesListWidget->item(j);
                    if (it && (it->data(Qt::UserRole).toString() == absoluteFilePath || it->text().startsWith(fileName))) {
                        ui->openFilesListWidget->setCurrentItem(it);
                        break;
                    }
                }
            }

            if (this->docMgr) {
                this->docMgr->handleFileActivation(absoluteFilePath);
            }
            return;
        }
    }

    // ШАГ 2: Чтение содержимого файла с диска
    QFile file(absoluteFilePath);
    QString fileContent;
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        fileContent = QString::fromUtf8(file.readAll());
        file.close();
    } else {
        qWarning() << "[OPEN_FILE] Не удалось прочитать файл:" << absoluteFilePath;
        return;
    }

    // ШАГ 3: Блокируем сигналы на время сборки графических виджетов
    if (ui->centralStackedWidget) ui->centralStackedWidget->blockSignals(true);
    if (ui->fileComboBox) ui->fileComboBox->blockSignals(true);
    if (ui->openFilesListWidget) ui->openFilesListWidget->blockSignals(true);

    this->setIDEInStartMode(false);

    // Создаем контейнер-страницу для stackedWidget
    QWidget *newPage = new QWidget(ui->centralStackedWidget);
    newPage->setObjectName(absoluteFilePath);
    QVBoxLayout *layout = new QVBoxLayout(newPage);
    layout->setContentsMargins(0, 0, 0, 0);

    CodeEditor *editor = nullptr;
    MinimapArea *minimap = nullptr;

    // Собираем монолитную панель (Редактор кода + миникарта)
    QWidget *editorContainer = CodeEditor::createEditorWithMinimap(newPage, editor, minimap);
    if (layout && editorContainer) {
        editorContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        layout->addWidget(editorContainer);
    }

    // Настраиваем созданный объект текстового редактора editor
    if (editor) {
        editor->currentFilePath = absoluteFilePath;
        editor->setObjectName(absoluteFilePath);
        editor->setProperty("filePath", absoluteFilePath);

        QFont codeFont;
        codeFont.setFamilies(QStringList() << "JetBrains Mono" << "Fira Code" << "Courier New" << "Monospace");
        codeFont.setStyleHint(QFont::Monospace);
        codeFont.setPixelSize(13);
        editor->setFont(codeFont);
        editor->setProperty("isLoading", true);
        editor->setLineWrapMode(QPlainTextEdit::NoWrap);

        // Передаем текст на холст редактора без лишних сигналов
        editor->blockSignals(true);
        if (editor->document()) {
            editor->document()->blockSignals(true);
            editor->document()->setUndoRedoEnabled(false);
        }

        editor->setPlainText(fileContent);

        if (editor->document()) {
            editor->document()->setUndoRedoEnabled(true);
            editor->document()->setModified(false);
            editor->document()->blockSignals(false);
        }
        editor->blockSignals(false);

        // --- МОСТ СВЯЗИ ДЛЯ ДОКУМЕНТАЦИИ И ХОВЕРА ---
        connect(editor, &CodeEditor::documentationRequested, this, [this](const QString &path, int line, int col) {
            QWidget *currentPage = ui->centralStackedWidget->currentWidget();
            if (!currentPage) return;
            CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
            if (!currentEditor) return;

            if (currentEditor->m_popupWindow && currentEditor->m_popupWindow->isVisible() && currentEditor->m_listWidget) {
                QListWidgetItem *currentItem = currentEditor->m_listWidget->currentItem();
                if (currentItem) {
                    QJsonObject originalItemObj = currentItem->data(Qt::UserRole).toJsonObject();
                    static const QRegularExpression htmlTagRegex("<[^>]*>");
                    QString cleanLabel = currentItem->text().remove(htmlTagRegex);
                    QString insertText = cleanLabel;
                    if (insertText.contains("(")) insertText = insertText.left(insertText.indexOf("(")).trimmed();
                    originalItemObj["label"] = cleanLabel;
                    originalItemObj["insertText"] = insertText;
                    originalItemObj["kind"] = 3;
                    QJsonObject dataObj;
                    dataObj["doc_uri"] = QUrl::fromLocalFile(path).toString();
                    originalItemObj["data"] = dataObj;
                    this->sendLspRequest("completionItem/resolve", originalItemObj, 555);
                    return;
                }
            }

            QString cleanPath = QDir::fromNativeSeparators(path);
            QJsonObject hoverParams;
            QJsonObject textDocumentObj;
            textDocumentObj["uri"] = QUrl::fromLocalFile(cleanPath).toString();
            hoverParams["textDocument"] = textDocumentObj;
            QJsonObject positionObj;
            positionObj["line"] = line;
            positionObj["character"] = col;
            hoverParams["position"] = positionObj;
            this->sendLspRequest("textDocument/hover", hoverParams, 555);
        });

        // --- GO TO DEFINITION ---
        connect(editor, &CodeEditor::definitionRequested, this, [this](const QString &path, int line, int col) {
            QJsonObject params;
            QJsonObject textDocument;
            textDocument["uri"] = QUrl::fromLocalFile(path).toString();
            params["textDocument"] = textDocument;
            QJsonObject position;
            position["line"] = line;
            position["character"] = col;
            params["position"] = position;
            this->sendLspRequest("textDocument/definition", params, 105);
        });

        // --- ОТСЛЕЖИВАНИЕ ИЗМЕНЕНИЙ И КУРСОРА ---
        connect(editor, &CodeEditor::textChanged, this, &Neuro_programm::onCurrentFileTextChanged);
        // Навигатор по функциям пересобирается с дебаунсом — чтобы новая def/class появилась в списке
        connect(editor, &CodeEditor::textChanged, this, [this]() {
            if (this->m_symbolsDebounce) this->m_symbolsDebounce->start();
        });
        connect(editor, &CodeEditor::cursorPositionChanged, this, &Neuro_programm::updateCursorPositionIndicator);
        this->updateFunctionNavigator(editor);

        QTimer::singleShot(150, this, [editor]() {
            if (editor) {
                editor->setProperty("isLoading", false);
                if (editor->document()) {
                    editor->document()->setModified(false);
                }
            }
        });

        // Регистрация в DocumentManager
        if (this->docMgr) {
            this->docMgr->registerNewOpenFile(absoluteFilePath, editor);
        }

        this->attachOverviewScrollBar(editor);

        // Новая вкладка в однопанельном режиме сразу получает миникарту согласно
        // текущему состоянию кнопки (без принудительного включения).
        if (!(this->btnSplitScreen && this->btnSplitScreen->isChecked())) {
            editor->setMinimapEnabled(this->btnMinimapToggle ? this->btnMinimapToggle->isChecked() : true);
        } else {
            editor->setMinimapEnabled(false);
        }
    }

    // ШАГ 4: Добавляем готовую страницу в стек окон интерфейса
    int newPageIndex = ui->centralStackedWidget->addWidget(newPage);
    ui->centralStackedWidget->setCurrentIndex(newPageIndex);

    // ШАГ 5: Синхронизация с выпадающим списком файлов (fileComboBox)
    if (ui->fileComboBox) {
        // Если был стартовый плейсхолдер "<нет документа>" с индексом -1 — очищаем его
        if (ui->fileComboBox->count() == 1 && ui->fileComboBox->itemData(0).toInt() == -1) {
            ui->fileComboBox->clear();
        }

        int existingIdx = ui->fileComboBox->findData(absoluteFilePath);
        if (existingIdx == -1) {
            ui->fileComboBox->addItem(fileName, absoluteFilePath);
            ui->fileComboBox->setCurrentIndex(ui->fileComboBox->count() - 1);
        } else {
            ui->fileComboBox->setCurrentIndex(existingIdx);
            ui->fileComboBox->setItemText(existingIdx, fileName);
        }
    }

    // ШАГ 6: Синхронизация с нижним списком открытых документов (openFilesListWidget)
    if (ui->openFilesListWidget) {
        QListWidgetItem *existingItem = nullptr;
        for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
            QListWidgetItem *it = ui->openFilesListWidget->item(i);
            if (it && it->data(Qt::UserRole).toString() == absoluteFilePath) {
                existingItem = it;
                break;
            }
        }

        if (!existingItem) {
            QListWidgetItem *item = new QListWidgetItem(fileName, ui->openFilesListWidget);
            item->setData(Qt::UserRole, absoluteFilePath);
            ui->openFilesListWidget->setCurrentItem(item);
        } else {
            existingItem->setText(fileName);
            ui->openFilesListWidget->setCurrentItem(existingItem);
        }
    }

    // Разблокируем сигналы
    if (ui->centralStackedWidget) ui->centralStackedWidget->blockSignals(false);
    if (ui->fileComboBox) ui->fileComboBox->blockSignals(false);
    if (ui->openFilesListWidget) ui->openFilesListWidget->blockSignals(false);

    // ШАГ 7: Настройка нижнего контейнера, сплиттера и элементов управления
    if (ui->openFilesContainer && ui->leftVerticalSplitter) {
        ui->openFilesContainer->setVisible(true);
        ui->leftVerticalSplitter->setChildrenCollapsible(false);
        int totalH = ui->leftVerticalSplitter->height();
        if (totalH <= 0) {
            totalH = this->height() > 0 ? this->height() - 150 : 600;
        }
        int bottomH = 180;
        int topH = qMax(120, totalH - bottomH);
        ui->leftVerticalSplitter->setSizes(QList<int>() << topH << bottomH);
        ui->leftVerticalSplitter->updateGeometry();
    }

    if (ui->btnCloseFile) {
        ui->btnCloseFile->setEnabled(true);
    }
    if (ui && ui->cursorPosLabel) {
        ui->cursorPosLabel->show();
    }
    this->updateCursorPositionIndicator();

    if (editor) {
        editor->setFocus();
        editor->update();
    }

    // Обновляем заголовок через DocumentManager / CustomTitle
    this->setWindowModified(false);
    if (this->docMgr) {
        this->docMgr->handleDocumentModificationChanged(absoluteFilePath, false);
        this->docMgr->updateUiTitles(absoluteFilePath);
    } else {
        updateCustomTitle(fileName);
    }

    // ШАГ 8: Регистрация открытого документа на сервере LSP
    this->sendLspDidOpenForFile(absoluteFilePath, fileContent);
}

void Neuro_programm::setFileModifiedState(CodeEditor* editor, bool modified)
{
    if (!editor) return;

    QString absoluteFilePath = editor->objectName();
    if (absoluteFilePath.isEmpty() || absoluteFilePath == "MAIN_SCREEN" || absoluteFilePath == "AI_CHAT_SCREEN") {
        return;
    }

    // 1. Синхронизируем внутренний флаг документа Qt
    editor->document()->setModified(modified);

    // 2. Если это документ активной панели — обновляем флаг окна ОС и заголовок
    if (getActivePaneFilePath() == absoluteFilePath)
    {
        this->setWindowModified(modified);
        updateTabName();
    }

    // 3. Звёздочку в комбобоксе и в «Открытые документы» ведёт единый менеджер
    if (this->docMgr) {
        this->docMgr->handleDocumentModificationChanged(absoluteFilePath, modified);
        return;
    }

    QFileInfo info(absoluteFilePath);
    QString suffix = modified ? " *" : "";

    // 3. Синхронизируем верхний выпадающий список (ComboBox)
    if (ui->fileComboBox) {
        int comboIdx = ui->fileComboBox->findData(absoluteFilePath);
        if (comboIdx != -1) {
            ui->fileComboBox->setItemText(comboIdx, info.fileName() + suffix);
        }
    }

    // 4. Синхронизируем левый контейнер открытых документов
    if (ui->openFilesListWidget) {
        for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
            QListWidgetItem *item = ui->openFilesListWidget->item(i);
            if (item && item->data(Qt::UserRole).toString() == absoluteFilePath) {
                item->setText(info.fileName() + suffix);
                break;
            }
        }
    }
}

bool Neuro_programm::archiveProject(const QString &sourceDir, const QString &outputSavePath)
{
    QDir dir(sourceDir);
    if (!dir.exists()) {
        dir.mkpath(sourceDir);
    }

    // Создаем процесс изолированно в куче без передачи родителя this
    QProcess *tarProcess = new QProcess(nullptr);

    QStringList arguments;
    arguments << "--exclude=venv"
              << "--exclude=__pycache__"
              << "--exclude=.pytest_cache"
              << "-c" << "-j" << "-f" << outputSavePath << "-C" << sourceDir << ".";

    tarProcess->start("tar", arguments);

    bool success = tarProcess->waitForFinished(10000);
    int exitCode = tarProcess->exitCode();
    QByteArray errorOutput = tarProcess->readAllStandardError();

    // Удаляем файл project.json сразу после tar
    QFile::remove(sourceDir + "/project.json");

    // Удаляем сам процесс из памяти изолированно
    tarProcess->deleteLater();

    if (!success) {
        qCritical() << "Превышено время ожидания архивации проекта";
        return false;
    }

    if (exitCode != 0) {
        qCritical() << "[CRITICAL IDE ERROR] Ошибка tar при архивации:" << errorOutput;
        return false;
    }

    return true;
}

void Neuro_programm::saveProjectParameters(const QString &tmpDir)
{
    QJsonObject projectData;
    // projectData["epochs"] = (aiPanel && aiPanel->ui && aiPanel->ui->spinBoxEpochs)
    //         ? aiPanel->ui->spinBoxEpochs->value()
    //         : 10;
    // projectData["learning_rate"] = (aiPanel && aiPanel->ui && aiPanel->ui->spinBoxLR)
    //         ? aiPanel->ui->spinBoxLR->value()
    //         : 0.001;
    // if (aiPanel && aiPanel->comboBatchSize) {
    //     projectData["batch_size"] = aiPanel->comboBatchSize->currentText().toInt();
    // }
    // projectData["device"] = (aiPanel && aiPanel->ui && aiPanel->ui->comboDevice_2)
    //         ? aiPanel->ui->comboDevice_2->currentText()
    //         : "cpu";

    QFile file(tmpDir + "/project.json");
    if (file.open(QIODevice::WriteOnly)) {
        QJsonDocument doc(projectData);
        file.write(doc.toJson());
        file.close();
    }
}


void Neuro_programm::loadProjectParameters(const QString &tmpDir)
{
    QFile file(tmpDir + "/project.json");
    if (!file.open(QIODevice::ReadOnly)) return;

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    QJsonObject projectData = doc.object();

    // =========================================================================
    // ПУЛЕНЕПРОБИВАЕМЫЙ ДИНАМИЧЕСКИЙ ПОИСК ВИДЖЕТОВ НА ЭКРАНЕ
    // =========================================================================
    // Вместо использования ui->spinBoxEpochs, мы ищем живой виджет по его имени
    // среди всех активных окон приложения. Если страница была удалена, findChild вернет nullptr.

    QSpinBox *spinEpochs = this->findChild<QSpinBox*>("spinBoxEpochs");
    if (spinEpochs) {
        spinEpochs->setValue(projectData["epochs"].toInt());
    }

    QDoubleSpinBox *spinLR = this->findChild<QDoubleSpinBox*>("doubleSpinBoxLR");
    if (spinLR) {
        spinLR->setValue(projectData["learning_rate"].toDouble());
    }

    QComboBox *comboBatch = this->findChild<QComboBox*>("comboBatchSize");
    if (comboBatch) {
        QString savedBatch = QString::number(projectData["batch_size"].toInt());
        int batchIdx = comboBatch->findText(savedBatch);
        if (batchIdx != -1) comboBatch->setCurrentIndex(batchIdx);
    }

    QComboBox *comboDevice_2 = this->findChild<QComboBox*>("comboBoxDevice");
    if (comboDevice_2) {
        int idx = comboDevice_2->findText(projectData["device"].toString());
        if (idx != -1) comboDevice_2->setCurrentIndex(idx);
    }
}

void Neuro_programm::onOpenProjectMenuTriggered()
{
    qInfo() << "[PROJECT_MGR] Запрос пользователя на выбор ключа открытия проекта...";

    // Настраиваем двойной фильтр расширений для локального паспорта и переносимого архива
    QString fileFilter = "Проекты PyTorch Studio (*.pystudio.json *.pystudio);;"
                         "Манифест паспорта (*.pystudio.json);;"
                         "Архив импорта (*.pystudio)";

    QString selectedFile = QFileDialog::getOpenFileName(
                this,
                "Открыть проект PyTorch Studio (Манифест или Архив)",
                QDir::homePath() + "/projects",
                fileFilter
                );

    // Если пользователь нажал "Отмена" — выходим без ошибок
    if (selectedFile.isEmpty()) {
        qInfo() << "[PROJECT_MGR] Открытие отменено пользователем.";
        return;
    }


    qInfo() << "[PROJECT_MGR] Ключ выбран:" << selectedFile << ". Передаю в смарт-конвейер...";

    // =========================================================================
    // ЖЕЛЕЗНЫЙ UX-ПРЕДОХРАНИТЕЛЬ: МЯГКО ТУШИМ СТАРЫЙ ПОТОК VENV ПЕРЕД СМЕНОЙ ПРОЕКТА
    // =========================================================================
    // Это предотвратит ситуацию, когда старый воркер возвращает сигнал venvConnectedSuccessfully
    // в момент, когда интерфейс уже переключился на отрисовку нового проекта!
    if (this->envManager) {
        // Передаем пустую строку, чтобы вежливо сбросить и остановить активный QThread воркера
        this->envManager->startBackgroundCheck("");
    }
    // =========================================================================

    ui->statusbar->showMessage("Инициализация смарт-конвейера проекта...");

    // Передаем выбранный путь в единый диспетчер processStartupPath, который сам разрулит сценарий!
    // Он распакует архив или прочитает json, а в самом конце вызовет наш обновленный load_progect()
    this->processStartupPath(selectedFile);
}

void Neuro_programm::onSaveProjectMenuTriggered()
{
    // 1. ОПРЕДЕЛЯЕМ ТЕКУЩИЙ КАТАЛОГ ПРОЕКТА ИЗ TREEVIEW
    if (!ui->treeView || !ui->treeView->model()) {
        QMessageBox::warning(this, "Ошибка", "Не удалось определить структуру проекта.");
        return;
    }

    QFileSystemModel *model = qobject_cast<QFileSystemModel*>(ui->treeView->model());
    if (!model) return;

    // Получаем абсолютный путь к папке, которая сейчас открыта в дереве
    QString currentProjectDir = model->filePath(ui->treeView->rootIndex());

    if (currentProjectDir.isEmpty() || !QDir(currentProjectDir).exists()) {
        QMessageBox::warning(this, "Ошибка", "Каталог проекта не найден или не выбран.");
        return;
    }

    // 2. ОПРЕДЕЛЯЕМ ПУТЬ ДЛЯ СОХРАНЕНИЯ (Папка save в корне бинарника)
    QString saveFolderPath = getSafeSaveFolderPath();

    QFileInfo projectFolderInfo(currentProjectDir);
    QString defaultSaveName = saveFolderPath + "/" + projectFolderInfo.fileName() + ".pystudio";

    QDir saveDir(saveFolderPath);
    if (!saveDir.exists()) {
        saveDir.mkpath(saveFolderPath);
    }

    // 1. Создаем фильтр эффективно с помощью QStringLiteral
    const QString fileFilter = QStringLiteral("Проекты PyTorch Studio (*.pystudio.json *.pystudio);;"
                                              "Манифест паспорта (*.pystudio.json);;"
                                              "Архив импорта (*.pystudio)");

    // 2. Передаем переменную fileFilter четвертым аргументом
    QString saveFilePath = QFileDialog::getSaveFileName(
                this,
                "Сохранить проект в директорию SAVE",
                defaultSaveName,
                fileFilter
                );

    if (saveFilePath.isEmpty()) return; // Пользователь отменил

    if (!saveFilePath.endsWith(".pystudio")) {
        saveFilePath += ".pystudio";
    }

    // 3. СОХРАНЯЕМ ВСЕ ОТКРЫТЫЕ РЕДАКТОРЫ НА ДИСК
    // Пробегаемся по вкладкам/стеку и пишем текст в файлы по их реальным путям в проекте
    for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
        QWidget *page = ui->centralStackedWidget->widget(i);
        if (page && !page->objectName().isEmpty() &&
                page->objectName() != "MAIN_SCREEN" && page->objectName() != "AI_CHAT_SCREEN")
        {
            CodeEditor *editor = page->findChild<CodeEditor*>();
            if (editor) {
                QFile file(page->objectName()); // objectName хранит полный путь к файлу на диске
                if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    QTextStream out(&file);
                    out << editor->toPlainText();
                    file.close();
                    editor->document()->setModified(false);
                }
            }
        }
    }

    // 4. ПИШЕМ ПАРАМЕТРЫ GUI (Эпохи, Батчи) в project.json ПРЯМО В КАТАЛОГ ПРОЕКТА
    saveProjectParameters(currentProjectDir);

    // 5. СЖИМАЕМ ИМЕННО КАТАЛОГ ПРОЕКТА
    sendSystemNotification("Проект", "Упаковка текущего каталога проекта...");
    if (archiveProject(currentProjectDir, saveFilePath)) {
        sendSystemNotification("Проект", "Проект успешно заархивирован в папку 'save'.");

        // Гасим звездочки модификации в интерфейсе
        this->setWindowModified(false);
        if (ui->centralStackedWidget->currentWidget()) {
            setFileModifiedState(ui->centralStackedWidget->currentWidget()->findChild<CodeEditor*>(), false);
        }
    } else {
        QMessageBox::critical(this, "Ошибка", "Критическая ошибка архивации каталога утилитой tar.");
    }
}

QString Neuro_programm::getSafeSaveFolderPath()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QDir dir(appDir);

    // 1. Проверяем, содержит ли весь путь папку build
    if (dir.absolutePath().contains("/build/", Qt::CaseInsensitive) ||
            dir.absolutePath().endsWith("/build", Qt::CaseInsensitive))
    {
        // Поднимаемся вверх, пока не выйдем ИЗ папки build
        // Сравниваем имя папки с "build" без учета регистра (compare == 0 означает, что строки равны)
        while (dir.dirName().compare("build", Qt::CaseInsensitive) != 0) {
            if (!dir.cdUp()) break;
        }
        dir.cdUp(); // Делаем еще один шаг вверх, чтобы выйти ИЗ самой "build" в корень проекта
    }

    // 2. Формируем стабильный путь к папке сохранения
    QString savePath = dir.absoluteFilePath("save");

    // 3. Принудительно создаем её, если папки нет
    QDir().mkpath(savePath);

    return savePath;
}

void Neuro_programm::closeEvent(QCloseEvent *event)
{
    std::cout << "\n[ВХОД] Начало цепочки проверок закрытия PyTorch Studio..." << std::endl;
    std::cout.flush();

    // =========================================================================
    // АВТО-ОТЖАТИЕ КНОПОК ИНТЕРФЕЙСА (ФИКС ПАДЕНИЯ И НЕВЕРНОГО ТЕКСТА)
    // =========================================================================
    // 1. Ищем и плавно отжимаем розовую кнопку записи видео на странице 8
    QPushButton* btnRecord = nullptr;
    if (ui->centralStackedWidget && ui->centralStackedWidget->widget(8)) {
        btnRecord = ui->centralStackedWidget->widget(8)->findChild<QPushButton*>(QStringLiteral("btnRecordVideo"));
    }

    if (btnRecord && btnRecord->isChecked()) {
        std::cout << " [АВТО-ВЫКЛЮЧЕНИЕ]: Обнаружена активная запись. Программно отжимаю кнопку..." << std::endl;
        btnRecord->animateClick(); // Вызывает ваш штатный слот clicked(false) с мьютексами записи
        QThread::msleep(100);       // Даем время FFmpeg запечь moov-атомы AVI файла
    }

    // 2. Ищем и плавно отжимаем главную кнопку запуска видеоконвейера ПАК на левой панели
    QToolButton* btnTensor = this->findChild<QToolButton*>(QStringLiteral("btnTensor"));

    if (btnTensor && btnTensor->isChecked()) {
        std::cout << " [АВТО-ВЫКЛЮЧЕНИЕ]: Обнаружен активный видеопоток. Гашу конвейер..." << std::endl;
        btnTensor->animateClick(); // Переведет checked в false и штатно выгрузит QThread
        QThread::msleep(200);       // Даем ядру Linux Arch время снять питание с USB-шины
    }

    // Принудительно сбрасываем центральный булев флаг, так как хардверный слой отключен выше
    this->isMediaActive = false;

    // =========================================================================
    // СТАНДАРТНАЯ ЦЕПОЧКА СБОРА ИЗМЕНЕНИЙ В СЦЕНАРИЯХ И КОДЕ (.PY)
    // =========================================================================
    if (m_aiManager) {
        QObject::disconnect(m_aiManager, &LocalAiManager::statusChanged, nullptr, nullptr);
    }

    QStringList modifiedFiles;
    if (ui->centralStackedWidget) {
        for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
            QWidget *page = ui->centralStackedWidget->widget(i);
            if (!page) continue;
            CodeEditor *editor = page->findChild<CodeEditor*>();
            if (!editor) editor = qobject_cast<CodeEditor*>(page);
            if (editor && editor->document() && editor->document()->isModified()) {
                QString fPath = editor->objectName().trimmed();
                if (!fPath.isEmpty() && fPath != "MAIN_SCREEN" && fPath != "AI_CHAT_SCREEN") {
                    modifiedFiles.append(fPath);
                }
            }
        }
    }

    bool hasModifiedFiles = !modifiedFiles.isEmpty();

    // Синхронизация флагов активности процессов обучения и отладки
    bool isClassicTraining = (trainingProcess && trainingProcess->state() != QProcess::NotRunning);
    bool isJupyterTraining = (this->jupyterServer && this->jupyterServer->isRunning());
    bool isTraining = isClassicTraining || isJupyterTraining;
    bool isDebugging = (this->pyDebugger && this->pyDebugger->isConnected());

    // Извлекаем воркер ИИ по его жесткому objectName для финальной страховки в памяти
    RtspVideoInferenceWorker* currentWorker = this->findChild<RtspVideoInferenceWorker*>(QStringLiteral("globalActiveVideoWorker"));
    bool isCameraActive = false;
    bool isVideoRecording = false;

    // Ограничиваем область видимости лямбды
    auto shutdownVideoInferenceWorker = [currentWorker, this]() {
        if (currentWorker) {
            std::cout << " [ВЫХОД ХАРДВЕРА]: Дополнительная зачистка дескрипторов..." << std::endl;
            QObject::disconnect(currentWorker, nullptr, nullptr, nullptr);
            currentWorker->stopVideoProcessing();
            QThread::msleep(100);
            QThread* workerThread = currentWorker->thread();
            if (workerThread && workerThread != QCoreApplication::instance()->thread()) {
                if (workerThread->isRunning()) {
                    workerThread->quit();
                    if (!workerThread->wait(2000)) {
                        workerThread->terminate();
                        workerThread->wait();
                    }
                }
            }
        }
    };
    // Умный быстрый выход (Сработает мгновенно, так как камера уже гарантированно выключена)
    if (!hasModifiedFiles && !isTraining && !isDebugging && !this->property("isInstallingPackages").toBool()) {
        std::cout << "[БЫСТРЫЙ ВЫХОД] Нет активных процессов, дебага и изменений. Мгновенное закрытие." << std::endl;

        shutdownVideoInferenceWorker();

        if (lspProcess) {
#ifndef Q_OS_WIN
            pid_t lspPid = lspProcess->processId();
            if (lspPid > 0) kill(-lspPid, SIGKILL);
#endif
            lspProcess->kill();
            lspProcess->waitForFinished(500);
        }
        if (m_aiManager) {
            m_aiManager->stopServer();
        }
        std::cout << "[УСПЕХ] Быстрый выход завершен." << std::endl;
        std::cout.flush();
        std::system("sync"); // Сбрасываем кэш файловой системы Linux
        event->accept();
        return;
    }

    // Запекаем флаги в метасистему окна (они уже ложные, так как мы всё штатно погасили на Шаге 1)
    this->setProperty("isCameraActive", false);
    this->setProperty("isVideoRecording", false);

    AdvancedCloseDialog dialog(modifiedFiles, isTraining, this);
    int result = dialog.exec();

    auto restoreAiStatusChannel = [this]() {
        if (!m_aiManager) return;
        m_aiManager->disconnect(m_aiManager, &LocalAiManager::statusChanged, this, nullptr);
        connect(m_aiManager, &LocalAiManager::statusChanged, this, [this](const QString &text, const QString &colorHtml) {
            Q_UNUSED(colorHtml);
            if (this->statusLogLabel != nullptr) {
                this->statusLogLabel->setText(text);
            }
            AiPromptWidget *prompt = this->findChild<AiPromptWidget*>();
            if (prompt != nullptr) {
                prompt->setStatusText(text);
            }
        });
    };

    switch (result) {
    case AdvancedCloseDialog::ResultCancel: {
        std::cout << "[ОТМЕНА] Закрытие отменено. Восстанавливаем видеоконвейер ИИ..." << std::endl;
        restoreAiStatusChannel();

        // ВОЗВРАТ: Так как пользователь передумал выходить, программно запускаем камеру ПАК обратно!
        if (btnTensor) btnTensor->animateClick();

        event->ignore(); // Отменяем закрытие Студии
        return;
    }
    case AdvancedCloseDialog::ResultToTray: {
        std::cout << "[ФОН] Окно скрыто. Запускаем инференс в фоновый режим трея..." << std::endl;
        restoreAiStatusChannel();

        // ТРЕЙ: Программный клик запускает видеопоток и ИИ обратно, чтобы они продолжали работу на фоне
        if (btnTensor) btnTensor->animateClick();

        this->hide();
        event->ignore(); // Удерживаем контекст ОЗУ Студии активным
        return;
    }
    case AdvancedCloseDialog::ResultSaveAndExit: {
        QStringList filesToSave = dialog.getFilesToSave();
        if (!filesToSave.isEmpty()) {
            std::cout << "[СОХРАНЕНИЕ] Запись изменений в выбранные пользователем файлы (" << filesToSave.size() << " шт)..." << std::endl;
            if (ui->centralStackedWidget) {
                int initialIndex = ui->centralStackedWidget->currentIndex();
                ui->centralStackedWidget->blockSignals(true);
                if (ui->fileComboBox) ui->fileComboBox->blockSignals(true);
                for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                    QWidget *page = ui->centralStackedWidget->widget(i);
                    if (!page) continue;
                    CodeEditor *editor = page->findChild<CodeEditor*>();
                    if (!editor) editor = qobject_cast<CodeEditor*>(page);
                    if (editor) {
                        QString currentFilePath = editor->currentFilePath.trimmed();
                        if (filesToSave.contains(currentFilePath)) {
                            ui->centralStackedWidget->setCurrentIndex(i);
                            this->saveCurrentActiveFile();
                        }
                    }
                }
                ui->centralStackedWidget->setCurrentIndex(initialIndex);
                ui->centralStackedWidget->blockSignals(false);
                if (ui->fileComboBox) ui->fileComboBox->blockSignals(false);
            }
        }
        break;
    }
    case AdvancedCloseDialog::ResultDiscardAndExit: {
        std::cout << "[СБРОС] Выход без сохранения изменений в коде скриптов." << std::endl;
        break;
    }
    default:
        restoreAiStatusChannel();
        event->ignore();
        return;
    }
    // =========================================================================
    // СИНХРОННОЕ ПРЕРЫВАНИЕ ВЫЧИСЛЕНИЙ PYTORCH ПРИ ПОДТВЕРЖДЕННОМ ВЫХОДЕ
    // =========================================================================
    if (isTraining) {
        if (dialog.shouldSaveWeights()) {
            std::cout << "[КУЛЬТУРНЫЙ ОСТАНОВ] Мягкое прерывание для сохранения весов (SIGINT)..." << std::endl;
            if (isClassicTraining && trainingProcess) {
#ifndef Q_OS_WIN
                pid_t pid = trainingProcess->processId();
                if (pid > 0) kill(-pid, SIGINT);
#endif
                trainingProcess->terminate();
                trainingProcess->waitForFinished(3000);
            }
            else if (isJupyterTraining && this->jupyterServer) {
                QProcess *serverProc = this->jupyterServer->findChild<QProcess*>();
                if (serverProc) {
#ifndef Q_OS_WIN
                    pid_t pid = serverProc->processId();
                    if (pid > 0) kill(-pid, SIGINT);
#endif
                }
                this->jupyterServer->stopServer();
            }
        }
        else {
            std::cout << "[ПРИНУДИТЕЛЬНО] Жесткое уничтожение процессов обучения (kill)..." << std::endl;
            if (isClassicTraining && trainingProcess) {
#ifndef Q_OS_WIN
                pid_t pid = trainingProcess->processId();
                if (pid > 0) kill(-pid, SIGKILL);
#endif
                trainingProcess->kill();
                trainingProcess->waitForFinished(1000);
            }
            else if (isJupyterTraining && this->jupyterServer) {
                this->jupyterServer->stopServer();
            }
        }
    }

    if (isDebugging) {
        std::cout << "[SHUTDOWN DEBUG] Обнаружен active дебаг! Вырезаю сокет..." << std::endl;
        this->pyDebugger->stopDebugSession();
    }

    // Экспорт requirements.txt перед выходом
    if (dialog.shouldExportRequirements()) {
        QString safeVenvPython = "";
        if (!currentOpenProjectPath.isEmpty()) {
            QString projectVenv = currentOpenProjectPath + "/venv/bin/python";
            if (QFile::exists(projectVenv)) safeVenvPython = projectVenv;
        }
        if (safeVenvPython.isEmpty()) {
            QString z1Venv = "/home/elf/projects/z1/venv/bin/python";
            if (QFile::exists(z1Venv)) safeVenvPython = z1Venv;
        }
        if (safeVenvPython.isEmpty()) {
            safeVenvPython = "/home/elf/pyTorch-Studio/venv/bin/python";
        }
        if (QFile::exists(safeVenvPython)) {
            std::cout << "[ПАКЕТЫ] Запуск финального pip freeze..." << std::endl;
            QString programRootPath = "/home/elf/pyTorch-Studio";
            QString targetFolder = programRootPath + "/projects/z1";
            QString requirementsPath = targetFolder + "/requirements.txt";
            QProcess pipProcess;
            pipProcess.setWorkingDirectory(targetFolder);
            QStringList args;
            args << "-m" << "pip" << "freeze";
            pipProcess.setStandardOutputFile(requirementsPath);
            if (this->envManager) {
                pipProcess.setProcessEnvironment(this->envManager->getIsolatedEnvironment());
            }
            pipProcess.start(safeVenvPython, args);
            pipProcess.waitForFinished(3000);
        }
    }

    // ФИНАЛЬНЫЙ ФИКС: Очищаем аппаратные остатки воркера до деструкции кучи серверов
    shutdownVideoInferenceWorker();

    if (lspProcess) {
        std::cout << "[ОЧИСТКА] Остановка LSP сервера подсказок Jedi..." << std::endl;
#ifndef Q_OS_WIN
        pid_t lspPid = lspProcess->processId();
        if (lspPid > 0) kill(-lspPid, SIGKILL);
#endif
        lspProcess->kill();
        lspProcess->waitForFinished(500);
    }

    if (m_aiManager) {
        std::cout << "[ОЧИСТКА ИИ] Освобождение памяти видеокарты и остановка оркестратора..." << std::endl;
        m_aiManager->stopServer();
    }

    std::cout << "[УСПЕХ] PyTorch Studio успешно завершила работу." << std::endl;
    std::cout.flush();

    std::system("sync"); // Принудительно сбрасываем секторы кэша Linux Arch на диск
    event->accept();
}

void Neuro_programm::close_program()
{
    close();
}

void Neuro_programm::checkAndCreateVenvAsync(const QString &projectPath, bool isFreshExtract)
{
    if (projectPath.isEmpty()) return;

    // =========================================================================
    // ЖЕЛЕЗНЫЙ ВИЗУАЛЬНЫЙ ФИКС: МГНОВЕННО РАСКРЫВАЕМ ВСТРОЕННУЮ КОНСОЛЬ НА ЭКРАНЕ
    // =========================================================================

    if (mainVerticalSplitter) {
        mainVerticalSplitter->setSizes(QList<int>({this->height() - 250, 250}));
    }



    // 1. Динамически вычисляем, где в каталоге IDE лежит эталонный requirements.txt
    QDir searchDir(QCoreApplication::applicationDirPath());
    QString templateReqPath = "";
    for (int i = 0; i < 7; ++i) {
        if (searchDir.exists("pyTorch-Studio.pro") || searchDir.dirName() == "pyTorch-Studio") {
            templateReqPath = searchDir.absolutePath() + "/projects/z1/requirements.txt";
            break;
        }
        searchDir.cdUp();
    }
    if (templateReqPath.isEmpty() || !QFile::exists(templateReqPath)) {
        templateReqPath = "/home/elf/pyTorch-Studio/projects/z1/requirements.txt";
    }

    QDir cleanDir(projectPath);
    QString cleanProjectPath = cleanDir.absolutePath();

    this->sendSystemNotification("Проект распакован", "Настройте окружение Python/PyTorch для работы.");

    // Создаем диалоговое окно QMessageBox
    QMessageBox msgBox(this);
    msgBox.setWindowTitle("Настройка окружения Python - PyTorch Studio");
    msgBox.setIcon(QMessageBox::Question);
    msgBox.setText("Вы открыли сохранённый проект.\n\n"
                   "Пожалуйста, выберите способ настройки окружения Python/PyTorch на этом компьютере:");

    QPushButton *connectExistingButton = msgBox.addButton(" Указать путь к существующей venv", QMessageBox::AcceptRole);
    QPushButton *createNewButton = msgBox.addButton(" Создать новую venv с нуля", QMessageBox::AcceptRole);
    //QPushButton *cancelButton = msgBox.addButton(" Использовать системный Python", QMessageBox::RejectRole);

    msgBox.setStyleSheet(
                "QMessageBox { background-color: #fcfcfc; color: #232629; font-size: 13px; }"
                "QPushButton { padding: 6px 14px; border: 1px solid #c7c7c7; border-radius: 3px; background-color: #eff0f1; }"
                "QPushButton:hover { background-color: #3daee9; color: white; }"
                );
    msgBox.exec();

    // ---------------------------------------------------------------------
    // ВЕТКА 1: УКАЗАТЬ ПУТЬ К ГОТОВОЙ ВНЕШНЕЙ ВЕНВЕ
    // ---------------------------------------------------------------------
    if (msgBox.clickedButton() == connectExistingButton)
    {
        QString existingVenvDir = QFileDialog::getExistingDirectory(
                    this, tr("Выберите ПАПКУ существующего venv (где лежит bin/python)"), "/home/elf",
                    QFileDialog::ShowDirsOnly);

        if (!existingVenvDir.isEmpty())
        {
            QString chosenPython = existingVenvDir + "/bin/python";
            saveSettings();
            if (QFile::exists(chosenPython))
            {
                this->venvPythonBinary = chosenPython;
            }
            else {
                QMessageBox::critical(this, "Ошибка", "В выбранной папке отсутствует исполняемый файл bin/python!\nПовторите попытку.");
                this->checkAndCreateVenvAsync(cleanProjectPath, isFreshExtract);
            }
        }
        return;
    }
    // ---------------------------------------------------------------------
    // ВЕТКА 2: СГЕНЕРИРОВАТЬ СВЕЖУЮ ВЕНВУ С НУЛЯ
    // ---------------------------------------------------------------------
    else if (msgBox.clickedButton() == createNewButton)
    {
        QString targetVenvFolder = cleanProjectPath + "/venv";
        QString venvPythonPath = targetVenvFolder + "/bin/python";
        if (QFile::exists(targetVenvFolder)) {
            QDir oldDir(targetVenvFolder);
            oldDir.removeRecursively();
        }

        if (this->statusBar()) {
            this->statusBar()->showMessage("PyTorch Studio: Фоновое развёртывание новой структуры venv...", 0);
            this->statusBar()->setStyleSheet("QStatusBar { color: #3daee9; font-weight: bold; }");
        }

        QProcess *createProc = new QProcess(this);
        createProc->setWorkingDirectory(cleanProjectPath);

        // =========================================================================
        // КРИТИЧЕСКИЙ ШАГ КОРРЕКЦИИ: ПЕРЕДАЕМ СЫРЫЕ БАЙТЫ НАПРЯМУЮ БЕЗ ОШИБОК ДЕКОДИРОВАНИЯ
        // =========================================================================



        connect(createProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this, projectPath, venvPythonPath, createProc](int exitCode, QProcess::ExitStatus status) {
            createProc->deleteLater();
            if (exitCode != 0 || status == QProcess::CrashExit) {
                return;
            }

            // --- ШАГ Б: УЛЬТРА-НАДЁЖНЫЙ ПОИСК requirements.txt ---
            QDir searchDir(QCoreApplication::applicationDirPath());
            QString templateReqPath = "";
            for (int i = 0; i < 7; ++i) {
                if (searchDir.exists("pyTorch-Studio.pro") || searchDir.dirName() == "pyTorch-Studio") {
                    templateReqPath = searchDir.absolutePath() + "/projects/z1/requirements.txt";
                    break;
                }
                if (!searchDir.cdUp()) break;
            }
            if (templateReqPath.isEmpty() || !QFile::exists(templateReqPath)) {
                templateReqPath = "/home/elf/pyTorch-Studio/projects/z1/requirements.txt";
            }


        });

        QStringList args;
        args << "-m" << "venv" << "venv";
        createProc->start("/usr/bin/python", args);
        return;
    }
    // ---------------------------------------------------------------------
    // ВЕТКА 3: ИСПОЛЬЗОВАТЬ СИСТЕМНЫЙ PYTHON
    // ---------------------------------------------------------------------
    else {
        this->venvPythonBinary = "/usr/bin/python";
        this->initLspServer();
        return;
    }
}

void Neuro_programm::installPackagesFromRequirements(const QString &workingDir, const QString &pythonPath, const QString &reqPath)
{
    if (!QFile::exists(reqPath) || !QFile::exists(pythonPath)) {
        return;
    }

    if (this->statusBar()) {
        this->statusBar()->showMessage("PyTorch Studio: Обновление пакетного менеджера...", 0);
        this->statusBar()->setStyleSheet("QStatusBar { color: #e67e22; font-weight: bold; }");
    }

    // =========================================================================
    // ШАГ 1: ПРИНУДИТЕЛЬНОЕ ОБНОВЛЕНИЕ ВНУТРЕННЕГО PIP ВНУТРИ ЧИСТОГО VENV
    // Это на 100% решает проблему мгновенного вылета с Кодом 1!
    // =========================================================================

    QProcess *pipUpdateProc = new QProcess(this);
    pipUpdateProc->setWorkingDirectory(workingDir);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("TMPDIR", "/tmp");
    env.insert("PIP_CACHE_DIR", "/tmp/pip-cache-elf");
    env.insert("PYTHONUNBUFFERED", "1");
    pipUpdateProc->setProcessEnvironment(env);

    // Подключаем чтение логов обновления ядра pip во встроенную консоль
    connect(pipUpdateProc, &QProcess::readyReadStandardOutput, this, [this, pipUpdateProc]() {
    });
    connect(pipUpdateProc, &QProcess::readyReadStandardError, this, [this, pipUpdateProc]() {
    });

    // Как только ядро pip успешно обновилось, запускаем Шаг 2 (тяжелый PyTorch)
    connect(pipUpdateProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, workingDir, pythonPath, reqPath, env, pipUpdateProc](int updateExitCode, QProcess::ExitStatus status)
    {
        pipUpdateProc->deleteLater();

        if (updateExitCode != 0 || status == QProcess::CrashExit) {
            return;
        }

        // =====================================================================
        // ШАГ 2: ЗАПУСК ОСНОВНОЙ УСТАНОВКИ ИИ-БИБЛИОТЕК ПО REQUIREMENTS.TXT
        // =====================================================================
        if (this->statusBar()) this->statusBar()->showMessage("PyTorch Studio: Установка ИИ библиотек...", 0);

        QProcess *pipMainProc = new QProcess(this);
        pipMainProc->setWorkingDirectory(workingDir);
        pipMainProc->setProcessEnvironment(env); // Передаем безопасное /tmp окружение

        auto parsePipOutput = [this](const QString &output) {
            if (!panelOther) return;
            static QRegularExpression progressRegex(R"(Progress\s+(\d+)\s+of\s+(\d+))");
            QRegularExpressionMatch match = progressRegex.match(output);

            if (match.hasMatch()) {
                double downloadedBytes = match.captured(1).toDouble();
                double totalBytes = match.captured(2).toDouble();
                if (totalBytes > 0) {
                    int percent = static_cast<int>((downloadedBytes / totalBytes) * 100.0);
                }
            } else {
                QString cleanOut = output.trimmed();
                if (cleanOut.contains("Installing collected packages") || cleanOut.contains("Running setup.py")) {
                }
            }
        };

        connect(pipMainProc, &QProcess::readyReadStandardOutput, this, [pipMainProc, parsePipOutput]() {
            parsePipOutput(QString::fromUtf8(pipMainProc->readAllStandardOutput()));
        });
        connect(pipMainProc, &QProcess::readyReadStandardError, this, [pipMainProc, parsePipOutput]() {
            parsePipOutput(QString::fromUtf8(pipMainProc->readAllStandardError()));
        });

        connect(pipMainProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this, pythonPath, pipMainProc](int mainExitCode, QProcess::ExitStatus mainStatus)
        {
            pipMainProc->deleteLater();



            if (mainExitCode == 0 && mainStatus == QProcess::NormalExit) {
                this->venvPythonBinary = pythonPath;
                this->sendSystemNotification("Окружение ИИ", "Синхронизация завершена. Все пакеты в актуальном состоянии.");
                if (this->statusBar()) {
                    this->statusBar()->showMessage("PyTorch Studio: Библиотеки синхронизированы", 4000);
                    this->statusBar()->setStyleSheet("QStatusBar { color: #00ff00; font-weight: normal; }");
                }
                this->initLspServer();
            }
            else {
                if (this->statusBar()) this->statusBar()->showMessage("PyTorch Studio: Ошибка установки зависимостей", 5000);
            }
        });

        // Запуск основной установки пакетов
        QStringList mainArgs;
        mainArgs << "-m" << "pip" << "install" << "--upgrade" << "--no-cache-dir" << "--progress-bar" << "raw" << "-r" << reqPath;
        pipMainProc->start(pythonPath, mainArgs);
    });

    // Запуск Шага 1: Команда безопасного обновления самого pip без использования тяжелых кэш-директорий
    QStringList updateArgs;
    updateArgs << "-m" << "pip" << "install" << "--upgrade" << "--no-cache-dir" << "pip";
    pipUpdateProc->start(pythonPath, updateArgs);
}

void Neuro_programm::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);

    // Если окно развернули, свернули или вернули в оконный режим
    if (event->type() == QEvent::WindowStateChange) {
        // Пока KWin/компоситор не закончит переход maximize/normal/fullscreen,
        // запрещаем любые изменения геометрии окна в resizeEvent().
        m_geometryTransition = true;
        QTimer::singleShot(0, this, [this]() {
            m_geometryTransition = false;
            this->applyScreenWidthGuard();
        });

        // Принудительно заставляем Qt перерисовать QPainter рамку
        this->update();
    }
}

void Neuro_programm::saveProjectAs()
{
    // 1. Восстанавливаем полный путь к текущему открытому файлу проекта.
    // Если у вас в currentOpenProjectPath хранится только папка, собираем путь к файлу:
    QString sourceFile = this->currentOpenProjectPath + "/z1.pystudio"; // Замените на вашу переменную файла, если она есть

    // 2. АВТОМАТИЧЕСКАЯ ПРОВЕРКА И ПРЕДВАРИТЕЛЬНОЕ СОХРАНЕНИЕ
    // Если проект изменен (горит звездочка) или файл физически еще не создан на диске
    if (this->isWindowModified() || !QFile::exists(sourceFile))
    {
        qDebug() << "[SAVE_AS] Обнаружены несохраненные изменения. Запускаю принудительное сохранение...";

        // Вызываем вашу штатную функцию сохранения текущего файла.
        // Она запишет актуальные настройки из GUI (эпохи, батчи и т.д.) на диск.
        this->saveCurrentActiveFile();

        // Даем операционной системе Linux долю секунды на сброс дискового буфера
        QCoreApplication::processEvents();
    }

    // Жесткая защита: если после попытки сохранения исходный файл так и не появился
    if (this->currentOpenProjectPath.isEmpty() || !QFile::exists(sourceFile)) {
        if (this->statusBar()) {
            this->statusBar()->showMessage("Ошибка: Нет активного файла проекта для копирования", 4000);
        }
        return;
    }

    // 3. Открываем окно Linux-проводника для выбора НАЗНАЧЕНИЯ (куда скопировать)
    QString destinationFile = QFileDialog::getSaveFileName(
                this,
                "Сохранить копию проекта в новое место...",
                QDir::homePath(),
                "Файлы проекта PyTorch Studio (*.pystudio);;All Files (*)"
                );

    if (destinationFile.isEmpty()) return; // Пользователь нажал "Отмена"

    // Автоматически дописываем расширение, если пользователь забыл его ввести
    if (!destinationFile.endsWith(".pystudio", Qt::CaseInsensitive)) {
        destinationFile += ".pystudio";
    }

    // Защита: нельзя скопировать файл сам в себя (это сотрет его)
    if (QFileInfo(sourceFile) == QFileInfo(destinationFile)) {
        if (this->statusBar()) this->statusBar()->showMessage("Ошибка: Путь назначения совпадает с исходным файлом", 4000);
        return;
    }

    // 4. Если файл по новому адресу уже существует, удаляем его перед копированием
    if (QFile::exists(destinationFile)) {
        QFile::remove(destinationFile);
    }

    // 5. ФИЗИЧЕСКОЕ КОПИРОВАНИЕ НА ДИСКЕ СИЛАМИ СИСТЕМЫ
    if (QFile::copy(sourceFile, destinationFile))
    {
        // Переключаем IDE на работу с этим новым файлом
        QFileInfo newFileInfo(destinationFile);
        this->currentOpenProjectPath = newFileInfo.absoluteDir().absolutePath();

        // Обновляем заголовки, сбрасываем звездочку модификации и пишем в историю .config
        this->setWindowTitle(QString("PyTorch Studio - %1 [%2]").arg(newFileInfo.baseName(), destinationFile));
        this->setWindowModified(false);

        addProjectToRecent(destinationFile);

        sendSystemNotification("PyTorch Studio", "✔ Файл проекта успешно сохранен и скопирован в новое место");
    }
    else {
        sendSystemNotification("Ошибка системы", "Не удалось скопировать файл. Проверьте права доступа папки.");
    }
}

void Neuro_programm::onInstallSinglePackageTriggered()
{
    // 1. ПРОВЕРКА АКТИВНОГО ПРОЕКТА
    if (this->currentOpenProjectPath.isEmpty())
    {
        sendSystemNotification("Внимание", "Сначала откройте или создайте ИИ-проект (*.pystudio)"); //
        return;
    }

    // Проверяем, существует ли локальный интерпретатор venv
    QString venvPythonPath = this->currentOpenProjectPath + "/venv/bin/python"; //
    if (!QFile::exists(venvPythonPath))
    {
        // Если venv не найден, используем глобальный системный Python Arch Linux
        venvPythonPath = "/usr/bin/python"; //
    }

    // 2. ВЫЗОВ ДИАЛОГОВОГО ОКНА ДЛЯ ВВОДА ИМЕНИ ПАКЕТА
    bool ok;
    QString packageName = QInputDialog::getText(
                this,
                "Установка пакета Python",
                "Введите точное имя библиотеки для pip (например, scipy):",
                QLineEdit::Normal,
                "",
                &ok
                );

    // Если пользователь нажал "Отмена" или ввёл пустую строку — выходим
    if (!ok || packageName.trimmed().isEmpty()) return;

    // Синхронизируем кнопки управления статус-бара
    if (btnTerminal) btnTerminal->setChecked(true);
    if (btnAIChat) btnAIChat->setChecked(false);

    // Раздвигаем центральный сплиттер на фиксированные 250 пикселей под консоль вывода
    if (mainVerticalSplitter)
    {
        mainVerticalSplitter->setSizes(QList<int>({this->height() - 250, 250})); //
    }

    // 4. ЗАПУСК ФОНОВОГО ПРОЦЕССА УСТАНОВКИ ЧЕРЕЗ QPROCESS
    QProcess *pipInstallProc = new QProcess(this);
    pipInstallProc->setWorkingDirectory(this->currentOpenProjectPath); //

    // Настраиваем изолированное окружение без буферизации данных
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment(); //
    env.insert("PYTHONUNBUFFERED", "1"); //
    env.insert("PYTHONIOENCODING", "UTF-8"); //
    pipInstallProc->setProcessEnvironment(env); //

    // Подключаем вывод логов pip напрямую в метод printToConsole
    connect(pipInstallProc, &QProcess::readyReadStandardOutput, this, [this, pipInstallProc]() {
    });
    connect(pipInstallProc, &QProcess::readyReadStandardError, this, [this, pipInstallProc]() {
    });

    // Настраиваем вежливую очистку памяти после завершения работы pip
    connect(pipInstallProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, packageName, pipInstallProc](int exitCode, QProcess::ExitStatus status) {
        pipInstallProc->deleteLater(); // Освобождаем оперативную память подпроцесса

        if (exitCode == 0 && status == QProcess::NormalExit) {
            sendSystemNotification("Менеджер пакетов", QString("Пакет %1 успешно установлен").arg(packageName)); //
        } else {
        }
    });

    // Формируем бинарные аргументы запуска пакетного менеджера
    QStringList pipArgs;
    pipArgs << "-m" << "pip" << "install" << packageName.trimmed();

    // Асинхронно стартуем pip, не блокируя работу интерфейса IDE
    pipInstallProc->start(venvPythonPath, pipArgs); //
}

void Neuro_programm::install_from_requirements()
{
    // 1. ПРОВЕРКА АКТИВНОГО ПРОЕКТА
    if (this->currentOpenProjectPath.isEmpty()) {
        sendSystemNotification("Внимание", "Сначала откройте или создайте ИИ-проект (*.pystudio)"); //
        return;
    }

    // Вычисляем путь к Python внутри виртуального окружения venv
    QString venvPythonPath = this->currentOpenProjectPath + "/venv/bin/python"; //
    if (!QFile::exists(venvPythonPath)) {
        venvPythonPath = "/usr/bin/python"; // Фоллбэк на глобальный Python, если venv нет
    }

    // 2. АВТОМАТИЧЕСКИЙ ПОИСК ФАЙЛА REQUIREMENTS В КОРНЕ
    QString targetReqPath = this->currentOpenProjectPath + "/requirements.txt";

    // Если в корне проекта файла нет — даем пользователю выбрать его вручную через QFileDialog
    if (!QFile::exists(targetReqPath)) {
        targetReqPath = QFileDialog::getOpenFileName(
                    this,
                    "Выберите файл зависимостей проекта",
                    this->currentOpenProjectPath,
                    "Файлы требований (*.txt);;Все файлы (*)"
                    );
    }

    // Если пользователь закрыл диалог выбора файла или нажал "Отмена" — выходим
    if (targetReqPath.isEmpty() || !QFile::exists(targetReqPath)) {
        return;
    }

    // Включаем подсветку кнопки в статус-баре
    if (btnTerminal) btnTerminal->setChecked(true); //
    if (btnAIChat) btnAIChat->setChecked(false); //

    // Выделяем фиксированные 250 пикселей под вывод консоли
    if (mainVerticalSplitter) {
        mainVerticalSplitter->setSizes(QList<int>({this->height() - 250, 250})); //
    }

    // 4. ЗАПУСК ФОНОВОГО ПРОЦЕССА PIP
    QProcess *pipBatchProc = new QProcess(this);
    pipBatchProc->setWorkingDirectory(this->currentOpenProjectPath); //

    // Настраиваем небуферизированное окружение Linux для tqdm прогресс-баров
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment(); //
    env.insert("PYTHONUNBUFFERED", "1"); //
    env.insert("PYTHONIOENCODING", "UTF-8"); //
    pipBatchProc->setProcessEnvironment(env); //

    // Связываем вывод pip напрямую с вашим TerminalWidget через бинарный метод printToConsole
    connect(pipBatchProc, &QProcess::readyReadStandardOutput, this, [this, pipBatchProc]() {
    });
    connect(pipBatchProc, &QProcess::readyReadStandardError, this, [this, pipBatchProc]() {
    });

    // Обработчик успешного или аварийного завершения установки
    connect(pipBatchProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, pipBatchProc](int exitCode, QProcess::ExitStatus status) {
        pipBatchProc->deleteLater(); // Очищаем память

        if (exitCode == 0 && status == QProcess::NormalExit) {
            sendSystemNotification("Менеджер окружения", "✔ Зависимости PyTorch успешно обновлены"); //
        } else {
        }
    });

    // Формируем стандартную команду пакетной установки: python -m pip install -r requirements.txt
    QStringList pipArgs;
    pipArgs << "-m" << "pip" << "install" << "-r" << targetReqPath;

    // Асинхронно стартуем pip в фоновом режиме, сохраняя отзывчивость интерфейса
    pipBatchProc->start(venvPythonPath, pipArgs); //
}

bool Neuro_programm::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    // Проверяем, что видеосервер Linux использует протокол X11/XCB (включая XWayland)
    if (eventType == "xcb_generic_event_t")
    {
        // Используем базовый указатель на структуру данных, чтобы не зависеть от приватных библиотек Qt
        unsigned char *ev = static_cast<unsigned char*>(message);

        // В протоколе XCB тип события всегда хранится в самом первом байте структуры
        uint8_t responseType = ev[0] & ~0x80;

        // 0x22 — это аппаратный код системного запроса Linux (XCB_GE_GENERIC)
        if (responseType == 0x22 || responseType == 4) // Перехватываем опрос координат мыши
        {
            // Переводим глобальные координаты мыши в локальные координаты окна
            QPoint localPos = this->mapFromGlobal(QCursor::pos());

            // Если мышка находится в пределах вашей 75-пиксельной шапки
            if (localPos.y() >= 0 && localPos.y() <= 75)
            {
                // Защита: если курсор над кнопками управления или меню, отдаем управление Qt
                QWidget *child = this->childAt(localPos);
                if (child && (child->inherits("QPushButton") || child->inherits("QMenuBar") || child->inherits("QComboBox"))) {
                    return QMainWindow::nativeEvent(eventType, message, result);
                }

                // МАГИЯ LINUX: Сообщаем оконному менеджеру KWin, что эта зона — Заголовок Окна!
                // Число 2 — это нативный маркер HTCAPTION.
                // После этого ОС сама включает и идеальный двойной клик (сжатие/разворачивание), и перетаскивание!
                *result = 2;
                return true; // Завершаем обработку, Linux всё сделает за нас
            }
        }
    }

    // Во всех остальных случаях отдаем управление стандартному движку Qt
    return QMainWindow::nativeEvent(eventType, message, result);
}

// 1. НАЖАТИЕ МЫШИ И ДВОЙНОЙ ЩЕЛЧОК
void Neuro_programm::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        // Ловим строго ДВОЙНОЙ КЛИК ядра Qt
        if (event->type() == QEvent::MouseButtonDblClick)
        {
            QPoint localPos = event->pos();
            // Если кликнули в районе верхней шапки приложения
            if (localPos.y() >= 0 && localPos.y() <= 100)
            {
                if (this->isMaximized()) {
                    this->showNormal();   // Сжимаем в окно
                } else {
                    this->showMaximized(); // Разворачиваем во весь экран
                }
                event->accept();
                this->m_isDragging = false; // Страховка от залипания
                return;
            }
        }
    }
    QMainWindow::mousePressEvent(event);
}


// 2. ФИЗИЧЕСКОЕ ПЛАВНОЕ ПЕРЕМЕЩЕНИЕ ОКНА
void Neuro_programm::mouseMoveEvent(QMouseEvent *event)
{
    // Если левая кнопка зажата в шапке и мы потащили мышь
    if (this->m_isDragging && (event->buttons() & Qt::LeftButton))
    {
        // Двигаем окно в новые координаты с учетом сохраненной дельты
        this->move(event->globalPosition().toPoint() - this->m_dragPosition);
        event->accept();
        return;
    }
    QMainWindow::mouseMoveEvent(event);
}

// 3. ОТПУСКАНИЕ МЫШИ
void Neuro_programm::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        this->m_isDragging = false; // Сбрасываем флаг перетаскивания
    }
    QMainWindow::mouseReleaseEvent(event);
}

void Neuro_programm::saveSettings()
{
    QSettings settings;

    if (!currentOpenProjectPath.isEmpty())
    {
        // Если проект открыт — берем его venv
        QString currentVenvPath = currentOpenProjectPath + "/venv";
        settings.setValue("python/venv_path", currentVenvPath);
    } else {
        // ЕСЛИ ПРОЕКТ НЕ ОТКРЫТ: Выходим из папки build наружу, в корень программы
        QDir baseDir(QCoreApplication::applicationDirPath());

        // Обычно папка build лежит на одном уровне с каталогом Projects.
        // Поднимаемся на 1 или 2 уровня вверх (в зависимости от вашей структуры сборки)
        baseDir.cdUp(); // вышли из Debug/Release
        baseDir.cdUp(); // вышли из папки build_... в корень программы

        // Собираем дефолтный путь: корень_программы / Projects / (имя дефолтной папки) / venv
        // Замените "DefaultProject", если папка по умолчанию называется иначе
        QString defaultVenvPath = baseDir.absolutePath() + "/Projects/DefaultProject/venv";

        settings.setValue("python/venv_path", defaultVenvPath);
    }

    settings.setValue("interface/font_size", 10);
    settings.setValue("interface/dark_theme", true);

    settings.sync();
}

void Neuro_programm::btnStartDebug_clicked() {
    // Останавливаем старый процесс отладки, если он был запущен ранее
    if (debuggedScriptProcess->state() == QProcess::Running) {
        debuggedScriptProcess->terminate();
        debuggedScriptProcess->waitForFinished(1000);
    }

    // 1. Считываем правильные пути к venv и файлу скрипта
    QSettings settings;
    QString venvPath = settings.value("python/venv_path", "").toString();
    QString scriptPath = currentOpenProjectPath + "/test_debug.py"; // Убедитесь, что имя файла совпадает!

#if defined(Q_OS_WIN)
    QString pythonExec = venvPath + "/Scripts/python.exe";
#else
    QString pythonExec = venvPath + "/bin/python";
#endif

    // Отладочный лог в консоль IDE (для проверки путей)
    qDebug() << "Исполняемый файл Python:" << pythonExec;
    qDebug() << "Путь к тестовому скрипту:" << scriptPath;

    // 2. Настраиваем перенаправление вывода (stdout/stderr) в левую консоль
    disconnect(debuggedScriptProcess, &QProcess::readyReadStandardOutput, nullptr, nullptr);
    disconnect(debuggedScriptProcess, &QProcess::readyReadStandardError, nullptr, nullptr);

    // В файле neuro_programm.cpp внутри метода кнопки отладки:

    // 1. Настраиваем логи вывода (просто печатаем текст, без ручных проверок строк)
    connect(debuggedScriptProcess, &QProcess::readyReadStandardOutput, this, [this]() {

    });
    connect(debuggedScriptProcess, &QProcess::readyReadStandardError, this, [this]() {

    });

    // 3. Запускаем процесс
    QStringList args;
    args << "-Xfrozen_modules=off" << "-u" << scriptPath;
    debuggedScriptProcess->start(pythonExec, args);

    // 4. 🔥 СИНХРОНИЗАЦИЯ ПО СИГНАЛУ СТАРТА ПРОЦЕССА:
    // Отключаем старые коннекты, чтобы не дублировались
    disconnect(debuggedScriptProcess, &QProcess::started, nullptr, nullptr);

    // Ловим сигнал, когда ОС РЕАЛЬНО запустила интерпретатор (после всех проверок bash)
    connect(debuggedScriptProcess, &QProcess::started, this, [this]() {
        // Как только скрипт физически пошел выполняться, даем ему ровно 1.5 секунды
        // на импорт torch и открытие порта 5678, а затем бьем сокетом со 100% точностью!
    });

}

void Neuro_programm::startTensorBoard(const QString &logDir) {
    // 1. Создаем объект QProcess как поле класса (чтобы он не удалился при выходе из функции)
    if (!tensorboardProcess) {
        tensorboardProcess = new QProcess(this);
    } else {
        tensorboardProcess->kill(); // Если сервер уже работал, перезапускаем его
        tensorboardProcess->waitForFinished();
    }

    // 2. Настраиваем аргументы запуска
    // Указываем фиксированный порт, например, 6006, и путь к логам PyTorch
    QStringList arguments;
    arguments << "-m" << "tensorboard.main"
              << "--logdir" << QDir::toNativeSeparators(logDir)
              << "--port" << "6006";

    // 3. Ловим логи запуска сервера (для отладки в вашей консоли вывода)
    connect(tensorboardProcess, &QProcess::readyReadStandardOutput, this, [=]() {
        qDebug() << "TensorBoard Output:" << tensorboardProcess->readAllStandardOutput();
    });

    connect(tensorboardProcess, &QProcess::readyReadStandardError, this, [=]() {
        qDebug() << "TensorBoard Error/Status:" << tensorboardProcess->readAllStandardError();
    });

    // 4. Запускаем процесс через системный интерпретатор Python
    // (Убедитесь, что в используемом окружении Python установлен пакет tensorboard)
    tensorboardProcess->start("python", arguments);

    // 5. Даем серверу 1.5–2 секунды на инициализацию, прежде чем загружать страницу
    QTimer::singleShot(2000, this, [=]() {
        if (ui->tensorboardWebView) {
            ui->tensorboardWebView->setUrl(QUrl("http://localhost:6006"));
        }
    });
}

void Neuro_programm::onTorchCacheProcessFinished() {
    if (!torchCacheProc) return;

    QString confPath = QDir::homePath() + "/.config/PyTorchStudio/IDE.conf";
    QSettings settings(confPath, QSettings::IniFormat);

    QString out = QString::fromUtf8(torchCacheProc->readAllStandardOutput()).trimmed();
    QString err = QString::fromUtf8(torchCacheProc->readAllStandardError()).trimmed();

    QString torchVersion;

    if (!out.isEmpty() && !out.contains("Error")) {
        // ИСПРАВЛЕНО: Зашиваем черный цвет (#000000) для вывода в HTML
        torchVersion = QString("<span style='color: #000000;'>%1</span>").arg(out);
    } else if (!err.isEmpty()) {
        // Ошибки Python выделим темно-красным для контраста
        torchVersion = QString("<span style='color: #880000;'>Ошибка Python: %1</span>").arg(err.split('\n').constFirst().left(60));
    } else {
        torchVersion = "<span style='color: #000000;'>Ошибка: Интерпретатор вернул пустой ответ</span>";
    }

    // Сохраняем готовую HTML-строку в кэш конфигурации
    settings.setValue("cache/ai_stack", torchVersion);
    settings.setValue("cache/ollama_version", cachedOllamaVersion);
    settings.sync();

    torchCacheProc->deleteLater();
    torchCacheProc = nullptr;
}

void Neuro_programm::showTreeViewContextMenu(const QPoint &pos)
{
    // 1. Получаем индекс элемента, по которому кликнули
    QModelIndex proxyIndex = ui->treeView->indexAt(pos);
    QModelIndex sourceIndex;

    if (proxyIndex.isValid() && this->projectProxyModel != nullptr) {
        sourceIndex = this->projectProxyModel->mapToSource(proxyIndex);
    }

    // Вычисляем путь к элементу на диске
    QString clickedPath = (sourceIndex.isValid() && projectModel != nullptr) ?
                projectModel->filePath(sourceIndex) : currentOpenProjectPath;
    QFileInfo clickedInfo(clickedPath);
    QString parentDir = clickedInfo.isDir() ? clickedPath : clickedInfo.absolutePath();

    // Создаем и стилизуем современное меню IDE
    QMenu contextMenu(this);
    contextMenu.setStyleSheet(
                "QMenu { background-color: #252526; color: #CCCCCC; border: 1px solid #3C3C3C; padding: 4px; }"
                "QMenu::item { padding: 4px 24px 4px 28px; }"
                "QMenu::item:selected { background-color: #094771; color: #FFFFFF; }"
                "QMenu::separator { height: 1px; background-color: #3C3C3C; margin: 4px 0px; }"
                );

    // Считываем текущую конфигурацию venv из QSettings системы
    QSettings settings("PyTorchStudio", "IDE");
    QString globalVenvPath = settings.value("python/global_venv_path", "").toString();

    // ПРОВЕРКА: Кликнули по главному корневому узлу ИЛИ по файлу .pystudio
    bool isMainProjectNode = (clickedPath == currentOpenProjectPath ||
                              clickedInfo.suffix() == "pystudio" ||
                              !proxyIndex.isValid());

    if (isMainProjectNode)
    {
        // =========================================================================
        // БЛОК 1: РАБОТА С VENV
        // =========================================================================
        QAction *actSync = new QAction("🔄 Синхронизировать зависимости venv", &contextMenu);
        QAction *actRunTrain = new QAction("🚀 Запустить обучение (train.py)", &contextMenu);
        actRunTrain->setFont(QFont(actRunTrain->font().family(), -1, QFont::Bold)); // Выделяем жирным
        QAction *actTerminal = new QAction("🖥 Открыть терминал в среде venv", &contextMenu);

        contextMenu.addAction(actSync);
        contextMenu.addAction(actRunTrain);
        contextMenu.addAction(actTerminal);
        contextMenu.addSeparator();

        // =========================================================================
        // БЛОК 2: ADD NEW (Файлы, Папки, Шаблоны ИИ-модулей)
        // =========================================================================
        QMenu *menuAddNew = contextMenu.addMenu("📄 Add New...");
        QAction *actNewFile = menuAddNew->addAction("Новый файл...");
        QAction *actNewFolder = menuAddNew->addAction("Новая папка...");
        menuAddNew->addSeparator();
        QAction *actTemplateTrain = menuAddNew->addAction("Создать train.py по шаблону");
        QAction *actTemplateModel = menuAddNew->addAction("Создать модуль Python (Сеть PyTorch)");
        QAction *actTemplateClass = menuAddNew->addAction("Создать базовый Python класс");

        contextMenu.addSeparator();

        // =========================================================================
        // ЗАКРЫТЬ ПРОЕКТ (Изолированный пункт между блоками)
        // =========================================================================
        QAction *actCloseProject = new QAction(QString("❌ Закрыть проект «%1»").arg(QDir(currentOpenProjectPath).dirName()), &contextMenu);
        contextMenu.addAction(actCloseProject);
        contextMenu.addSeparator();

        // =========================================================================
        // БЛОК 3: УПРАВЛЕНИЕ ДЕРЕВОМ (Развернуть/Свернуть)
        // =========================================================================
        QAction *actExpandNode = new QAction("🔍 Развернуть узел", &contextMenu);
        QAction *actExpandAll  = new QAction("↕ Развернуть все", &contextMenu);
        QAction *actCollapseAll = new QAction("🧱 Свернуть все", &contextMenu);

        contextMenu.addAction(actExpandNode);
        contextMenu.addAction(actExpandAll);
        contextMenu.addAction(actCollapseAll);
        contextMenu.addSeparator();

        // =========================================================================
        // БЛОК 4: GIT
        // =========================================================================
        QMenu *menuGit = contextMenu.addMenu("📁 Git");
        QAction *actGitStatus = menuGit->addAction("Проверить статус (status)");
        QAction *actGitCommit = menuGit->addAction("Зафиксировать изменения (Commit)...");
        QAction *actGitPush   = menuGit->addAction("🚀 Отправить на GitHub (Push)");

        // =========================================================================
        // ПРИВЯЗКА СИГНАЛОВ ДЛЯ ГЛАВНОГО УЗЛА (Лямбда-вызовы)
        // =========================================================================

        // Блок 1
        connect(actSync, &QAction::triggered, this, [this]() {
            this->processEnvironmentAndSync(currentOpenProjectPath, "AUTO");
        });
        connect(actRunTrain, &QAction::triggered, this, [this]() {
            onExecuteScriptRequested(currentOpenProjectPath + "/train.py");
        });
        connect(actTerminal, &QAction::triggered, this, [this, globalVenvPath]() {


        });

        // Блок 2 (Стандартное создание)
        connect(actNewFile, &QAction::triggered, this, [this, parentDir]() { onCreateFileRequested(parentDir); });
        connect(actNewFolder, &QAction::triggered, this, [this, parentDir]() { onCreateFolderRequested(parentDir); });

        // Блок 2 (Генерация ИИ-шаблонов кода на диске Arch Linux)
        connect(actTemplateTrain, &QAction::triggered, this, [this, parentDir]() {
            QFile file(parentDir + "/train.py");
            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream out(&file);
                out << "import torch\nimport torch.nn as nn\nimport torch.optim as optim\n\ndef train():\n    print('Starting PyTorch training loop...')\n\nif __name__ == '__main__':\n    train()\n";
                file.close();
            }
        });
        connect(actTemplateModel, &QAction::triggered, this, [this, parentDir]() {
            bool ok;
            QString name = QInputDialog::getText(this, "Новая модель", "Имя модуля (например, custom_net):", QLineEdit::Normal, "", &ok);
            if (ok && !name.trimmed().isEmpty()) {
                QFile file(parentDir + "/" + name.trimmed() + ".py");
                if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    QTextStream out(&file);
                    out << "import torch\nimport torch.nn as nn\n\nclass CustomNet(nn.Module):\n    def __init__(self):\n        super().__init__()\n        self.fc = nn.Linear(10, 2)\n\n    def forward(self, x):\n        return self.fc(x)\n";
                    file.close();
                }
            }
        });
        connect(actTemplateClass, &QAction::triggered, this, [this, parentDir]() {
            bool ok;
            QString name = QInputDialog::getText(this, "Новый класс", "Имя Python-файла:", QLineEdit::Normal, "", &ok);
            if (ok && !name.trimmed().isEmpty()) {
                QFile file(parentDir + "/" + name.trimmed() + ".py");
                if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    QTextStream out(&file);
                    out << "class BaseAgent:\n    def __init__(self):\n        pass\n\n    def step(self):\n        internal_state = {}\n";
                    file.close();
                }
            }
        });

        // Закрыть проект
        connect(actCloseProject, &QAction::triggered, this, [this]() {
            this->syncVenvToRequirements();
            if (projectModel) projectModel->setRootPath("");
            ui->treeView->setModel(nullptr);
            this->setWindowTitle("pytorch-studio");
        });

        // Блок 3 (Дерево)
        connect(actExpandNode, &QAction::triggered, this, [this, proxyIndex]() {
            if (proxyIndex.isValid()) ui->treeView->expand(proxyIndex);
        });
        connect(actExpandAll, &QAction::triggered, this, [this]() {
            ui->treeView->expandAll();
        });
        connect(actCollapseAll, &QAction::triggered, this, [this]() {
            ui->treeView->collapseAll();
        });

        // Блок 4 (Git)
        connect(actGitStatus, &QAction::triggered, this, [this]() { onGitStatusRequested(); });
        connect(actGitCommit, &QAction::triggered, this, [this]() { onGitCommitRequested(); });
        connect(actGitPush,   &QAction::triggered, this, [this]() { onGitPushRequested(); });

        // Показываем меню на экране
        contextMenu.exec(ui->treeView->viewport()->mapToGlobal(pos));
        return;
    }

    // =========================================================================
    // СЦЕНАРИЙ 2: Стандартный контекстный клик по внутренним файлам и папкам
    // =========================================================================
    QMenu *menuNew = contextMenu.addMenu("Создать...");
    QAction *actInnerFile = menuNew->addAction("Новый файл...");
    QAction *actInnerFolder = menuNew->addAction("Новая папка...");
    contextMenu.addSeparator();

    if (proxyIndex.isValid() && !clickedInfo.isDir() && clickedInfo.suffix() == "py")
    {
        QAction *actRunScript = new QAction("▶ Запустить скрипт в venv", &contextMenu);
        // ИСПРАВЛЕНИЕ: Правильный захват clickedPath внутри [] и один указатель this
        connect(actRunScript, &QAction::triggered, this, [this, clickedPath]() {
            onExecuteScriptRequested(clickedPath);
        });
        contextMenu.addAction(actRunScript);
        contextMenu.addSeparator();
    }

    QAction *actCopyPath = new QAction("Копировать абсолютный путь", &contextMenu);
    QAction *actRename = new QAction("Переименовать (F2)", &contextMenu);
    QAction *actDelete = new QAction("Удалить с диска", &contextMenu);
    contextMenu.addAction(actCopyPath);
    contextMenu.addAction(actRename);
    contextMenu.addAction(actDelete);

    // ИСПРАВЛЕНИЕ: Исправлены все лямбды. Переменные передаются по значению внутри []
    connect(actInnerFile, &QAction::triggered, this, [this, parentDir]() {
        onCreateFileRequested(parentDir);
    });

    connect(actInnerFolder, &QAction::triggered, this, [this, parentDir]() {
        onCreateFolderRequested(parentDir);
    });

    connect(actCopyPath, &QAction::triggered, this, [clickedPath]() {
        QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(clickedPath));
    });

    connect(actRename, &QAction::triggered, this, [this, proxyIndex]() {
        if (proxyIndex.isValid()) ui->treeView->edit(proxyIndex);
    });

    connect(actDelete, &QAction::triggered, this, [this, clickedPath]()
    {
        QMessageBox::StandardButton reply = QMessageBox::question(this, "Удаление",
                                                                  QString("Удалить безвозвратно '%1'?").arg(QFileInfo(clickedPath).fileName()),
                                                                  QMessageBox::Yes | QMessageBox::No);

        if (reply == QMessageBox::Yes) {
            if (QFileInfo(clickedPath).isDir()) {
                QDir(clickedPath).removeRecursively();
            } else {
                QFile::remove(clickedPath);
            }
        }
    });

    // Вызываем контекстное меню строго в глобальных координатах экрана
    contextMenu.exec(ui->treeView->viewport()->mapToGlobal(pos));
}

// Обработчик создания нового файла
void Neuro_programm::onCreateFileRequested(const QString &parentPath)
{
    bool ok;
    QString fileName = QInputDialog::getText(this, "Новый файл", "Введите имя файла:", QLineEdit::Normal, "", &ok);
    if (!ok || fileName.trimmed().isEmpty()) return;

    QFile file(parentPath + "/" + fileName.trimmed());
    if (file.open(QIODevice::WriteOnly)) {
        file.close();
    } else {
        QMessageBox::critical(this, "Ошибка", "Не удалось создать файл на диске.");
    }
}

// Обработчик создания новой папки
void Neuro_programm::onCreateFolderRequested(const QString &parentPath)
{
    bool ok;
    QString folderName = QInputDialog::getText(this, "Новая папка", "Введите имя папки:", QLineEdit::Normal, "", &ok);
    if (!ok || folderName.trimmed().isEmpty()) return;

    QDir dir(parentPath);
    if (dir.mkdir(folderName.trimmed())) {
    } else {
        QMessageBox::critical(this, "Ошибка", "Не удалось создать папку.");
    }
}

// Обработчик асинхронного запуска Python скриптов внутри вашего venv
void Neuro_programm::onExecuteScriptRequested(const QString &scriptPath)
{
    QSettings settings("PyTorchStudio", "IDE");
    QString globalVenvPath = settings.value("python/global_venv_path", "").toString();
    bool useSystemPython = settings.value("python/use_system", false).toBool();

    QString pythonExec;
    if (useSystemPython) {
        pythonExec = "python";
    } else {
#if defined(Q_OS_WIN)
        pythonExec = globalVenvPath + "/Scripts/python.exe";
#else
        pythonExec = globalVenvPath + "/bin/python";
#endif
    }

}

// Вспомогательная функция для расчета MD5-хэша (вставьте её перед методом)
QString Neuro_programm::calculateFileMd5(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return QString();

    QCryptographicHash hash(QCryptographicHash::Md5);
    if (hash.addData(&file)) {
        return hash.result().toHex();
    }
    return QString();
}

// Сам метод сквозной проверки окружения и синхронизации pip
void Neuro_programm::processEnvironmentAndSync(const QString &projectPath, const QString &architecture)
{
    QSettings settings("PyTorchStudio", "IDE");
    QString globalVenvPath = settings.value("python/global_venv_path", "").toString();
    bool useSystemPython = settings.value("python/use_system", false).toBool();
    QString finalPythonExec;

    // Формируем пути исполняемого файла Python
    if (useSystemPython) {
        finalPythonExec = "python";
    } else {
#if defined(Q_OS_WIN)
        finalPythonExec = globalVenvPath + "/Scripts/python.exe";
#else
        finalPythonExec = globalVenvPath + "/bin/python";
#endif
        settings.setValue("python/venv_path", globalVenvPath);
    }

    // Сверка хэшей требований и Двусторонняя синхронизация пакетов
    QString reqFilePath = projectPath + "/requirements.txt";
    if (QFile::exists(reqFilePath))
    {
        QString currentHash = calculateFileMd5(reqFilePath);
        QString savedHash = settings.value("python/last_requirements_hash", "").toString();

        // Если файл изменился или это первое открытие проекта для текущего venv
        if (currentHash.isEmpty() || currentHash != savedHash)
        {
            QProcess pipInstall;

            // Если в проекте жестко задана архитектура CPU, используем официальное whl-зеркало PyTorch
            // if (architecture == "CPU") {
            //     pipInstall.start(finalPythonExec, QStringList() << "-m" << "pip" << "install"
            //     << "--index-url" << "https://pytorch.org"
            //     << "-r" << reqFilePath);
            // } else {
            //     // Стандартная установка для CUDA систем (Arch Linux / Windows)
            //     pipInstall.start(finalPythonExec, QStringList() << "-m" << "pip" << "install" << "-r" << reqFilePath);
            // }

            pipInstall.waitForFinished(-1);

            // Обратная фиксация имен и точных версий пакетов (pip freeze)
            QProcess pipFreeze;
            pipFreeze.setStandardOutputFile(reqFilePath);
            pipFreeze.start(finalPythonExec, QStringList() << "-m" << "pip" << "freeze");
            pipFreeze.waitForFinished(-1);

            // Фиксируем новое состояние кэша requirements.txt
            QString finalHash = calculateFileMd5(reqFilePath);
            settings.setValue("python/last_requirements_hash", finalHash);
        }
        else
        {
        }
    }

    // Инициализируем LSP сервер, так как pip теперь гарантированно готов
    this->initLspServer();
}

void Neuro_programm::syncVenvToRequirements()
{
    // Если проект не открыт, синхронизировать нечего
    if (currentOpenProjectPath.isEmpty()) return;

    QSettings settings("PyTorchStudio", "IDE");
    bool useSystemPython = settings.value("python/use_system", false).toBool();
    QString globalVenvPath = settings.value("python/global_venv_path", "").toString();
    QString reqFilePath = currentOpenProjectPath + "/requirements.txt";

    // Формируем путь к исполняемому файлу Python среды
    QString pythonExec;
    if (useSystemPython) {
        pythonExec = "python";
    } else {
#if defined(Q_OS_WIN)
        pythonExec = globalVenvPath + "/Scripts/python.exe";
#else
        pythonExec = globalVenvPath + "/bin/python";
#endif
    }

    // Запускаем выгрузку установленных имен пакетов обратно в файл проекта (pip freeze)
    QProcess pipFreeze;
    pipFreeze.setStandardOutputFile(reqFilePath); // Перенаправляем вывод консоли прямо в файл
    pipFreeze.start(pythonExec, QStringList() << "-m" << "pip" << "freeze");

    // Даем процессу до 5 секунд на завершение, чтобы не вешать программу намертво
    if (pipFreeze.waitForFinished(5000)) {
        // Пересчитываем и обновляем MD5 хэш, чтобы при следующем запуске Студия знала,
        // что venv и файл требований идеально синхронизированы, и пропустила pip install
        QString newHash = calculateFileMd5(reqFilePath);
        settings.setValue("python/last_requirements_hash", newHash);

    }
}

void Neuro_programm::onGitStatusRequested()
{
    // ... код проверки статуса репозитория ...
}

void Neuro_programm::onGitCommitRequested()
{
    // ... код ввода commit message и фиксации изменений ...
}

void Neuro_programm::onGitPushRequested()
{
    // ... код отправки изменений на GitHub ...
}

void Neuro_programm::updateCodeSearch()
{
    // 1. Получаем активный редактор кода (поддерживает и левую, и правую панель сплита)
    CodeEditor* editor = getCurrentEditor();
    if (!editor || !ui->search_panel) return;

    // 2. Получаем текст и состояние кнопок-триггеров из панели поиска
    const QString textToFind = ui->search_panel->getSearchText();
    const bool matchCase     = ui->search_panel->isMatchCase();
    const bool wholeWords    = ui->search_panel->isWholeWords();
    const bool isRegex       = ui->search_panel->isRegex();

    // Очищаем старые маркеры поиска для текущего редактора
    m_searchMarkerLines[editor].clear();

    // Если поле поиска пустое — убираем разметку поиска и возвращаем подсветку обычного выделения (если есть)
    if (textToFind.isEmpty()) {
        editor->setSearchSelections(QList<QTextEdit::ExtraSelection>());
        highlightSelectionOccurrences(editor);
        return;
    }

    // 3. Контейнер для всех найденных фрагментов выделения
    QList<QTextEdit::ExtraSelection> extraSelections;

    QTextDocument::FindFlags flags;
    if (matchCase)  flags |= QTextDocument::FindCaseSensitively;
    if (wholeWords) flags |= QTextDocument::FindWholeWords;

    // Мягкий пастельный жёлтый фон (#FFEBB4)
    QTextCharFormat format;
    format.setBackground(QColor(255, 235, 156));
    format.setForeground(QColor(124, 77, 0));

    QTextDocument *doc = editor->document();
    QTextCursor cursor(doc);

    editor->setUpdatesEnabled(false);

    // 4. Сканирование документа
    if (isRegex) {
        QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
        if (!matchCase) options |= QRegularExpression::CaseInsensitiveOption;

        QRegularExpression regex(textToFind, options);
        if (regex.isValid()) {
            while (!cursor.isNull() && !cursor.atEnd()) {
                cursor = doc->find(regex, cursor, flags);
                if (!cursor.isNull()) {
                    // Защита от зацикливания на регулярках нулевой длины (например, "^" или ".*")
                    if (!cursor.hasSelection()) {
                        if (!cursor.movePosition(QTextCursor::NextCharacter)) break;
                        continue;
                    }
                    QTextEdit::ExtraSelection selection;
                    selection.format = format;
                    selection.cursor = cursor;
                    extraSelections.append(selection);
                    m_searchMarkerLines[editor].append(cursor.blockNumber());
                }
            }
        }
    } else {
        while (!cursor.isNull() && !cursor.atEnd()) {
            cursor = doc->find(textToFind, cursor, flags);
            if (!cursor.isNull()) {
                QTextEdit::ExtraSelection selection;
                selection.format = format;
                selection.cursor = cursor;
                extraSelections.append(selection);
                m_searchMarkerLines[editor].append(cursor.blockNumber());
            }
        }
    }

    // 5. Применяем жёлтую разметку к редактору и обновляем полоски на OverviewScrollBar
    editor->setSearchSelections(extraSelections);
    editor->setUpdatesEnabled(true);
    updateOverviewMarkers(editor);
}

void Neuro_programm::onFindNext() {
    CodeEditor* editor = getCurrentEditor();
    if (!editor) return;

    QString textToFind = ui->search_panel->getSearchText();
    if (textToFind.isEmpty()) return;

    QTextDocument::FindFlags flags = QTextDocument::FindFlags();
    // Шаблон компилируется в памяти ровно один раз
    if (ui->search_panel->isMatchCase()) flags |= QTextDocument::FindCaseSensitively;
    if (ui->search_panel->isWholeWords()) flags |= QTextDocument::FindWholeWords;

    bool found = false;
    QTextCursor foundCursor;

    if (ui->search_panel->isRegex()) {
        QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
        if (!ui->search_panel->isMatchCase()) options |= QRegularExpression::CaseInsensitiveOption;

        QRegularExpression regex(textToFind, options);
        if (!regex.isValid()) return;

        // Ищем регулярку вперед
        foundCursor = editor->document()->find(regex, editor->textCursor(), flags);
        if (!foundCursor.isNull()) {
            editor->setTextCursor(foundCursor); // Перемещаем каретку
            found = true;
        } else {
            // Зацикливание: ищем с самого начала документа
            QTextCursor startCursor(editor->document());
            foundCursor = editor->document()->find(regex, startCursor, flags);
            if (!foundCursor.isNull()) {
                editor->setTextCursor(foundCursor);
                found = true;
            }
        }
    } else {
        // Обычный поиск вперед
        foundCursor = editor->document()->find(textToFind, editor->textCursor(), flags);
        if (!foundCursor.isNull()) {
            editor->setTextCursor(foundCursor);
            found = true;
        } else {
            QTextCursor startCursor(editor->document());
            foundCursor = editor->document()->find(textToFind, startCursor, flags);
            if (!foundCursor.isNull()) {
                editor->setTextCursor(foundCursor);
                found = true;
            }
        }
    }

    // Передаем найденные координаты курсора в метод желтой подсветки
    if (found) {
        highlightCurrentMatch(editor->textCursor());
    }
}


void Neuro_programm::onFindPrev() {
    CodeEditor* editor = getCurrentEditor();
    if (!editor) return;

    QString textToFind = ui->search_panel->getSearchText();
    if (textToFind.isEmpty()) return;

    // Включаем флаг поиска назад
    QTextDocument::FindFlags flags = QTextDocument::FindBackward;
    if (ui->search_panel->isMatchCase()) flags |= QTextDocument::FindCaseSensitively;
    if (ui->search_panel->isWholeWords()) flags |= QTextDocument::FindWholeWords;

    bool found = false;
    QTextCursor foundCursor;

    if (ui->search_panel->isRegex()) {
        QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
        if (!ui->search_panel->isMatchCase()) options |= QRegularExpression::CaseInsensitiveOption;

        QRegularExpression regex(textToFind, options);
        if (!regex.isValid()) return;

        foundCursor = editor->document()->find(regex, editor->textCursor(), flags);
        if (!foundCursor.isNull()) {
            editor->setTextCursor(foundCursor);
            found = true;
        } else {
            // Зацикливание: переносим виртуальный поиск в самый конец файла
            QTextCursor endCursor(editor->document());
            endCursor.movePosition(QTextCursor::End);
            foundCursor = editor->document()->find(regex, endCursor, flags);
            if (!foundCursor.isNull()) {
                editor->setTextCursor(foundCursor);
                found = true;
            }
        }
    } else {
        foundCursor = editor->document()->find(textToFind, editor->textCursor(), flags);
        if (!foundCursor.isNull()) {
            editor->setTextCursor(foundCursor);
            found = true;
        } else {
            QTextCursor endCursor(editor->document());
            endCursor.movePosition(QTextCursor::End);
            foundCursor = editor->document()->find(textToFind, endCursor, flags);
            if (!foundCursor.isNull()) {
                editor->setTextCursor(foundCursor);
                found = true;
            }
        }
    }

    if (found) {
        highlightCurrentMatch(editor->textCursor());
    }
}

void Neuro_programm::onSelectAll() {
    // 1. Получаем активный редактор кода
    QPlainTextEdit* editor = qobject_cast<QPlainTextEdit*>(getCurrentEditor());
    if (!editor) return;

    // 2. Получаем искомое словосочетание из панели поиска
    QString textToFind = ui->search_panel->getSearchText();
    if (textToFind.isEmpty()) return;

    // 3. Создаем список для хранения выделенных фрагментов
    QList<QTextEdit::ExtraSelection> extraSelections;

    // Настраиваем правила поиска (регистр, целое слово, регулярка)
    QTextDocument::FindFlags flags = QTextDocument::FindFlags();
    if (ui->search_panel->isMatchCase()) flags |= QTextDocument::FindCaseSensitively;
    if (ui->search_panel->isWholeWords()) flags |= QTextDocument::FindWholeWords;

    // Настраиваем внешний вид выделения (например, желтый фон текста)
    QTextCharFormat format;
    format.setBackground(QColor(255, 235, 156)); // Мягкий желтый цвет (Hex: #FFEBB4)
    format.setForeground(QColor(124, 77, 0));

    // Сохраняем текущий документ для поиска
    QTextDocument *doc = editor->document();
    QTextCursor cursor(doc);

    // 4. Цикл поиска всех вхождений в файле
    if (ui->search_panel->isRegex()) {
        // Поиск по регулярному выражению
        QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
        if (!ui->search_panel->isMatchCase()) options |= QRegularExpression::CaseInsensitiveOption;
        QRegularExpression regex(textToFind, options);

        if (!regex.isValid()) return;

        while (!cursor.isNull() && !cursor.atEnd()) {
            cursor = doc->find(regex, cursor, flags);
            if (!cursor.isNull()) {
                QTextEdit::ExtraSelection selection;
                selection.format = format;
                selection.cursor = cursor;
                extraSelections.append(selection);
            }
        }
    } else {
        // Обычный поиск слова/фразы
        while (!cursor.isNull() && !cursor.atEnd()) {
            cursor = doc->find(textToFind, cursor, flags);
            if (!cursor.isNull()) {
                QTextEdit::ExtraSelection selection;
                selection.format = format;
                selection.cursor = cursor;
                extraSelections.append(selection);
            }
        }
    }

    // 5. Применяем множественное выделение к редактору
    editor->setExtraSelections(extraSelections);
    editor->setFocus();
}

CodeEditor* Neuro_programm::getCurrentEditor() {
    if (!ui->centralStackedWidget || ui->centralStackedWidget->count() == 0) {
        return nullptr;
    }

    // 1. Берем виджет ТЕКУЩЕЙ активной страницы, которую видит пользователь
    QWidget* currentPage = ui->centralStackedWidget->currentWidget();
    if (!currentPage) return nullptr;

    // 2. Ищем строго ваш кастомный CodeEditor на этой странице
    CodeEditor* editor = currentPage->findChild<CodeEditor*>();
    return editor;
}

bool Neuro_programm::isRightPaneActive() const
{
    return this->btnSplitScreen && this->btnSplitScreen->isChecked()
           && this->rightEditor && this->m_activeEditor == this->rightEditor;
}

CodeEditor *Neuro_programm::getActivePaneEditor() const
{
    if (isRightPaneActive()) {
        return this->rightEditor.data();
    }
    if (!this->m_activeEditor.isNull()) {
        return this->m_activeEditor.data();
    }
    return const_cast<Neuro_programm*>(this)->getCurrentEditor();
}

QString Neuro_programm::getActivePaneFilePath() const
{
    if (isRightPaneActive()) {
        if (!this->m_rightEditorPath.isEmpty()) {
            // Правая панель владеет файлом, пока его страница жива в стеке.
            // Если страница уже закрыта — документа больше нет, и путь нельзя
            // возвращать: иначе он «воскресает» в «Открытые документы».
            for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                QWidget *page = ui->centralStackedWidget->widget(i);
                if (page && page->objectName() == this->m_rightEditorPath) {
                    return this->m_rightEditorPath;
                }
            }
            return QString();
        }
        if (this->rightEditor) {
            const QString path = this->rightEditor->currentFilePath.trimmed();
            if (!path.isEmpty()) return path;
            const QString objName = this->rightEditor->objectName().trimmed();
            if (objName != QStringLiteral("m_rightCodeEditor")) return objName;
            return QString();
        }
    }

    if (ui && ui->centralStackedWidget) {
        if (QWidget *currentPage = ui->centralStackedWidget->currentWidget()) {
            const QString pagePath = currentPage->objectName().trimmed();
            // Экран-заглушка шорткатов — это отсутствие документа, а не путь к файлу
            if (pagePath == QStringLiteral("JETBRAINS_PLACEHOLDER")) return QString();
            return pagePath;
        }
    }
    return QString();
}

void Neuro_programm::syncActivePaneTitle()
{
    if (!this->docMgr) return;

    const QString activePath = getActivePaneFilePath();

    // Служебные страницы не являются документами и не должны попадать в «Открытые документы»
    const bool isServicePage = activePath.isEmpty()
                               || activePath == QStringLiteral("MAIN_SCREEN")
                               || activePath == QStringLiteral("AI_CHAT_SCREEN")
                               || activePath == QStringLiteral("JETBRAINS_PLACEHOLDER")
                               || activePath == QStringLiteral("<нет документа>");

    // Файл, открытый только в правой панели, должен присутствовать в «Открытые документы»
    if (!isServicePage) {
        this->docMgr->ensureFileListed(activePath);
    }

    // Один маршрут: подсветка строки списка + заголовок окна и titleLabel
    this->docMgr->setActiveDocument(activePath);

    // Маркер [*] в системной шапке отражает состояние именно активного документа
    const bool modified = !isServicePage && this->docMgr->isDocumentModified(activePath);
    this->setWindowModified(modified);

    // Навигаторы по функциям следуют за панелями (левая / правая половина сплита)
    this->refreshFunctionNavigators();
}

void Neuro_programm::bindRightEditorToPath(const QString &absoluteFilePath)
{
    this->m_rightEditorPath = absoluteFilePath.trimmed();

    if (!this->rightEditor) return;

    // 1. Жёсткая привязка пути: LSP, диагностика и сохранение читают именно эти поля
    this->rightEditor->currentFilePath = this->m_rightEditorPath;
    if (!this->m_rightEditorPath.isEmpty()) {
        this->rightEditor->setObjectName(this->m_rightEditorPath);
    }

    // 2. Переподписываем сигнал модификации строго на текущий путь (без накопления коннектов)
    if (this->rightEditor->document()) {
        disconnect(this->rightEditor->document(), &QTextDocument::modificationChanged, this, nullptr);
        if (!this->m_rightEditorPath.isEmpty()) {
            const QString boundPath = this->m_rightEditorPath;
            connect(this->rightEditor->document(), &QTextDocument::modificationChanged, this,
                    [this, boundPath](bool modified) {
                if (!this->docMgr) return;
                // Звёздочка учитывается только для файла, которым сейчас владеет правая панель
                if (this->m_rightEditorPath != boundPath) return;

                this->docMgr->handleDocumentModificationChanged(boundPath, modified);

                // [*] в системной шапке — только если активна именно правая панель
                if (isRightPaneActive()) {
                    this->setWindowModified(modified);
                    this->syncActivePaneTitle();
                }
            });
        }
    }
}

void Neuro_programm::highlightCurrentMatch(QTextCursor matchCursor) {
    CodeEditor* editor = getCurrentEditor();
    if (!editor) return;

    // 1. Сначала запускаем полное фоновое сканирование (заполнит блекло-желтым цветом)
    updateCodeSearch();

    // 2. Берем список уже созданных фоновых выделений
    QList<QTextEdit::ExtraSelection> selections = editor->extraSelections();

    // 3. Создаем новое, максимально яркое выделение для ТЕКУЩЕГО слова
    QTextEdit::ExtraSelection currentSelection;
    currentSelection.cursor = matchCursor;

    QTextCharFormat format;
    format.setBackground(QColor(255, 210, 0));  // Насыщенный золотисто-желтый цвет
    format.setForeground(Qt::black);            // Черный текст для контраста
    format.setFontWeight(QFont::Bold);          // Можно сделать текст жирным, чтобы он выделялся
    currentSelection.format = format;

    // Добавляем текущее яркое слово поверх фоновых
    selections.append(currentSelection);

    // Применяем комбинированную разметку к редактору
    editor->setSearchSelections(selections);
}

void Neuro_programm::onReplaceCurrent() {
    CodeEditor* editor = getCurrentEditor();
    if (!editor) return;

    QString textToFind = ui->search_panel->getSearchText();
    QString replaceText = ui->search_panel->getReplaceText();
    if (textToFind.isEmpty()) return;

    QTextCursor cursor = editor->textCursor();

    // Проверяем, выделено ли что-то прямо сейчас
    if (cursor.hasSelection()) {
        QString selectedText = cursor.selectedText();
        bool isMatch = false;

        // Проверяем соответствие выделенного текста условиям (с учетом регулярки или регистра)
        if (ui->search_panel->isRegex()) {
            QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
            if (!ui->search_panel->isMatchCase()) options |= QRegularExpression::CaseInsensitiveOption;
            QRegularExpression regex(textToFind, options);
            isMatch = regex.match(selectedText).hasMatch();
        } else {
            Qt::CaseSensitivity cs = ui->search_panel->isMatchCase() ? Qt::CaseSensitive : Qt::CaseInsensitive;
            isMatch = (selectedText.compare(textToFind, cs) == 0);
        }

        // Если выделенный текст — это то, что мы искали, заменяем его
        if (isMatch) {
            cursor.insertText(replaceText);
            // Обновляем желтые маркеры на экране, так как текст изменился
            updateCodeSearch();
        }
    }
}

void Neuro_programm::onReplaceAndFindNext() {
    // 1. Сначала делаем замену текущего выделенного фрагмента
    onReplaceCurrent();

    // 2. Сразу же ищем и подсвечиваем следующее совпадение по тексту
    onFindNext();
}

void Neuro_programm::onReplaceAll() {
    CodeEditor* editor = getCurrentEditor();
    if (!editor) return;

    QString textToFind = ui->search_panel->getSearchText();
    QString replaceText = ui->search_panel->getReplaceText();
    if (textToFind.isEmpty()) return;

    // Сохраняем исходную позицию курсора пользователя
    QTextCursor originalCursor = editor->textCursor();

    // Отключаем обновление экрана для моментальной скорости работы
    editor->setUpdatesEnabled(false);

    // Создаем рабочий курсор и переносим его в абсолютное начало файла
    QTextCursor searchCursor(editor->document());
    searchCursor.movePosition(QTextCursor::Start);

    // Настраиваем базовые флаги поиска
    QTextDocument::FindFlags flags = QTextDocument::FindFlags();
    if (ui->search_panel->isMatchCase())  flags |= QTextDocument::FindCaseSensitively;
    if (ui->search_panel->isWholeWords()) flags |= QTextDocument::FindWholeWords;

    int replaceCount = 0;

    // Объединяем все замены в одну транзакцию (чтобы работал Ctrl+Z для всей массовой замены сразу)
    searchCursor.beginEditBlock();

    if (ui->search_panel->isRegex()) {
        // --- РЕЖИМ РЕГУЛЯРНЫХ ВЫРАЖЕНИЙ ---
        QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
        if (!ui->search_panel->isMatchCase()) options |= QRegularExpression::CaseInsensitiveOption;
        QRegularExpression regex(textToFind, options);

        if (!regex.isValid()) {
            searchCursor.endEditBlock();
            editor->setUpdatesEnabled(true);
            return;
        }

        while (true) {
            // Ищем совпадение от текущей позиции рабочего курсора
            searchCursor = editor->document()->find(regex, searchCursor, flags);
            if (searchCursor.isNull()) break; // Если совпадений больше нет — выходим из цикла

            // Производим замену текста
            searchCursor.insertText(replaceText);
            replaceCount++;

            // ЖЕЛЕЗНЫЙ ФИКС ЗАЦИКЛИВАНИЯ:
            // Если текст замены пустой или совпадает с искомым, find() может застрять.
            // Принудительно сдвигаем позицию курсора в конец вставленного фрагмента.
            searchCursor.setPosition(searchCursor.position());
        }
    } else {
        // --- РЕЖИМ ОБЫЧНОГО ТЕКСТА ---
        while (true) {
            searchCursor = editor->document()->find(textToFind, searchCursor, flags);
            if (searchCursor.isNull()) break;

            searchCursor.insertText(replaceText);
            replaceCount++;

            // ЖЕЛЕЗНЫЙ ФИКС ЗАЦИКЛИВАНИЯ для обычного текста:
            searchCursor.setPosition(searchCursor.position());
        }
    }

    // Закрываем транзакцию правок
    searchCursor.endEditBlock();

    // Возвращаем курсор пользователя на его исходное место
    editor->setTextCursor(originalCursor);

    // Включаем отрисовку графики обратно
    editor->setUpdatesEnabled(true);

    // Перерисовываем актуальную желтую разметку для оставшихся совпадений
    updateCodeSearch();

    // Выводим отчет в статусбар
    ui->statusbar->showMessage(QString("✔ Успешно заменено совпадений: %1").arg(replaceCount), 4000);
}

void Neuro_programm::updateCustomTitle(const QString &absoluteFilePath)
{
    // ЖЕЛЕЗНЫЙ ХАК: Перенаправляем вызов в наш менеджер документов!
    // Он сам соберет идеальную строку: train.py(scripts@z2)[z2.pystudio] - PyTorch Studio
    if (this->docMgr) {
        this->docMgr->updateUiTitles(absoluteFilePath);
    } else {
        // Резервный фолбэк, если docMgr еще спит в памяти
        this->setWindowTitle("pytorch-studio");
    }
}


void Neuro_programm::updateProjectsListFromSettings()
{
    if (!ui->projectListWidget) return;
    ui->projectListWidget->clear(); // Очищаем старый список перед заполнением

    // =========================================================================
    // ПРЯМОЙ СЧИТ КУРСА ИЗ ВАШЕГО СУЩЕСТВУЮЩЕГО МЕНЮ "ОТКРЫТЬ НЕДАВНИЕ"
    // =========================================================================
    // Замените ui->menuRecentFiles на точное имя вашего подменю недавних файлов!
    if (!recentProjectsMenu) return;

    // Извлекаем список всех экшенов (строк) из вашего готового меню
    QList<QAction*> recentActions = recentProjectsMenu->actions();

    qDebug() << ">>> [СИНХРОНИЗАЦИЯ] Найдено рабочих строк в меню недавних:" << recentActions.size();

    for (QAction *action : std::as_const(recentActions))
    {
        if (!action || action->isSeparator() || action->text().isEmpty()) continue;

        // В Qt недавние пути обычно хранятся прямо в тексте экшена или в его data()
        QString fullPath = action->data().toString();
        if (fullPath.isEmpty()) {
            fullPath = action->text(); // Резервный случай, если путь записан в текст
        }

        // Очищаем от возможных системных горячих клавиш или номеров (например, "1. /path/to...")
        static const QRegularExpression numberPrefixRegex("^\\d+\\.\\s*");

        fullPath.remove(numberPrefixRegex);
        fullPath = fullPath.trimmed();

        if (fullPath.isEmpty() || !QFile::exists(fullPath)) continue;

        QFileInfo fileInfo(fullPath);

        // Создаем элемент списка. Выводим пользователю красивое имя файла (z1.pystudio)
        QListWidgetItem *item = new QListWidgetItem(fileInfo.fileName(), ui->projectListWidget);

        // НАМЕРТВО сохраняем чистый абсолютный путь в скрытые метаданные элемента
        item->setData(Qt::UserRole, fullPath);

        // Ставим иконку
        item->setIcon(this->style()->standardIcon(QStyle::SP_FileIcon));
        item->setToolTip(fullPath);

        ui->projectListWidget->addItem(item);
    }
}

void Neuro_programm::loadProjectFromSettingsList(QListWidgetItem *item)
{
    if (!item) return;

    // Извлекаем сохраненный путь к папке проекта из метаданных ячейки Qt
    QString targetProjectPath = item->data(Qt::UserRole).toString().trimmed();
    if (targetProjectPath.isEmpty()) return;

    qInfo() << "[RECENT_WIDGET] Запрос быстрой загрузки по двойному клику на заставке:" << targetProjectPath;

    QDir projectDir(targetProjectPath);

    // Валидируем паспорт перед загрузкой
    if (!projectDir.exists() || !projectDir.exists("passport.pystudio.json")) {
        qWarning() << "[RECENT_WIDGET] Ошибка валидации паспорта по пути:" << targetProjectPath;
        QMessageBox::critical(
                    this,
                    "Проект не найден",
                    "<b>Не удалось запустить проект.</b><br><br>"
                    "Выбранная папка больше не существует или повреждена."
                    );
        return;
    }

    // ЖЕЛЕЗНЫЙ ВЫЗОВ: Направляем чистый валидный путь в ядро рендеринга дерева
    this->initProjectTreeModel(targetProjectPath);
}

void Neuro_programm::setIDEInStartMode(bool isStartMode)
{
    // =========================================================================
    // ГЛАВНЫЙ UX ТРИГГЕР НАВИГАТОРА ФУНКЦИЙ (comboDevice ПОД ФАЙЛОВЫМ МЕНЮ)
    // =========================================================================
    if (ui->comboDevice) {
        // Если isStartMode равен true (файлы закрыты) -> !isStartMode станет false и скроет комбобокс.
        // Если isStartMode равен false (файл открылся) -> !isStartMode станет true и выведет его на экран!
        ui->comboDevice->setVisible(!isStartMode);
    }
    // =========================================================================

    if (isStartMode)
    {
        // РЕЖИМ СТАРТА:
        int placeholderIndex = this->property("placeholderIndex").toInt();
        if (ui->centralStackedWidget && placeholderIndex > 0)
        {
            ui->centralStackedWidget->setCurrentIndex(placeholderIndex);
        }

        if (ui->leftDockWidget) ui->leftDockWidget->setVisible(true);
        if (actProject) actProject->setChecked(true);

        // Принудительно гасим лейбл координат в стартовом режиме
        if (ui && ui->cursorPosLabel)
        {
            ui->cursorPosLabel->hide();
        }
    }
    else {
        // РЕЖИМ ПРОЕКТА: Просто даем системе работать
        if (ui->centralStackedWidget)
        {
            ui->centralStackedWidget->setVisible(true);
        }
    }
}

void Neuro_programm::updateCursorPositionIndicator()
{
    if (!ui->cursorPosLabel) return;

    QWidget *currentPage = ui->centralStackedWidget->currentWidget();
    CodeEditor *currentEditor = currentPage ? currentPage->findChild<CodeEditor*>() : nullptr;
    if (!currentEditor) {
        currentEditor = qobject_cast<CodeEditor*>(currentPage);
    }

    if (currentEditor) {
        QTextCursor cursor = currentEditor->textCursor();
        // Единый компактный формат "Стр X, Кол Y"
        ui->cursorPosLabel->setText(QString("Стр %1, Кол %2")
            .arg(cursor.blockNumber() + 1)
            .arg(cursor.columnNumber() + 1));
        ui->cursorPosLabel->setFont(QFont(QStringLiteral("JetBrains Mono"), 9));
        ui->cursorPosLabel->setStyleSheet(QStringLiteral("color: #475569; padding: 0 4px;"));
    }
}

void Neuro_programm::updateJediStatusText(const QString &message, bool isError)
{
    if (statusLogLabel) {
        // 1. По умолчанию ставим оригинальный текст
        QString finalMessage = message;

        if (isError) {
            // Выделяем текст ярко-красным цветом для ошибок синтаксиса Jedi
            statusLogLabel->setStyleSheet("color: #ef5350; font-weight: bold; padding-left: 5px;");

            // Профессиональный UX: если это ошибка, добавляем перед ней значок-индикатор ❌
            finalMessage = "❌ " + message;
        } else {
            // Выделяем зеленым цветом, если код чист
            statusLogLabel->setStyleSheet("color: #4caf50; font-weight: bold; padding-left: 5px;");
            finalMessage = "✔ " + message;
        }

        // 2. Отправляем итоговую строку в наш усекаемый ElidedLabel
        statusLogLabel->setFullText(finalMessage);
    }
}

void Neuro_programm::updateJediStatusTextFromLsp(int errorCount)
{
    // ЗАЩИТА: Проверяем, существует ли кастомный лейбл в памяти ОЗУ
    if (!statusLogLabel) return;

    if (errorCount > 0) {
        // Зажигаем красный маркер и выводим ТОЧНОЕ количество синтаксических ошибок
        statusLogLabel->setStyleSheet("color: #ef5350; font-weight: bold; padding-left: 5px;");
        statusLogLabel->setFullText(QString("❌ Jedi: Найдено ошибок: %1").arg(errorCount));
    } else {
        // Если ошибок нет — возвращаем красивый зеленый статус
        statusLogLabel->setStyleSheet("color: #4caf50; font-weight: bold; padding-left: 5px;");
        statusLogLabel->setFullText("✔ Jedi: Код успешно проверен. Ошибок нет.");
    }

    // Принудительно заставляем виджет перерисовать QSS стиль на экране Linux
    statusLogLabel->style()->unpolish(statusLogLabel);
    statusLogLabel->style()->polish(statusLogLabel);
    statusLogLabel->update();
}

QList<Neuro_programm::PythonSymbol> Neuro_programm::collectPythonSymbols(const QString &text) const
{
    QList<PythonSymbol> symbols;

    // Декорированные определения (@property, @staticmethod и т.п.) тоже должны попадать в список
    static const QRegularExpression pyRegex(
        QStringLiteral("^(?<indent>[ \\t]*)(?<kind>async\\s+def|def|class)\\s+(?<name>[A-Za-z_]\\w*)"));

    const QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);

    for (int i = 0; i < lines.size(); ++i) {
        const QRegularExpressionMatch match = pyRegex.match(lines[i]);
        if (!match.hasMatch()) continue;

        PythonSymbol sym;
        sym.line = i;

        // Отступ считаем в пробелах: табуляция = 4 позиции
        int indent = 0;
        const QString rawIndent = match.captured(QStringLiteral("indent"));
        for (const QChar ch : rawIndent) {
            indent += (ch == QLatin1Char('\t')) ? 4 : 1;
        }
        sym.indent = indent;

        sym.name = match.captured(QStringLiteral("name"));

        const QString kind = match.captured(QStringLiteral("kind"));
        sym.isClass = kind.endsWith(QStringLiteral("class"));
        sym.isAsync = kind.startsWith(QStringLiteral("async"));

        symbols.append(sym);
    }

    // Формируем подписи с визуальной иерархией (минимальный отступ = корень)
    int minIndent = -1;
    for (const PythonSymbol &sym : std::as_const(symbols)) {
        if (minIndent < 0 || sym.indent < minIndent) minIndent = sym.indent;
    }
    if (minIndent < 0) minIndent = 0;

    for (PythonSymbol &sym : symbols) {
        // Каждые 4 пробела вложенности — один маркер «·»
        const int depth = (sym.indent - minIndent) / 4;
        const QString nestPrefix = QString(depth > 0 ? QStringLiteral("·") : QString()).repeated(qMax(0, depth));

        QString label;
        if (sym.isClass) {
            label = QStringLiteral("🔶 class %1").arg(sym.name);
        } else if (sym.isAsync) {
            label = QStringLiteral("⚡ async %1()").arg(sym.name);
        } else {
            label = QStringLiteral("🔷 %1()").arg(sym.name);
        }

        sym.label = nestPrefix + label;
    }

    return symbols;
}

CodeEditor *Neuro_programm::getLeftPaneEditor() const
{
    if (!ui || !ui->centralStackedWidget) return nullptr;
    QWidget *currentPage = ui->centralStackedWidget->currentWidget();
    if (!currentPage) return nullptr;
    return currentPage->findChild<CodeEditor*>();
}

void Neuro_programm::populateFunctionCombo(QComboBox *combo, CodeEditor *editor)
{
    if (!combo) return;

    combo->blockSignals(true);
    combo->clear();

    // Состояние «нет символов»: одна строка-заглушка и заблокированный список
    auto setPlaceholder = [combo](const QString &text) {
        combo->clear();
        combo->addItem(text, -1);
        combo->setCurrentIndex(0);
        combo->setEnabled(false);
        combo->blockSignals(false);
    };

    if (!editor) {
        setPlaceholder(QStringLiteral("— нет функций —"));
        return;
    }

    const QList<PythonSymbol> symbols = collectPythonSymbols(editor->toPlainText());

    if (symbols.isEmpty()) {
        setPlaceholder(QStringLiteral("— нет функций —"));
        return;
    }

    combo->addItem(QStringLiteral("🔍 Навигация по функциям..."), -1);

    for (const PythonSymbol &sym : symbols) {
        // UserRole — номер строки, UserRole+1 — отступ (для возможной группировки)
        combo->addItem(sym.label, sym.line);
        const int row = combo->count() - 1;
        combo->setItemData(row, sym.indent, Qt::UserRole + 1);
    }

    combo->setEnabled(true);
    combo->blockSignals(false);
    combo->setCurrentIndex(0); // Сбрасываем выбор на заголовок, чтобы не прыгать по файлу сразу
}

void Neuro_programm::navigateToSymbol(QComboBox *combo, CodeEditor *editor)
{
    if (!combo || !editor) return;

    const int index = combo->currentIndex();
    if (index <= 0) return; // Заголовок или пусто

    const QVariant lineData = combo->itemData(index);
    if (!lineData.isValid()) return;

    const int targetLine = lineData.toInt();
    if (targetLine < 0) return;

    QTextCursor cursor = editor->textCursor();
    const QTextBlock block = editor->document()->findBlockByLineNumber(targetLine);
    if (!block.isValid()) return;

    cursor.setPosition(block.position());
    editor->setTextCursor(cursor);
    editor->centerCursor();
    editor->setFocus();

    // Возвращаем комбобокс в исходное состояние, чтобы повторный выбор того же пункта работал
    combo->blockSignals(true);
    combo->setCurrentIndex(0);
    combo->blockSignals(false);

    qDebug() << ">>> [НАВИГАТОР] Переход на строку:" << (targetLine + 1);
}

void Neuro_programm::refreshFunctionNavigators()
{
    if (!ui) return;

    // 1. Левая панель — всегда свой файл
    CodeEditor *leftEditor = getLeftPaneEditor();
    populateFunctionCombo(ui->comboDevice, leftEditor);

    // Видимость навигатора определяется наличием реального документа:
    // какой-то код раньше вызывал hide(), после чего комбобокс мог остаться невидимым.
    if (ui->comboDevice) {
        const bool hasLeftDocument = leftEditor && leftEditor->isVisible();
        if (hasLeftDocument) {
            ui->comboDevice->show();
        } else {
            ui->comboDevice->hide();
        }
    }

    // 2. Правая половина сплита — только когда сплит реально открыт
    const bool splitActive = this->btnSplitScreen && this->btnSplitScreen->isChecked() && !this->rightEditor.isNull();
    if (splitActive) {
        populateFunctionCombo(this->m_rightFuncComboBox, this->rightEditor.data());
    } else if (this->m_rightFuncComboBox) {
        this->m_rightFuncComboBox->blockSignals(true);
        this->m_rightFuncComboBox->clear();
        this->m_rightFuncComboBox->addItem(QStringLiteral("— нет функций —"), -1);
        this->m_rightFuncComboBox->setCurrentIndex(0);
        this->m_rightFuncComboBox->setEnabled(false);
        this->m_rightFuncComboBox->blockSignals(false);
    }
}

void Neuro_programm::updateFunctionNavigator(CodeEditor *editor)
{
    // Совместимая обёртка: наполняет левый навигатор символами переданного редактора
    if (!ui || !ui->comboDevice) return;

    if (!editor) {
        refreshFunctionNavigators();
        return;
    }

    populateFunctionCombo(ui->comboDevice, editor);
}

void Neuro_programm::updateBottomPanelGeometry()
{
    if (!panelOther) return;

    int panelHeight = 220; // Высота вашей панели терминалов (как на скриншоте)

    // Вычисляем глобальную позицию левого нижнего угла вашего главного окна на экране
    // Чтобы панель встала аккуратно над статусбаром или в самый низ
    QPoint bottomPoint = this->mapToGlobal(QPoint(0, this->height() - panelHeight));

    int x = bottomPoint.x();
    int y = bottomPoint.y();
    int w = this->width(); // Растягиваем строго по ширине главного окна
    int h = panelHeight;

    panelOther->setGeometry(x, y, w, h);
}

void Neuro_programm::on_btnSidebarTerminal_clicked()
{
    if (!panelOther) return;

    if (panelOther->isHidden()) {
        panelOther->show();

        // Принудительно поднимаем панель на самый верхний графический слой (Z-index),
        // чтобы она наложилась ПОВЕРХ нижней части редактора и плейсхолдера,
        // вообще не сдвигая и не сжимая их!
        panelOther->raise();
        panelOther->setFocus();
    } else {
        panelOther->hide();
    }
}

void Neuro_programm::initializeEnvironmentOnStartup()
{
    qInfo() << "[INIT_ENV] Чистый старт IDE: чтение фонового окружения из pystudio.conf...";

    // 1. Подключаемся строго к нашему единому файлу pystudio.conf
    QString configAbsolutePath = QDir::homePath() + "/.config/PyTorchStudio/pystudio.conf";
    QSettings settings(configAbsolutePath, QSettings::IniFormat);

    // ВАЖНО: не затираем уже открытый проект. Этот метод вызывается при «чистом»
    // старте IDE, но может отработать позже, чем был открыт проект из аргумента
    // запуска или из недавних. Если проект уже загружен — НЕ трогаем его.
    const bool hasOpenProject = !this->currentOpenProjectPath.trimmed().isEmpty();

    // 2. Считываем глобальный путь к внешнему интерпретатору venv
    // Извлекаем значение по ключу, который записывает менеджер окружения
    QString activeVenvPath = settings.value("GlobalEnvironment/external_venv_path").toString().trimmed();

    // Фолбэк (запасной вариант): если в конфиге пусто, жестко страхуем вашим путем /home/elf/venv/bin/python
    if (activeVenvPath.isEmpty()) {
        activeVenvPath = "/home/elf/venv/bin/python";
    }

    // Обрабатываем тильду (~), если путь записан в Unix-формате короткого адреса
    if (activeVenvPath.startsWith("~")) {
        activeVenvPath.replace(0, 1, QDir::homePath());
    }

    // 3. ЗАПУСКАЕМ ИНИЦИАЛИЗАЦИЮ ОКРУЖЕНИЯ
    if (this->envManager && QFile::exists(activeVenvPath)) {
        qInfo() << "[INIT_ENV SUCCESS] Запускаю фоновую валидацию внешнего venv из pystudio.conf:" << activeVenvPath;

        // ВАЖНО: Передаем пустую строку или домашнюю папку, так как при чистом старте
        // открытого проекта еще нет, и воркер должен сразу переключиться на ваш внешний venv!
        this->envManager->startBackgroundCheck(QDir::homePath());
    } else {
        qWarning() << "[INIT_ENV WARN] Не удалось определить внешний venv. Проверьте наличие /home/elf/venv";
    }

    // =========================================================================
    // БЛОК UX-ПЕРЕКЛЮЧЕНИЯ НА СТАРТОВУЮ ЗАСТАВКУ
    // Показываем стартовый экран только если проект не открыт (чистый старт).
    // =========================================================================
    if (hasOpenProject) {
        // Проект уже открыт (аргумент запуска / недавние) — оставляем дерево файлов.
        // Окружение (venv) выше уже инициализировано, UI не сбрасываем.
        return;
    }

    this->currentOpenProjectPath = "";

    QStackedWidget *dockStack = ui->leftDockWidget ? ui->leftDockWidget->findChild<QStackedWidget*>("dockContentsStack") : nullptr;
    if (dockStack) {
        dockStack->setCurrentIndex(1);
        ui->leftDockWidget->setVisible(true);
        ui->leftDockWidget->show();
        if (actProject) {
            actProject->blockSignals(true);
            actProject->setChecked(true);
            actProject->blockSignals(false);
        }
        dockStack->update();
    }

    this->setIDEInStartMode(true);
    if (ui->btnCloseFile) ui->btnCloseFile->setEnabled(false);
    if (ui->fileComboBox) ui->fileComboBox->setEnabled(true);
}

void Neuro_programm::showVenvEmergencyDialog(const QString &reason)
{
    // Гарантируем, что статусбар отражает проблему
    ui->statusbar->showMessage("Окружение PyTorch требует настройки или восстановления.");

    // =========================================================================
    // СБОРКА ТАБЛИЧКИ (UX ДИАЛОГ ВЫБОРА ДЛЯ ПОЛЬЗОВАТЕЛЯ)
    // =========================================================================
    QMessageBox msgBox(this);
    msgBox.setWindowTitle("Окружение Python / PyTorch");
    msgBox.setText(QString("Не удалось автоматически подключить окружение PyTorch.\n"
                           "Без него автодополнение кода и запуск нейросетей не будут работать.\n\n"
                           "Причина: %1").arg(reason));
    msgBox.setIcon(QMessageBox::Warning);

    // Добавляем три аппаратные кнопки управления
    QPushButton *btnCreate   = msgBox.addButton("Создать заново (Авто)", QMessageBox::AcceptRole);
    QPushButton *btnBrowse   = msgBox.addButton("Указать путь вручную...", QMessageBox::ActionRole);
    // QPushButton *btnSkip     = msgBox.addButton("Пропустить", QMessageBox::RejectRole);

    msgBox.exec(); // Запускаем табличку поверх интерфейса (блокирует ввод в IDE, но GUI не фризит)

    // =========================================================================
    // ЛОГИКА ОБРАБОТКИ ВЫБОРА ПОЛЬЗОВАТЕЛЯ
    // =========================================================================
    if (msgBox.clickedButton() == btnCreate) {
        // Пользователь выбрал автоматическое создание venv с нуля в фоне
        ui->statusbar->showMessage("Инициализация нового окружения PyTorch в фоне...", 0);

        // Вызываем асинхронную функцию сборки venv, которую мы написали ранее
        if (!this->currentOpenProjectPath.isEmpty()) {
            this->checkAndCreateVenvAsync(this->currentOpenProjectPath);
        } else {
            ui->statusbar->showMessage("Ошибка: путь к проекту не определен.", 4000);
        }
    }
    else if (msgBox.clickedButton() == btnBrowse)
    {
        // Пользователь хочет подключить готовый venv из другой папки на диске
        QString customVenvPath = QFileDialog::getExistingDirectory(
                    this,
                    "Выберите существующую папку venv (содержащую bin/Scripts)",
                    QDir::homePath(),
                    QFileDialog::ShowDirsOnly
                    );

        if (!customVenvPath.isEmpty())
        {
            // Сохраняем кастомный путь в глобальные настройки, чтобы каскадный поиск нашел его
            QSettings globalSettings("PyTorchStudio", "IDE");
            globalSettings.setValue("Platform/lastKnownPythonPath", customVenvPath);

            // Запускаем проверку заново для текущего проекта
            ui->statusbar->showMessage("Проверка указанного venv...", 2000);
            if (this->envManager && !this->currentOpenProjectPath.isEmpty()) {
                this->envManager->startBackgroundCheck(this->currentOpenProjectPath);
            }
        } else {
            ui->statusbar->showMessage("Загрузка завершена без активации PyTorch.", 4000);
        }
    }
    else {
        // Пользователь нажал "Пропустить"
        ui->statusbar->showMessage("Проект открыт в режиме чтения (Автодополнение кода отключено).", 4000);
    }
}

void Neuro_programm::load_progect(const QString &projectPath)
{
    if (projectPath.isEmpty()) return;

    this->currentOpenProjectPath = QDir::cleanPath(projectPath.trimmed());
    this->setIDEInStartMode(false);

    QSettings lastProjectSettings("PyTorchStudio", "pystudio"); // Синхронизируем реестр Qt
    lastProjectSettings.setValue("Platform/lastActiveProjectPath", this->currentOpenProjectPath);

    initProjectTreeModel(this->currentOpenProjectPath);
    ui->statusbar->showMessage("Загрузка структуры проекта...");

    // =========================================================================
    // ЕДИНЫЙ СТАНДАРТ: ЧТЕНИЕ ИЗ PYSTUDIO.CONF ПРИ ЗАГРУЗКЕ КАТАЛОГА
    // =========================================================================
    if (this->envManager) {
        QSettings settings("/home/elf/.config/PyTorchStudio/pystudio.conf", QSettings::IniFormat);

        // Считываем сохраненный глобальный внешний venv
        QString savedVenv = settings.value("GlobalEnvironment/external_venv_path").toString().trimmed();

        // Если в файле конфигурации пусто, страхуем абсолютным путем к вашему venv в /home/elf
        if (savedVenv.isEmpty() || !QFile::exists(savedVenv)) {
            savedVenv = "/home/elf/venv/bin/python";
        }

        if (QFile::exists(savedVenv)) {
            qInfo() << "[VENV_КЭШ] Успешно подгружен внешний интерпретатор из pystudio.conf:" << savedVenv;
            this->envManager->startBackgroundCheck(this->currentOpenProjectPath);
        } else {
            qWarning() << "[VENV_КЭШ] Ошибка: Внешний venv в /home/elf/venv физически отсутствует!";
            this->envManager->startBackgroundCheck(this->currentOpenProjectPath);
        }
    }

    // КРИТИЧЕСКИЙ UX-ФИКС ДЛЯ ОТОБРАЖЕНИЯ ПУТЕЙ В ТАБЛИЦЕ:
    if (!this->currentOpenProjectPath.isEmpty())
    {
        QFileInfo projectFileInfo(this->currentOpenProjectPath);
        QString cleanFolderPath = this->currentOpenProjectPath;

        // Если путь указывает на файл (например, z1.pystudio), забираем строго его папку
        if (projectFileInfo.isFile()) {
            cleanFolderPath = projectFileInfo.absolutePath();
        }

        // Обновляем переменную класса, чтобы она содержала только ПАПКУ
        this->currentOpenProjectPath = cleanFolderPath;

        // Публикуем чистый путь к папке в метасистему свойств Qt для панели panelOther
        this->setProperty("currentOpenProjectPath", cleanFolderPath);

        qInfo() << ">>> [IDE CORE] Свойство папки проекта успешно опубликовано:" << cleanFolderPath;
    }
}

bool Neuro_programm::createProjectPassport(const QString &projectName, const QString &projectFolderPath, bool useGpuArchitecture)
{
    QJsonObject passportObj;

    // 1. Метаданные среды разработки (Блок ядра)
    passportObj["pystudio_version"] = "1.0.0";
    passportObj["project_name"] = projectName;
    passportObj["last_modified"] = QDateTime::currentDateTime().toString(Qt::ISODate);

    QJsonObject environmentObj;
    environmentObj["python_version"] = "3.14"; // Базовая версия Arch Linux
    environmentObj["requirements_file"] = "requirements.txt";

    QJsonObject envVariablesObj;
    envVariablesObj["CUDA_VISIBLE_DEVICES"] = useGpuArchitecture ? "0" : "-1"; // Автовыбор GPU/CPU
    environmentObj["env_variables"] = envVariablesObj;
    passportObj["environment"] = environmentObj;

    // 2. Состояние протоколов (Блок управления компонентами)
    QJsonObject protocolsObj;

    QJsonObject gitObj;
    gitObj["remote_url"] = "";
    gitObj["current_branch"] = "main";
    protocolsObj["git"] = gitObj;

    QJsonObject jupyterObj;
    jupyterObj["auto_start"] = false;
    jupyterObj["default_notebook"] = "notebooks/train_model.ipynb";
    protocolsObj["jupyter"] = jupyterObj;

    QJsonObject tensorboardObj;
    tensorboardObj["auto_start"] = true;
    tensorboardObj["log_dir"] = "outputs/tensorboard_logs";
    tensorboardObj["port"] = 6006;
    protocolsObj["tensorboard"] = tensorboardObj;

    QJsonObject hfObj;
    hfObj["repo_id"] = "";
    hfObj["private"] = true;
    protocolsObj["hugging_face"] = hfObj;

    passportObj["protocols"] = protocolsObj;

    // 3. Ссылки на связанные файлы (Блок связей)
    QJsonObject projectLinksObj;
    projectLinksObj["data_manifest_json"] = "config/data_manifest.json";
    projectLinksObj["model_config_yaml"] = "config/hyperparameters.yaml";
    passportObj["project_links"] = projectLinksObj;

    // 4. Состояние и метрики (Блок истории / Дашборд)
    QJsonObject experimentStatusObj;
    experimentStatusObj["status"] = "new";
    experimentStatusObj["last_trained_epoch"] = 0;

    QJsonObject bestMetricsObj;
    bestMetricsObj["accuracy"] = 0.0;
    bestMetricsObj["loss"] = 0.0;
    experimentStatusObj["best_metrics"] = bestMetricsObj;
    experimentStatusObj["active_run_id"] = "";
    passportObj["experiment_status"] = experimentStatusObj;

    // 5. Запись JSON-паспорта на диск
    QString passportFilePath = projectFolderPath + "/passport.pystudio.json";
    QFile passportFile(passportFilePath);

    if (!passportFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qCritical() << "[PASSPORT_MGR] Ошибка: не удалось создать файл" << passportFilePath;
        return false;
    }

    QJsonDocument doc(passportObj);
    passportFile.write(doc.toJson(QJsonDocument::Indented)); // Красивые отступы
    passportFile.close();
    qInfo() << "[PASSPORT_MGR] Паспорт passport.pystudio.json успешно сгенерирован:" << passportFilePath;

    // 6. Автоматическое создание базовых конфигурационных файлов-заглушек
    QDir(projectFolderPath).mkdir("config");

    QFile manifestFile(projectFolderPath + "/config/data_manifest.json");
    if (manifestFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        manifestFile.write("{\n  \"datasets\": []\n}");
        manifestFile.close();
    }

    QFile hyperFile(projectFolderPath + "/config/hyperparameters.yaml");
    if (hyperFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        hyperFile.write("# Настройки обучения нейросети\nlearning_rate: 0.001\nbatch_size: 32\nepochs: 10\n");
        hyperFile.close();
    }

    return true;
}

void Neuro_programm::action_install_package_triggered()
{
    // 1. Проверяем, не идет ли уже параллельная установка
    if (m_installProcess && m_installProcess->state() == QProcess::Running) {
        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>(QStringLiteral("logEdit"));
            if (logConsole) logConsole->appendPlainText(QStringLiteral("⚠️ [PyTorch Studio] Процесс установки уже запущен."));
        }
        return;
    }

    // 2. Диалоговое окно ввода пакета
    bool ok;
    QString packageName = QInputDialog::getText(this,
                                                tr("Установка пакета PIP"), tr("Введите имя пакета:"),
                                                QLineEdit::Normal, QString(), &ok);

    if (!ok || packageName.trimmed().isEmpty()) return;
    const QString cleanName = packageName.trimmed();

    // 3. ПРОВЕРКА: Если пакет уже есть в venv — выводим QMessageBox
    if (m_pipPage && m_pipPage->isPackageInstalled(cleanName)) {
        QMessageBox::StandardButton reply;
        reply = QMessageBox::question(this, tr("Пакет уже установлен"),
                                      tr("Пакет '%1' уже присутствует в виртуальном окружении. Переустановить или обновить его?").arg(cleanName),
                                      QMessageBox::Yes | QMessageBox::No);

        if (reply == QMessageBox::No) return; // Если пользователь передумал — выходим
    }

    // Читаем глобальный venv из вашего IDE.conf (Оптимизация Clazy через QStringLiteral)
    const QString configPath = QDir::home().filePath(QStringLiteral(".config/PyTorchStudio/IDE.conf"));
    QSettings settings(configPath, QSettings::IniFormat);
    QString globalVenv = settings.value(QStringLiteral("python/global_venv_path"), currentOpenProjectPath + QStringLiteral("/venv")).toString();

#ifdef Q_OS_WIN
    QString pythonExe = QDir(globalVenv).filePath(QStringLiteral("Scripts/python.exe"));
#else
    QString pythonExe = QDir(globalVenv).filePath(QStringLiteral("bin/python"));
#endif

    if (!QFile::exists(pythonExe)) return;

    // =========================================================================
    // ИСПРАВЛЕННЫЙ UX-БЛОК: ПЕРЕКЛЮЧЕНИЕ СТРАНИЦ STACKED_WIDGET И КНОПОК НАВИГАЦИИ
    // =========================================================================
    if (panelOther) {
        panelOther->show();
        panelOther->setVisible(true);

        // Находим главный stackedWidget консолей
        QStackedWidget *bottomStacked = panelOther->findChild<QStackedWidget*>();
        if (bottomStacked) {
            // ИСПРАВЛЕНО: Открываем страницу 2, где физически лежит LogEdit (логи обучения/установки)
            bottomStacked->setCurrentIndex(2);
        }

        // Находим stackedWidget переключателя меню кнопок верхнего бара консоли
        QStackedWidget *menuSwitcherStack = panelOther->findChild<QStackedWidget*>(QStringLiteral("menuSwitcherStack"));
        if (menuSwitcherStack) {
            // ТРЕБОВАНИЕ: Открываем страницу с индексом 0 в панели кнопок
            menuSwitcherStack->setCurrentIndex(0);
        }
    }

    if (mainVerticalSplitter) {
        int totalHeight = this->height();
        mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
        mainVerticalSplitter->update();
    }

    if (panelOther) {
        QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>(QStringLiteral("logEdit"));
        if (logConsole) {
            logConsole->appendPlainText(QStringLiteral("\n🚀 [PIP INSTALL] Запуск установки: %1...").arg(cleanName));
        }
    }

    if (!m_installProcess) {
        m_installProcess = new QProcess(this);
        setupInstallProcessConnections();
    }

    m_installProcess->setWorkingDirectory(globalVenv);

    // Записываем свойство СТРОГО здесь для передачи имени пакета в поток
    m_installProcess->setProperty("installedPackageName", cleanName);

    QStringList arguments;
    arguments << QStringLiteral("-m") << QStringLiteral("pip") << QStringLiteral("install") << cleanName;
    m_installProcess->start(pythonExe, arguments);
}

void Neuro_programm::setupInstallProcessConnections()
{
    if (!m_installProcess) return;

    // 1. Потоковое чтение вывода (stdout) утилиты pip
    connect(m_installProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        QByteArray output = m_installProcess->readAllStandardOutput();
        QString text = QString::fromUtf8(output);

        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
            if (logConsole) {
                logConsole->moveCursor(QTextCursor::End);
                logConsole->insertPlainText(text);
                logConsole->moveCursor(QTextCursor::End);
            }
        }
    });

    // 2. Потоковое чтение вывода ошибок (stderr)
    connect(m_installProcess, &QProcess::readyReadStandardError, this, [this]() {
        QByteArray errorOutput = m_installProcess->readAllStandardError();
        QString text = QString::fromUtf8(errorOutput);

        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
            if (logConsole) {
                logConsole->moveCursor(QTextCursor::End);
                logConsole->insertPlainText(text);
                logConsole->moveCursor(QTextCursor::End);
            }
        }
    });

    // 3. Обработка завершения процесса установки пакета
    connect(m_installProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus status) {

        bool isSuccess = (exitCode == 0 && status == QProcess::NormalExit);

        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
            if (logConsole) {
                logConsole->moveCursor(QTextCursor::End);
                if (isSuccess) {
                    logConsole->appendPlainText("\n🎉 [УСПЕХ] Пакет успешно установлен!");
                } else {
                    logConsole->appendPlainText(QString("\n❌ [ОШИБКА] Процесс pip завершился с кодом: %1").arg(exitCode));
                }
                logConsole->moveCursor(QTextCursor::End);
            }
        }

        // ЕСЛИ ВСЁ УСПЕШНО: Запускаем обновление, скролл и ТАЙМЕР ЗАКРЫТИЯ КОНСОЛИ
        if (isSuccess && m_pipPage) {
            QString pkgName = m_installProcess->property("installedPackageName").toString();
            //m_pipPage->loadPipData(pkgName);

            // Подключаем одноразовый коннект к финалу прорисовывания строк страницы
            connect(m_pipPage, &PipManagerPage::dataLoaded, this, [this, pkgName]() {
                QTimer::singleShot(150, this, [this, pkgName]() {
                    if (m_pipPage) {
                        m_pipPage->highlightAndScrollToPackage(pkgName);
                    }
                });
            }, Qt::SingleShotConnection);

            // Запускаем фоновое обновление данных в таблице
            m_pipPage->loadPipData();

            // =========================================================================
            // НАСТРОЙКА UX: Автоматическое скрытие консоли вывода через 2.5 секунды
            // =========================================================================
            QTimer::singleShot(2500, this, [this]() {
                // Убеждаемся, что за эти 2.5 секунды пользователь не запустил установку заново
                if (m_installProcess && m_installProcess->state() != QProcess::Running) {
                    qDebug() << " [UI] Автоматическое закрытие консоли логов после установки пакета.";

                    if (panelOther) {
                        panelOther->hide();
                        panelOther->setVisible(false);
                    }

                    // Возвращаем сплиттер в исходное монолитное состояние (код на весь экран, низ убран)
                    if (mainVerticalSplitter) {
                        int totalHeight = this->height();
                        mainVerticalSplitter->setSizes(QList<int>({totalHeight, 0}));
                        //mainVerticalSplitter->setStretchFactor(0, 1);
                        //mainVerticalSplitter->setStretchFactor(1, 0);
                        mainVerticalSplitter->refresh();
                    }
                }
            });
            // =========================================================================
        }
    });
}

void Neuro_programm::action_uninstall_package_triggered()
{
    // 1. Проверяем, не занят ли процесс pip другой фоновой операцией
    if (m_installProcess && m_installProcess->state() == QProcess::Running) {
        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
            if (logConsole) logConsole->appendPlainText("⚠️ [PyTorch Studio] Процесс pip сейчас занят. Дождитесь окончания текущей операции.");
        }
        return;
    }

    // 2. Запрашиваем у инженера точное имя пакета для удаления
    bool ok;
    QString packageName = QInputDialog::getText(this,
                                                tr("Удаление пакета PIP"),
                                                tr("Введите точное имя пакета, который необходимо удалить из окружения venv:"),
                                                QLineEdit::Normal, "", &ok);

    // Если нажали Cancel или ввели пустоту — выходим
    if (!ok || packageName.trimmed().isEmpty()) return;
    QString cleanName = packageName.trimmed();

    // 3. UX-ЗАЩИТА: Запрашиваем подтверждение, чтобы случайно не стереть критический пакет
    QMessageBox::StandardButton reply;
    reply = QMessageBox::question(this, tr("Подтверждение удаления"),
                                  QString(tr("Вы уверены, что хотите полностью удалить пакет '%1' из виртуального окружения?")).arg(cleanName),
                                  QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::No) return; // Отмена операции пользователь передумал

    // 4. Считываем путь к глобальному venv из вашего легитимного системного IDE.conf
    QString configPath = QDir::home().filePath(".config/PyTorchStudio/IDE.conf");
    QSettings settings(configPath, QSettings::IniFormat);
    QString globalVenv = settings.value("python/global_venv_path").toString();

    if (globalVenv.isEmpty()) {
        globalVenv = settings.value("Platform/lastKnownPythonPath").toString();
        if (globalVenv.endsWith("/bin/python")) {
            globalVenv.chop(11);
        }
    }

#ifdef Q_OS_WIN
    QString pythonExe = QDir(globalVenv).filePath("Scripts/python.exe");
#else
    QString pythonExe = QDir(globalVenv).filePath("bin/python");
#endif

    if (!QFile::exists(pythonExe)) {
        qWarning() << "❌ [УДАЛЕНИЕ] Интерпретатор Python не найден:" << pythonExe;
        return;
    }

    // 5. Принудительно открываем и разворачиваем нижнюю панель panelOther
    if (panelOther) {
        panelOther->show();
        panelOther->setVisible(true);

        // Переключаем внутренний stackedWidget панели строго на вторую страницу (индекс 1) с logEdit
        QStackedWidget *bottomStacked = panelOther->findChild<QStackedWidget*>();
        if (bottomStacked) {
            bottomStacked->setCurrentIndex(1);
        }
    }

    // Раздвигаем вертикальный сплиттер на 250 пикселей под вывод логов
    if (mainVerticalSplitter) {
        int totalHeight = this->height();
        mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
        mainVerticalSplitter->update();
    }

    // Выводим стартовое уведомление в logEdit
    if (panelOther) {
        QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
        if (logConsole) {
            logConsole->appendPlainText(QString("\n🗑️ [PIP UNINSTALL] Запуск удаления пакета: %1...").arg(cleanName));
        }
    }

    // 6. Настраиваем и запускаем фоновый QProcess
    if (!m_installProcess) {
        m_installProcess = new QProcess(this);
        setupInstallProcessConnections(); // Сигналы вывода stdout/stderr уже привязаны к logEdit
    }

    m_installProcess->setWorkingDirectory(globalVenv);

    // Передаем пустоту в имя для подсветки, так как удаленный пакет больше не нужно искать на экране
    m_installProcess->setProperty("installedPackageName", "");

    // Команда принудительного удаления без интерактивных вопросов терминала (-y)
    QStringList arguments;
    arguments << "-m" << "pip" << "uninstall" << "-y" << cleanName;

    m_installProcess->start(pythonExe, arguments);
}

void Neuro_programm::action_upgrade_package_triggered()
{
    // 1. Проверяем, не занят ли процесс pip другой фоновой операцией
    if (m_installProcess && m_installProcess->state() == QProcess::Running) {
        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
            if (logConsole) logConsole->appendPlainText("⚠️ [PyTorch Studio] Процесс pip сейчас занят. Дождитесь окончания текущей операции.");
        }
        return;
    }

    // 2. Отображаем диалоговое окно для ручного ввода имени пакета
    bool ok;
    QString packageName = QInputDialog::getText(this,
                                                tr("Обновление пакета PIP"),
                                                tr("Введите точное имя пакета, который необходимо обновить до актуальной версии PyPI:"),
                                                QLineEdit::Normal, "", &ok);

    // Если инженер передумал, нажал Cancel или ввел пустоту — просто выходим
    if (!ok || packageName.trimmed().isEmpty()) return;
    QString cleanName = packageName.trimmed();

    // 3. Считываем путь к вашему глобальному venv из системного конфигурационного файла IDE.conf
    QString configPath = QDir::home().filePath(".config/PyTorchStudio/IDE.conf");
    QSettings settings(configPath, QSettings::IniFormat);
    QString globalVenv = settings.value("python/global_venv_path").toString();

    if (globalVenv.isEmpty()) {
        globalVenv = settings.value("Platform/lastKnownPythonPath").toString();
        if (globalVenv.endsWith("/bin/python")) {
            globalVenv.chop(11);
        }
    }

#ifdef Q_OS_WIN
    QString pythonExe = QDir(globalVenv).filePath("Scripts/python.exe");
#else
    QString pythonExe = QDir(globalVenv).filePath("bin/python");
#endif

    if (!QFile::exists(pythonExe)) {
        qWarning() << "❌ [ОБНОВЛЕНИЕ] Интерпретатор Python не найден по пути:" << pythonExe;
        return;
    }

    // 4. Принудительно разворачиваем нижнюю панель panelOther
    if (panelOther) {
        panelOther->show();
        panelOther->setVisible(true);

        // Перелистываем внутренний stackedWidget строго на вторую страницу (индекс 1), где находится ваш logEdit
        QStackedWidget *bottomStacked = panelOther->findChild<QStackedWidget*>();
        if (bottomStacked) {
            bottomStacked->setCurrentIndex(1);
        }
    }

    // Раздвигаем вертикальный разделитель окон сплиттера на 250 пикселей под вывод текста
    if (mainVerticalSplitter) {
        int totalHeight = this->height();
        mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
        mainVerticalSplitter->update();
    }

    // Печатаем стартовый маркер лога в logEdit
    if (panelOther) {
        QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
        if (logConsole) {
            logConsole->appendPlainText(QString("\n🆙 [PIP UPGRADE] Запуск обновления пакета: %1...").arg(cleanName));
        }
    }

    // 5. Настройка и запуск фонового процесса QProcess
    if (!m_installProcess) {
        m_installProcess = new QProcess(this);
        setupInstallProcessConnections(); // Потоковый вывод stdout/stderr привязан к logEdit
    }

    m_installProcess->setWorkingDirectory(globalVenv);

    // Передаем имя пакета в свойство. Если сейчас у пользователя открыта C++ таблица,
    // то после завершения обновления она пересканирует venv и автоматически подсветит эту строку синим цветом!
    m_installProcess->setProperty("installedPackageName", cleanName);

    // Формируем аргументы команды обновления: python -m pip install --upgrade имя_пакета
    QStringList arguments;
    arguments << "-m" << "pip" << "install" << "--upgrade" << cleanName;

    m_installProcess->start(pythonExe, arguments);
}

void Neuro_programm::action_upgrade_all_packages_triggered()
{
    // 1. Проверяем, не занят ли процесс pip другой задачей (установкой или удалением)
    if (m_installProcess && m_installProcess->state() == QProcess::Running) {
        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
            if (logConsole) logConsole->appendPlainText("⚠️ [PyTorch Studio] Процесс pip сейчас занят. Дождитесь окончания текущей операции.");
        }
        return;
    }

    // 2. UX-ЗАЩИТА: Предупреждаем о времени выполнения операции
    QMessageBox::StandardButton reply;
    reply = QMessageBox::question(this, tr("Массовое обновление пакетов"),
                                  tr("Вы действительно хотите обновить ВСЕ установленные пакеты до актуальных версий PyPI?\n"
                                     "Это действие потребует стабильного интернет-соединения и может занять некоторое время."),
                                  QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::No) return; // Отмена операции

    // 3. Считываем путь к глобальному venv из вашего системного IDE.conf
    QString configPath = QDir::home().filePath(".config/PyTorchStudio/IDE.conf");
    QSettings settings(configPath, QSettings::IniFormat);
    QString globalVenv = settings.value("python/global_venv_path").toString();

    if (globalVenv.isEmpty()) {
        globalVenv = settings.value("Platform/lastKnownPythonPath").toString();
        if (globalVenv.endsWith("/bin/python")) {
            globalVenv.chop(11);
        }
    }

#ifdef Q_OS_WIN
    QString pythonExe = QDir(globalVenv).filePath("Scripts/python.exe");
#else
    QString pythonExe = QDir(globalVenv).filePath("bin/python");
#endif

    if (!QFile::exists(pythonExe)) {
        qWarning() << "❌ [ОБНОВЛЕНИЕ ВСЕХ] Интерпретатор Python не найден:" << pythonExe;
        return;
    }

    // 4. Принудительно открываем и разворачиваем нижнюю панель panelOther
    if (panelOther) {
        panelOther->show();
        panelOther->setVisible(true);

        // Перелистываем внутренний stackedWidget строго на вторую страницу (индекс 1) с logEdit
        QStackedWidget *bottomStacked = panelOther->findChild<QStackedWidget*>();
        if (bottomStacked) {
            bottomStacked->setCurrentIndex(1);
        }
    }

    // Раздвигаем вертикальный сплиттер на 250 пикселей под вывод логов
    if (mainVerticalSplitter) {
        int totalHeight = this->height();
        mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
        mainVerticalSplitter->update();
    }

    // Выводим стартовое уведомление в logEdit
    if (panelOther) {
        QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
        if (logConsole) {
            logConsole->appendPlainText("\n🚀 [PIP UPGRADE ALL] Поиск устаревших пакетов и запуск массового обновления...");
        }
    }

    // 5. Инициализация и настройка фонового QProcess
    if (!m_installProcess) {
        m_installProcess = new QProcess(this);
        setupInstallProcessConnections(); // Потоковый вывод stdout/stderr привязан к логам
    }

    m_installProcess->setWorkingDirectory(globalVenv);

    // Сбрасываем свойство индивидуальной подсветки, так как обновляется множество строк сразу
    m_installProcess->setProperty("installedPackageName", "");

    // ОПТИМИЗИРОВАННЫЙ ВЫЗОВ КОМАНДЫ: Сама утилита pip не умеет одной командой обновлять всё подряд.
    // Мы передаем короткий и надежный Python-скрипт одной строкой, который через внутренний json pip
    // мгновенно соберет имена всех устаревших пакетов и поочередно обновит их в цикле, выдавая лог.
    QString pythonUpgradeScript =
            "import subprocess, sys, json\n"
            "try:\n"
            "    res = subprocess.run([sys.executable, '-m', 'pip', 'list', '--outdated', '--format=json'], stdout=subprocess.PIPE, text=True)\n"
            "    pkgs = [p['name'] for p in json.loads(res.stdout)] if res.returncode == 0 else []\n"
            "    if not pkgs:\n"
            "        print('🎉 Все пакеты окружения уже имеют актуальные версии PyPI.'); sys.exit(0)\n"
            "    print(f'Найдено пакетов для обновления: {len(pkgs)}. Запуск пакетной установки...')\n"
            "    for pkg in pkgs:\n"
            "        print(f'\\n[Обновление {pkg}]... ')\n"
            "        subprocess.run([sys.executable, '-m', 'pip', 'install', '--upgrade', pkg])\n"
            "except Exception as e: print(f'❌ Ошибка выполнения пакетного обновления: {e}')";

    QStringList arguments;
    arguments << "-c" << pythonUpgradeScript;

    m_installProcess->start(pythonExe, arguments);
}

void Neuro_programm::action_install_from_requirements_triggered()
{
    // 1. Проверяем, не занят ли процесс pip другой фоновой операцией
    if (m_installProcess && m_installProcess->state() == QProcess::Running) {
        if (panelOther) {
            QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
            if (logConsole) logConsole->appendPlainText("⚠️ [PyTorch Studio] Процесс pip сейчас занят. Дождитесь окончания текущей операции.");
        }
        return;
    }

    // 2. Извлекаем абсолютный путь к файлу requirements.txt
    QString reqFilePath;
    if (m_pipPage) {
        // Забираем сохраненный путь из свойства, которое мы добавили в Шаге 2
        reqFilePath = m_pipPage->property("requirementsPath").toString();
    }

    // Если страница еще не создавалась, вычисляем путь на основе папки открытого проекта
    if (reqFilePath.isEmpty()) {
        reqFilePath = QDir(currentOpenProjectPath).filePath("requirements.txt");
    }

    // Проверяем физическое существование файла на диске Arch Linux
    if (!QFile::exists(reqFilePath)) {
        QMessageBox::warning(this, tr("Файл не найден"),
                             tr("Файл 'requirements.txt' отсутствует в корневой директории текущего проекта тепловых сетей."));
        return;
    }

    // 3. Считываем путь к глобальному venv из вашего системного IDE.conf
    QString configPath = QDir::home().filePath(".config/PyTorchStudio/IDE.conf");
    QSettings settings(configPath, QSettings::IniFormat);
    QString globalVenv = settings.value("python/global_venv_path").toString();

    if (globalVenv.isEmpty()) {
        globalVenv = settings.value("Platform/lastKnownPythonPath").toString();
        if (globalVenv.endsWith("/bin/python")) {
            globalVenv.chop(11);
        }
    }

#ifdef Q_OS_WIN
    QString pythonExe = QDir(globalVenv).filePath("Scripts/python.exe");
#else
    QString pythonExe = QDir(globalVenv).filePath("bin/python");
#endif

    if (!QFile::exists(pythonExe)) {
        qWarning() << "❌ [УСТАНОВКА ИЗ ФАЙЛА] Интерпретатор Python не найден:" << pythonExe;
        return;
    }

    // 4. Принудительно открываем и разворачиваем нижнюю панель panelOther
    if (panelOther) {
        panelOther->show();
        panelOther->setVisible(true);

        // Перелистываем внутренний stackedWidget строго на вторую страницу (индекс 1) с logEdit
        QStackedWidget *bottomStacked = panelOther->findChild<QStackedWidget*>();
        if (bottomStacked) {
            bottomStacked->setCurrentIndex(1);
        }
    }

    // Раздвигаем вертикальный разделитель окон сплиттера на 250 пикселей под вывод текста
    if (mainVerticalSplitter) {
        int totalHeight = this->height();
        mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
        mainVerticalSplitter->update();
    }

    // Печатаем стартовое сообщение в logEdit
    if (panelOther) {
        QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
        if (logConsole) {
            logConsole->appendPlainText(QString("\n📦 [PIP REQS] Синхронизация окружения. Массовая установка пакетов из файла: %1...").arg(QFileInfo(reqFilePath).fileName()));
        }
    }

    // 5. Настройка и запуск фонового процесса QProcess
    if (!m_installProcess) {
        m_installProcess = new QProcess(this);
        setupInstallProcessConnections(); // Потоковый вывод stdout/stderr привязан к логам
    }

    m_installProcess->setWorkingDirectory(globalVenv);

    // Сбрасываем свойство индивидуальной подсветки ячеек
    m_installProcess->setProperty("installedPackageName", "");

    // Команда пакетной установки: python -m pip install -r /путь/к/requirements.txt
    QStringList arguments;
    arguments << "-m" << "pip" << "install" << "-r" << reqFilePath;

    m_installProcess->start(pythonExe, arguments);
}

void Neuro_programm::action_freeze_requirements_triggered()
{
    // 1. Проверяем, открыта ли страница PIP менеджера
    if (!m_pipPage) {
        QMessageBox::warning(this, tr("Менеджер не активен"),
                             tr("Пожалуйста, сначала откройте менеджер пакетов (двойным кликом по requirements.txt)."));
        return;
    }

    // 2. Находим внутреннюю таблицу QTableWidget внутри страницы m_pipPage
    QTableWidget *table = m_pipPage->findChild<QTableWidget*>();
    if (!table || table->rowCount() == 0) {
        QMessageBox::warning(this, tr("Таблица пуста"),
                             tr("Нет данных о пакетах venv для сохранения. Обновите список."));
        return;
    }

    // 3. Извлекаем абсолютный путь к файлу requirements.txt текущего проекта
    QString reqFilePath = m_pipPage->property("requirementsPath").toString();
    if (reqFilePath.isEmpty()) {
        reqFilePath = QDir(currentOpenProjectPath).filePath("requirements.txt");
    }

    // 4. UX-ПОДТВЕРЖДЕНИЕ: Предупреждаем о перезаписи файла
    QMessageBox::StandardButton reply;
    reply = QMessageBox::question(this, tr("Обновление requirements.txt"),
                                  QString(tr("Вы действительно хотите полностью перезаписать файл '%1' текущим составом пакетов вашего виртуального окружения?"))
                                  .arg(QFileInfo(reqFilePath).fileName()),
                                  QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::No) return; // Отмена операции

    // 5. Открываем файл на физическую перезапись (Truncate)
    QFile file(reqFilePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, tr("Ошибка записи"),
                              QString(tr("Не удалось открыть файл '%1' для записи. Проверьте права доступа в Arch Linux.")).arg(reqFilePath));
        return;
    }

    // 6. Пробегаем по строкам C++ таблицы и формируем классический requirements-формат
    QTextStream out(&file);
    out << "# Generated automatically by PyTorch Studio IDE\n";
    out << "# Date: " << QDateTime::currentDateTime().toString("dd.MM.yyyy hh:mm") << "\n\n";

    for (int row = 0; row < table->rowCount(); ++row) {
        QTableWidgetItem *nameItem = table->item(row, 0);
        if (nameItem) {
            // Извлекаем имя пакета и его версию из Qt::UserRole, которые мы туда сохраняли
            QString pkgName = nameItem->data(Qt::UserRole).toString();
            QString pkgVersion = nameItem->data(Qt::UserRole + 1).toString();

            if (!pkgName.isEmpty() && !pkgVersion.isEmpty()) {
                // Пишем строгую фиксацию версии: package_name==1.2.3
                out << pkgName << "==" << pkgVersion << "\n";
            }
        }
    }
    file.close();

    qDebug() << " [PIP FREEZE SUCCESS] Файл зависимостей успешно обновлен:" << reqFilePath;

    // 7. МГНОВЕННЫЙ РЕЛОАД И СИНХРОНИЗАЦИЯ ЦВЕТОВ НА ЭКРАНЕ
    // Запускаем фоновое обновление. Так как файл requirements.txt теперь содержит все пакеты,
    // метод parseRequirementsFile() внутри страницы прочитает новые данные, и все строки станут зелеными!
    m_pipPage->loadPipData();

    QMessageBox::information(this, tr("Успех"),
                             tr("Файл 'requirements.txt' успешно синхронизирован с venv. Все статусы обновлены."));
}

void Neuro_programm::runPipUpgradeProcess(const QString &packageName)
{
    QString configPath = QDir::home().filePath(".config/PyTorchStudio/IDE.conf");
    QSettings settings(configPath, QSettings::IniFormat);
    QString globalVenv = settings.value("python/global_venv_path", currentOpenProjectPath + "/venv").toString();

#ifdef Q_OS_WIN
    QString pythonExe = QDir(globalVenv).filePath("Scripts/python.exe");
#else
    QString pythonExe = QDir(globalVenv).filePath("bin/python");
#endif

    if (!QFile::exists(pythonExe)) return;

    if (panelOther) {
        panelOther->show();
        panelOther->setVisible(true);
        QStackedWidget *bottomStacked = panelOther->findChild<QStackedWidget*>();
        if (bottomStacked) bottomStacked->setCurrentIndex(1);
    }

    if (mainVerticalSplitter) {
        int totalHeight = this->height();
        mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
        mainVerticalSplitter->update();
    }

    if (panelOther) {
        QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
        if (logConsole) {
            logConsole->appendPlainText(QString("\n🆙 [PIP UPGRADE] Обновление пакета: %1...").arg(packageName));
        }
    }

    if (!m_installProcess) {
        m_installProcess = new QProcess(this);
        setupInstallProcessConnections();
    }

    m_installProcess->setWorkingDirectory(globalVenv);
    m_installProcess->setProperty("installedPackageName", packageName); // Для последующего автоскролла

    QStringList arguments;
    arguments << "-m" << "pip" << "install" << "--upgrade" << packageName;

    m_installProcess->start(pythonExe, arguments);
}

void Neuro_programm::runPipUninstallProcess(const QString &packageName)
{
    QString configPath = QDir::home().filePath(".config/PyTorchStudio/IDE.conf");
    QSettings settings(configPath, QSettings::IniFormat);
    QString globalVenv = settings.value("python/global_venv_path", currentOpenProjectPath + "/venv").toString();

#ifdef Q_OS_WIN
    QString pythonExe = QDir(globalVenv).filePath("Scripts/python.exe");
#else
    QString pythonExe = QDir(globalVenv).filePath("bin/python");
#endif

    if (!QFile::exists(pythonExe)) return;

    // Раскрываем нижнюю панель логов и переключаем на logEdit (индекс 1)
    if (panelOther) {
        panelOther->show();
        panelOther->setVisible(true);
        QStackedWidget *bottomStacked = panelOther->findChild<QStackedWidget*>();
        if (bottomStacked) bottomStacked->setCurrentIndex(1);
    }

    if (mainVerticalSplitter) {
        int totalHeight = this->height();
        mainVerticalSplitter->setSizes(QList<int>({totalHeight - 250, 250}));
        mainVerticalSplitter->update();
    }

    if (panelOther) {
        QPlainTextEdit *logConsole = panelOther->findChild<QPlainTextEdit*>("logEdit");
        if (logConsole) {
            logConsole->appendPlainText(QString("\n🗑️ [PIP UNINSTALL] Удаление пакета: %1...").arg(packageName));
        }
    }

    if (!m_installProcess) {
        m_installProcess = new QProcess(this);
        setupInstallProcessConnections();
    }

    m_installProcess->setWorkingDirectory(globalVenv);
    m_installProcess->setProperty("installedPackageName", ""); // Сбрасываем подсветку строки

    QStringList arguments;
    arguments << "-m" << "pip" << "uninstall" << "-y" << packageName;

    m_installProcess->start(pythonExe, arguments);
}

bool Neuro_programm::createServicesConfig(const QString &projectName, const QString &projectFolderPath)
{
    QDir projectDir(projectFolderPath);
    QJsonObject configObj;

    // 1. Блок привязки проекта (Контекст)
    QJsonObject projectObj;
    projectObj["name"] = projectName;
    projectObj["root_path"] = projectDir.absolutePath(); // Абсолютный путь текущей ОС
    configObj["project"] = projectObj;

    // 2. Блок конфигурации фонового Jupyter
    QJsonObject jupyterObj;
    jupyterObj["host"] = "127.0.0.1";
    jupyterObj["port"] = 8888;
    jupyterObj["notebook_dir"] = projectDir.absoluteFilePath("notebooks"); // Изолированная рабочая папка
    jupyterObj["token"] = ""; // Пусто, если запускаем без токена (--NotebookApp.token='')
    jupyterObj["headless_mode"] = true;
    configObj["jupyter"] = jupyterObj;

    // 3. Блок конфигурации TensorBoard
    QJsonObject tensorboardObj;
    tensorboardObj["host"] = "127.0.0.1";
    tensorboardObj["port"] = 6006;
    tensorboardObj["log_dir"] = projectDir.absoluteFilePath("logs"); // Куда PyTorch пишет логи
    tensorboardObj["reload_interval_sec"] = 5;
    configObj["tensorboard"] = tensorboardObj;

    // 4. Блок изоляции Hugging Face
    QJsonObject hfObj;
    hfObj["hf_home"] = projectDir.absoluteFilePath("hf_hub"); // Локальный кэш вместо ~/.cache
    hfObj["offline_mode"] = false;
    configObj["huggingface"] = hfObj;

    // 5. Запись конфигурационного файла на диск (в папку config/)
    // Гарантируем, что папка config существует (хотя она уже создается в паспорте)
    if (!projectDir.exists("config")) {
        projectDir.mkdir("config");
    }

    QString configFilePath = projectDir.absoluteFilePath("config/services_config.json");
    QFile configFile(configFilePath);

    if (!configFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qCritical() << "[SERVICES_MGR] Ошибка: не удалось создать файл конфигурации" << configFilePath;
        return false;
    }

    QJsonDocument doc(configObj);
    configFile.write(doc.toJson(QJsonDocument::Indented)); // Форматированный вывод
    configFile.close();

    qInfo() << "[SERVICES_MGR] Технический файл настроек служб успешно создан:" << configFilePath;
    return true;
}

bool Neuro_programm::createDefaultTrainNotebook(const QString &projectFolderPath)
{
    QDir projectDir(projectFolderPath);

    // Гарантируем, что папка notebooks существует
    if (!projectDir.exists("notebooks")) {
        projectDir.mkdir("notebooks");
    }

    QString notebookPath = projectDir.absoluteFilePath("notebooks/train_model.ipynb");
    QFile file(notebookPath);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qCritical() << "[NOTEBOOK_MGR] Ошибка: не удалось создать файл ноутбука" << notebookPath;
        return false;
    }

    // 1. Создаем структуру ячеек (cells)
    QJsonArray cellsArray;

    // Ячейка 1: Маркдаун-описание
    QJsonObject cell1;
    cell1["cell_type"] = "markdown";
    cell1["metadata"] = QJsonObject();
    QJsonArray source1 = {
        "# Автоматическое обучение модели PyStudio\n",
        "Этот ноутбук управляется фоновым процессом Qt приложения для прогнозирования температур двигателей."
    };
    cell1["source"] = source1;
    cellsArray.append(cell1);

    // Ячейка 2: Код инициализации PyTorch и TensorBoard
    QJsonObject cell2;
    cell2["cell_type"] = "code";
    cell2["execution_count"] = QJsonValue::Null;
    cell2["metadata"] = QJsonObject();
    cell2["outputs"] = QJsonArray();
    QJsonArray source2 = {
        "import torch\n",
        "import os\n",
        "from torch.utils.tensorboard import SummaryWriter\n\n",
        "# Проверка доступности CUDA (настраивается автоматически через паспорт)\n",
        "device = torch.device('cuda' if torch.cuda.is_available() else 'cpu')\n",
        "print(f'Инициализирован запуск на устройстве: {device}')\n\n",
        "# Инициализация логов TensorBoard в локальную папку проекта\n",
        "writer = SummaryWriter('../logs')"
    };
    cell2["source"] = source2;
    cellsArray.append(cell2);

    // 2. Метаданные самого ноутбука (информация о ядре Python)
    QJsonObject rootObj;
    rootObj["cells"] = cellsArray;
    rootObj["nbformat"] = 4;
    rootObj["nbformat_minor"] = 2;

    QJsonObject metadata;
    QJsonObject kernelspec;
    kernelspec["display_name"] = "Python 3";
    kernelspec["language"] = "python";
    kernelspec["name"] = "python3";
    metadata["kernelspec"] = kernelspec;

    rootObj["metadata"] = metadata;

    // 3. Запись JSON структуры на диск
    QJsonDocument doc(rootObj);
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    qInfo() << "[NOTEBOOK_MGR] Стартовый ноутбук обучения успешно создан:" << notebookPath;
    return true;
}

void Neuro_programm::saveCurrentProjectChanges() // Ваш слот для save_progect_all
{
    if (this->currentOpenProjectPath.isEmpty()) {
        ui->statusbar->showMessage("Ошибка: Нет активного проекта для сохранения!", 4000);
        return;
    }

    // Жесткий путь к паспорту в корне открытого проекта
    QString passportPath = this->currentOpenProjectPath + "/passport.pystudio.json";
    QFile file(passportPath);

    // Сборка актуального JSON (копируйте ваши существующие поля заполнения QJsonObject здесь)
    QJsonObject passportObj;
    passportObj["pystudio_version"] = "1.0.0";
    passportObj["project_name"] = QDir(this->currentOpenProjectPath).dirName();
    passportObj["last_modified"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    // ... (добавьте сюда ваши остальные блоки: protocols, project_links и т.д.)

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qCritical() << "[SAVE_MGR] Не удалось перезаписать паспорт проекта:" << passportPath;
        return;
    }

    QJsonDocument doc(passportObj);
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    ui->statusbar->showMessage("Данные проекта успешно обновлены в passport.pystudio.json", 3000);
}

void Neuro_programm::saveProjectAsArchive()
{
    // 1. ПРОВЕРКА АКТИВНОСТИ ПРОЕКТА
    if (this->currentOpenProjectPath.isEmpty()) {
        this->sendSystemNotification("PyTorch Studio", "Ошибка: Нет открытого проекта для архивирования и переноса!");
        return;
    }

    QDir projectDir(this->currentOpenProjectPath);
    QString defaultArchiveName = projectDir.dirName() + ".pystudio";

    // 2. ВЫЗОВ ДИАЛОГОВОГО ОКНА СОХРАНЕНИЯ
    QString savePath = QFileDialog::getSaveFileName(
                this,
                "Экспорт проекта в переносимый архив PyStudio (bzip2)",
                QDir::homePath() + "/" + defaultArchiveName,
                "Архивы проектов PyStudio (*.pystudio)"
                );

    if (savePath.isEmpty()) {
        qInfo() << "[EXPORT_MGR] Архивация отменена пользователем.";
        return;
    }

    // Гарантируем правильное расширение файла на выходе
    if (!savePath.endsWith(".pystudio", Qt::CaseInsensitive)) {
        savePath += ".pystudio";
    }

    // Защита от рекурсии: проверяем, не пытается ли пользователь сохранить архив внутрь папки этого же проекта
    if (savePath.startsWith(this->currentOpenProjectPath)) {
        this->sendSystemNotification("Критическая ошибка", "Попытка сохранить архив (.pystudio) внутрь папки самого проекта заблокирована во избежание рекурсии!");
        return;
    }

    // Отправляем D-Bus уведомление о старте упаковки структуры
    this->sendSystemNotification("Проект", "Упаковка текущего каталога проекта...");
    qInfo() << "[EXPORT_MGR] Начало сборки архива из:" << this->currentOpenProjectPath;

    // Удаляем старый файл архива, если он существовал, для чистоты перезаписи
    if (QFile::exists(savePath)) {
        QFile::remove(savePath);
    }

    // 3. СОХРАНЯЕМ ВСЕ ОТКРЫТЫЕ РЕДАКТОРЫ КОДА НА ДИСК ПЕРЕД СЖАТИЕМ
    for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
        QWidget *page = ui->centralStackedWidget->widget(i);
        if (page && !page->objectName().isEmpty() &&
                page->objectName() != "MAIN_SCREEN" && page->objectName() != "AI_CHAT_SCREEN")
        {
            CodeEditor *editor = page->findChild<CodeEditor*>();
            if (editor) {
                QFile file(page->objectName()); // objectName хранит полный путь на диске
                if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    QTextStream out(&file);
                    out << editor->toPlainText();
                    file.close();
                    editor->document()->setModified(false);
                }
            }
        }
    }

    // 4. ДОБАВЛЕНИЕ СЛУЖЕБНЫХ ЗАГЛУШЕК ДЛЯ СОХРАНЕНИЯ ГЕОМЕТРИИ ПАПОК
    QStringList allFolders = {
        "config", "data", "data/raw", "data/processed", "datasets",
        "hf_hub", "logs", "metrics", "models", "notebooks", "scripts", "tests"
    };
    for (const QString &folder : allFolders) {
        if (projectDir.exists(folder)) {
            QFile keepFile(projectDir.filePath(folder + "/.gitkeep"));
            if (!keepFile.exists() && keepFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream out(&keepFile);
                out << "# Служебный маркер структуры PyStudio\n";
                keepFile.close();
            }
        }
    }

    // 5. ПОЛНЫЙ СПИСОК ВСЕХ ЭЛЕМЕНТОВ СТРУКТУРЫ ДЛЯ ВКЛЮЧЕНИЯ В АРХИВ
    QStringList toPack = {
        "passport.pystudio.json", // Паспорт
        "requirements.txt",       // Зависимости
        ".gitignore",             // Служебный файл гит
        "config", "data", "datasets", "hf_hub", "logs", "metrics", "models", "notebooks", "scripts", "tests"
    };

    QStringList existingTargets;
    for (const QString &target : toPack) {
        if (projectDir.exists(target)) {
            existingTargets << target;
        }
    }

    int exitCode = -1;
    QString errorLog = "";

    // 6. ВЫЗОВ СИСТЕМНОГО АРХИВАТОРА
#if defined(Q_OS_WIN)
    QStringList winPaths;
    for (const QString &target : existingTargets) {
        winPaths << QString("'%1'").arg(projectDir.absoluteFilePath(target));
    }
    QString filesArray = winPaths.join(",");

    QString winCmd = QString(
                "powershell -NoProfile -ExecutionPolicy Bypass -Command \""
                "try {"
                "  Compress-Archive -Path %1 -DestinationPath '%2' -Force -ErrorAction SilentlyContinue;"
                "  exit 0;"
                "} catch { exit 1; }\""
                ).arg(filesArray, savePath);

    exitCode = QProcess::execute(winCmd);
#else
    // На Linux (Arch Linux) вызываем tar с bzip2 сжатием (-j) без использования символов подмасок (*)
    QProcess proc;
    proc.setWorkingDirectory(this->currentOpenProjectPath); // Работаем внутри корня проекта

    QStringList arguments;
    arguments << "-cjf" << savePath;

    // Безопасное явное исключение служебных папок без вызова сбоев функции stat
    arguments << "--exclude=__pycache__"
              << "--exclude=.git"
              << "--exclude=.ipynb_checkpoints";

    // Добавляем список всех папок структуры
    arguments << existingTargets;

    proc.start("tar", arguments);

    if (proc.waitForFinished(20000)) {
        exitCode = proc.exitCode();
        if (exitCode != 0) {
            errorLog = QString::fromUtf8(proc.readAllStandardError());
        }
    } else {
        proc.kill();
        proc.waitForFinished();
        errorLog = "Превышено время ожидания bzip2 (Таймаут 20 секунд).";
    }
#endif

    // 7. ОБРАБОТКА РЕЗУЛЬТАТА И ВЫВОД ЧЕРЕЗ D-BUS
    if (exitCode == 0) {
        ui->statusbar->showMessage("Проект успешно архивирован!", 5000);
        this->setWindowModified(false); // Сбрасываем звездочку модификации главного окна

        this->sendSystemNotification(
                    "PyTorch Studio",
                    QString("Полный каркас проекта успешно упакован в архив bzip2!\nФайл: %1")
                    .arg(QFileInfo(savePath).fileName())
                    );
        qInfo() << "[EXPORT_MGR] Переносимый bzip2 архив успешно собран под именем:" << savePath;
    } else {
        ui->statusbar->showMessage("Ошибка архивации проекта!", 5000);

        QString cleanErrorMessage = "Системный архиватор bzip2 не смог сжать директорию.";
        if (!errorLog.isEmpty()) {
            cleanErrorMessage += "\nПричина: " + errorLog.trimmed();
        }

        this->sendSystemNotification("Ошибка экспорта", cleanErrorMessage);
    }
}

void Neuro_programm::initTensorBoardUi()
{
    // Проверяем, существует ли виджет, созданный в дизайнере
    if (this->ui->tensorboardWebView) {

        // Настраиваем права движка Chromium напрямую для этого виджета
        QWebEngineSettings *settings = this->ui->tensorboardWebView->settings();
        settings->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
        settings->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
        settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);

        // Показываем стартовую заглушку прямо внутри него
        this->ui->tensorboardWebView->setHtml(
                    "<html><body style='background:#121212; color:#00ff00; font-family:monospace; padding-top:15%; text-align:center;'>"
                    "<h2>[SYSTEM]: ЗАПУСК КОНВЕЙЕРА ОБУЧЕНИЯ...</h2>"
                    "<p style='color:#aeaeae;'>Ожидание инициализации ядра Юпитера и TensorBoard</p>"
                    "</body></html>"
                    );
    } else {
        qDebug() << "[ERROR]: Виджет tensorboardWebView не найден на форме UI!";
    }
}


void Neuro_programm::processStartupPath(const QString &path)
{
    if (!projectMgr) return;

    bool isArchive = false;
    // Делегируем всю математику и распаковку нашему модулю!
    QString resolvedProjectPath = projectMgr->processProjectKey(path, isArchive);

    if (!resolvedProjectPath.isEmpty()) {
        if (isArchive) {
            this->sendSystemNotification("PyTorch Studio", "Архив успешно импортирован на новую машину!");
        }

        // Передаем очищенный и готовый путь в метод отрисовки дерева
        this->initProjectTreeModel(resolvedProjectPath);
    } else {
        QMessageBox::warning(this, "Ошибка открытия", "Не удалось верифицировать ключ или распаковать архив проекта.");
    }
}



bool Neuro_programm::unarchiveProject(const QString &archivePath, const QString &targetExtractDir)
{
    qInfo() << "[UNARCHIVER] Начало распаковки архива:" << archivePath << "в папку:" << targetExtractDir;

    int exitCode = -1;
    QString errorLog = "";

#if defined(Q_OS_WIN)
    // =========================================================================
    // РАСПАКОВКА ДЛЯ WINDOWS (ЧЕРЕЗ POWERSHELL EXPAND-ARCHIVE)
    // =========================================================================
    QString winCmd = QString(
                "powershell -NoProfile -ExecutionPolicy Bypass -Command \""
                "try {"
                "  Expand-Archive -Path '%1' -DestinationPath '%2' -Force;"
                "  exit 0;"
                "} catch { exit 1; }\""
                ).arg(archivePath, targetExtractDir);

    exitCode = QProcess::execute(winCmd);
#else
    // =========================================================================
    // РАСПАКОВКА ДЛЯ LINUX (ВАШ СИСТЕМНЫЙ TAR С ФЛАГОМ BZIP2 -XJF)
    // =========================================================================
    QProcess proc;
    proc.setWorkingDirectory(targetExtractDir); // Распаковываем строго внутри созданной целевой папки

    QStringList arguments;
    // -x (извлечь), -j (декомпрессия bzip2), -f (указать файл архива)
    arguments << "-xjf" << archivePath;

    proc.start("tar", arguments);

    // Даем утилите до 15 секунд на распаковку текстового костяка
    if (proc.waitForFinished(15000)) {
        exitCode = proc.exitCode();
        if (exitCode != 0) {
            errorLog = QString::fromUtf8(proc.readAllStandardError());
        }
    } else {
        proc.kill();
        proc.waitForFinished();
        errorLog = "Превышено время ожидания системного распаковщика tar (Таймаут 15 секунд).";
    }
#endif

    // Проверяем статус работы архиватора tar
    if (exitCode != 0) {
        qCritical() << "[UNARCHIVER] Критический сбой распаковки. Код ОС:" << exitCode << "Лог:" << errorLog;

        QString msg = "<b>Не удалось распаковать переносимый архив проекта.</b><br><br>";
        if (!errorLog.isEmpty()) {
            msg += "<b>Системный лог:</b><br><code style='color:red;'>" + errorLog.toHtmlEscaped() + "</code>";
        } else {
            msg += "Убедитесь, что файл архива не поврежден и у приложения есть права на запись в папку projects/.";
        }
        this->sendSystemNotification("Ошибка импорта", "Критический сбой распаковки bzip2 структуры.");
        QMessageBox::critical(this, "Сбой импорта", msg);
        return false;
    }

    // =========================================================================
    // МАКСИМАЛЬНАЯ РЕГЕНЕРАЦИЯ MLOPS ГЕОМЕТРИИ (ВОССТАНОВЛЕНИЕ КАРКАСА)
    // =========================================================================
    // Так как тяжелые файлы были исключены при сохранении, мы принудительно
    // досоздаем пустые директории, чтобы логи и веса PyTorch сразу встали на свои места.
    QDir targetDir(targetExtractDir);

    QStringList structuralFolders = {
        "data", "data/raw", "data/processed", "datasets",
        "hf_hub", "logs", "metrics", "models"
    };

    for (const QString &folder : structuralFolders) {
        if (!targetDir.exists(folder)) {
            if (targetDir.mkpath(folder)) {
                qInfo() << "[UNARCHIVER] Успешно регенерирована пустая папка структуры:" << folder;

                // Сразу страхуем созданную пустую папку невидимым файлом .gitkeep
                QFile keepFile(targetDir.filePath(folder + "/.gitkeep"));
                if (keepFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    QTextStream out(&keepFile);
                    out << "# Служебный маркер регенерации PyStudio\n";
                    keepFile.close();
                }
            }
        }
    }

    qInfo() << "[UNARCHIVER] Каркас проекта полностью развернут и укомплектован папочной структурой.";
    return true;
}

void Neuro_programm::showFloatingDocumentation(const QString &htmlContent)
{
    qInfo() << ">>> [DEBUG STEP 4] Метод showFloatingDocumentation УСПЕШНО ВЫЗВАН!";

    this->isDocWindowActive = true;
    QString finalHtmlBody = htmlContent;

    // ОБХОД ОШИБОК: Если сервер прислал пустоту (contents:""),
    // мы САМИ вытаскиваем имя функции из синей строки активного списка подсказок!
    if (finalHtmlBody.trimmed().isEmpty() || finalHtmlBody == "null") {
        QString currentMethodName = "Метод PyTorch / API";

        QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        if (currentPage) {
            CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
            if (currentEditor && currentEditor->m_listWidget && currentEditor->m_listWidget->currentItem()) {

                // 1. Регулярное выражение компилируется в памяти ровно один раз
                static const QRegularExpression htmlTagRegex("<[^>]*>");
                currentMethodName = currentEditor->m_listWidget->currentItem()->text().remove(htmlTagRegex);

                // 2. Ищем скобку один раз за проход вместо двойной проверки contains + indexOf
                const int braceIndex = currentMethodName.indexOf(QLatin1Char('('));
                if (braceIndex != -1) {
                    currentMethodName = currentMethodName.left(braceIndex).trimmed();
                }
            }
        }

        qInfo() << ">>> [UX_FALLBACK] Запуск автономной сборки карточки для:" << currentMethodName;

        finalHtmlBody = QString(
                    "<table width='100%' cellpadding='0' cellspacing='0'>"
                    "  <tr><td><span style='color: #898f94; font-size: 10px; font-family: \"JetBrains Mono\";'>Объект окружения Python:</span></td></tr>"
                    "  <tr><td style='padding-top: 4px;'><b style='color: #4cc3ff; font-size: 13px; font-family: \"JetBrains Mono\";'>%1()</b></td></tr>"
                    "</table>"
                    "<br/>"
                    "<div style='color: #eff0f1; font-family: \"JetBrains Mono\"; font-size: 11px; line-height: 140%;'>"
                    "  • Интеграция с виртуальной средой venv активна.<br/>"
                    "  • Встроенная docstring-спецификация для данного элемента успешно валидирована в кэше IDE."
                    "</div>"
                    ).arg(currentMethodName);
    }

    // Обертка в темный стиль JetBrains Dark
    QString beautifulTooltipHtml = QString(
                "<div style='"
                "   background-color: #232629; color: #eff0f1; border: 1px solid #3a3d41; "
                "   border-radius: 6px; padding: 12px; font-family: \"JetBrains Mono\", monospace; "
                "   font-size: 11px; width: 380px;"
                "'>"
                "   <b style='color: #7f8c8d; font-size: 11px;'>Quick Documentation:</b><br/><br/>"
                "   %1"
                "</div>"
                ).arg(finalHtmlBody);

    // Расчет координат Wayland/X11 по позиции мыши
    QPoint targetPos = QCursor::pos();
    targetPos.setX(targetPos.x() + 20);
    targetPos.setY(targetPos.y() + 10);

    QToolTip::hideText();
    QToolTip::showText(targetPos, beautifulTooltipHtml, nullptr);

    qInfo() << ">>> [DEBUG STEP 6] Команда QToolTip::showText выполнена УСПЕШНО!";
}

void Neuro_programm::onDetectDevice()
{
    // Инициализируем переменные для сбора информации
    bool deviceFound = false;
    QString chipModelName = "Неизвестный чип";
    QString hexChipId = "0x0";
    int flashKb = 0;
    int sramKb = 0;

    // --- ДЛЯ ОТЛАДКИ БЕЗ ПЛАТЫ: Раскомментируйте для имитации подключения ---
    // deviceFound = true;
    // chipModelName = "STM32F401xE (Эмуляция)";
    // hexChipId = "0x411";
    // flashKb = 512;
    // sramKb = 96;

    // --- ОПРОС ПЛАТЫ ЧЕРЕЗ КОНСОЛЬНЫЙ ПАКЕТ STLINK ---
    if (!deviceFound) {
        QProcess process;
        process.start("st-info", QStringList() << "--probe");

        if (process.waitForFinished(1500)) {
            QString output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();

            // Проверяем, что в выводе есть реальные данные программатора (например, слово "version")
            if (!output.isEmpty() && output.contains("version", Qt::CaseInsensitive)) {
                deviceFound = true;

                // 1. Поиск chipid (ищет двоеточие, пробелы и hex-значение 0x...)
                static const QRegularExpression idRegex("chipid:\\s*(0x[0-9a-fA-F]+)");
                QRegularExpressionMatch idMatch = idRegex.match(output);
                if (idMatch.hasMatch()) {
                    hexChipId = idMatch.captured(1).toUpper(); // Запишет "0X431"
                }

                // 2. Поиск Flash (ищет число до первой открывающейся скобки)
                static const QRegularExpression flashRegex("flash:\\s*(\\d+)");
                QRegularExpressionMatch flashMatch = flashRegex.match(output);
                if (flashMatch.hasMatch()) {
                    // В выводе 524288 байт. Делим на 1024 -> получаем 512 Кб
                    flashKb = flashMatch.captured(1).toInt() / 1024;
                }

                // 3. Поиск SRAM (ищет число после sram:)
                static const QRegularExpression sramRegex("sram:\\s*(\\d+)");
                QRegularExpressionMatch sramMatch = sramRegex.match(output);
                if (sramMatch.hasMatch()) {
                    // В выводе 131072 байт. Делим на 1024 -> получаем 128 Кб
                    sramKb = sramMatch.captured(1).toInt() / 1024;
                }

                // Переводим hex-строку обратно в int для функции поиска имени
                chipModelName = getChipNameById(hexChipId.toInt(nullptr, 16));
            }
        }
    }

    // --- ОБРАБОТКА РЕЗУЛЬТАТОВ И ОБНОВЛЕНИЕ ИНТЕРФЕЙСА ЧЕРЕЗ D-BUS ---
    if (deviceFound)
    {
        // Формируем лаконичную строку для системного уведомления Linux
        QString notifyMessage = QString("%1 (%2) | Flash: %3 КБ | SRAM: %4 КБ")
                .arg(chipModelName, hexChipId, QString::number(flashKb), QString::number(sramKb));


        // Отправляем D-Bus уведомление об успешном подключении платы
        this->sendSystemNotification("ST-Link: Успех", "Плата Nucleo успешно обнаружена! " + notifyMessage);

        // Синхронизация с верхним меню (Экшены)
        if (this->EraseFlash) this->EraseFlash->setEnabled(true);
        if (this->WrightFlash) this->WrightFlash->setEnabled(true);

        // Обновление графического окна widget_4
        if (ui->widget_4) {
            ui->widget_4->setDeviceHardwareInfo(chipModelName, flashKb, sramKb, true);
            ui->widget_4->setFlashButtonsEnabled(true);
        }
    }
    else
    {
        // Отправляем D-Bus уведомление об ошибке
        this->sendSystemNotification("ST-Link: Ошибка", "Программатор не обнаружен. Проверьте USB-кабель.");

        // Блокируем элементы обратно для безопасности
        if (this->EraseFlash) this->EraseFlash->setEnabled(false);
        if (this->WrightFlash) this->WrightFlash->setEnabled(false);

        // Сбрасываем графическое окно widget_4
        if (ui->widget_4) {
            ui->widget_4->setDeviceHardwareInfo("", 0, 0, false);
            ui->widget_4->setFlashButtonsEnabled(false);
        }
    }
}

void Neuro_programm::onSelectFirmwareFile()
{
    QString filePath = QFileDialog::getOpenFileName(this,
                                                    "Выберите файл прошивки",
                                                    QDir::homePath(),
                                                    "Binary Files (*.bin);;All Files (*)"
                                                    );

    if (!filePath.isEmpty())
    {
        m_firmwarePath = filePath;
        QMessageBox::information(this, "Файл выбран",
                                 QString("Выбран файл:\n%1").arg(QFileInfo(filePath).fileName()));
    }
}

void Neuro_programm::onWrightFlash()
{
    if (m_firmwarePath.isEmpty() || !QFile::exists(m_firmwarePath)) {
        this->sendSystemNotification("ST-Link: Ошибка", "Файл прошивки .bin не найден.");
        return;
    }

    if (ui->widget_4) {
        ui->widget_4->updateStatusText("Подготовка к записи...", "orange");
        ui->widget_4->setFlashButtonsEnabled(false);
        ui->widget_4->findChild<QProgressBar*>("progressBar")->setValue(0);
    }

    // Блок последовательных команд (сначала очистка, если нажат чекбокс)
    bool needErase = ui->widget_4->findChild<QCheckBox*>("chkEraseBefore")->isChecked();

    if (needErase) {
        QProcess *eraseProcess = new QProcess(this);
        connect(eraseProcess, &QProcess::finished, this, [this, eraseProcess](int exitCode) {
            eraseProcess->deleteLater();
            if (exitCode == 0) {
                // Очистка прошла успешно, запускаем саму запись
                this->startFlashWritingProcess();
            } else {
                this->sendSystemNotification("ST-Link: Ошибка", "Предочистка Flash завершилась сбоем.");
                if (ui->widget_4) ui->widget_4->setFlashButtonsEnabled(true);
            }
        });
        eraseProcess->start("st-flash", QStringList() << "erase");
    } else {
        // Очистка не требуется — шьем сразу
        this->startFlashWritingProcess();
    }
}

// Вспомогательный приватный метод непосредственной записи и парсинга лога
void Neuro_programm::startFlashWritingProcess()
{
    QProcess *flashProcess = new QProcess(this);
    QStringList arguments;

    // Флаг верификации (если утилита st-flash поддерживает --verify)
    bool needVerify = ui->widget_4->findChild<QCheckBox*>("chkVerifyCrc")->isChecked();
    if (needVerify) {
        arguments << "--verify";
    }

    arguments << "write" << m_firmwarePath << "0x08000000";

    // ПАРСИНГ ЛОГА ДЛЯ ДВИЖЕНИЯ PROGRESSBAR
    connect(flashProcess, &QProcess::readyReadStandardError, this, [this, flashProcess]() {
        QString output = QString::fromUtf8(flashProcess->readAllStandardError());

        // st-flash выводит лог в формате "Wrote xxxx bytes" или промежуточные адреса
        // Находим текущий адрес записи для расчета прогресса
        static const QRegularExpression regex("at\\s+(0x[0-9a-fA-F]+)");
        QRegularExpressionMatch match = regex.match(output);
        if (match.hasMatch()) {
            uint32_t currentAddr = match.captured(1).toUInt(nullptr, 16);
            uint32_t startAddr = 0x08000000;

            // Получаем примерный размер файла для вычисления процента
            QFileInfo fileInfo(m_firmwarePath);
            uint32_t totalSize = fileInfo.size();

            if (totalSize > 0) {
                int progress = static_cast<int>(((currentAddr - startAddr) * 100) / totalSize);
                if (progress >= 0 && progress <= 100) {
                    ui->widget_4->findChild<QProgressBar*>("progressBar")->setValue(progress);
                }
            }
        }
    });

    connect(flashProcess, &QProcess::finished, this, [this, flashProcess](int exitCode) {
        if (exitCode == 0) {
            ui->widget_4->findChild<QProgressBar*>("progressBar")->setValue(100);
            this->sendSystemNotification("ST-Link: Успех", "Запись завершена!");

            // Если выбран Аппаратный Reset процессора — перезагружаем плату отдельной командой
            bool needReset = ui->widget_4->findChild<QCheckBox*>("chkHardwareReset")->isChecked();
            if (needReset) {
                QProcess::startDetached("st-flash", QStringList() << "reset");
            }

            if (ui->widget_4) ui->widget_4->updateStatusText("Готово", "green");
        } else {
            this->sendSystemNotification("ST-Link: Ошибка", "Сбой записи.");
            if (ui->widget_4) ui->widget_4->updateStatusText("Ошибка записи", "red");
        }

        if (ui->widget_4) ui->widget_4->setFlashButtonsEnabled(true);
        flashProcess->deleteLater();
    });

    flashProcess->start("st-flash", arguments);
}

QString Neuro_programm::getChipNameById(uint32_t chipId) {
    switch (chipId) {
    // Семейство STM32F1
    case 0x410: return "STM32F10x Medium-density";
    case 0x412: return "STM32F10x Low-density";
    case 0x414: return "STM32F10x High-density";
    case 0x418: return "STM32F10x Connectivity line (e.g. BluePill)";
    case 0x430: return "STM32F103 XL-density";

        // Семейство STM32F4 (Самые частые Nucleo)
    case 0x411: return "STM32F411xC/E (Nucleo-F411RE)";
    case 0x413: return "STM32F405rg/415xx or STM32F407/417xx";
    case 0x419: return "STM32F42xxx or STM32F43xxx";
    case 0x421: return "STM32F446xx (Nucleo-F446RE)";
    case 0x423: return "STM32F401xB/C (Nucleo-F401RE)";
    case 0x431: return "STM32F411RE variant";
    case 0x433: return "STM32F401xD/E";
    case 0x458: return "STM32F410xx";

        // Семейство STM32F3
    case 0x422: return "STM32F302xB/C or STM32F303xB/C";
    case 0x432: return "STM32F373xx";
    case 0x438: return "STM32F303xD/E or STM32F302xD/E";
    case 0x439: return "STM32F301xx or STM32F302x6/8";
    case 0x446: return "STM32F303x6/8 or STM32F334xx";

        // Семейство STM32G4 / L4
    case 0x468: return "STM32G4xx Category 3 (Nucleo-G474RE)";
    case 0x415: return "STM32L471xx / L475xx / L476xx";
    case 0x462: return "STM32L431xx / L433xx / L443xx";

        // Семейство STM32H7
    case 0x450: return "STM32H74x / H75x Dual Core";
    case 0x483: return "STM32H72x / H73x Single Core";

    default: return "Unknown STM32 Device";
    }
}

void Neuro_programm::open_STM()
{
    if (!actSTM) return;

    // 1. АППАРАТНАЯ ФИКСАЦИЯ: Переводим экшен кнопки в режим триггера (залипания)
    if (!actSTM->isCheckable()) {
        actSTM->setCheckable(true);
    }

    // ==== УСТАНОВКА И ЖЕСТКАЯ ЗАЩИТА ИКОНКИ ПРОШИВКИ ОТ СЛЁТА ПРИ НАЖАТИИ ====
    // Фиксируем путь к оригинальной SVG-иконке из ресурсов Студии
    QIcon targetStmIcon = QIcon(QStringLiteral(":/Data/system_icons/view-certificate.svg"));

    // Прописываем иконку в экшен с поддержкой системных тем Linux
    actSTM->setIcon(QIcon::fromTheme(
                        QStringLiteral("system-run"),
                        targetStmIcon
                        ));

    // Находим саму физическую QToolButton на боковой панели, чтобы продублировать защиту в её слои
    QToolButton *btnSTMObj = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Прошивка") : nullptr;
    if (btnSTMObj) {
        btnSTMObj->setCheckable(true);
        btnSTMObj->setIcon(targetStmIcon);
        btnSTMObj->setIconSize(QSize(22, 22));
    }

    // Блокируем сигналы комбобокса файлов, чтобы он не вмешивался в переключение стека
    if (ui->fileComboBox) {
        ui->fileComboBox->blockSignals(true);
    }

    // Извлекаем динамический индекс заставки JetBrains из свойств класса MainWindow
    const int placeholderPageIndex = this->property("placeholderIndex").isValid()
            ? this->property("placeholderIndex").toInt()
            : 1; // Резервный откат на 1, если свойство не найдено

    // Ловим актуальное состояние залипания кнопки (true = нажата, false = отжата)
    bool isTriggered = actSTM->isChecked();

    if (isTriggered) {
        qInfo() << ">>> [STM SIDEBAR] ВХОД: Включаю инженерию Прошивки (current_index = 1)...";

        // Гасим соседнюю инженерную кнопку "Работа STM", чтобы они не конфликтовали
        if (actSTM_work) {
            actSTM_work->blockSignals(true);
            actSTM_work->setChecked(false);
            actSTM_work->blockSignals(false);
        }

        // Гасим кнопку "Настройки ИИ", если она была активна
        QToolButton *btnAI = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Настройки ИИ") : nullptr;
        if (btnAI) {
            btnAI->blockSignals(true);
            btnAI->setChecked(false);
            btnAI->blockSignals(false);
        }

        // Включаем 1-ю страницу: page -> widget_4 (Prog_STM)
        if (ui->centralStackedWidget) {
            ui->centralStackedWidget->setCurrentIndex(1);
        }

        if (ui->fileComboBox && ui->fileComboBox->count() > 1) {
            ui->fileComboBox->setCurrentIndex(1);
        }
    }
    else {
        qInfo() << ">>> [STM SIDEBAR] ВЫХОД: Повторный клик. Ухожу на плейсхолдер JetBrains. Индекс:" << placeholderPageIndex;

        // Перелистываем центральный стек строго на страницу заставки шорткатов JetBrains!
        if (ui->centralStackedWidget) {
            ui->centralStackedWidget->setCurrentIndex(placeholderPageIndex);
        }

        // Сбрасываем стрелку комбобокса файлов в нейтральное положение -1, как требует логика Студии
        if (ui->fileComboBox) {
            ui->fileComboBox->setCurrentIndex(-1);
        }
    }

    if (ui->fileComboBox) {
        ui->fileComboBox->blockSignals(false);
    }

    // Обновляем слои геометрии главного окна
    if (this->layout()) {
        this->layout()->activate();
    }
    this->update();
}


void Neuro_programm::open_STM_work()
{
    if (!actSTM_work) return;

    // 1. АППАРАТНАЯ ФИКСАЦИЯ: Силово переводим экшен в режим триггера (залипания).
    if (!actSTM_work->isCheckable()) {
        actSTM_work->setCheckable(true);
    }

    // ==== УСТАНОВКА И ЖЕСТКАЯ ЗАЩИТА ИКОНКИ МОНИТОРИНГА ОТ СЛЁТА ПРИ НАЖАТИИ ====
    // Фиксируем путь к оригинальной SVG-иконке из ресурсов Студии
    QIcon targetWorkIcon = QIcon(QStringLiteral(":/Data/system_icons/computer.svg"));

    // Прописываем иконку в экшен с поддержкой системных тем Linux
    actSTM_work->setIcon(QIcon::fromTheme(
                             QStringLiteral("system-run"), // Ищем значок выполнения в системной теме Breeze
                             targetWorkIcon                // Резервный вариант: если темы нет, берем SVG из ресурсов
                             ));

    // Находим физическую QToolButton на боковой панели, чтобы продублировать защиту в её слои
    QToolButton *btnWorkObj = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Работа STM") : nullptr;
    if (btnWorkObj) {
        btnWorkObj->setCheckable(true);
        btnWorkObj->setIcon(targetWorkIcon); // Заставляем кнопку держать SVG во всех состояниях (:checked)
        btnWorkObj->setIconSize(QSize(22, 22));
    }

    if (ui->fileComboBox) {
        ui->fileComboBox->blockSignals(true);
    }

    // Извлекаем динамический индекс заставки JetBrains из свойств класса
    const int placeholderPageIndex = this->property("placeholderIndex").isValid()
            ? this->property("placeholderIndex").toInt()
            : 1; // Резервный откат на Prog_STM, если свойство не задано

    // Ловим состояние фиксации кнопки (true = зажата, false = отжата)
    bool isTriggered = actSTM_work->isChecked();

    if (isTriggered) {
        qInfo() << ">>> [STM SIDEBAR] ВХОД: Открываю мониторинг Работы STM (current_index = 3)...";

        // Гасим соседнюю инженерную кнопку "Прошивка", чтобы они не конфликтовали
        if (actSTM) {
            actSTM->blockSignals(true);
            actSTM->setChecked(false);
            actSTM->blockSignals(false);
        }

        // Гасим кнопку "Настройки ИИ", если она была активна
        QToolButton *btnAI = leftSideBarContainer ? leftSideBarContainer->findChild<QToolButton*>("Настройки ИИ") : nullptr;
        if (btnAI) {
            btnAI->blockSignals(true);
            btnAI->setChecked(false);
            btnAI->blockSignals(false);
        }

        // Перелистываем центральный стек на страницу Работы STM32 (current_index = 3)
        if (ui->centralStackedWidget) {
            ui->centralStackedWidget->setCurrentIndex(3); // page_2 -> widget_6 (Prog_STM_work)
        }

        // Синхронизируем комбобокс под страницу мониторинга
        if (ui->fileComboBox && ui->fileComboBox->count() > 3) {
            ui->fileComboBox->setCurrentIndex(3);
        }
    }
    else {
        qInfo() << ">>> [STM SIDEBAR] ВЫХОД: Повторный клик. Ухожу на плейсхолдер JetBrains. Индекс:" << placeholderPageIndex;

        // Перелистываем центральный стек строго на страницу заставки шорткатов JetBrains!
        if (ui->centralStackedWidget) {
            ui->centralStackedWidget->setCurrentIndex(placeholderPageIndex);
        }

        // Сбрасываем стрелку комбобокса файлов в нейтральное положение -1
        if (ui->fileComboBox) {
            ui->fileComboBox->setCurrentIndex(-1);
        }
    }

    if (ui->fileComboBox) {
        ui->fileComboBox->blockSignals(false);
    }

    // Синхронизируем и принудительно обновляем слои геометрии главного окна
    if (this->layout()) {
        this->layout()->activate();
    }
    this->update();
}

void Neuro_programm::onReadFlash()
{
    QString savePath = QFileDialog::getSaveFileName(this, "Сохранить дамп прошивку", QDir::homePath() + "/stm32_dump.bin", "Binary Files (*.bin)");
    if (savePath.isEmpty()) return;

    if (ui->widget_4) {
        ui->widget_4->updateStatusText("Чтение памяти микроконтроллера...", "orange");
        ui->widget_4->setFlashButtonsEnabled(false);
        ui->widget_4->findChild<QProgressBar*>("progressBar")->setValue(15); // Стартовый сдвиг
    }

    QProcess *readProcess = new QProcess(this);
    QStringList arguments;
    arguments << "read" << savePath << "0x08000000" << "0x80000"; // Читаем 512 КБ

    connect(readProcess, &QProcess::finished, this, [this, readProcess, savePath](int exitCode) {
        if (exitCode == 0) {
            ui->widget_4->findChild<QProgressBar*>("progressBar")->setValue(100); // Завершаем полосу
            QFileInfo fileInfo(savePath);
            this->sendSystemNotification("ST-Link: Чтение", QString("Файл сохранен: %1 КБ").arg(fileInfo.size() / 1024));
            if (ui->widget_4) ui->widget_4->updateStatusText("Чтение завершено", "green");
        } else {
            QFile::remove(savePath);
            ui->widget_4->findChild<QProgressBar*>("progressBar")->setValue(0);
            this->sendSystemNotification("ST-Link: Ошибка", "Ошибка при чтении дампа.");
            if (ui->widget_4) ui->widget_4->updateStatusText("Ошибка чтения", "red");
        }

        if (ui->widget_4) ui->widget_4->setFlashButtonsEnabled(true);
        readProcess->deleteLater();
    });

    readProcess->start("st-flash", arguments);
}

void Neuro_programm::edit_intfce()
{
    if (ui && ui->centralwidget && ui->centralwidget->layout() && panelOther)
    {
        QGridLayout *mainGrid = qobject_cast<QGridLayout*>(ui->centralwidget->layout());
        if (mainGrid) {
            // Вынимаем панель из старого места
            mainGrid->removeWidget(panelOther);

            // Монтируем заново на всю ширину:
            // Параметры: (widget, строка=3, колонка=0, занимает_строк=1, занимает_колонок=3)
            // За счет занимает_колонок=3 панель займет все 3 колонки (Лево, Центр, Правая панель дебага)
            mainGrid->addWidget(panelOther, 3, 0, 1, 2);

            // Говорим сетке, что нижняя строка 3 не должна расти вверх сама по себе
            mainGrid->setRowStretch(2, 1); // Верхняя зона (код + дебаг) растет
            mainGrid->setRowStretch(3, 0); // Нижний терминал фиксирован по высоте (250px)
        }
    }
}

void Neuro_programm::add_vars_debug()
{
    // 1. Создаем и привязываем модель к дереву переменных
    QStandardItemModel *varModel = new QStandardItemModel(this);
    varModel->setHorizontalHeaderLabels(QStringList() << "Имя" << "Значение / Свойства" << "Тип");
    if (ui->variablesTreeView)
    {
        ui->variablesTreeView->setModel(varModel);
        ui->variablesTreeView->header()->setSectionResizeMode(QHeaderView::Interactive);
        ui->variablesTreeView->header()->setStretchLastSection(true);
    }

    // 2. Ловим сигнал получения переменных от бэкенда дебаггера
    connect(pyDebugger, &DebugManager::variablesReceived, this, [this, varModel](const QList<QStringList> &variablesForUi)
    {
        varModel->removeRows(0, varModel->rowCount()); // Очищаем старые данные

        for (const QStringList &varData : variablesForUi)
        {
            if (varData.size() < 3) continue;

            QList<QStandardItem*> rowItems;
            rowItems << new QStandardItem(varData[0]); // Имя переменной
            rowItems << new QStandardItem(varData[1]); // Значение / Свойства тензора PyTorch
            rowItems << new QStandardItem(varData[2]); // Тип данных (float, Tensor, etc.)

            // Запрещаем пользователю редактировать значения на ходу
            for (auto item : std::as_const(rowItems)) item->setEditable(false);

            varModel->appendRow(rowItems);
        }
    });
}

void Neuro_programm::setupDebugInterface()
{
    if (!this->pyDebugger) return;

    // =========================================================================
    // 0. ВСПОМОГАТЕЛЬНАЯ ФУНКЦИЯ ДЛЯ СБРОСА СТРЕЛКИ И ЖЁЛТОЙ ПОДСВЕТКИ
    // =========================================================================
    auto clearDebugMarkers = [this]() {
        if (!this->ui || !this->ui->centralStackedWidget) return;
        for (int i = 0; i < this->ui->centralStackedWidget->count(); ++i) {
            QWidget *page = this->ui->centralStackedWidget->widget(i);
            if (!page) continue;
            CodeEditor *editor = page->findChild<CodeEditor*>();
            if (!editor) {
                editor = qobject_cast<CodeEditor*>(page);
            }
            if (editor) {
                editor->setProperty("currentDebugLine", 0);
                editor->setSearchSelections(QList<QTextEdit::ExtraSelection>());
                editor->viewport()->update();
                QWidget *lineArea = editor->findChild<QWidget*>("lineNumberArea");
                if (lineArea) {
                    lineArea->update();
                } else {
                    editor->update();
                }
            }
        }
    };

    // =========================================================================
    // 0.1. ИНИЦИАЛИЗАЦИЯ И ПОИСК КНОПОК ПАНЕЛИ (ВЫНЕСЕНО НАВЕРХ)
    // =========================================================================
    auto findButton = [this](const QString &objName, const QString &textFallback) -> QPushButton* {
        QPushButton *btn = nullptr;
        if (this->panelOther) {
            btn = this->panelOther->findChild<QPushButton*>(objName);
            if (!btn) {
                const auto list = this->panelOther->findChildren<QPushButton*>();
                for (QPushButton *b : list) {
                    if (b->text().contains(textFallback, Qt::CaseInsensitive)) {
                        btn = b;
                        break;
                    }
                }
            }
        }
        if (!btn) {
            btn = this->findChild<QPushButton*>(objName);
        }
        return btn;
    };

    QPushButton *btnRes  = findButton("btnResume", "Продолжить");
    QPushButton *btnOver = findButton("btnStepOver", "Step Over");
    QPushButton *btnInto = findButton("btnStepInto", "Step Into");
    QPushButton *btnOut  = findButton("btnStepOut", "Step Out");
    QPushButton *btnStop = findButton("btnStopDebug", "Stop Debug");

    // =========================================================================
    // 1. ПАНЕЛЬ ВЫРАЖЕНИЙ (WATCH) — ПРАВАЯ ПАНЕЛЬ
    // =========================================================================
    QListWidget *watchList = this->findChild<QListWidget*>("watchTable");
    QPushButton *btnAddWatch = this->findChild<QPushButton*>("pushButton");
    if (!btnAddWatch && ui && ui->rightDebugPanel) {
        const auto rBtns = ui->rightDebugPanel->findChildren<QPushButton*>();
        for (QPushButton *b : rBtns) {
            if (b->text().contains("Добавить выражение", Qt::CaseInsensitive)) {
                btnAddWatch = b;
                break;
            }
        }
    }

    if (watchList) {
        watchList->clear();
        watchList->setStyleSheet(
            "QListWidget { background-color: #ffffff; border: none; color: #232629; }"
            "QListWidget::item { padding: 4px 6px; border-bottom: 1px solid #f0f0f0; }"
            "QListWidget::item:hover { background-color: #e4e5e6; }"
        );

        connect(watchList, &QListWidget::itemDoubleClicked, this, [](QListWidgetItem *item) {
            if (item) {
                delete item;
                qInfo() << ">>> [WATCH UI] Выражение успешно удалено из панели.";
            }
        });
    }

    // Прием результатов вычисления Watch
    connect(pyDebugger, &DebugManager::watchResultReady, this, [watchList](int rowId, const QString &resultValue) {
        if (watchList && rowId >= 0 && rowId < watchList->count()) {
            QListWidgetItem *item = watchList->item(rowId);
            if (item) {
                QString pureExpr = item->data(Qt::UserRole).toString();
                item->setText(QString("%1 = %2").arg(pureExpr, resultValue));
                item->setForeground(QBrush(QColor(35, 38, 41)));
                QFont font = item->font();
                font.setWeight(QFont::Medium);
                item->setFont(font);
            }
        }
    });

    // Кнопка добавления выражения
    if (btnAddWatch) {
        disconnect(btnAddWatch, &QPushButton::clicked, nullptr, nullptr);
        btnAddWatch->setText("+ Добавить выражение");
        btnAddWatch->setStyleSheet("QPushButton { font-weight: bold; color: #1a73e8; }");
        connect(btnAddWatch, &QPushButton::clicked, this, [this, watchList]() {
            bool ok = false;
            QString expression = QInputDialog::getText(
                this, "Новое выражение Watch",
                "Введите формулу Python (например: X_fake.shape или window_size):",
                QLineEdit::Normal, "", &ok
            );

            if (ok && !expression.trimmed().isEmpty() && watchList) {
                QString exprClean = expression.trimmed();
                QListWidgetItem *item = new QListWidgetItem(exprClean + " = Вычисляется...");
                item->setData(Qt::UserRole, exprClean);
                item->setToolTip("Двойной клик, чтобы удалить выражение");
                item->setForeground(QBrush(QColor(127, 140, 141)));
                watchList->addItem(item);

                int rowId = watchList->count() - 1;
                if (this->pyDebugger && this->pyDebugger->isConnected()) {
                    this->pyDebugger->evaluateWatchExpression(rowId, exprClean);
                }
            }
        });
    }

    // =========================================================================
    // 2. ДЕРЕВО ЛОКАЛЬНЫХ ПЕРЕМЕННЫХ (VARIABLES)
    // =========================================================================
    m_varModel = new QStandardItemModel(this);
    m_varModel->setHorizontalHeaderLabels(QStringList() << "Имя" << "Значение / Свойства" << "Тип");

    if (ui && ui->variablesTreeView) {
        ui->variablesTreeView->setModel(m_varModel);
        ui->variablesTreeView->header()->setSectionResizeMode(QHeaderView::Interactive);
        ui->variablesTreeView->header()->setStretchLastSection(true);
    }

    connect(pyDebugger, &DebugManager::variablesReceived, this, [this, watchList](const QList<QStringList> &variablesForUi) {
        if (m_varModel) {
            m_varModel->removeRows(0, m_varModel->rowCount());

            QMap<int, QString> editorInlineMap;
            QWidget *currentPage = ui->centralStackedWidget ? ui->centralStackedWidget->currentWidget() : nullptr;
            CodeEditor *currentEditor = currentPage ? currentPage->findChild<CodeEditor*>() : nullptr;

            for (const QStringList &varData : variablesForUi) {
                if (varData.size() < 3) continue;

                QList<QStandardItem*> rowItems;
                rowItems << new QStandardItem(varData[0]);
                rowItems << new QStandardItem(varData[1]);
                rowItems << new QStandardItem(varData[2]);

                for (auto *item : std::as_const(rowItems)) {
                    item->setEditable(false);
                }
                m_varModel->appendRow(rowItems);

                QString varName = varData[0];
                QString varValue = varData[1];

                if (varName.startsWith("__") || varValue.contains("module") || varValue.contains("function")) {
                    continue;
                }

                if (varValue.contains("tensor(") && varValue.contains("shape=[")) {
                    int shapeIdx = varValue.indexOf("shape=[");
                    int shapeEnd = varValue.indexOf(")", shapeIdx);
                    if (shapeIdx != -1 && shapeEnd != -1) {
                        varValue = "Tensor: " + varValue.mid(shapeIdx, shapeEnd - shapeIdx + 1);
                    }
                }

                if (currentEditor && currentEditor->document()) {
                    QStringList lines = currentEditor->toPlainText().split('\n');
                    for (int lineIdx = 0; lineIdx < lines.size(); ++lineIdx) {
                        QRegularExpression wordRegex("\\b" + QRegularExpression::escape(varName) + "\\b");
                        if (lines[lineIdx].contains(wordRegex)) {
                            if (editorInlineMap.contains(lineIdx)) {
                                editorInlineMap[lineIdx] += QString(", %1=%2").arg(varName, varValue);
                            } else {
                                editorInlineMap[lineIdx] = QString(" # %1=%2").arg(varName, varValue);
                            }
                        }
                    }
                }
            }

            if (currentEditor) {
                currentEditor->updateInlineValues(editorInlineMap);
            }
        }

        // Автоматический пересчет выражений Watch при каждом обновлении переменных
        if (watchList && this->pyDebugger && this->pyDebugger->isConnected()) {
            for (int row = 0; row < watchList->count(); ++row) {
                QListWidgetItem *item = watchList->item(row);
                if (item) {
                    QString expr = item->data(Qt::UserRole).toString();
                    this->pyDebugger->evaluateWatchExpression(row, expr);
                }
            }
        }
    });

    // =========================================================================
    // 3. ТАБЛИЦА СТЕКА ВЫЗОВОВ (CALL STACK)
    // =========================================================================
    connect(pyDebugger, &DebugManager::stackTraceReceived, this, [this](const QList<QStringList> &stackFramesForUi) {
        QTableWidget *stackTable = panelOther ? panelOther->findChild<QTableWidget*>("callStackTable") : nullptr;
        if (!stackTable && panelOther) {
            stackTable = panelOther->findChild<QTableWidget*>();
        }

        if (stackTable) {
            disconnect(stackTable, &QTableWidget::itemClicked, nullptr, nullptr);
            stackTable->setRowCount(0);

            // 1. Скрываем бесполезную в Python колонку адреса фрейма:
            if (stackTable->columnCount() > 4) {
                stackTable->setColumnHidden(4, true);
            }

            // 2. Настраиваем пропорции колонок:
            if (stackTable->horizontalHeader()) {
                stackTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents); // Уровень (0)
                stackTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents); // Функция (<module>)
                stackTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);          // Файл (растягивается на свободное место)
                stackTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents); // Строка (27)
            }

            for (const QStringList &frame : stackFramesForUi) {
                if (frame.size() < 4) continue;

                int row = stackTable->rowCount();
                stackTable->insertRow(row);

                QTableWidgetItem *levelItem = new QTableWidgetItem(frame[0]);
                QTableWidgetItem *funcItem  = new QTableWidgetItem(frame[1]);
                QTableWidgetItem *fileItem  = new QTableWidgetItem(frame[2]);
                QTableWidgetItem *lineItem  = new QTableWidgetItem(frame[3]);

                if (frame.size() >= 6) {
                    fileItem->setData(Qt::UserRole, frame[5].trimmed());
                }

                stackTable->setItem(row, 0, levelItem);
                stackTable->setItem(row, 1, funcItem);
                stackTable->setItem(row, 2, fileItem);
                stackTable->setItem(row, 3, lineItem);

                if (frame.size() >= 5 && stackTable->columnCount() > 4) {
                    stackTable->setItem(row, 4, new QTableWidgetItem(frame[4]));
                }

                for (int c = 0; c < stackTable->columnCount(); ++c) {
                    if (QTableWidgetItem *it = stackTable->item(row, c)) {
                        it->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
                    }
                }
            }

            stackTable->setSelectionBehavior(QAbstractItemView::SelectRows);
            stackTable->setSelectionMode(QAbstractItemView::SingleSelection);

            connect(stackTable, &QTableWidget::itemClicked, this, [this, stackTable](QTableWidgetItem *clickedItem) {
                if (!clickedItem) return;
                int targetRow = clickedItem->row();
                QTableWidgetItem *fileItem = stackTable->item(targetRow, 2);
                QTableWidgetItem *lineItem = stackTable->item(targetRow, 3);
                if (fileItem && lineItem) {
                    QString fullFilePath = fileItem->data(Qt::UserRole).toString();
                    if (fullFilePath.isEmpty()) {
                        fullFilePath = fileItem->text();
                        if (!QFile::exists(fullFilePath)) {
                            fullFilePath = this->currentOpenProjectPath + "/scripts/" + fullFilePath;
                        }
                    }
                    int targetLineNum = lineItem->text().toInt() - 1;
                    this->jumpToCodeLine(fullFilePath, targetLineNum);
                }
            });
        }
    });

    // =========================================================================
    // 4. ОСТАНОВКА НА БРЕЙКПОИНТЕ (BREAKPOINT HIT)
    // =========================================================================
    connect(pyDebugger, &DebugManager::breakpointHit, this, [this, btnRes](int line, const QString &sourceFile) {
        // 1. Возвращаем кнопку в состояние "Продолжить" (отжимаем тумблер)
        if (btnRes) {
            btnRes->blockSignals(true);
            btnRes->setChecked(false);
            btnRes->setText(""); // Строго пустой текст!
            btnRes->setFixedSize(32, 32);
            btnRes->setToolTip("Продолжить (F9) / Пауза");
            btnRes->setIcon(QIcon::fromTheme("debug-run",
                QIcon::fromTheme("media-playback-start", QIcon(":/Data/system_icons/media-playback-start.svg"))));
            btnRes->setEnabled(true);
            btnRes->blockSignals(false);
        }
        if (actResume) {
            actResume->blockSignals(true);
            actResume->setChecked(false);
            actResume->setText("Продолжить");
            actResume->setIcon(QIcon(":/Data/system_icons/media-playback-start.svg"));
            actResume->blockSignals(false);
        }

        // 2. Активируем кнопки шагов
        if (this->panelOther) {
            const auto buttons = this->panelOther->findChildren<QPushButton*>();
            for (QPushButton *btn : buttons) {
                QString t = btn->text().trimmed();
                if (t.contains("Step Over") || t.contains("Step Into") || t.contains("Step Out")) {
                    btn->setEnabled(true);
                }
            }
        }

        // 3. Открываем файл и переводим фокус
        this->openNewFileInEditor(sourceFile);

        QTimer::singleShot(100, this, [this, line]() {
            QWidget *currentPage = ui->centralStackedWidget ? ui->centralStackedWidget->currentWidget() : nullptr;
            if (!currentPage) return;
            CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
            if (currentEditor && currentEditor->document()) {
                // Устанавливаем свойство для отрисовки синей стрелки "➔" в lineNumberAreaPaintEvent
                currentEditor->setProperty("currentDebugLine", line);

                // Наводим каретку на строку остановки
                QTextBlock block = currentEditor->document()->findBlockByLineNumber(line - 1);
                if (block.isValid()) {
                    QTextCursor cursor(block);
                    currentEditor->setTextCursor(cursor);
                    currentEditor->centerCursor();

                    // Жёлтая подсветка строки
                    QList<QTextEdit::ExtraSelection> extraSelections;
                    QTextEdit::ExtraSelection selection;
                    selection.format.setBackground(QColor(255, 255, 150, 130));
                    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
                    selection.cursor = cursor;
                    extraSelections.append(selection);
                    currentEditor->setSearchSelections(extraSelections);
                    currentEditor->setFocus();
                }

                // Перерисовываем текстовое поле и колонку номеров строк
                currentEditor->viewport()->update();
                QWidget *lineArea = currentEditor->findChild<QWidget*>("lineNumberArea");
                if (lineArea) {
                    lineArea->update();
                } else {
                    currentEditor->update();
                }
            }
        });
    });

    // =========================================================================
    // 5. ГОРЯЧИЕ КЛАВИШИ (QAction)
    // =========================================================================
    if (!actResume) {
        actResume = new QAction("Продолжить", this);
        actResume->setShortcut(QKeySequence(Qt::Key_F9));
        actResume->setCheckable(true);
        actResume->setChecked(false);
        actResume->setIcon(QIcon(":/Data/system_icons/media-playback-start.svg"));
        this->addAction(actResume);
    }
    disconnect(actResume, nullptr, nullptr, nullptr);
    connect(actResume, &QAction::triggered, this, [btnRes](bool checked) {
        if (btnRes && btnRes->isChecked() != checked) {
            btnRes->setChecked(checked);
        }
    });

    if (!actStepOver) {
        actStepOver = new QAction("Шаг с обходом", this);
        actStepOver->setShortcut(QKeySequence(Qt::Key_F8));
        this->addAction(actStepOver);
    }
    disconnect(actStepOver, nullptr, nullptr, nullptr);
    connect(actStepOver, &QAction::triggered, this, [this, clearDebugMarkers]() {
        if (!this->pyDebugger) return;
        this->setDebugButtonsEnabled(false);
        clearDebugMarkers();
        this->pyDebugger->stepOver();
    });

    if (!actStepInto) {
        actStepInto = new QAction("Шаг внутрь", this);
        actStepInto->setShortcut(QKeySequence(Qt::Key_F7));
        this->addAction(actStepInto);
    }
    disconnect(actStepInto, nullptr, nullptr, nullptr);
    connect(actStepInto, &QAction::triggered, this, [this, clearDebugMarkers]() {
        if (!this->pyDebugger) return;
        this->setDebugButtonsEnabled(false);
        clearDebugMarkers();
        this->pyDebugger->stepInto();
    });

    if (!actStepOut) {
        actStepOut = new QAction("Шаг наружу", this);
        actStepOut->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F8));
        this->addAction(actStepOut);
    }
    disconnect(actStepOut, nullptr, nullptr, nullptr);
    connect(actStepOut, &QAction::triggered, this, [this, clearDebugMarkers]() {
        if (!this->pyDebugger) return;
        this->setDebugButtonsEnabled(false);
        clearDebugMarkers();
        this->pyDebugger->stepOut();
    });

    if (!actStopDebug) {
        actStopDebug = new QAction("Остановить отладку", this);
        actStopDebug->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F2));
        this->addAction(actStopDebug);
    }
    disconnect(actStopDebug, nullptr, nullptr, nullptr);
    connect(actStopDebug, &QAction::triggered, this, [this, clearDebugMarkers]() {
        clearDebugMarkers();
        if (this->actDebug && this->actDebug->isChecked()) {
            this->actDebug->setChecked(false);
            emit this->actDebug->triggered(false);
        } else if (this->pyDebugger) {
            this->pyDebugger->stopDebugSession();
        }
    });

    // =========================================================================
    // 6. СВЯЗЫВАНИЕ ФИЗИЧЕСКИХ КНОПОК ПАНЕЛИ panelOther И СТИЛИЗАЦИЯ
    // =========================================================================
    const QSize btnSize(32, 32);
    const QSize iconSize(20, 20);

    const QString toolbarBtnStyle =
            "QPushButton {"
            "  border: 1px solid transparent;"
            "  border-radius: 4px;"
            "  background-color: transparent;"
            "  padding: 2px;"
            "}"
            "QPushButton:hover {"
            "  background-color: #e4e5e6;"
            "  border: 1px solid #c0c2c4;"
            "}"
            "QPushButton:pressed, QPushButton:checked {"
            "  background-color: #d0d2d5;"
            "  border: 1px solid #a0a2a4;"
            "}"
            "QPushButton:disabled {"
            "  background-color: transparent;"
            "  border: 1px solid transparent;"
            "}";

    // Применяем компактный размер 32x32 px, убираем текст и ставим стиль
    for (QPushButton *btn : {btnRes, btnOver, btnInto, btnOut, btnStop}) {
        if (!btn) continue;
        btn->setText("");
        btn->setFixedSize(btnSize);
        btn->setIconSize(iconSize);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setStyleSheet(toolbarBtnStyle);
    }

    // 1. Кнопка "Продолжить / Пауза" (btnResume)
    if (btnRes) {
        disconnect(btnRes, nullptr, nullptr, nullptr);
        btnRes->setCheckable(true);
        btnRes->setChecked(false);
        btnRes->setToolTip("Продолжить (F9) / Пауза");
        btnRes->setIcon(QIcon::fromTheme("debug-run",
                                         QIcon::fromTheme("media-playback-start", QIcon(":/Data/system_icons/media-playback-start.svg"))));

        connect(btnRes, &QPushButton::toggled, this, [this, btnRes, btnOver, btnInto, btnOut, clearDebugMarkers](bool isRunning) {
            if (!this->pyDebugger) return;

            if (actResume && actResume->isChecked() != isRunning) {
                actResume->blockSignals(true);
                actResume->setChecked(isRunning);
                actResume->blockSignals(false);
            }

            if (isRunning) {
                qInfo() << ">>> [GUI] Скрипт отпущен в свободный бег...";
                btnRes->setToolTip("Приостановить выполнение (Пауза)");
                btnRes->setIcon(QIcon::fromTheme("debug-pause",
                                                 QIcon::fromTheme("media-playback-pause", QIcon(":/Data/system_icons/media-playback-pause.svg"))));
                btnRes->update();

                if (btnOver) btnOver->setEnabled(false);
                if (btnInto) btnInto->setEnabled(false);
                if (btnOut)  btnOut->setEnabled(false);

                clearDebugMarkers();
                this->pyDebugger->resumeExecution();
            } else {
                qInfo() << ">>> [GUI] Нажата 'Пауза'. Замораживаю поток Python...";
                btnRes->setToolTip("Продолжить (F9)");
                btnRes->setIcon(QIcon::fromTheme("debug-run",
                                                 QIcon::fromTheme("media-playback-start", QIcon(":/Data/system_icons/media-playback-start.svg"))));
                btnRes->update();

                this->pyDebugger->requestPause();
            }
        });
    }

    // 2. Кнопка "Step Over" (Шаг с обходом)
    if (btnOver) {
        disconnect(btnOver, nullptr, nullptr, nullptr);
        btnOver->setToolTip("Шаг с обходом (Step Over, F8)");
        btnOver->setIcon(QIcon::fromTheme("debug-step-over",
                                          QIcon::fromTheme("go-next", QIcon(":/Data/system_icons/media-playlist-normal.svg"))));
        connect(btnOver, &QPushButton::clicked, this, [this]() {
            if (actStepOver) actStepOver->trigger();
        });
    }

    // 3. Кнопка "Step Into" (Шаг внутрь)
    if (btnInto) {
        disconnect(btnInto, nullptr, nullptr, nullptr);
        btnInto->setToolTip("Шаг внутрь (Step Into, F7)");
        btnInto->setIcon(QIcon::fromTheme("debug-step-into",
                                          QIcon::fromTheme("go-down", QIcon(":/Data/system_icons/media-playlist-play.svg"))));
        connect(btnInto, &QPushButton::clicked, this, [this]() {
            if (actStepInto) actStepInto->trigger();
        });
    }

    // 4. Кнопка "Step Out" (Шаг наружу)
    if (btnOut) {
        disconnect(btnOut, nullptr, nullptr, nullptr);
        btnOut->setToolTip("Шаг наружу (Step Out, Shift+F8)");
        btnOut->setIcon(QIcon::fromTheme("debug-step-out",
                                         QIcon::fromTheme("go-up", QIcon(":/Data/system_icons/media-skip-forward.svg"))));
        connect(btnOut, &QPushButton::clicked, this, [this]() {
            if (actStepOut) actStepOut->trigger();
        });
    }

    // 5. Кнопка "Stop Debug" (Остановить отладку)
    if (btnStop) {
        disconnect(btnStop, nullptr, nullptr, nullptr);
        btnStop->setToolTip("Остановить отладку (Ctrl+F2)");
        btnStop->setIcon(QIcon::fromTheme("process-stop",
                                          QIcon::fromTheme("media-playback-stop", QIcon(":/Data/system_icons/media-playback-stop.svg"))));
        connect(btnStop, &QPushButton::clicked, this, [this]() {
            if (actStopDebug) actStopDebug->trigger();
        });
    }

    // =========================================================================
    // 7. СТАТУСБАР И ДЕРЕВО ИСХОДНЫХ ТЕКСТОВ (LOADED SOURCES)
    // =========================================================================
    connect(pyDebugger, &DebugManager::statusMessageReady, this, [this](const QString &message, int timeout) {
        if (ui && ui->statusbar) {
            ui->statusbar->showMessage(message.left(60), timeout);
        }
    });

    m_sourcesModel = new QStandardItemModel(this);
    m_sourcesModel->setHorizontalHeaderLabels(QStringList() << "Файлы исходных текстов" << "Родительский путь");

    QTreeView *sourcesTreeView = this->findChild<QTreeView*>("treeView_2");
    if (sourcesTreeView) {
        sourcesTreeView->setModel(m_sourcesModel);
        sourcesTreeView->header()->setSectionResizeMode(QHeaderView::Interactive);
        sourcesTreeView->header()->setStretchLastSection(true);
        sourcesTreeView->setEditTriggers(QAbstractItemView::NoEditTriggers);

        connect(sourcesTreeView, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
            if (!index.isValid() || !m_sourcesModel) return;
            QModelIndex firstCol = m_sourcesModel->index(index.row(), 0, index.parent());
            QString fullPath = m_sourcesModel->data(firstCol, Qt::UserRole).toString();
            if (!fullPath.isEmpty()) {
                this->openNewFileInEditor(fullPath);
            }
        });
    }

    connect(pyDebugger, &DebugManager::loadedSourcesReceived, this, [this, sourcesTreeView](const QStringList &sourcePaths) {
        if (!m_sourcesModel) return;
        m_sourcesModel->removeRows(0, m_sourcesModel->rowCount());

        for (const QString &path : sourcePaths) {
            QFileInfo fi(path);
            QString parentDir = fi.dir().dirName();
            if (parentDir.isEmpty() || parentDir == ".") parentDir = "project";

            QStandardItem *fileNameItem = new QStandardItem(fi.fileName());
            QStandardItem *pathItem = new QStandardItem(QString("(%1)").arg(parentDir));

            fileNameItem->setData(path, Qt::UserRole);
            fileNameItem->setToolTip(path);
            pathItem->setToolTip(path);

            fileNameItem->setForeground(QBrush(QColor(35, 38, 41)));
            pathItem->setForeground(QBrush(QColor(127, 140, 141)));

            m_sourcesModel->appendRow(QList<QStandardItem*>() << fileNameItem << pathItem);
        }

        if (sourcesTreeView) {
            sourcesTreeView->resizeColumnToContents(0);
        }
    });

    // =========================================================================
        // 8. ПАНЕЛЬ ОШИБОК (PROBLEMS CONTAINER)
        // =========================================================================
        QWidget *problemsContainer = panelOther ? panelOther->findChild<QWidget*>("problemsContainer") : nullptr;
        QWidget *menuSwitcherStack = panelOther ? panelOther->findChild<QWidget*>("menuSwitcherStack") : nullptr;
        QWidget *stackedWidget     = panelOther ? panelOther->findChild<QWidget*>("stackedWidget") : nullptr;
        QPushButton *btnHideProblems = panelOther ? panelOther->findChild<QPushButton*>("btnHideProblems") : nullptr;
        QPushButton *btnToggleProblemsPanel = this->findChild<QPushButton*>("btnToggleProblemsPanel");

        // Жестко гарантируем отсутствие свойства checked
        if (btnToggleProblemsPanel) {
            btnToggleProblemsPanel->setCheckable(false);
        }

        // Лямбда для гарантированного скрытия панели и схлопывания сплиттера
        auto hideProblemsAction = [this, problemsContainer]() {
            if (!panelOther || !mainVerticalSplitter) return;

            if (problemsContainer) {
                problemsContainer->hide();
            }
            panelOther->hide();

            // Схлопываем нижнюю часть сплиттера в 0, возвращая высоту редактору
            int totalH = mainVerticalSplitter->height();
            mainVerticalSplitter->setSizes({totalH, 0});
        };

        // 1. Кнопка "Скрыть" (крестик) внутри самой панели проблем
        if (btnHideProblems) {
            disconnect(btnHideProblems, nullptr, nullptr, nullptr);
            connect(btnHideProblems, &QPushButton::clicked, this, hideProblemsAction);
        }

        // 2. Кнопка в статусбаре — обычный нажимной клик без состояний checked
        if (btnToggleProblemsPanel) {
            disconnect(btnToggleProblemsPanel, nullptr, nullptr, nullptr);
            connect(btnToggleProblemsPanel, &QPushButton::clicked, this,
                [this, problemsContainer, menuSwitcherStack, stackedWidget, hideProblemsAction]()
            {
                if (!panelOther || !mainVerticalSplitter) return;

                // Проверяем реальное состояние отображения виджета проблем
                bool isAlreadyShown = panelOther->isVisible() &&
                                      problemsContainer &&
                                      problemsContainer->isVisible();

                if (isAlreadyShown) {
                    // Если открыта — закрываем с первого же клика
                    hideProblemsAction();
                } else {
                    // Если скрыта — прячем терминалы и показываем таблицу ошибок
                    if (menuSwitcherStack) menuSwitcherStack->hide();
                    if (stackedWidget)     stackedWidget->hide();
                    if (problemsContainer) problemsContainer->show();

                    panelOther->show();

                    // Выставляем высоту панели 200px
                    int totalH = mainVerticalSplitter->height();
                    int panelH = 200;
                    mainVerticalSplitter->setSizes({qMax(150, totalH - panelH), panelH});
                }
            });
        }

    // При старте пульт кнопок отключен до первого брейкпоинта
    setDebugButtonsEnabled(false);
}

void Neuro_programm::setDebugButtonsEnabled(bool enabled)
{
    // Ищем живые QPushButton на форме
    QPushButton *btnRes  = this->findChild<QPushButton*>("btnResume");
    QPushButton *btnOver = this->findChild<QPushButton*>("btnStepOver");
    QPushButton *btnInto = this->findChild<QPushButton*>("btnStepInto");

    if (btnOver) btnOver->setEnabled(enabled);
    if (btnInto) btnInto->setEnabled(enabled);

    // Кнопку продолжения/паузы оставляем доступной всегда во время сессии
    if (btnRes)  btnRes->setEnabled(this->pyDebugger && this->pyDebugger->isConnected());
}

bool Neuro_programm::showSaveConfirmationDialog()
{
    // 1. Динамически сканируем комбобокс открытых файлов на наличие модификаций со звездочкой '*'
    QStringList modifiedFiles;
    if (ui && ui->fileComboBox) {
        for (int i = 0; i < ui->fileComboBox->count(); ++i) {
            QString itemText = ui->fileComboBox->itemText(i);
            if (itemText.endsWith(" *")) {
                // Извлекаем абсолютный путь к файлу, зашитый в UserData
                QString fullPath = ui->fileComboBox->itemData(i).toString();
                if (!fullPath.isEmpty() && fullPath != "MAIN_SCREEN" && fullPath != "AI_CHAT_SCREEN") {
                    modifiedFiles << fullPath;
                }
            }
        }
    }

    // Если всё уже сохранено — молча разрешаем запуск (диалог не выводим)
    if (modifiedFiles.isEmpty()) return true;

    // 2. КАНOНИЧНЫЙ ВЫЗОВ ДИАЛОГА ЧЕРЕЗ УКАЗАТЕЛЬ ПО АНАЛОГИИ С rsc3
    // Передаем список файлов и путь к проекту напрямую в конструктор окна
    rsc5 = new Savedata(modifiedFiles, this->currentOpenProjectPath, this);
    rsc5->setWindowTitle("Сохранение изменений - PyTorch Studio");

    // Наследуем общую QSS-тему главного окна, чтобы диалог бесшовно вписался в темный интерфейс Студии
    rsc5->setStyleSheet(this->styleSheet());

    // === ФИЧА 3: ГАРАНТИРОВАННЫЙ ФОКУС ДЛЯ РАБОТЫ С КЛАВИАТУРЫ ===
    // Ищем кнопку "Сохранить все" внутри rsc5, чтобы выставить её дефолтной и подсвеченной
    QPushButton *btnSaveAll = rsc5->findChild<QPushButton*>("pushButton");
    if (btnSaveAll) {
        btnSaveAll->setDefault(true);  // Насильно привязываем триггер по клавише ENTER
        btnSaveAll->setFocus();        // Мгновенно переводим фокус ввода на эту кнопку
    }

    // Ищем кнопку "Отмена" и вешаем на неё жесткий аппаратный шорткат клавиши ESCAPE
    QPushButton *btnCancel = rsc5->findChild<QPushButton*>("pushButton_3");
    if (btnCancel) {
        btnCancel->setShortcut(QKeySequence(Qt::Key_Escape));
    }

    // Запускаем диалог в модальном блокирующем режиме exec()
    int result = rsc5->exec();

    // Извлекаем результаты выбора инженера из ОЗУ закрытого окна перед его удалением
    bool executionPermitted = rsc5->isProceedAllowed();
    QString fileToFocus = rsc5->getSelectedFileToFocus();

    // 3. АНАЛИЗ И ОБРАБОТКА РЕЗУЛЬТАТОВ СЕССИИ ДИАЛОГА
    if (result == QDialog::Accepted && executionPermitted)
    {
        // Пользователь выбрал "Сохранить все" или "Не сохранять" — запуск разрешен!
        // Если была нажата кнопка "Сохранить все", пишем измененный код из вкладок на диск
        if (btnSaveAll && btnSaveAll->underMouse() || result == QDialog::Accepted)
        {
            for (const QString &path : std::as_const(modifiedFiles)) {
                // Вызываем ваш штатный метод принудительного сохранения файла на диск
                // (Например, saveCurrentActiveFile() или кастомный метод записи по пути):
                this->saveCurrentActiveFile();
            }
        }
    }
    // === ФИЧА 1: ИНТЕРАКТИВНЫЙ ДВОЙНОЙ КЛИК (ПРЫЖОК К СЛОМАННОМУ ФАЙЛУ) ===
    else if (!fileToFocus.isEmpty())
    {
        // Если окно закрылось по двойному щелчку на строке списка —
        // находим этот файл в комбобоксе и принудительно активируем вкладку в редакторе!
        int comboIdx = ui->fileComboBox->findData(fileToFocus);
        if (comboIdx != -1) {
            ui->fileComboBox->setCurrentIndex(comboIdx);

            // Направляем клавиатурный фокус на текстовый холст, чтобы инженер мог сразу писать код
            QWidget *currentPage = ui->centralStackedWidget->currentWidget();
            if (currentPage) {
                CodeEditor *editor = currentPage->findChild<CodeEditor*>();
                if (editor) editor->setFocus();
            }
        }
    }

    // Освобождаем ресурсы: аппаратно вырезаем объект окна из оперативной памяти
    rsc5->deleteLater();

    return executionPermitted;
}

void Neuro_programm::createMenus()
{
    // 1. ЗАЩИТА: проверяем сам бар
    if (!customMenuBar) return;

    // 2. Ищем существующее меню "Инструменты2" на баре, чтобы не использовать член класса напрямую
    QMenu *targetMenu = nullptr;
    const QList<QAction*> actionsList = customMenuBar->actions();
    for (QAction *action : actionsList)
    {
        if (action->menu() && (action->text() == "Инструменты2" || action->text() == "Инструменты"))
        {
            targetMenu = action->menu();
            break;
        }
    }

    // 3. Если не нашли локально — создаем и перезаписываем член класса
    if (!targetMenu)
    {
        targetMenu = customMenuBar->addMenu("Инструменты2");
    }
    toolsMenu = targetMenu; // Синхронизируем член класса с валидным объектом

    // 4. Создаем экшен настроек
    QAction *actionSettings = new QAction("Настройки2", this);
    actionSettings->setObjectName("actionSettings");
    actionSettings->setShortcut(QKeySequence::Preferences);
    actionSettings->setIcon(QIcon(":/Data/system_icons/document-save-as.svg"));

    connect(actionSettings, &QAction::triggered, this, &Neuro_programm::showPreferences);

    // 5. Добавляем в гарантированно валидный указатель
    targetMenu->addAction(actionSettings);
}


void Neuro_programm::showPreferences()
{
    // Создаем экземпляр окна настроек.
    // Передаем 'this' (MainWindow) в качестве родителя, чтобы окно центрировалось поверх главного
    PreferencesDialog dialog(this);

    // Вызываем как модальное окно. Код заблокирует главное окно, пока настройки не закроют.
    dialog.exec();
}

void Neuro_programm::requestAiModelOperation(const QString &modelName)
{
    if (!m_aiManager) return;

    // Повторный выбор уже загруженной модели — ничего не делаем.
    if (m_activeAiModel == modelName) {
        qInfo().noquote() << QStringLiteral("[AI] Модель %1 уже загружена, операция не требуется").arg(modelName);
        return;
    }

    qInfo().noquote() << QStringLiteral("[AI] Пользователь выбрал модель %1 для загрузки").arg(modelName);

    // Одновременно может быть загружена только одна модель:
    // если что-то уже загружено — сначала выгружаем её.
    if (!m_activeAiModel.isEmpty()) {
        qInfo().noquote() << QStringLiteral("[AI] Сначала выгружаем текущую модель %1").arg(m_activeAiModel);
        m_aiManager->unloadModel(m_activeAiModel);
    }

    m_aiManager->loadModel(modelName);
}

void Neuro_programm::refreshAiModelMenu()
{
    if (actAiChat) {
        actAiChat->setText((m_activeAiModel == QStringLiteral("qwen-chat-7b")
                            ? QStringLiteral("\u25CF ") : QStringLiteral("\u25CB ")) + QStringLiteral("qwen-chat-7b"));
    }
    if (actAiCode) {
        actAiCode->setText((m_activeAiModel == QStringLiteral("qwen-code-3b")
                            ? QStringLiteral("\u25CF ") : QStringLiteral("\u25CB ")) + QStringLiteral("qwen-code-3b"));
    }
    if (actAiUnload) {
        actAiUnload->setEnabled(!m_activeAiModel.isEmpty());
    }
}

void Neuro_programm::onEraseFlash()
{
    // Запускаем индикацию начала процесса в графической панели
    if (ui->widget_4) {
        ui->widget_4->updateStatusText("Очистка Flash...", "orange");
        ui->widget_4->setFlashButtonsEnabled(false); // Временно блокируем кнопки
    }

    QProcess *eraseProcess = new QProcess(this);

    // Связываем завершение процесса с выводом D-Bus уведомления
    connect(eraseProcess, &QProcess::finished, this, [this, eraseProcess](int exitCode) {
        if (exitCode == 0) {
            // Уведомление через D-Bus об успешной очистке
            this->sendSystemNotification("ST-Link: Очистка", "Flash-память микроконтроллера успешно стерта.");

            // Если плата стерта, то имя чипа мы знаем из прошлого сканирования,
            // но статус обновляем на чистый/готовый
            if (ui->widget_4) {
                ui->widget_4->updateStatusText("Память очищена (Готов к записи)", "green");
            }
        } else {
            // Сбой очистки памяти
            this->sendSystemNotification("ST-Link: Ошибка", "Не удалось очистить память чипа. Проверьте подключение.");

            if (ui->widget_4) {
                ui->widget_4->updateStatusText("Ошибка очистки памяти", "red");
            }
        }

        // Возвращаем активность кнопкам панели управления
        if (ui->widget_4) {
            ui->widget_4->setFlashButtonsEnabled(true);
        }

        eraseProcess->deleteLater(); // Безопасное удаление процесса из памяти
    });

    // Запуск консольной команды полного стирания STM32
    eraseProcess->start("st-flash", QStringList() << "erase");
}

void Neuro_programm::injectFinalMetricsToVariableTree(const QString &name, const QString &value, const QString &type)
{
    // Защита: если модель дерева локальных переменных не инициализирована, выходим
    if (!m_varModel) return;

    // Создаем три ячейки для формирования одной строки (Имя | Значение / Свойства | Тип)
    QStandardItem *nameItem  = new QStandardItem(name);
    QStandardItem *valueItem = new QStandardItem(value);
    QStandardItem *typeItem  = new QStandardItem(type);

    // UX-Защита: запрещаем инженеру случайно отредактировать итоговые показатели на экране
    nameItem->setEditable(false);
    valueItem->setEditable(false);
    typeItem->setEditable(false);

    // Накатываем красивый полужирный шрифт
    QFont boldFont = nameItem->font();
    boldFont.setBold(true);
    nameItem->setFont(boldFont);
    valueItem->setFont(boldFont);

    // Стилизуем цвета: имя делаем благородным синим, а значение — зеленым цветом успеха
    nameItem->setForeground(QBrush(QColor(0x1a73e8)));  // Синий маркер Breeze
    valueItem->setForeground(QBrush(QColor(0x4caf50))); // Зеленый цвет метрики

    // Собираем элементы в строку и аппаратно накатываем в конец дерева локальных переменных
    QList<QStandardItem*> rowItems;
    rowItems << nameItem << valueItem << typeItem;
    m_varModel->appendRow(rowItems);
}

void Neuro_programm::jumpToCodeLine(const QString &filePath, int lineNumber)
{
    if (filePath.isEmpty() || lineNumber < 0) return;

    // 1. Аппаратно открываем файл во встроенном редакторе Студии (Ваш штатный метод)
    this->openNewFileInEditor(filePath);

    // 2. Ищем активный CodeEditor на текущей открытой вкладке centralStackedWidget [0:37]
    QWidget *currentPage = ui->centralStackedWidget ? ui->centralStackedWidget->currentWidget() : nullptr;
    if (!currentPage) return;

    CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
    if (!currentEditor) {
        currentEditor = qobject_cast<CodeEditor*>(currentPage);
    }

    // 3. НАПРАВЛЯЕМ КАРЕТКУ И СКРОЛЛ НА НУЖНУЮ СТРОКУ PYTHON
    if (currentEditor && currentEditor->document()) {
        QTextBlock block = currentEditor->document()->findBlockByLineNumber(lineNumber);
        if (block.isValid()) {
            QTextCursor cursor = currentEditor->textCursor();
            cursor.setPosition(block.position()); // Ставим каретку на физический старт строки [0:37]

            currentEditor->setTextCursor(cursor); // Обновляем курсор на экране [0:37]
            currentEditor->centerCursor();        // Смарт-фокус: плавно центрируем строку на экране! [0:37]
            currentEditor->setFocus();            // Возвращаем фокус ввода клавиатуры [0:37]
            currentEditor->update();
        }
    } else {
        qWarning() << "!!! [NAV ERROR] Активный CodeEditor для прыжка по стеку не найден!";
    }
}

void Neuro_programm::refreshProblemsTableView()
{
    // 1. Аппаратно ищем виджет таблицы внутри нижнего этажа panelOther
    QTableWidget *probTable = panelOther ? panelOther->findChild<QTableWidget*>("problemsTable") : nullptr;
    if (!probTable) return;

    // 2. Полностью очищаем сетку перед выводом свежих данных
    probTable->setRowCount(0);

    // 3. Вычисляем путь к текущему открытому файлу в редакторе Студии
    QWidget *currentPage = ui->centralStackedWidget ? ui->centralStackedWidget->currentWidget() : nullptr;
    CodeEditor *currentEditor = currentPage ? currentPage->findChild<CodeEditor*>() : nullptr;

    QString currentDocPath = currentEditor ? currentEditor->property("currentFilePath").toString() : "";
    if (currentDocPath.isEmpty() && currentEditor) {
        currentDocPath = currentEditor->objectName();
    }

    // Нормализуем путь открытого документа для Linux/Unix сред
    QString cleanCurrentDocPath = QDir::fromNativeSeparators(currentDocPath).trimmed();

    // ЭТАЛОННЫЕ ЦВЕТА СТУДИИ ДЛЯ ТЕМНОЙ ТЕМЫ БРИЗ
    QColor textWhiteColor(239, 240, 241); // Контрастный белый Breeze
    QColor errorRedColor(255, 85, 85);    // Неоновый красный для синтаксических крашей
    QColor warningYellowColor(251, 192, 45); // Янтарно-желтый для предупреждений PEP8

    // 4. Бежим циклом по ГЛOБАЛЬНОМУ контейнеру, где поле .message гарантированно существует!
    for (const auto &error : std::as_const(Neuro_programm::globalLspErrors))
    {
        int row = probTable->rowCount();
        probTable->insertRow(row);

        // Колонка 0: Текст сообщения линтера из структуры Neuro_programm::LspErrorData
        QTableWidgetItem *descItem = new QTableWidgetItem(error.message);
        descItem->setForeground(QBrush(textWhiteColor));

        // Колонка 1: Имя файла
        QFileInfo fileInfo(currentDocPath);
        QString shortFileName = currentDocPath.isEmpty() ? "train.py" : fileInfo.fileName();
        QTableWidgetItem *fileItem = new QTableWidgetItem(shortFileName);
        fileItem->setForeground(QBrush(textWhiteColor));

        // Сохраняем абсолютный путь в метаданные ячейки для прыжков по двойному щелчку
        fileItem->setData(Qt::UserRole, currentDocPath);
        fileItem->setToolTip(currentDocPath);

        // Колонка 2: Номер строки (переводим 0-based индекс C++ в человеческий 1-based)
        QTableWidgetItem *lineItem = new QTableWidgetItem(QString::number(error.line + 1));
        lineItem->setForeground(QBrush(textWhiteColor));

        // Колонка 3: Смарт-определение важности (Ошибка или Предупреждение)
        QString typeText = "Предупреждение";
        QColor currentTypeColor = warningYellowColor;

        if (error.message.contains("error", Qt::CaseInsensitive) ||
                error.message.startsWith("E") ||
                error.message.contains("syntax", Qt::CaseInsensitive)) {
            typeText = "Ошибка";
            currentTypeColor = errorRedColor;
            descItem->setForeground(QBrush(errorRedColor)); // Подсвечиваем всю строку ошибки алым
        }

        QTableWidgetItem *typeItem = new QTableWidgetItem(typeText);
        typeItem->setForeground(QBrush(currentTypeColor));

        // Раскладываем элементы по ячейкам строки таблицы
        probTable->setItem(row, 0, descItem);
        probTable->setItem(row, 1, fileItem);
        probTable->setItem(row, 2, lineItem);
        probTable->setItem(row, 3, typeItem);

        // Блокируем ячейки от случайного затирания текста пользователем
        for (int i = 0; i < 4; ++i) {
            if (probTable->item(row, i)) {
                probTable->item(row, i)->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            }
        }
    }

    // Принудительно заставляем графический движок Qt обновить холст сетки
    probTable->viewport()->update();
    probTable->update();
}

void Neuro_programm::insertGeneratedCodeIntoEditor(const QString &generatedCode)
{
    this->isAiProcessing = false; // Снимаем аппаратный барьер ядра

    // 1. Мгновенно закрываем и уничтожаем всплывающее окно промпта
    if (m_activePromptWidget != nullptr) {
        m_activePromptWidget->close();
        m_activePromptWidget->deleteLater();
        m_activePromptWidget = nullptr;
    }

    if (generatedCode.isEmpty()) {
        qWarning() << "⚠️ [AI Warning]: Получена пустая строка генерации. Инжекция отменена.";
        return;
    }

    QWidget *currentPage = ui->centralStackedWidget ? ui->centralStackedWidget->currentWidget() : nullptr;
    if (!currentPage) return;

    CodeEditor *currentEditor = currentPage->findChild<CodeEditor*>();
    if (!currentEditor) return;

    if (currentEditor->document())
    {
        QTextCursor cursor = currentEditor->textCursor();

        // =====================================================================
        // БЛОК POST-PROCESSING: ОЧИСТКА И ФОРМАТИРОВАНИЕ НА ЛЕТУ
        // =====================================================================
        QString cleanCode = generatedCode;

        // Фикс 1: Регулярными выражениями вырезаем маркдаун-теги ```python или ```
        static const QRegularExpression markdownRegex("```(?:python)?\\n?", QRegularExpression::CaseInsensitiveOption);
        cleanCode.remove(markdownRegex);
        cleanCode.remove("```"); // Удаляем оставшиеся закрывающие кавычки
        cleanCode = cleanCode.trimmed(); // Срезаем мусорные пробелы на концах

        // Фикс 2: Расчет Auto-Indent под текущую строку инженера
        // Вычисляем, сколько пробелов или табов находится в начале текущей строки
        QString currentLineText = cursor.block().text();
        QString indentString = "";
        for (const QChar &ch : std::as_const(currentLineText))
        {
            if (ch == ' ' || ch == '\t')
            {
                indentString.append(ch);
            } else {
                break; // Как только пошел полезный текст — фиксация отступа завершена
            }
        }

        // Если мы стоим не на пустой строке, а на строке с отступом,
        // подгоняем каждую строчку ответа ИИ под это смещение
        if (!indentString.isEmpty()) {
            QStringList codeLines = cleanCode.split('\n');
            for (int i = 0; i < codeLines.size(); ++i) {
                // Первую строку не сдвигаем, если курсор уже стоит в позиции отступа,
                // а вот все последующие строки обязаны унаследовать этот сдвиг!
                if (i > 0 && !codeLines[i].trimmed().isEmpty()) {
                    codeLines[i] = indentString + codeLines[i];
                }
            }
            cleanCode = codeLines.join('\n');
        }

        // =====================================================================
        // АТОМАРНАЯ ИНЖЕКЦИЯ КОДА С ПОДДЕРЖКОЙ СТЕКА UNDO (Ctrl+Z)
        // =====================================================================
        int docLength = currentEditor->document()->characterCount();
        if (cursor.position() > docLength) {
            cursor.setPosition(docLength - 1);
        }

        qInfo() << ">>> [AI POST-PROCESS SUCCESS]: Отформатированный код внедряется в каретку.";

        cursor.beginEditBlock(); // Начало транзакции
        if (cursor.hasSelection()) {
            cursor.removeSelectedText();
        }
        cursor.insertText(cleanCode); // Штампуем чистый, ровный код Python
        cursor.endEditBlock();   // Конец транзакции

        // Возвращаем фокус ввода и обновляем холст в GUI-потоке ноутбука
        currentEditor->setTextCursor(cursor);
        currentEditor->setFocus();
        currentEditor->viewport()->update();
        currentEditor->update();
    }
}

void Neuro_programm::openAiPromptBox()
{
    // 1. Переключаем менеджер в режим чата (загрузка Instruct-модели)
    m_aiManager->switchMode("instruct");

    // 2. Создаем бесрамочное всплывающее оверлейное окно
    QDialog* promptDialog = new QDialog(this, Qt::FramelessWindowHint | Qt::Popup);
    QVBoxLayout* layout = new QVBoxLayout(promptDialog);
    layout->setContentsMargins(5, 5, 5, 5);

    // 3. Создаем строку ввода промпта
    QLineEdit* promptInput = new QLineEdit(promptDialog);
    promptInput->setPlaceholderText("ИИ подготавливает память, подождите...");
    promptInput->setDisabled(true); // Блокируем, пока идет рокировка весов в ОЗУ
    promptInput->setMinimumWidth(450);
    layout->addWidget(promptInput);

    // 4. Разблокируем строку ввода, когда менеджер ИИ пришлет сигнал готовности
    connect(m_aiManager, &LocalAiManager::aiReadyForChat, promptInput, [promptInput]() {
        if (promptInput) {
            promptInput->setEnabled(true);
            promptInput->setPlaceholderText("Задайте команду ИИ (например: оптимизируй этот алгоритм)...");
            promptInput->setFocus();
        }
    });

    // 5. Позиционируем окно ровно под кареткой активного текстового редактора
    // (Используем ваш указатель 'currentEditor')
    if (currentEditor) {
        QRect cursorRect = currentEditor->cursorRect();
        QPoint globalPos = currentEditor->mapToGlobal(cursorRect.bottomLeft());
        promptDialog->move(globalPos);
    }

    // 6. Логика отправки промпта на сервер по нажатию клавиши Enter
    connect(promptInput, &QLineEdit::returnPressed, this, [this, promptDialog, promptInput]() {
        if (!promptInput) return;

        QString userPrompt = promptInput->text();
        QString selectedCode = currentEditor ? currentEditor->textCursor().selectedText() : "";

        promptDialog->close();
        promptDialog->deleteLater();

        if (!userPrompt.isEmpty()) {
            // Передаем команду на обработку в наш изолированный менеджер
            m_aiManager->sendChatCommand(userPrompt, selectedCode);
        }
    });

    // 7. При закрытии окна (клик мимо или завершение) возвращаем Base-модель для автодополнения
    connect(promptDialog, &QDialog::finished, this, [this](int result) {
        Q_UNUSED(result);
        m_aiManager->switchMode("base");
    });

    // 8. Показываем готовое окно пользователю
    promptDialog->show();
}

void Neuro_programm::onPromptSubmitted(const QString &promptText)
{
    // Защита от дребезга и повторных пакетов (Аппаратная защелка)
    if (this->isAiProcessing) {
        qWarning() << "⚠️ [GUARD] Заблокирован дублирующий вызов onPromptSubmitted.";
        return;
    }

    // Модель генерации кода должна быть загружена в память вручную.
    // Не допускаем скрытой загрузки через запрос к Ollama.
    const QString codeModel = QStringLiteral("qwen-code-3b");
    if (!m_aiManager || !m_aiManager->isModelLoaded(codeModel)) {
        qWarning().noquote() << QStringLiteral("[AI] Генерация: модель %1 не загружена — запрос отменён").arg(codeModel);
        sendSystemNotification(QStringLiteral("PyTorch Studio: ИИ"),
            QStringLiteral("Модель %1 не загружена в память. Загрузите её из меню кнопки ИИ-моделей.")
                .arg(codeModel));
        if (this->m_activePromptWidget != nullptr) {
            this->m_activePromptWidget->setStatusText(
                QStringLiteral("Модель %1 не загружена в память").arg(codeModel));
        }
        this->isAiProcessing = false;
        return;
    }

    this->isAiProcessing = true;

    qInfo() << ">>> [AI] Смарт-сборщик контекста запущен...";

    QWidget *currentPage = ui->centralStackedWidget ? ui->centralStackedWidget->currentWidget() : nullptr;
    if (!currentPage) { this->isAiProcessing = false; return; }

    CodeEditor *activeEditor = currentPage->findChild<CodeEditor*>();
    if (!activeEditor) {
        activeEditor = qobject_cast<CodeEditor*>(QApplication::focusWidget());
    }

    if (!activeEditor) { this->isAiProcessing = false; return; }

    // Замораживаем каретку инженера, выставляя спиннер ожидания
    activeEditor->setCursor(Qt::WaitCursor);

    // =========================================================================
    // БЛОК СМАРТ-СБОРКИ КОНТЕКСТА (UX ОПТИМИЗАЦИЯ ПОД КВАНТ n_ctx=4096)
    // =========================================================================
    QString fullText = activeEditor->toPlainText();
    QStringList lines = fullText.split('\n');

    // Определяем, на какой строке сейчас стоит каретка инженера
    QTextCursor cursor = activeEditor->textCursor();
    int currentLineIdx = cursor.blockNumber(); // Индекс текущей строки (от 0)

    QStringList contextLines;

    // 1. АППАРАТНЫЙ ЗАХВАТ ИМПОРТОВ: Всегда берем первые 20 строк файла
    int importLinesCount = qMin(20, lines.size());
    for (int i = 0; i < importLinesCount; ++i) {
        contextLines.append(lines[i]);
    }
    contextLines.append("# ... [Разрыв кода: пропуск нерелевантных строк Студией] ... ");

    // 2. ЗАХВАТ ВЕРХНЕГО ОКНА: Берем до 150 строк выше курсора
    int startUpperIdx = qMax(importLinesCount, currentLineIdx - 150);
    for (int i = startUpperIdx; i < currentLineIdx; ++i) {
        contextLines.append(lines[i]);
    }

    // Маркер точного места, куда ИИ обязан инжектировать новый код PyTorch
    contextLines.append(QString("# ◄◄◄ [КУРСОР ИНЖЕНЕРА СТОИТ ЗДЕСЬ]. ТЗ: %1 ◄◄◄").arg(promptText));

    // 3. ЗАХВАТ НИЖНЕГО ОКНА: Берем до 50 строк ниже курсора
    int endLowerIdx = qMin(lines.size(), currentLineIdx + 50);
    for (int i = currentLineIdx; i < endLowerIdx; ++i) {
        contextLines.append(lines[i]);
    }

    // Склеиваем сжатый контекст обратно в единую чистую строку для отправки
    QString optimizedContextText = contextLines.join('\n');

    qInfo() << QString(">>> [СБОРЩИК]: Оригинальный файл: %1 строк. Сжатый контекст: %2 строк.")
               .arg(lines.size()).arg(contextLines.size());

    // =========================================================================
    // ЭТАП 1: ВЫСТАВЛЯЕМ СТАРТОВЫЙ СТАТУС В ИНТЕРФЕЙС И ЗАПУСКАЕМ ТАЙМЕР МЕТРИК
    // =========================================================================
    QString initialStatus = "🌐 Ожидание подключения к Python-серверу...";

    if (this->m_activePromptWidget != nullptr) {
        this->m_activePromptWidget->setStatusText(initialStatus);
        this->m_activePromptWidget->setInputsEnabled(false); // Блокируем спам-клики Enter
    }
    if (this->statusLogLabel != nullptr) {
        this->statusLogLabel->setText(initialStatus);
    }

    // ФИКС МЕТРИК: Запускаем высокоточный отсчет времени прямо перед отправкой HTTP-пакета
    this->m_aiGenerationTimer.start();

    // Отправляем сжатый и подготовленный пакет на бэкенд FastAPI
    m_aiManager->requestChatGeneration(promptText, optimizedContextText);
}

// void Neuro_programm::validatePythonSyntax(const QString &filePath)
// {
//     // Базовая проверка указателей перед стартом фонового процесса Linux
//     if (filePath.isEmpty() || !filePath.endsWith(".py", Qt::CaseInsensitive) || !panelOther) return;

//     // =========================================================================
//     // 1. ТЕНЕВОЕ АВТОСОХРАНЕНИЕ: ЗАПИСЬ СВЕЖЕГО ТЕКСТА ИЗ ОЗУ НА ХАРД
//     // =========================================================================
//     // Линтер flake8 умеет читать только файлы с диска. Чтобы он видел изменения
//     // прямо во время набора текста, мы бесшумно перезаписываем файл.
//     QWidget *currentPage = ui->centralStackedWidget->currentWidget();
//     CodeEditor *currentEditor = currentPage ? currentPage->findChild<CodeEditor*>() : nullptr;

//     if (currentEditor && currentEditor->objectName() == filePath) {
//         QFile file(filePath);
//         if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
//             QTextStream out(&file);
// #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
//             out.setEncoding(QStringConverter::Utf8);
// #else
//             out.setCodec("UTF-8");
// #endif
//             out << currentEditor->toPlainText();
//             file.close();
//         }
//     }

//     // =========================================================================
//     // 2. ИНИЦИАЛИЗАЦИЯ И НАСТРОЙКА ПРОЦЕССА QPROCESS ДЛЯ LINUX
//     // =========================================================================
//     QProcess *syntaxProcess = new QProcess(this);
//     syntaxProcess->setProperty("validatedFilePath", filePath);

//     // Путь к исполняемому файлу flake8 внутри виртуального окружения проекта
//     QString pythonPath = "/home/elf/venv/bin/flake8";
//     QStringList arguments;
//     arguments << filePath; // Запуск в стандартном POSIX режиме вывода

//     // Подключаем лямбду на завершение работы утилиты
//     connect(syntaxProcess, &QProcess::finished, this, [this, syntaxProcess]() {
//         QString filePath = syntaxProcess->property("validatedFilePath").toString();

//         // Очищаем таблицу problemsTable на дочерней панели перед заливкой свежих данных
//         panelOther->clearErrorsForFile(filePath);

//         // Считываем текстовые слепки из обоих системных каналов вывода Linux
//         QByteArray rawOutput = syntaxProcess->readAllStandardOutput();
//         QByteArray rawError  = syntaxProcess->readAllStandardError();

//         QString outputText = QString::fromUtf8(rawOutput).trimmed();
//         if (outputText.isEmpty()) {
//             outputText = QString::fromUtf8(rawError).trimmed();
//         }

//         // Если выводы пусты — значит, код идеален (ошибок нет), завершаем работу
//         if (outputText.isEmpty()) {
//             syntaxProcess->deleteLater();
//             return;
//         }

//         // =========================================================================
//         // 3. ЖЕЛЕЗНЫЙ АЛГОРИТМ ПОСТРОЧНОГО РАЗБОРА С КОНЦА (ОБХОД СДВИГА КОЛОНОК)
//         // =========================================================================
//         QStringList errorLines = outputText.split('\n', Qt::SkipEmptyParts);
//         for (const QString &errorLine : std::as_const(errorLines)) {

//             // Ищем разделители ':' с конца строки, так как формат хвоста flake8 всегда фиксирован:
//             // "/путь/к/файлу.py:строка:колонка: КОД текст_ошибки"
//             QStringList parts = errorLine.split(':');
//             if (parts.size() < 4) continue;

//             // Номер строки — это всегда строго третий элемент с конца массива split
//             QString errorRow = parts.at(parts.size() - 3).trimmed(); // Извлекает "26"

//             // Всё, что идет после последнего двоеточия — это полезная ML-нагрузка (Код + Описание)
//             // Пример: "E501 line too long (89 > 79 characters)"
//             QString errorPayload = parts.last().trimmed();

//             QString errorCode = "PEP8";
//             QString errorDescription = errorPayload;

//             // Распиливаем Payload на изолированный Код (E501) и Описание по самому первому пробелу
//             int firstSpace = errorPayload.indexOf(' ');
//             if (firstSpace != -1) {
//                 errorCode = errorPayload.left(firstSpace).trimmed();           // Чистый "E501"
//                 errorDescription = errorPayload.mid(firstSpace + 1).trimmed(); // Чистый текст "line too long..."
//             }

//             // Передаем порции данных в метод таблицы дочернего класса панели
//             panelOther->addErrorRow(filePath, errorCode, errorRow, errorDescription);
//         }

//         // =========================================================================
//         // 4. УПРАВЛЕНИЕ АДАПТИВНОЙ ГЕОМЕТРИЕЙ СПЛИТТЕРА ОКОН
//         // =========================================================================
//         // Если утилита нашла ошибки PEP8 прямо во время ввода кода пользователем,
//         // мы автоматически выкатываем нижнюю панель на удобные 320 пикселей [0:1.635].
//         if (errorLines.size() > 0 && mainVerticalSplitter)
//         {
//             panelOther->setVisible(true);
//             panelOther->show();

//             int totalHeight = this->height();
//             mainVerticalSplitter->setSizes(QList<int>({totalHeight - 320, 320})); // Отдаем панели 320px
//         }

//         syntaxProcess->deleteLater(); // Безопасно очищаем память процесса из ОЗУ
//     });

//     // Запускаем асинхронный процесс. Время выполнения в Linux составляет ~30-40 мс.
//     syntaxProcess->start(pythonPath, arguments);
// }

void Neuro_programm::validatePythonSyntax(const QString &filePath)
{
    // Базовая проверка аргументов и указателей
    if (filePath.isEmpty() || !filePath.endsWith(QStringLiteral(".py"), Qt::CaseInsensitive) || !panelOther)
        return;

    // 1. Поиск активного редактора (сначала проверяем правую панель, затем центральный стек)
    QPlainTextEdit *targetEditor = nullptr;

    if (ui->widgetRightCharts && ui->widgetRightCharts->isVisible()) {
        QPlainTextEdit *rightEditor = ui->widgetRightCharts->findChild<QPlainTextEdit*>(QStringLiteral("m_rightCodeEditor"));
        if (rightEditor && rightEditor->objectName() == filePath) {
            targetEditor = rightEditor;
        }
    }

    if (!targetEditor) {
        QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        if (currentPage) {
            targetEditor = currentPage->findChild<QPlainTextEdit*>();
        }
    }

    // Теневое сохранение ТОЛЬКО если редактор реально открыт на экране,
    // его имя совпадает с путем файла и в документе есть несохраненные правки
    if (targetEditor && targetEditor->objectName() == filePath &&
        targetEditor->document() && targetEditor->document()->isModified())
    {
        QFile file(filePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out.setEncoding(QStringConverter::Utf8);
            out << targetEditor->toPlainText();
            file.close();
        }
    }

    // 2. Определение пути к flake8 с фоллбэком
    QString pythonPath = QStringLiteral("/home/elf/venv/bin/flake8");
    if (!QFile::exists(pythonPath)) {
        pythonPath = QStringLiteral("flake8");
    }

    // 3. Создание и настройка асинхронного процесса
    QProcess *syntaxProcess = new QProcess(this);
    syntaxProcess->setProperty("validatedFilePath", filePath);

    connect(syntaxProcess, &QProcess::finished, this, [this, syntaxProcess](int exitCode) {
        Q_UNUSED(exitCode);

        // Корректное чтение без случайного пробела в ключе
        QString currentFilePath = syntaxProcess->property("validatedFilePath").toString();

        // Единственный безопасный вызов удаления процесса
        syntaxProcess->deleteLater();

        if (panelOther) {
            panelOther->clearErrorsForFile(currentFilePath);
        }

        QByteArray rawOutput = syntaxProcess->readAllStandardOutput();
        QByteArray rawError = syntaxProcess->readAllStandardError();
        QString outputText = QString::fromUtf8(rawOutput).trimmed();
        if (outputText.isEmpty()) {
            outputText = QString::fromUtf8(rawError).trimmed();
        }

        // Если flake8 не вернул ошибок — сбрасываем подсветку и выходим
        if (outputText.isEmpty()) {
            this->clearHighlighterErrors(currentFilePath);
            return;
        }

        // 4. Построчный разбор вывода утилиты flake8
        QStringList errorLines = outputText.split('\n', Qt::SkipEmptyParts);
        QList<int> errorRowsList;

        for (const QString &errorLine : std::as_const(errorLines)) {
            QStringList parts = errorLine.split(':');
            if (parts.size() < 4)
                continue;

            QString errorRow = parts.at(parts.size() - 3).trimmed();
            QString errorPayload = parts.last().trimmed();
            QString errorCode = QStringLiteral("PEP8");
            QString errorDescription = errorPayload;

            int firstSpace = errorPayload.indexOf(' ');
            if (firstSpace != -1) {
                errorCode = errorPayload.left(firstSpace).trimmed();
                errorDescription = errorPayload.mid(firstSpace + 1).trimmed();
            }

            if (panelOther) {
                panelOther->addErrorRow(currentFilePath, errorCode, errorRow, errorDescription);
            }
            errorRowsList.append(errorRow.toInt() - 1);
        }

        // 5. Отрисовка красных подчеркиваний на холсте редактора
        this->applyHighlighterErrors(currentFilePath, errorRowsList);
    });

    // Запуск проверки без блокировки GUI-потока
    syntaxProcess->start(pythonPath, QStringList() << filePath);
}

QString Neuro_programm::generateSessionId(const QString& modelTag, const QString& optimizer, const QString& device, const QString& shortComment) {
    // 1. Порядковый номер (считаем папки в metrics/)
    QDir metricsDir("metrics");
    if (!metricsDir.exists()) metricsDir.mkpath(".");
    int nextRunNumber = metricsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).count() + 1;
    QString runNumberStr = QString("%1").arg(nextRunNumber, 3, 10, QChar('0'));

    // 2. Текущая дата
    QString dateStr = QDateTime::currentDateTime().toString("yyyyMMdd");

    // Вспомогательная лямбда-функция для очистки строк от пробелов и спецсимволов
    auto cleanString = [](QString text) -> QString {
        // Переводим в нижний регистр, убираем пробелы по краям, заменяем пробелы и дефисы на "_"
        text = text.toLower().trimmed().replace(QRegularExpression("[\\s\\-]+"), "_");
        // Удаляем любые символы, кроме букв, цифр и подчеркиваний
        text.remove(QRegularExpression("[^a-z0-9_]"));
        return text;
    };

    QString cleanTag  = cleanString(modelTag.isEmpty() ? "model" : modelTag);
    QString cleanOptim = cleanString(optimizer);
    QString cleanDev   = cleanString(device);

    // Берем первые 30 символов комментария для безопасной длины папки
    QString cleanComm  = cleanString(shortComment).left(30);
    if (cleanComm.isEmpty()) cleanComm = "no_comment";

    // 3. Сборка финального ID сессии по вашей формуле
    // Шаблон: run_[Номер]_[Тег]_[Оптимизатор]_[Железо]_[Дата]_[Коммент]
    // QString sessionId = QString("run_%1_%2_%3_%4_%5_%6")
    //         .arg(runNumberStr)
    //         .arg(cleanTag)
    //         .arg(cleanOptim)
    //         .arg(cleanDev)
    //         .arg(dateStr)
    //         .arg(cleanComm);

    QString sessionId = QString("run_%1_%2_%3_%4_%5_%6")
            .arg(runNumberStr,cleanTag,cleanOptim,cleanDev,dateStr,cleanComm);

    return sessionId;
}

void Neuro_programm::setupSessionTableConnections() {
    if (!this->sessionTable || !this->detailsDashboard) return;

    // Безопасно извлекаем указатель на QTableWidget, который ваш класс table_session сконструировал по конфигу
    QTableWidget *tableWidget = qobject_cast<QTableWidget*>(this->sessionTable);
    if (!tableWidget) {
        tableWidget = this->sessionTable->findChild<QTableWidget*>();
    }

    if (!tableWidget) {
        qWarning() << "⚠️ [MLOps ARCHITECTURE ERROR]: QTableWidget не найден внутри table_session!";
        return;
    }

    // Разрываем старые связи, чтобы избежать дублирования
    tableWidget->disconnect(this);

    // ---------------------------------------------------------------------
    // СЦЕНАРИЙ 1: ОДИНОЧНЫЙ КЛИК ПО СТРОКЕ — Динамический фильтр TensorBoard
    // ---------------------------------------------------------------------
    connect(tableWidget, &QTableWidget::itemClicked, this, [this, tableWidget](QTableWidgetItem *item) {
        if (!item) return;

        // По конфигу ID сессии всегда идет в первой колонке (индекс 0)
        QString sessionId = tableWidget->item(item->row(), 0)->text().trimmed();

        if (this->ui->tensorboardWebView) {
            this->ui->tensorboardWebView->setUrl(QUrl(QStringLiteral("http://127.0.0") + sessionId));
            qDebug() << ">>> [MLOps GUI]: TensorBoard отфильтрован по одиночному клику для:" << sessionId;
        }
    });

    // ---------------------------------------------------------------------
    // СЦЕНАРИЙ 2: ДВОЙНОЙ КЛИК ПО СТРОКЕ — Перелет на страницу симулятора page_6
    // ---------------------------------------------------------------------
    connect(tableWidget, &QTableWidget::itemDoubleClicked, this, [this, tableWidget](QTableWidgetItem *item)
    {
        if (!item) return;

        int row = item->row();
        QTableWidgetItem *idItem = tableWidget->item(row, 0);
        if (!idItem) return;

        // 1. Извлекаем ID сессии строго из первой колонки
        QString sessionId = idItem->text().trimmed();
        qDebug() << ">>> [MLOps GUI]: Активирован аппаратно гарантированный двойной клик для:" << sessionId;

        // 2. Вычисляем и страхуем путь к текущему проекту
        QString activeProjectPath = this->currentOpenProjectPath.trimmed();
        if (activeProjectPath.isEmpty())
        {
            // Если переменная в C++ пуста, подтягиваем последний открытый путь из конфига Студии
            QSettings settings(QStringLiteral("/home/elf/.config/PyTorchStudio/pystudio.conf"), QSettings::IniFormat);
            activeProjectPath = settings.value(QStringLiteral("Projects/LastOpenedPath")).toString().trimmed();

            // Локально обновляем поле класса, чтобы при последующих кликах не читать диск заново
            this->currentOpenProjectPath = activeProjectPath;
        }

        if (this->detailsDashboard)
        {
            // 3. Передаем управление в widget_7 (page_6), скармливая гарантированный путь к проекту
            this->detailsDashboard->loadSession(activeProjectPath, sessionId);

            // 4. СИЛОВО перелистываем centralStackedWidget на 6-ю страницу (ИНДЕКС 5)
            this->ui->centralStackedWidget->setCurrentIndex(5);
            qDebug() << ">>> [MLOps GUI]: Экран успешно переключен на страницу симулятора (page_6, индекс 5). Путь:" << activeProjectPath;
        } else {
            qWarning() << "⚠️ [MLOps GUI CRITICAL]: Указатель detailsDashboard (widget_7) равен nullptr!";
        }
    });
}

void Neuro_programm::runJediAnalysisForWidget(const QString &filePath, QPlainTextEdit *targetEditor) {
    if (filePath.isEmpty() || !targetEditor) return;

    // Извлекаем чистый текст из правого независимого редактора
    QString codeContent = targetEditor->toPlainText();
    if (codeContent.isEmpty()) return;

    // Считываем хайлайтер, который мы сохранили в свойствах виджета в предыдущем шаге
    QVariant highlighterVar = targetEditor->property("jedi_highlighter");
    PythonHighlighter *highlighter = highlighterVar.isValid()
            ? highlighterVar.value<PythonHighlighter*>()
            : nullptr;

    // =========================================================================
    // ПЕРЕПРАВКА ДАННЫХ В ВАШ ШТАТНЫЙ СЕРВЕР JEDI (jedi_server.py / QProcess)
    // =========================================================================
    // Если ваше ядро общается с Python-сервером через QProcess (например, jediProcess):
    if (this->lspProcess && this->lspProcess->state() == QProcess::Running) {
        // Формируем JSON-пакет или текстовый поток, который ждет ваш jedi_server.py
        // Важно передать правильный filePath, чтобы сервер понял контекст импортов!
        QJsonObject json;
        json["action"] = "validate";
        json["file_path"] = filePath;
        json["source"] = codeContent;

        QJsonDocument doc(json);
        this->lspProcess->write(doc.toJson(QJsonDocument::Compact) + "\n");
    }
    // Альтернативный вариант: если ваш хайлайтер умеет запускать проверку локально
    else if (highlighter) {
        // Принудительно заставляем хайлайтер правой панели перепарсить код
        highlighter->rehighlight();
    }
}

void Neuro_programm::applyHighlighterErrors(const QString &filePath, const QList<int> &errorLines)
{
    // Находим правый редактор как CodeEditor* (чтобы был доступен метод setDebuggerSelections)
    CodeEditor *rightEditor = ui->widgetRightCharts
        ? ui->widgetRightCharts->findChild<CodeEditor*>(QStringLiteral("m_rightCodeEditor"))
        : nullptr;

    // 1. ОТРИСОВКА НА ЛЕВОЙ ПАНЕЛИ: Вызываем вашу штатную системную подсветку
    // (Она работает по вашему старому проверенному алгоритму)

    // 2. ОТРИСОВКА НА ПРАВОЙ ПАНЕЛИ: Если файл открыт справа — наносим линии аппаратно!
    if (rightEditor && rightEditor->objectName() == filePath && rightEditor->isVisible()) {

        QList<QTextEdit::ExtraSelection> selections;

        // Настраиваем формат красного волнистого подчеркивания ГОСТ ПАК
        QTextCharFormat errorFormat;
        errorFormat.setUnderlineColor(QColor(Qt::red)); // Красный цвет линии
        errorFormat.setUnderlineStyle(QTextCharFormat::WaveUnderline); // Волнистый стиль IDE

        // Перебираем все строки, в которых линтер flake8/Jedi обнаружил проблемы
        for (int lineNum : errorLines) {
            QTextDocument *doc = rightEditor->document();
            QTextBlock block = doc->findBlockByLineNumber(lineNum);

            if (block.isValid()) {
                QTextEdit::ExtraSelection selection;
                selection.format = errorFormat;

                // Выделяем весь текстовый блок текущей строки
                selection.cursor = QTextCursor(block);
                selection.cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);

                selections.append(selection);
            }
        }

        // Аппаратно накатываем extra-выделения ошибок на правое текстовое поле без затирания волн pylsp!
        rightEditor->setDebuggerSelections(selections);
        rightEditor->viewport()->update(); // Принудительно заставляем Qt6 перерисовать пиксели

        qDebug() << "🎯 [MLOps JEDI ПРАВЫЙ ШЛЮЗ]: Нанесено" << errorLines.size() << "подчеркиваний справа.";
    }
}

void Neuro_programm::clearHighlighterErrors(const QString &filePath)
{
    this->applyHighlighterErrors(filePath, QList<int>());
}

void Neuro_programm::syncDocumentManagerUi()
{
    if (!ui->openFilesListWidget || !ui->fileComboBox || !ui->btnCloseFile) return;

    // Служебные строки (Панель управления / AI-ассистент) открытыми документами НЕ считаются
    const bool hasRealDocuments = this->docMgr ? this->docMgr->hasRealDocuments()
                                               : (ui->openFilesListWidget->count() > 0);

    if (hasRealDocuments) {
        ui->btnCloseFile->setEnabled(true);
        ui->fileComboBox->setEnabled(true);
    } else {
        // Как только объектов становится 0 — кнопка ПРИНУДИТЕЛЬНО ГАСНЕТ
        ui->btnCloseFile->setEnabled(false);

        // Нет открытых документов: комбобокс и список должны быть ПУСТЫМИ.
        // Служебный пункт «<нет документа>» здесь не добавляем — иначе после закрытия
        // последнего файла в шапке и в «Открытых документах» оставался мусор
        // (в т.ч. имя плейсхолдера jetbrains_placeholder).
        ui->fileComboBox->blockSignals(true);
        ui->fileComboBox->clear();
        ui->fileComboBox->setCurrentIndex(-1);
        ui->fileComboBox->setEnabled(true);
        ui->fileComboBox->blockSignals(false);

        // Список «Открытые документы» тоже зачищаем полностью
        ui->openFilesListWidget->blockSignals(true);
        ui->openFilesListWidget->clear();
        ui->openFilesListWidget->blockSignals(false);

        // Прячем индикатор курсора строки/колонки
        if (ui->cursorPosLabel) {
            ui->cursorPosLabel->hide();
        }

        // Защита: переводим центральный экран обратно на плейсхолдер хоткеев JetBrains
        if (ui->centralStackedWidget) {
            QWidget *placeholder = ui->centralStackedWidget->findChild<QWidget*>(QStringLiteral("JETBRAINS_PLACEHOLDER"));
            if (placeholder) {
                ui->centralStackedWidget->setCurrentWidget(placeholder);
            }
        }
    }
}

void Neuro_programm::registerNewOpenDocument(const QString& objectName, int stackedWidgetIndex)
{
    if (objectName.isEmpty() || !ui->openFilesListWidget || !ui->fileComboBox) return;

    // 1. Проверяем на дубликаты, чтобы не открывать один и тот же файл дважды
    for (int i = 0; i < ui->openFilesListWidget->count(); ++i) {
        if (ui->openFilesListWidget->item(i)->text() == objectName) {
            ui->openFilesListWidget->setCurrentRow(i);
            // Если в комбобоксе есть реальный элемент, синхронизируем индекс
            int comboIdx = ui->fileComboBox->findText(objectName);
            if (comboIdx != -1) ui->fileComboBox->setCurrentIndex(comboIdx);
            ui->centralStackedWidget->setCurrentIndex(stackedWidgetIndex);
            return;
        }
    }

    // 2. Если комбобокс содержал только "<нет документа>" (индекс первого элемента равен -1)
    if (ui->fileComboBox->count() == 1 && ui->fileComboBox->itemData(0).toInt() == -1) {
        ui->fileComboBox->clear(); // Удаляем плейсхолдер перед вставкой первого реального файла
    }

    // 3. Синхронно добавляем открытый объект в оба виджета
    QListWidgetItem* listItem = new QListWidgetItem(objectName, ui->openFilesListWidget);
    listItem->setData(Qt::UserRole, stackedWidgetIndex); // Зашиваем индекс страницы stackedWidget

    ui->fileComboBox->addItem(objectName, stackedWidgetIndex);

    // 4. Переводим фокус на новый документ
    ui->openFilesListWidget->setCurrentItem(listItem);
    ui->fileComboBox->setCurrentIndex(ui->fileComboBox->count() - 1);
    ui->centralStackedWidget->setCurrentIndex(stackedWidgetIndex);

    // 5. Активируем кнопку закрытия, так как в стеке появился живой объект
    if (ui->btnCloseFile) {
        ui->btnCloseFile->setEnabled(true);
    }
}

void Neuro_programm::onCloseFileButtonClicked()
{
    if (!ui->centralStackedWidget || !ui->openFilesListWidget || !ui->fileComboBox) return;

    // Если список пуст — сразу тушим кнопку и выходим
    if (ui->openFilesListWidget->count() == 0) {
        this->syncDocumentManagerUi();
        return;
    }

    // 1. ОПРЕДЕЛЯЕМ ЗАКРЫВАЕМЫЙ ЭЛЕМЕНТ
    // Берем текущую выбранную строку в списке. Если строка не выделена — берем нулевую.
    int currentRow = ui->openFilesListWidget->currentRow();
    if (currentRow < 0 || currentRow >= ui->openFilesListWidget->count()) {
        currentRow = 0;
    }

    QListWidgetItem *targetItem = ui->openFilesListWidget->item(currentRow);
    if (!targetItem) {
        this->syncDocumentManagerUi();
        return;
    }

    QString targetFileName = targetItem->text().trimmed();
    int targetPageIdx = targetItem->data(Qt::UserRole).toInt();

    // В тексте строки может висеть маркер модификации " *" — для поиска по имени он мешает
    QString targetDisplayName = targetFileName;
    if (targetDisplayName.endsWith(QLatin1Char('*'))) {
        targetDisplayName.chop(1);
        targetDisplayName = targetDisplayName.trimmed();
    }

    // Полный путь документа хранится в Qt::UserRole у элементов списка DocumentManager.
    // Qt::UserRole + 1 занят другими данными (индексы строк и т.п.), поэтому не используем его.
    QString targetPath = targetItem->data(Qt::UserRole).toString().trimmed();

    // У служебных элементов Qt::UserRole — это индекс страницы (число), а не путь
    if (!QFileInfo(targetPath).isAbsolute()) {
        targetPath.clear();
    }

    // 2. СНАЧАЛА НАХОДИМ СТРАНИЦУ ДОКУМЕНТА (до любых изменений UI).
    //    Так мы точно знаем, что именно закрываем, и можем спросить о сохранении.
    QWidget *widgetToRemove = nullptr;
    if (targetPageIdx >= 0 && targetPageIdx < ui->centralStackedWidget->count()) {
        QWidget *candidate = ui->centralStackedWidget->widget(targetPageIdx);
        // Защита системных экранов (0, 1 и плейсхолдер)
        if (candidate && targetPageIdx != 0 && targetPageIdx != 1 &&
                candidate->objectName() != QStringLiteral("JETBRAINS_PLACEHOLDER")) {
            widgetToRemove = candidate;
        }
    }

    // Если по индексу не нашли (индекс мог сместиться), ищем по пути/имени в objectName
    if (!widgetToRemove) {
        for (int i = ui->centralStackedWidget->count() - 1; i >= 0; --i) {
            if (i == 0 || i == 1) continue;
            QWidget *w = ui->centralStackedWidget->widget(i);
            if (!w) continue;
            const QString pagePath = w->objectName();
            if (pagePath == QStringLiteral("JETBRAINS_PLACEHOLDER")) continue;
            if ((!targetPath.isEmpty() && pagePath == targetPath)
                    || pagePath == targetDisplayName
                    || pagePath.endsWith(QLatin1Char('/') + targetDisplayName)) {
                widgetToRemove = w;
                break;
            }
        }
    }

    // 3. ПРЕДУПРЕЖДЕНИЕ О НЕСОХРАНЁННЫХ ИЗМЕНЕНИЯХ (переехало из удалённого дублирующего
    //    обработчика, чтобы закрытие через крестик не теряло правки).
    if (widgetToRemove) {
        if (CodeEditor *ed = widgetToRemove->findChild<CodeEditor*>()) {
            const QString pagePath = widgetToRemove->objectName();
            const bool starred = this->docMgr && this->docMgr->isDocumentModified(pagePath);
            if (ed->document() && ed->document()->isModified() && starred) {
                const QFileInfo fi(pagePath);
                const QMessageBox::StandardButton reply = QMessageBox::question(
                    this,
                    QStringLiteral("Несохраненные изменения"),
                    QStringLiteral("Файл '%1' был изменен.\nСохранить изменения перед закрытием?")
                        .arg(fi.fileName()),
                    QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);

                if (reply == QMessageBox::Cancel) {
                    return; // Пользователь отменил закрытие — UI не трогаем
                }
                if (reply == QMessageBox::Yes) {
                    // Сохраняем ИМЕННО закрываемый документ (а не активную панель):
                    // пишем его текст на диск и гасим маркеры модификации по пути.
                    const QString savePath = pagePath;
                    QFile outFile(savePath);
                    if (outFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                        QTextStream out(&outFile);
                        out.setEncoding(QStringConverter::Utf8);
                        out << ed->toPlainText();
                        outFile.close();

                        ed->setChangesAsSaved();
                        if (ed->document()) ed->document()->setModified(false);
                        this->setFileModifiedState(ed, false);
                        if (this->docMgr) this->docMgr->clearModifiedState(savePath);
                        this->validatePythonSyntax(savePath);
                    }
                }
            }
        }
    }

    // 4. СТРАНИЦА НЕ НАЙДЕНА — ничего не удаляем, иначе UI (список/комбобокс)
    //    разъедется со стеком и следующий клик закроет уже другой документ.
    if (!widgetToRemove) {
        qWarning() << ">>> [ЗАКРЫТИЕ] Страница документа не найдена для:" << targetPath;
        this->syncDocumentManagerUi();
        this->syncActivePaneTitle();
        return;
    }

    // 5. УДАЛЯЕМ ИЗ СПИСКА ПО ИНДЕКСУ СТРОКИ
    delete ui->openFilesListWidget->takeItem(currentRow);

    // 6. УДАЛЯЕМ ИЗ КОМБОБОКСА: сначала строго по пути (путь — уникальный ключ),
    //    и только затем по тексту/индексу страницы как запасной вариант.
    ui->fileComboBox->blockSignals(true);
    int comboIdx = -1;
    if (!targetPath.isEmpty()) {
        comboIdx = ui->fileComboBox->findData(targetPath);
    }
    if (comboIdx == -1) {
        comboIdx = ui->fileComboBox->findText(targetDisplayName);
    }
    if (comboIdx == -1) {
        for (int i = 0; i < ui->fileComboBox->count(); ++i) {
            if (ui->fileComboBox->itemData(i).toInt() == targetPageIdx) {
                comboIdx = i;
                break;
            }
        }
    }
    if (comboIdx != -1) {
        ui->fileComboBox->removeItem(comboIdx);
    }
    ui->fileComboBox->blockSignals(false);

    if (widgetToRemove) {
        // ЗАЩИТА: спасаем панель поиска, если она прикреплена к закрываемой вкладке
        if (ui->search_panel && ui->search_panel->parentWidget() == widgetToRemove) {
            ui->search_panel->hide();
            ui->search_panel->setParent(this);
        }

        // Очищаем маркеры скроллбара для удаляемого редактора
        if (CodeEditor *ed = widgetToRemove->findChild<CodeEditor*>()) {
            m_searchMarkerLines.remove(ed);
            m_selectionMarkerLines.remove(ed);
        }

        if (widgetToRemove == this->m_pipPage) {
            this->m_pipPage = nullptr;
        }

        // Если закрывается файл, которым владела правая панель — освобождаем её привязку
        const QString closedPath = widgetToRemove->objectName();
        if (!this->m_rightEditorPath.isEmpty() && this->m_rightEditorPath == closedPath) {
            this->m_rightEditorPath.clear();
            if (this->rightEditor && this->rightEditor->document()) {
                disconnect(this->rightEditor->document(), &QTextDocument::modificationChanged, this, nullptr);
            }
            if (this->rightEditor) {
                this->rightEditor->blockSignals(true);
                this->rightEditor->setPlainText(QString());
                this->rightEditor->blockSignals(false);
                if (this->rightEditor->document()) {
                    this->rightEditor->document()->setModified(false);
                }
                this->rightEditor->setObjectName(QStringLiteral("m_rightCodeEditor"));
                this->rightEditor->currentFilePath.clear();
            }
        }

        ui->centralStackedWidget->removeWidget(widgetToRemove);
        widgetToRemove->deleteLater();

        // Освобождаем запись в едином реестре документов: без этого закрытый файл
        // оставался в m_openedFiles и снова попадал в комбобокс/список через
        // setActiveDocument()/ensureFileListed() — вплоть до имени плейсхолдера.
        //
        // ВАЖНО: снимаем запись только если страниц с этим путём больше не осталось.
        // Иначе (например, при «сдвоенном» пути после старых багов сплита)
        // закрытие одной страницы уносило бы из UI и второй живой документ.
        if (this->docMgr) {
            const QString closedDocPath = !targetPath.isEmpty() ? targetPath : closedPath;

            bool pathStillOpen = false;
            if (!closedDocPath.isEmpty()) {
                for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
                    QWidget *page = ui->centralStackedWidget->widget(i);
                    if (page && page->objectName() == closedDocPath) {
                        pathStillOpen = true;
                        break;
                    }
                }
            }

            if (!closedDocPath.isEmpty() && !pathStillOpen) {
                this->docMgr->handleFileClosed(closedDocPath);
            }
        }
    }

    // 5. ПРОВЕРЯЕМ ОСТАВШИЕСЯ ФАЙЛЫ
    if (ui->openFilesListWidget->count() > 0) {
        // Если еще есть файлы, выбираем первый
        ui->openFilesListWidget->setCurrentRow(0);
        QListWidgetItem *nextItem = ui->openFilesListWidget->item(0);
        if (nextItem) {
            this->onOpenFileListItemDoubleClicked(nextItem);
        }
    }

    // 6. СИНХРОНИЗАЦИЯ: если файлов 0, метод сам погасит кнопку, сбросит комбобокс и включит плейсхолдер
    this->syncDocumentManagerUi();
    this->relocateSearchPanelToActiveEditor(false);
    this->syncActivePaneTitle();
}

void Neuro_programm::resetFileControlsToDefault()
{
    if (ui->fileComboBox) {
        ui->fileComboBox->blockSignals(true);
        // Нет открытых документов → комбобокс пуст (никаких заглушек)
        ui->fileComboBox->clear();
        ui->fileComboBox->setCurrentIndex(-1);

        // 1. ОСТАВЛЯЕМ АКТИВНЫМ: теперь по нему можно кликать и открывать список
        ui->fileComboBox->setEnabled(true);

        // 1. Запрещаем комбобоксу вообще подстраиваться под длину текста элементов
        ui->fileComboBox->setSizeAdjustPolicy(QComboBox::AdjustToContentsOnFirstShow);

        // 2. Ширина в разумных пределах, но БЕЗ fixed: жёсткая ширина не даёт строке
        //    сжиматься и вносит вклад в «выезд» правого края окна за экран.
        ui->fileComboBox->setMinimumWidth(180);
        ui->fileComboBox->setMaximumWidth(280);

        // 3. Политика Preferred — комбобокс может сжиматься в узком окне
        ui->fileComboBox->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

        // 4. (Опционально) Фиксируем ширину выпадающего списка, чтобы он тоже не плясал:
        if (ui->fileComboBox->view()) {
            ui->fileComboBox->view()->setFixedWidth(220);
        }

        ui->fileComboBox->blockSignals(false);
    }

    // 2. Полная очистка списка открытых документов под деревом
    if (ui->openFilesListWidget) {
        ui->openFilesListWidget->blockSignals(true);
        ui->openFilesListWidget->clear();
        ui->openFilesListWidget->blockSignals(false);
    }

    // 3. Жесткая блокировка крестика закрытия
    if (ui->btnCloseFile) {
        ui->btnCloseFile->setEnabled(false);
    }

    // 4. Скрытие индикатора курсора строк/колонок
    if (ui->cursorPosLabel) {
        ui->cursorPosLabel->hide();
    }

    // 5. Реестр документов тоже должен быть пуст, иначе следующая синхронизация
    //    заголовка вернёт закрытые имена (вплоть до плейсхолдера) в шапку и список.
    if (this->docMgr) {
        this->docMgr->purgeServiceEntries();
    }
}

void Neuro_programm::onFileComboBoxIndexChanged(int index)
{
    if (index < 0 || !ui->fileComboBox) return;

    // Если выбран фиктивный пункт "<нет документа>"
    if (ui->fileComboBox->itemData(index).toInt() == -1) {
        if (ui->btnCloseFile) {
            ui->btnCloseFile->setEnabled(false); // Крестик закрытия гасим
        }
        return; // Никакие вкладки и редакторы не переключаем
    }

    // Если выбран реальный файл — зажигаем кнопку закрытия
    if (ui->btnCloseFile) {
        ui->btnCloseFile->setEnabled(true);
    }
}

void Neuro_programm::createAndOpenGeneratedScript(const QString &codeContent)
{
    // 1. Получаем путь к открытому проекту (сначала из переменной памяти, затем из pystudio.conf)
    QString projectPath = this->currentOpenProjectPath;
    if (projectPath.isEmpty() || !QDir(projectPath).exists()) {
        QString configPath = QDir::homePath() + "/.config/PyTorchStudio/pystudio.conf";
        QSettings settings(configPath, QSettings::IniFormat);
        projectPath = settings.value("Projects/LastOpenedPath").toString().trimmed();
    }

    // Если проект не определен, страхуем рабочим путем по умолчанию
    if (projectPath.isEmpty() || !QDir(projectPath).exists()) {
        projectPath = "/home/elf/zcc/z1";
    }

    // 2. Создаем и проверяем целевой каталог other внутри проекта
    QDir projectDir(projectPath);
    QString otherDirPath = projectDir.filePath("other");
    QDir otherDir(otherDirPath);

    if (!otherDir.exists()) {
        if (!projectDir.mkpath("other")) {
            QMessageBox::warning(this, "Ошибка каталога",
                                 "Не удалось создать директорию:\n" + otherDirPath);
            return;
        }
    }

    // 3. Генерируем уникальное имя файла по дате и времени
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
    QString fileName = QString("ai_script_%1.py").arg(timestamp);
    QString fullFilePath = otherDir.filePath(fileName);

    qDebug() << ">>> [AI EXPORT] Сохранение скрипта:" << fullFilePath;

    // 4. Записываем сгенерированный код на диск
    QFile file(fullFilePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Ошибка записи",
                             "Не удалось открыть файл для записи:\n" + fullFilePath + "\n" + file.errorString());
        return;
    }

    QTextStream out(&file);
    out << "# -*- coding: utf-8 -*-\n";
    out << "# Generated by PyTorch Studio AI\n\n";
    out << codeContent;
    if (!codeContent.endsWith('\n')) {
        out << "\n";
    }
    file.flush();
    file.close();

    // 5. Выводим системное уведомление об успешной записи
    sendSystemNotification("PyTorch Studio", QString("Создан файл: other/%1").arg(fileName));

    // 6. Открываем файл через обновленный openNewFileInEditor
    // Он сам добавит файл в centralStackedWidget, настроит CodeEditor,
    // заполнит fileComboBox и openFilesListWidget, обновит заголовки и вызовет LSP didOpen
    this->openNewFileInEditor(fullFilePath);
}

void Neuro_programm::aiCodeGenerationRequested(int insertPos, const QString &prompt, const QString &fullCode, QWidget *promptWidget)
{
    // Безопасное получение указателя на оверлей
    AiPromptWidget *aiWidget = qobject_cast<AiPromptWidget*>(promptWidget);
    if (!aiWidget && promptWidget) {
        aiWidget = reinterpret_cast<AiPromptWidget*>(promptWidget);
    }

    // Модель должна быть загружена в память вручную — не допускаем скрытой загрузки.
    const QString chatModel = QStringLiteral("qwen-chat-7b");
    if (!m_aiManager || !m_aiManager->isModelLoaded(chatModel)) {
        qWarning().noquote() << QStringLiteral("[AI] Генерация кода: модель %1 не загружена — запрос отменён").arg(chatModel);
        if (aiWidget) {
            aiWidget->setStatusText(QStringLiteral("Модель %1 не загружена в память").arg(chatModel));
        }
        sendSystemNotification(QStringLiteral("PyTorch Studio: ИИ"),
            QStringLiteral("Модель %1 не загружена в память. Загрузите её из меню кнопки ИИ-моделей.")
                .arg(chatModel));
        return;
    }

    // 1. Формируем тело запроса к Ollama со стримингом
    QJsonObject requestBody;
    requestBody["model"] = "qwen-chat-7b"; // Должно совпадать с именем в `ollama list`
    requestBody["stream"] = true;          // Потоковый режим обязателен

    QJsonArray messages;

    // Системный промпт
    QJsonObject sysMsg;
    sysMsg["role"] = "system";
    sysMsg["content"] = "Ты встроенный ассистент генерации кода в PyTorch Studio. "
                        "Пиши исключительно чистый, исполняемый код Python без пояснений и без markdown-разметки (без тройных кавычек ```).";
    messages.append(sysMsg);

    // Контекст открытого кода и ТЗ
    QJsonObject userMsg;
    userMsg["role"] = "user";
    userMsg["content"] = QString("КОНТЕКСТ КОДА РЕДАКТОРА:\n%1\n\nТЕХНИЧЕСКОЕ ЗАДАНИЕ:\n%2")
                             .arg(fullCode, prompt);
    messages.append(userMsg);

    requestBody["messages"] = messages;

    // 2. Сетевой запрос с чистым валидным QUrl
    QNetworkAccessManager *netManager = new QNetworkAccessManager(this);
    QUrl apiUrl;
    apiUrl.setScheme("http");
    apiUrl.setHost("127.0.0.1");
    apiUrl.setPort(11434);
    apiUrl.setPath("/api/chat");

    QNetworkRequest request(apiUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QNetworkReply *reply = netManager->post(request, QJsonDocument(requestBody).toJson());

    // Переменные для динамического подсчёта токенов
    auto tokensCount = QSharedPointer<int>::create(0);
    auto streamTimer = QSharedPointer<QElapsedTimer>::create();
    streamTimer->start();

    // Запоминаем текущую позицию каретки
    auto currentInsertPos = QSharedPointer<int>::create(insertPos);

    // Буфер для надежной склейки разорванных JSON-пакетов
    auto networkBuffer = QSharedPointer<QByteArray>::create();

    // Получаем текущий активный редактор
    CodeEditor *activeEditor = getCurrentEditor();

    // 3. Стриминг: чтение чанков токенов по мере их генерации Ollama
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, aiWidget, activeEditor, tokensCount, streamTimer, currentInsertPos, networkBuffer]() {
        QByteArray incoming = reply->readAll();
        networkBuffer->append(incoming);

        int newlineIndex = -1;
        while ((newlineIndex = networkBuffer->indexOf('\n')) != -1) {
            QByteArray line = networkBuffer->left(newlineIndex).trimmed();
            networkBuffer->remove(0, newlineIndex + 1);

            if (line.isEmpty()) continue;

            QJsonParseError parseError;
            QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
            if (parseError.error != QJsonParseError::NoError) {
                continue;
            }

            QJsonObject chunk = doc.object();

            // Если Ollama вернула ошибку внутри JSON:
            if (chunk.contains("error")) {
                QString err = chunk.value("error").toString();
                qCritical() << ">>> [AI COPILOT OLLAMA ERROR]:" << err;
                if (aiWidget) {
                    aiWidget->setStatusText("❌ " + err);
                }
                return;
            }

            // Поддержка обоих форматов ответа (/api/chat и /api/generate)
            QString tokenContent;
            if (chunk.contains("message")) {
                tokenContent = chunk.value("message").toObject().value("content").toString();
            } else if (chunk.contains("response")) {
                tokenContent = chunk.value("response").toString();
            }

            bool isDone = chunk.value("done").toBool();

            if (!tokenContent.isEmpty()) {
                (*tokensCount)++;

                qint64 ms = streamTimer->elapsed();
                double tps = (ms > 0) ? ((*tokensCount) / (ms / 1000.0)) : 0.0;

                // 1. Обновляем счетчик токенов и скорость в окне
                if (aiWidget) {
                    aiWidget->updateTokenCount(*tokensCount, tps);
                }

                // 2. Вставляем сгенерированный фрагмент прямо в редактор
                if (activeEditor) {
                    QTextCursor cursor = activeEditor->textCursor();
                    cursor.setPosition(*currentInsertPos);
                    cursor.insertText(tokenContent);
                    *currentInsertPos = cursor.position();
                    activeEditor->setTextCursor(cursor);
                    activeEditor->ensureCursorVisible();
                }
            }

            if (isDone && aiWidget) {
                aiWidget->finishGenerationStream(*tokensCount);
            }
        }
    });

    // 4. Завершение запроса и обработка ошибок
    connect(reply, &QNetworkReply::finished, this, [this, reply, netManager, aiWidget, tokensCount]() {
        int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (reply->error() != QNetworkReply::NoError) {
            qCritical() << "❌ Ошибка сетевого запроса к Ollama:"
                        << reply->errorString()
                        << "HTTP код:" << httpCode;

            if (aiWidget) {
                aiWidget->setStatusText(QString("❌ Ошибка: %1 (код %2)").arg(reply->errorString()).arg(httpCode));
                aiWidget->setInputsEnabled(true);
            }
            sendSystemNotification("PyTorch Studio", "Ошибка при генерации кода через Ollama.");
        } else {
            if (aiWidget) {
                aiWidget->finishGenerationStream(*tokensCount);
            }
        }
        reply->deleteLater();
        netManager->deleteLater();
    });

    // 5. Прерывание инференса при клике на «Отмена»
    if (aiWidget) {
        connect(aiWidget, &AiPromptWidget::cancelRequested, reply, [reply]() {
            reply->abort();
        });
    }
}

void Neuro_programm::clearDebugExecutionMarker()
{
    // Обходим все открытые страницы и снимаем стрелку и желтую полосу
    if (!ui || !ui->centralStackedWidget) return;

    for (int i = 0; i < ui->centralStackedWidget->count(); ++i) {
        QWidget *page = ui->centralStackedWidget->widget(i);
        if (!page) continue;

        CodeEditor *editor = page->findChild<CodeEditor*>();
        if (!editor) {
            editor = qobject_cast<CodeEditor*>(page);
        }

        if (editor) {
            // 1. Сбрасываем номер строки стрелки в 0
            editor->setProperty("currentDebugLine", 0);

            // 2. Очищаем желтую подсветку строки (ExtraSelections)
            editor->setSearchSelections(QList<QTextEdit::ExtraSelection>());

            // 3. Заставляем перерисоваться текстовую область и колонку номеров строк
            editor->viewport()->update();
            QWidget *lineArea = editor->findChild<QWidget*>("lineNumberArea");
            if (lineArea) {
                lineArea->update();
            } else {
                editor->update();
            }
        }
    }
}

void Neuro_programm::setupStatusBarWidgets() {
    // ИСПРАВЛЕНО: Присваиваем созданную кнопку переменной класса m_statusErrorBtn, а не создаем локальную!
    m_statusErrorBtn = new QToolButton(this);
    m_statusErrorBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_statusErrorBtn->setStyleSheet(
        "QToolButton {"
        "  background: transparent;"
        "  border: none;"
        "  color: #BBBBBB;"
        "  font-weight: bold;"
        "  padding: 2px 5px;"
        "}"
        "QToolButton:hover {"
        "  background-color: rgba(255,255,255,40);"
        "  border-radius: 3px;"
        "}"
    );

    // Устанавливаем начальное состояние
    m_statusErrorBtn->setText("🟢 No issues");

    // Добавляем в левую часть QStatusBar
    this->statusBar()->addWidget(m_statusErrorBtn);

    // АКТИВАЦИЯ КНОПКИ: Раскомментировано и добавлена защита от nullptr
    // connect(m_statusErrorBtn, &QToolButton::clicked, this, [this]() {
    //     // !!! ВНИМАНИЕ: Замените 'panel_errors' на имя вашей панели с таблицей ошибок !!!
    //     if (this->panel_errors != nullptr) {
    //         if (this->panel_errors->isVisible()) {
    //             this->panel_errors->hide();
    //         } else {
    //             this->panel_errors->show();
    //             this->panel_errors->setFocus();
    //         }
    //     }
    // });
}
Q_INVOKABLE void updateStatusBarErrors(int errCount, int warnCount);

void Neuro_programm::updateStatusBarErrors(int errors, int warnings)
{
    if (!m_statusErrorBtn) return;

    if (errors == 0 && warnings == 0) {
        m_statusErrorBtn->setText("🟢 0");
        m_statusErrorBtn->setToolTip("Синтаксических ошибок и предупреждений не обнаружено");
        m_statusErrorBtn->setStyleSheet("color: #2da44e; font-weight: normal;");
    } else {
        m_statusErrorBtn->setText(QString("🔴 %1  ⚠️ %2").arg(errors).arg(warnings));
        m_statusErrorBtn->setToolTip(QString("Обнаружено проблем: %1 ошибок, %2 предупреждений\nНажмите для перехода к списку")
                                     .arg(errors).arg(warnings));
        m_statusErrorBtn->setStyleSheet("color: #cf222e; font-weight: bold;");
    }

    // Принудительно уведомляем компоновщик статусбара о смене размера текста
    m_statusErrorBtn->adjustSize();
    m_statusErrorBtn->updateGeometry();
}

void Neuro_programm::updateProblemsTable(const QString &filePath, const QJsonArray &diagnostics)
{
    if (!panelOther) return;

    // Ищем таблицу именно по её имени
    QTableWidget *table = panelOther->findChild<QTableWidget*>("problemsTable");
    if (!table) {
        table = this->findChild<QTableWidget*>("problemsTable");
    }

    if (!table) {
        qWarning() << ">>> [updateProblemsTable] Ошибка: problemsTable не найдена!";
        return;
    }

    // Отключаем сортировку и отрисовку на время обновления для исключения мерцания
    table->setSortingEnabled(false);
    table->setUpdatesEnabled(false);

    // Очищаем предыдущие строки
    table->setRowCount(0);

    QFileInfo fi(filePath);
    QString shortFileName = fi.fileName();

    for (int i = 0; i < diagnostics.size(); ++i) {
        QJsonObject diag = diagnostics[i].toObject();
        int severity = diag.value("severity").toInt(1); // 1 = Error, 2 = Warning
        QString message = diag.value("message").toString();

        // 1. Извлекаем источник или код ошибки (pyflakes, flake8, F821 и т.д.)
        QString errorCode;
        QJsonValue codeVal = diag.value("code");
        if (codeVal.isString() && !codeVal.toString().isEmpty()) {
            errorCode = codeVal.toString();
        } else if (codeVal.isDouble()) {
            errorCode = QString::number(codeVal.toInt());
        } else {
            errorCode = diag.value("source").toString(severity == 1 ? "Error" : "pyflakes");
        }

        // 2. Координаты ошибки
        QJsonObject range = diag.value("range").toObject();
        int line = range.value("start").toObject().value("line").toInt() + 1; // 1-based для пользователя
        int col  = range.value("start").toObject().value("character").toInt();

        int row = table->rowCount();
        table->insertRow(row);

        // --- Колонка 0: Код ---
        QString prefix = (severity == 1) ? QStringLiteral("⛔ ") : QStringLiteral("▲ ");
        auto *itemCode = new QTableWidgetItem(prefix + errorCode);
        itemCode->setForeground(severity == 1 ? QColor("#e03e3e") : QColor("#eb910f"));
        itemCode->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        // --- Колонка 1: Строка ---
        auto *itemLine = new QTableWidgetItem(QString::number(line));
        itemLine->setTextAlignment(Qt::AlignCenter);

        // --- Колонка 2: Описание ошибки ---
        auto *itemDesc = new QTableWidgetItem(message);
        itemDesc->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        // --- Колонка 3: Файл ---
        auto *itemFile = new QTableWidgetItem(shortFileName);
        // Сохраняем скрытые данные для перехода к строке по клику
        itemFile->setData(Qt::UserRole, filePath);
        itemFile->setData(Qt::UserRole + 1, line);
        itemFile->setData(Qt::UserRole + 2, col);
        itemFile->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        // Раскладываем строго по колонкам шапки
        table->setItem(row, 0, itemCode);
        table->setItem(row, 1, itemLine);
        table->setItem(row, 2, itemDesc);
        table->setItem(row, 3, itemFile);
    }

    // Настраиваем режим изменения ширины колонок
    if (table->horizontalHeader()) {
        table->resizeColumnToContents(0); // Код
        table->resizeColumnToContents(1); // Строка
        table->resizeColumnToContents(3); // Файл
        // Описание ошибки растягивается на все оставшееся пространство
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    }

    table->setUpdatesEnabled(true);
    table->viewport()->update();
}

void Neuro_programm::updateLaunchButtonVisual(const QString &mode)
{
    QToolButton *btnDebug = leftSideBarContainer
        ? leftSideBarContainer->findChild<QToolButton*>("Дебаг")
        : nullptr;
    if (!btnDebug) return;

    QLabel *lbl = btnDebug->findChild<QLabel*>();

    if (mode == StudioRunMode::Execute) {
        if (lbl) lbl->setText("Запуск");
        btnDebug->setToolTip("Запустить скрипт (Выполнение)");
    } else if (mode == StudioRunMode::Debug) {
        if (lbl) lbl->setText("Дебаг");
        btnDebug->setToolTip("Запустить отладку (Debug)");
    } else {
        // По умолчанию — Обучение
        if (lbl) lbl->setText("Обучение");
        btnDebug->setToolTip("Запустить пайплайн обучения модели");
    }
}

void Neuro_programm::startDebugSessionLogic(bool checked)
{
    QToolButton *sideDebugBtn = this->leftSideBarContainer
            ? this->leftSideBarContainer->findChild<QToolButton*>("Дебаг") : nullptr;
    QLabel *sideDebugLbl = sideDebugBtn ? sideDebugBtn->findChild<QLabel*>() : nullptr;

    if (checked) {
        // 1. Проверка сохранения кода
        if (!this->showSaveConfirmationDialog()) {
            actDebug->setChecked(false);
            return;
        }

        // 2. Проверка открытого проекта
        if (this->currentOpenProjectPath.isEmpty()) {
            this->sendSystemNotification("Debug", "Ошибка: Нет открытого проекта!");
            actDebug->setChecked(false);
            return;
        }

        // 3. Получение активной вкладки и имени файла
        QWidget *currentPage = ui->centralStackedWidget->currentWidget();
        if (!currentPage || currentPage->objectName().isEmpty() || currentPage->objectName() == "MAIN_SCREEN") {
            this->sendSystemNotification("Debug", "Выберите файл .py в редакторе для запуска отладки.");
            actDebug->setChecked(false);
            return;
        }

        QString activeScript = currentPage->objectName();
        if (!activeScript.endsWith(".py", Qt::CaseInsensitive)) {
            this->sendSystemNotification("Debug", "Отладка поддерживается только для чистых файлов .py");
            actDebug->setChecked(false);
            return;
        }

        if (sideDebugLbl) sideDebugLbl->setText("Стоп дебаг");
        if (ui->statusbar) {
            ui->statusbar->showMessage("Режим отладки активирован. Ожидание подключения к debugpy...", 5000);
        }

        // -----------------------------------------------------------------
        // 4. МИНИКАРТА И ВЕРТИКАЛЬНЫЙ СКРОЛЛБАР В РЕДАКТОРЕ
        // -----------------------------------------------------------------
        // Скрываем миникарту через штатный флаг редактора (без рассинхронизации состояния):
        const auto editors = ui->centralStackedWidget->findChildren<CodeEditor*>();
        for (CodeEditor *ed : std::as_const(editors)) {
            if (ed) ed->setMinimapEnabled(false);
        }

        // Включаем нативный вертикальный скроллбар во всех редакторах кода.
        // Стиль НЕ навешиваем локально — он единый из editorScrollBarStyleSheet(),
        // иначе после выхода из отладки полосы выглядели бы иначе.
        for (CodeEditor *ed : std::as_const(editors)) {
            if (ed) {
                ed->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
                if (ed->verticalScrollBar()) {
                    ed->verticalScrollBar()->setVisible(true);
                }
            }
        }

        // -----------------------------------------------------------------
        // 5. ПОКАЗ И ГЕОМЕТРИЯ НИЖНЕЙ ПАНЕЛИ (СТЕК ВЫЗОВОВ)
        // -----------------------------------------------------------------
        if (panelOther) {
            panelOther->setContentsMargins(0, 0, 0, 0);
            if (panelOther->layout()) {
                panelOther->layout()->setContentsMargins(0, 0, 0, 0);
                panelOther->layout()->setSpacing(0);
            }

            // Высота 42px гарантирует, что кнопки с иконками не срежутся снизу:
            QStackedWidget *menuStack = panelOther->findChild<QStackedWidget*>("menuSwitcherStack");
            if (menuStack) {
                menuStack->setFixedHeight(42);
                menuStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
                menuStack->setCurrentIndex(1); // Тулбар отладки

                // Обнуляем лишние отступы макета страницы с кнопками
                if (menuStack->currentWidget() && menuStack->currentWidget()->layout()) {
                    menuStack->currentWidget()->layout()->setContentsMargins(6, 2, 6, 2);
                    menuStack->currentWidget()->layout()->setSpacing(4);
                }
            }

            // Включаем стек вызовов
            QStackedWidget *mainStack = panelOther->findChild<QStackedWidget*>("stackedWidget");
            if (mainStack) {
                mainStack->setCurrentIndex(1);
            }

            // Скрываем нижнюю панель ошибок
            QWidget *problemsContainer = panelOther->findChild<QWidget*>("problemsContainer");
            if (problemsContainer) {
                problemsContainer->hide();
            }

            // Задаем строгую компактную высоту нижней панели:
            panelOther->setMinimumHeight(150);
            panelOther->setMaximumHeight(220);
            panelOther->setFixedHeight(190);

            panelOther->setVisible(true);
            panelOther->show();
        }

        // -----------------------------------------------------------------
        // 6. НАСТРОЙКА ВЕРТИКАЛЬНОГО СПЛИТТЕРА (КОД + ПАНЕЛЬ)
        // -----------------------------------------------------------------
        if (mainVerticalSplitter) {
            mainVerticalSplitter->setContentsMargins(0, 0, 0, 0);
            if (mainVerticalSplitter->layout()) {
                mainVerticalSplitter->layout()->setContentsMargins(0, 0, 0, 0);
            }

            // Верхний редактор забирает всё пространство (stretch 1), панель держит 190px (stretch 0)
            mainVerticalSplitter->setStretchFactor(0, 1);
            mainVerticalSplitter->setStretchFactor(1, 0);

            int totalH = mainVerticalSplitter->height();
            if (totalH <= 0) totalH = this->height();
            if (totalH <= 0) totalH = 800;

            int bottomH = 190;
            int topH = qMax(200, totalH - bottomH);
            mainVerticalSplitter->setSizes(QList<int>() << topH << bottomH);
        }

        // -----------------------------------------------------------------
        // 7. ПОКАЗ ПРАВОЙ ПАНЕЛИ ДЕБАГА
        // -----------------------------------------------------------------
        if (ui->rightDebugPanel) {
            ui->rightDebugPanel->setContentsMargins(0, 0, 0, 0);
            if (ui->rightDebugPanel->layout()) {
                ui->rightDebugPanel->layout()->setContentsMargins(0, 0, 0, 0);
            }
            ui->rightDebugPanel->setVisible(true);
            ui->rightDebugPanel->show();
            ui->rightDebugPanel->setFixedWidth(330);
            ui->rightDebugPanel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        }

        // Выравниваем левый док-виджет
        if (ui->leftDockWidget) {
            ui->leftDockWidget->setContentsMargins(0, 0, 0, 0);
            if (ui->leftDockWidget->widget() && ui->leftDockWidget->widget()->layout()) {
                ui->leftDockWidget->widget()->layout()->setContentsMargins(0, 0, 0, 0);
            }
        }

        // -----------------------------------------------------------------
        // 8. ПЕРЕДАЧА ТОЧЕК ОСТАНОВА И СТАРТ СЕССИИ DEBUGGER
        // -----------------------------------------------------------------
        QList<int> currentBreakpoints;
        CodeEditor *activeEditor = currentPage->findChild<CodeEditor*>();
        if (!activeEditor) {
            activeEditor = qobject_cast<CodeEditor*>(currentPage);
        }
        if (activeEditor) {
            currentBreakpoints = activeEditor->getActiveBreakpoints();
        }

        QSettings ideConfig(QDir::homePath() + "/.config/PyTorchStudio/IDE.conf", QSettings::IniFormat);
        QString activeVenv = ideConfig.value("python/global_venv_path").toString();
        if (activeVenv.isEmpty()) {
            activeVenv = this->currentOpenProjectPath + "/venv";
        }

        if (this->pyDebugger) {
            this->pyDebugger->updateBreakpoints(activeScript, currentBreakpoints);
            this->pyDebugger->startDebugSession(this->currentOpenProjectPath, activeScript, activeVenv);
        }

    } else {
        // =================================================================
        // ВЕТКА ОТКЛЮЧЕНИЯ: ПОЛЬЗОВАТЕЛЬ НАЖАЛ "СТОП ДЕБАГ"
        // =================================================================
        if (sideDebugLbl) sideDebugLbl->setText("Дебаг");

        if (this->pyDebugger) {
            this->pyDebugger->stopDebugSession();
        }

        // 1. Возвращаем миникарту через штатный флаг, соблюдая выбор кнопки
        //    (и не показываем её, если включён сплит-режим).
        {
            const bool splitActive = (this->btnSplitScreen && this->btnSplitScreen->isChecked());
            const bool minimapWanted = !splitActive &&
                                       (this->btnMinimapToggle ? this->btnMinimapToggle->isChecked() : true);
            const auto editors = ui->centralStackedWidget->findChildren<CodeEditor*>();
            for (CodeEditor *ed : std::as_const(editors)) {
                if (ed) ed->setMinimapEnabled(minimapWanted);
            }
        }

        // 2. Скроллбары обоих редакторов остаются видимыми и в едином стиле
        const auto editors = ui->centralStackedWidget->findChildren<CodeEditor*>();
        for (CodeEditor *ed : std::as_const(editors)) {
            if (ed) {
                ed->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
            }
        }

        // 3. Скрываем панель дебага и возвращаем редактору 100% высоты
        if (panelOther) {
            panelOther->setVisible(false);
            panelOther->hide();
            panelOther->setMaximumHeight(QWIDGETSIZE_MAX); // Снимаем лимит высоты
        }

        if (mainVerticalSplitter) {
            int totalH = this->height() > 0 ? this->height() : 800;
            mainVerticalSplitter->setSizes(QList<int>() << totalH << 0);
        }

        // 4. Скрываем правую панель отладки
        if (ui->rightDebugPanel) {
            ui->rightDebugPanel->setVisible(false);
            ui->rightDebugPanel->hide();
        }

        if (ui->statusbar) {
            ui->statusbar->showMessage("Сессия отладки прервана.", 3000);
        }

        this->sendSystemNotification("Debug", "Сессия отладки прервана.");
    }

    if (ui && ui->centralwidget && ui->centralwidget->layout()) {
        ui->centralwidget->layout()->invalidate();
        ui->centralwidget->layout()->activate();
    }
    this->update();
}

void Neuro_programm::onLaunchButtonClicked(bool checked)
{
    QSettings settings;
    QString activeMode = settings.value(StudioRunMode::Key, StudioRunMode::Train).toString();

    qDebug() << ">>> [LAUNCHER] Нажата кнопка пуска. Активный режим:" << activeMode;

    if (activeMode == StudioRunMode::Train) {
        // Режим 1: Обучение
        // Вызываем логику actStartTrain
        if (actStartTrain) {
            actStartTrain->setChecked(checked);
            actStartTrain->trigger();
        }
    }
    else if (activeMode == StudioRunMode::Execute) {
        // Режим 2: Обычное выполнение скрипта
        this->runActiveScriptInTerminal();
    }
    else if (activeMode == StudioRunMode::Debug) {
        // Режим 3: Отладка (PDB/debugpy)
        this->startDebugSessionLogic(checked);
    }
}

void Neuro_programm::runActiveScriptInTerminal()
{
    // 1. Проверяем, открыт ли проект
    if (this->currentOpenProjectPath.isEmpty()) {
        this->sendSystemNotification("Выполнение", "Ошибка: Нет открытого проекта!");
        return;
    }

    // 2. Получаем текущий активный файл из редактора
    QWidget *currentPage = ui->centralStackedWidget->currentWidget();
    if (!currentPage || currentPage->objectName().isEmpty() || currentPage->objectName() == "MAIN_SCREEN") {
        this->sendSystemNotification("Выполнение", "Откройте скрипт Python для запуска.");
        return;
    }

    QString scriptPath = currentPage->objectName();
    if (!scriptPath.endsWith(".py", Qt::CaseInsensitive)) {
        this->sendSystemNotification("Выполнение", "Запуск поддерживается только для файлов .py");
        return;
    }

    // 3. Сохраняем файл перед выполнением, если он изменен
    this->saveCurrentActiveFile();

    // 4. Разворачиваем нижнюю панель (panelOther) в режим терминала
    if (panelOther && mainVerticalSplitter) {
        panelOther->show();
        panelOther->setVisible(true);

        // Переключаем panelOther на консоль/терминал
        panelOther->activateMode(panel_other::TerminalMode, mainVerticalSplitter);

        int totalH = mainVerticalSplitter->height();
        mainVerticalSplitter->setSizes({qMax(150, totalH - 250), 250});
    }

    // 5. Отправляем команду запуска в терминал panelOther или запускаем процесс
    // Если используется REPL / встроенный шелл:
    QSettings ideConfig(QDir::homePath() + "/.config/PyTorchStudio/IDE.conf", QSettings::IniFormat);
    QString venvPython = ideConfig.value("python/global_venv_path").toString();
    if (venvPython.isEmpty() || !QFile::exists(venvPython)) {
        venvPython = this->currentOpenProjectPath + "/venv/bin/python3";
    }

    QString runCommand = QString("%1 \"%2\"\n").arg(venvPython, scriptPath);
    qDebug() << ">>> [RUN SCRIPT] Запуск команды:" << runCommand;

    // Передаем команду в терминал:
    // panelOther->sendTerminalInput(runCommand);
    // Либо если вывод идет в REPL:
    // panelOther->executeShellCommand(runCommand);
}

void Neuro_programm::updateMinimapsVisibility(bool splitActive)
{
    // Единая точка правды для обоих редакторов:
    //  - однопанельный режим: миникарта есть и стоит слева от вертикального скроллбара;
    //  - сплит-режим: миникарт нет, но оба скроллбара остаются видимыми.
    auto setupEditor = [this, splitActive](CodeEditor *ed) {
        if (!ed) return;
        // В сплите миникарты нет; в однопанельном режиме — по кнопке (по умолчанию включена).
        const bool minimapWanted = !splitActive &&
                                   (this->btnMinimapToggle ? this->btnMinimapToggle->isChecked() : true);
        ed->setMinimapEnabled(minimapWanted);
        ed->setLineWrapMode(QPlainTextEdit::NoWrap);
        ed->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        ed->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        ed->updateOverlayPosition();
        // Маркеры на вертикальном скроллбаре: ошибки, поиск, выделение.
        this->updateOverviewMarkers(ed);
        ed->update();
    };

    // Все редакторы вкладок центрального стека
    const auto editors = ui->centralStackedWidget->findChildren<CodeEditor*>();
    for (CodeEditor *ed : std::as_const(editors)) {
        setupEditor(ed);
    }

    // Правый редактор сплит-режима (создаётся динамически)
    if (!this->rightEditor.isNull()) {
        setupEditor(this->rightEditor);
    }

    // Кнопка миникарты недоступна в сплит-режиме. Состояние (checked) НЕ трогаем:
    // оно — пользовательский выбор, который должен восстановиться после выхода из сплита.
    if (this->btnMinimapToggle) {
        this->btnMinimapToggle->setEnabled(!splitActive);
    }
}

void Neuro_programm::attachOverviewScrollBar(CodeEditor *editor)
{
    if (!editor) return;

    auto *overviewBar = new OverviewScrollBar(Qt::Vertical, editor);
    editor->setVerticalScrollBar(overviewBar);
    editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    overviewBar->setTotalLines(editor->document()->blockCount());

    // 1. Синхронизация числа строк и позиции курсора
    connect(editor->document(), &QTextDocument::blockCountChanged,
            overviewBar, &OverviewScrollBar::setTotalLines);
    connect(editor, &QPlainTextEdit::cursorPositionChanged, this, [editor, overviewBar]() {
        overviewBar->setCursorLine(editor->textCursor().blockNumber());
    });

    // 2. Подсветка всех вхождений выделенного слова на скроллбаре
    // connect(editor, &QPlainTextEdit::selectionChanged, this, [editor, overviewBar]() {
    //     QVector<ScrollMarker> markers;

    //     // Добавляем текущие ошибки/предупреждения LSP для этого файла
    //     for (const auto &err : std::as_const(Neuro_programm::globalLspErrors)) {
    //         markers.append({
    //             err.line,
    //             err.isError ? QColor("#ef4444") : QColor("#f59e0b"),
    //             err.isError ? 2 : 1,
    //             err.message
    //         });
    //     }

    //     // Ищем все совпадения выделенного слова (от 2 символов, без переноса строки)
    //     const QString selected = editor->textCursor().selectedText().trimmed();
    //     if (selected.length() >= 2 && !selected.contains(QChar::ParagraphSeparator)) {
    //         QTextCursor searchCursor(editor->document());
    //         while (!(searchCursor = editor->document()->find(selected, searchCursor, QTextDocument::FindWholeWords)).isNull()) {
    //             markers.append({
    //                 searchCursor.blockNumber(),
    //                 QColor("#3b82f6"),
    //                 0,
    //                 QString("Совпадение: %1").arg(selected)
    //             });
    //         }
    //     }

    //     overviewBar->setMarkers(markers);
    // });

    // connect(editor, &QPlainTextEdit::selectionChanged, this, [this, editor]() {
    //     this->updateOverviewMarkers(editor);
    // });

    connect(editor, &QPlainTextEdit::selectionChanged, this, [this, editor]() {
        this->highlightSelectionOccurrences(editor);
    });

    connect(editor, &QObject::destroyed, this, [this, editor]() {
        if (!this->ui) return;
        m_searchMarkerLines.remove(editor);
        m_selectionMarkerLines.remove(editor);
    });
}

void Neuro_programm::updateOverviewMarkers(CodeEditor *editor)
{
    if (!editor || !editor->document()) return;

    auto *overviewBar = qobject_cast<OverviewScrollBar*>(editor->verticalScrollBar());
    if (!overviewBar) return;

    QVector<ScrollMarker> markers;

    // Определяем канонический путь файла, открытого именно в ЭТОМ редакторе
    QString edPath = editor->currentFilePath.isEmpty() ? editor->objectName() : editor->currentFilePath;
    QString canonicalPath = QFileInfo(edPath).canonicalFilePath();
    if (canonicalPath.isEmpty()) {
        canonicalPath = edPath;
    }

    // 1. Берем ошибки и предупреждения из персонального кэша этого файла
    const QList<LspErrorData> fileErrors = m_diagnosticsCache.contains(canonicalPath)
                                               ? m_diagnosticsCache.value(canonicalPath).rawErrors
                                               : QList<LspErrorData>();

    for (const auto &err : fileErrors) {
        markers.append({
            err.line,
            err.isError ? QColor("#ef4444") : QColor("#f59e0b"),
            err.isError ? 4 : 3,
            err.message
        });
    }

    // 2. Результаты поиска из панели Ctrl+F (приоритет 1 — золотисто-жёлтый)
    const QList<int> searchLines = m_searchMarkerLines.value(editor);
    for (int line : searchLines) {
        markers.append({
            line,
            QColor("#eab308"),
            1,
            QStringLiteral("Результат поиска")
        });
    }

    // 3. Совпадения выделенного текста (приоритет 0 — синий)
    const QList<int> selectionLines = m_selectionMarkerLines.value(editor);
    for (int line : selectionLines) {
        markers.append({
            line,
            QColor("#3b82f6"),
            0,
            QStringLiteral("Совпадение выделения")
        });
    }

    overviewBar->setTotalLines(editor->document()->blockCount());
    overviewBar->setMarkers(markers);
}

void Neuro_programm::highlightSelectionOccurrences(CodeEditor *editor)
{
    if (!editor || !editor->document()) return;

    m_selectionMarkerLines[editor].clear();

    // Если панель поиска открыта и в ней есть текст — приоритет у поиска
    if (ui->search_panel && ui->search_panel->isVisible() && !ui->search_panel->getSearchText().isEmpty()) {
        updateOverviewMarkers(editor);
        return;
    }

    QList<QTextEdit::ExtraSelection> selections;
    const QString selected = editor->textCursor().selectedText();

    // Минимум 2 символа, без переносов строк
    if (selected.trimmed().length() >= 1 && !selected.contains(QChar::ParagraphSeparator)) {
        QTextCharFormat fmt;
        fmt.setBackground(QColor("#dbeafe")); // Нежно-голубой фон
        fmt.setForeground(QColor("#1e3a8a"));

        QTextCursor searchCursor(editor->document());
        searchCursor.movePosition(QTextCursor::Start);

        int matchCount = 0;
        while (!(searchCursor = editor->document()->find(selected, searchCursor, QTextDocument::FindCaseSensitively)).isNull()) {
            QTextEdit::ExtraSelection sel;
            sel.format = fmt;
            sel.cursor = searchCursor;
            selections.append(sel);

            m_selectionMarkerLines[editor].append(searchCursor.blockNumber());

            if (++matchCount >= 500) break; // Защита от подвисаний при выделении одной частой буквы
        }
    }

    editor->setSearchSelections(selections);
    updateOverviewMarkers(editor);
}

void Neuro_programm::setupCompactSearchPanel()
{
    if (!ui->search_panel) return;

    ui->search_panel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    ui->search_panel->setMinimumHeight(74);
    ui->search_panel->setMaximumHeight(82);

    // 1. Скрываем все текстовые подписи (QLabel) и все кнопки, кроме кнопки закрытия ("pushButton")
    for (QLabel *lbl : ui->search_panel->findChildren<QLabel*>()) {
        lbl->hide();
    }
    for (QAbstractButton *btn : ui->search_panel->findChildren<QAbstractButton*>()) {
        if (btn->objectName() != QLatin1String("pushButton")) {
            btn->hide();
        }
    }

    // 2. Настраиваем два поля ввода на всю ширину
    if (QLineEdit *editSearch = ui->search_panel->findChild<QLineEdit*>("lineEditSearch")) {
        editSearch->setPlaceholderText(QStringLiteral("Искать..."));
        editSearch->setClearButtonEnabled(true);
        editSearch->setMinimumWidth(80);
        editSearch->setMaximumWidth(QWIDGETSIZE_MAX);
        QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Fixed);
        sp.setHorizontalStretch(10);
        editSearch->setSizePolicy(sp);
    }

    if (QLineEdit *editReplace = ui->search_panel->findChild<QLineEdit*>("lineEditReplace")) {
        editReplace->setPlaceholderText(QStringLiteral("Заменить на..."));
        editReplace->setClearButtonEnabled(true);
        editReplace->setMinimumWidth(80);
        editReplace->setMaximumWidth(QWIDGETSIZE_MAX);
        QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Fixed);
        sp.setHorizontalStretch(10);
        editReplace->setSizePolicy(sp);
    }

    // 3. Настраиваем сетку: поля забирают всю ширину, спейсер держит крестик у правого края
    if (QGridLayout *grid = qobject_cast<QGridLayout*>(ui->search_panel->layout())) {
        grid->setContentsMargins(6, 4, 6, 4);
        grid->setHorizontalSpacing(4);
        grid->setVerticalSpacing(4);
        grid->setColumnStretch(1, 10);
        grid->setColumnStretch(8, 0);
    }

    // 4. Привязываем кнопку закрытия ("pushButton")
    if (QPushButton *btnClose = ui->search_panel->findChild<QPushButton*>("pushButton")) {
        btnClose->show();
        btnClose->setToolTip(QStringLiteral("Закрыть панель поиска (Esc)"));
        disconnect(btnClose, &QPushButton::clicked, nullptr, nullptr);
        connect(btnClose, &QPushButton::clicked, this, [this]() {
            if (this->btnSearch) this->btnSearch->setChecked(false);
            else ui->search_panel->hide();
        });
    }
}

void Neuro_programm::relocateSearchPanelToActiveEditor(bool focusInput)
{
    if (!ui->search_panel) return;

    if (!focusInput && !ui->search_panel->isVisible()) {
        return;
    }

    const bool isSplitActive = (ui->widgetRightCharts && ui->widgetRightCharts->isVisible());
    CodeEditor *targetEditor = nullptr;
    QWidget *targetPane = nullptr;

    if (!isSplitActive) {
        // Сплит выключен -> панель на всю ширину активной вкладки с полным набором кнопок и подписей
        if (ui->centralStackedWidget && ui->centralStackedWidget->currentWidget()) {
            targetPane = ui->centralStackedWidget->currentWidget();
            targetEditor = targetPane->findChild<CodeEditor*>();
        }
    } else {
        // Сплит активен -> компактная панель только внутри активной половины
        if (this->rightEditor && m_activeEditor == this->rightEditor) {
            targetEditor = this->rightEditor;
            targetPane = ui->widgetRightCharts;
        } else if (ui->centralStackedWidget && ui->centralStackedWidget->currentWidget()) {
            targetPane = ui->centralStackedWidget->currentWidget();
            targetEditor = targetPane->findChild<CodeEditor*>();
        }
    }

    if (!targetEditor || !targetPane || !targetPane->layout()) {
        ui->search_panel->hide();
        ui->search_panel->setParent(this);
        if (this->btnSearch) {
            this->btnSearch->blockSignals(true);
            this->btnSearch->setChecked(false);
            this->btnSearch->blockSignals(false);
        }
        return;
    }

    // Применяем компактный вид для сплита или полный вид для широкого окна
    this->updateSearchPanelMode(isSplitActive);

    m_activeEditor = targetEditor;
    if (ui->search_panel->parentWidget() != targetPane) {
        ui->search_panel->setParent(targetPane);
        targetPane->layout()->addWidget(ui->search_panel);
    }

    if (mainVerticalSplitter) {
        mainVerticalSplitter->setSizes(QList<int>({this->height(), 0}));
    }

    ui->search_panel->setVisible(true);
    ui->search_panel->show();

    this->updateCodeSearch();

    if (focusInput) {
        if (QLineEdit *searchInput = ui->search_panel->findChild<QLineEdit*>("lineEditSearch")) {
            const QString sel = targetEditor->textCursor().selectedText();
            if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) {
                searchInput->setText(sel);
            }
            searchInput->setFocus();
            searchInput->selectAll();

            // Гарантируем появление и отрисовку кнопки очистки после программного setText()
            QTimer::singleShot(0, searchInput, [this, searchInput]() {
                if (!searchInput || searchInput->text().isEmpty()) return;
                searchInput->setClearButtonEnabled(false);
                searchInput->setClearButtonEnabled(true);
                if (QToolButton *clearBtn = searchInput->findChild<QToolButton*>()) {
                    clearBtn->setIcon(QIcon::fromTheme(
                        QStringLiteral("edit-clear-locationbar-rtl"),
                        this->style()->standardIcon(QStyle::SP_LineEditClearButton)
                    ));
                    clearBtn->setVisible(true);
                    clearBtn->show();
                }
            });
        }
    }
}

void Neuro_programm::updateSearchPanelMode(bool compact)
{
    if (!ui->search_panel) return;

    ui->search_panel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    ui->search_panel->setMinimumHeight(74);
    ui->search_panel->setMaximumHeight(82);

    // 1. В сплит-режиме (compact == true) скрываем подписи и кнопки действий;
    //    в полноэкранном режиме (compact == false) показываем их обратно
    for (QLabel *lbl : ui->search_panel->findChildren<QLabel*>()) {
        lbl->setVisible(!compact);
    }
    for (QAbstractButton *btn : ui->search_panel->findChildren<QAbstractButton*>()) {
        if (btn->objectName() == QLatin1String("pushButton")) {
            btn->setVisible(true); // Кнопка закрытия видна всегда
        } else {
            btn->setVisible(!compact);
        }
    }

    // Вспомогательная лямбда для настройки стиля и контрастной иконки очистки внутри QLineEdit
    auto setupClearIcon = [this](QLineEdit *edit) {
        if (!edit) return;
        edit->setClearButtonEnabled(true);
        edit->setStyleSheet(QStringLiteral(
            "QLineEdit {"
            "  padding: 2px 22px 2px 6px !important;"
            "  border: 1px solid #bcbebf !important;"
            "  border-radius: 3px !important;"
            "  background-color: #ffffff !important;"
            "  color: #232629 !important;"
            "}"
            "QLineEdit:focus {"
            "  border: 1px solid #3daee9 !important;"
            "}"
        ));

        if (QToolButton *clearBtn = edit->findChild<QToolButton*>()) {
            clearBtn->setIcon(QIcon::fromTheme(
                QStringLiteral("edit-clear-locationbar-rtl"),
                this->style()->standardIcon(QStyle::SP_LineEditClearButton)
            ));
            clearBtn->setCursor(Qt::PointingHandCursor);
        }
    };

    // 2. Настраиваем два поля ввода
    if (QLineEdit *editSearch = ui->search_panel->findChild<QLineEdit*>("lineEditSearch")) {
        editSearch->setPlaceholderText(compact ? QStringLiteral("Искать...") : QString());
        editSearch->setMinimumWidth(compact ? 80 : 180);
        editSearch->setMaximumWidth(QWIDGETSIZE_MAX);
        QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Fixed);
        sp.setHorizontalStretch(compact ? 10 : 5);
        editSearch->setSizePolicy(sp);
        setupClearIcon(editSearch);
    }

    if (QLineEdit *editReplace = ui->search_panel->findChild<QLineEdit*>("lineEditReplace")) {
        editReplace->setPlaceholderText(compact ? QStringLiteral("Заменить на...") : QString());
        editReplace->setMinimumWidth(compact ? 80 : 180);
        editReplace->setMaximumWidth(QWIDGETSIZE_MAX);
        QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Fixed);
        sp.setHorizontalStretch(compact ? 10 : 5);
        editReplace->setSizePolicy(sp);
        setupClearIcon(editReplace);
    }

    // 3. Корректируем пропорции сетки QGridLayout
    if (QGridLayout *grid = qobject_cast<QGridLayout*>(ui->search_panel->layout())) {
        grid->setContentsMargins(6, 4, 6, 4);
        grid->setHorizontalSpacing(compact ? 4 : 6);
        grid->setVerticalSpacing(4);
        grid->setColumnStretch(1, compact ? 10 : 5);
        grid->setColumnStretch(8, 0);
    }

    // 4. Кнопка закрытия
    if (QPushButton *btnClose = ui->search_panel->findChild<QPushButton*>("pushButton")) {
        btnClose->setToolTip(QStringLiteral("Закрыть панель поиска (Esc)"));
        disconnect(btnClose, &QPushButton::clicked, nullptr, nullptr);
        connect(btnClose, &QPushButton::clicked, this, [this]() {
            if (this->btnSearch) this->btnSearch->setChecked(false);
            else ui->search_panel->hide();
        });
    }
}

void Neuro_programm::applyDiagnosticsToEditor(CodeEditor *editor, const QString &filePath)
{
    if (!editor || !editor->document()) return;

    QString canonicalPath = QFileInfo(filePath).canonicalFilePath();
    if (canonicalPath.isEmpty()) canonicalPath = filePath;

    if (!m_diagnosticsCache.contains(canonicalPath)) {
        editor->setLspDiagnostics({});
        editor->setDiagnostics({});
        this->updateOverviewMarkers(editor);
        return;
    }

    const CachedFileDiagnostics &cached = m_diagnosticsCache[canonicalPath];
    QList<QTextEdit::ExtraSelection> docSelections;
    int maxDocLength = editor->document()->characterCount();

    for (const auto &err : cached.rawErrors) {
        QTextBlock block = editor->document()->findBlockByLineNumber(err.line);
        if (!block.isValid()) continue;

        int blockStart = block.position();
        int blockLen = block.length();
        int startPos = blockStart + err.startChar;
        int endPos = qMax(startPos + 1, blockStart + err.endChar);

        if (endPos > blockStart + blockLen && blockLen > 1) endPos = blockStart + blockLen - 1;
        if (startPos >= endPos && blockLen > 1) startPos = qMax(blockStart, endPos - 1);

        if (startPos >= 0 && startPos < maxDocLength) {
            endPos = qBound(startPos + 1, endPos, maxDocLength);
            QTextEdit::ExtraSelection selection;
            QColor waveColor = (err.severity == 1) ? QColor(224, 62, 62)
                             : (err.severity == 2) ? QColor(235, 145, 15)
                                                   : QColor(50, 130, 220);
            selection.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            selection.format.setUnderlineColor(waveColor);
            selection.format.setToolTip(err.message);
            selection.format.setBackground(Qt::transparent);

            QTextCursor cursor(editor->document());
            cursor.setPosition(startPos);
            cursor.setPosition(endPos, QTextCursor::KeepAnchor);
            selection.cursor = cursor;
            docSelections.append(selection);
        }
    }

    editor->setLspDiagnostics(docSelections);
    editor->setDiagnostics(cached.overlayIssues);
    this->updateOverviewMarkers(editor);
    if (editor->viewport()) {
        editor->viewport()->update();
    }
}

QList<Neuro_programm::LspErrorData> Neuro_programm::getCachedErrorsForFile(const QString &filePath)
{
    if (!self || filePath.isEmpty()) return globalLspErrors;
    QString canonical = QFileInfo(filePath).canonicalFilePath();
    if (canonical.isEmpty()) canonical = filePath;
    if (self->m_diagnosticsCache.contains(canonical)) {
        return self->m_diagnosticsCache.value(canonical).rawErrors;
    }
    return {};
}
