#include "neuro_programm.h"
#include "mysplashscreen.h"

#include <QApplication>
#include <QDateTime>
#include <QStyleFactory>
#include <QDir>
#include <QFile>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextStream>
#include <iostream>
#include <QMutex>       // ОБЯЗАТЕЛЬНО: Подключаем мьютекс для защиты потоков!
#include <QMutexLocker>
#include <QVBoxLayout>
#include <QDockWidget>
#include <QGraphicsDropShadowEffect>
#include <QFontInfo>
#include "tabsearchfield.h"
#include "projectsearchpanel.h"
#include <execinfo.h>
#include <unistd.h>

// =========================================================================
// ШАГ 1.1: СОЗДАЕМ ГЛОБАЛЬНЫЙ ОБЪЕКТ ФАЙЛА ДЛЯ ДОСТУПА ИЗ ХЕНДЛЕРА
// =========================================================================
static QFile logFile;
static QMutex logMutex;

void linuxConsoleMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    std::string colorCode = "";
    std::string typeStr = "";

    switch (type) {
    case QtDebugMsg:    colorCode = "\033[36m"; typeStr = "[DEBUG]"; break;
    case QtInfoMsg:     colorCode = "\033[32m"; typeStr = "[INFO] "; break;
    case QtWarningMsg:  colorCode = "\033[33m"; typeStr = "[WARN] "; break;
    case QtCriticalMsg:
    case QtFatalMsg:
        colorCode = "\033[31m"; // Красный цвет для внешней консоли Arch Linux
        typeStr = "[ERROR]";
        break;
    }
    std::string resetCode = "\033[0m";

    // -------------------------------------------------------------------------
    // ЗАЩИЩЕННАЯ ПОТОКОБЕЗОПАСНАЯ ЗАПИСЬ В ТЕКСТОВЫЙ ЛОГ (ФИКС ДЛЯ JEDI)
    // -------------------------------------------------------------------------
    {
        // КРИТИЧЕСКИЙ ШАГ: Блокируем файл для текущего потока.
        // Если фоновый поток Jedi сейчас пишет лог, GUI-поток подождет долю микросекунды.
        QMutexLocker locker(&logMutex);

        if (logFile.isOpen()) {
            QTextStream stream(&logFile);
            stream << timestamp << " " << QString::fromStdString(typeStr) << " " << msg;

            // Если компилятор передал имя файла исходника, дописываем его в лог
            if (context.file) {
                stream << " (" << context.file << ":" << context.line << ")";
            }
            stream << "\n";
            stream.flush(); // Выталкиваем байты на диск мгновенно
        }
    } // Здесь locker автоматически открывает замок мьютекса для других потоков

    // Вывод лога во внешний системный терминал (Ваш родной код)
    std::cout << colorCode << timestamp.toStdString() << " " << typeStr << " "
              << msg.toStdString() << " (" << (context.file ? context.file : "") << ":" << context.line << ")"
              << resetCode << std::endl;

    // Магия авто-открытия встроенной консоли на экране при сбое
    if (type == QtCriticalMsg || type == QtFatalMsg) {
        if (Neuro_programm::self != nullptr) {
            Neuro_programm::self->forceOpenConsoleWithError(msg);
        }
    }
    if (type == QtFatalMsg) {
        if (logFile.isOpen()) {
            logFile.flush(); // Просто сбрасываем буферы на диск
            logFile.close();
        }
        abort();
    }
}

// int main(int argc, char *argv[])
// {
//     qputenv("QT_QPA_PLATFORMTHEME", "kde");
//     qputenv("XDG_CURRENT_DESKTOP", "KDE");
//     qputenv("FONTCONFIG_FILE", "/etc/fonts/fonts.conf");
//     qputenv("FONTCONFIG_PATH", "/etc/fonts");
//     qputenv("QTWEBENGINE_DISABLE_SANDBOX", "1");

//     // Разрешаем Chromium загружать JS-модули xterm.js напрямую с жесткого диска
//     qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-web-security --allow-file-access-from-files");

//     // Отключаем размытие шрифтов при масштабировании интерфейса
// #if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
//     QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::Round);
// #endif

//     QCoreApplication::setOrganizationName(QStringLiteral("elf"));
//     QCoreApplication::setOrganizationDomain(QStringLiteral("io.github.elf"));
//     QCoreApplication::setApplicationName(QStringLiteral("pytorch-studio"));
//     QGuiApplication::setApplicationDisplayName(QStringLiteral("pytorch-studio"));
//     QGuiApplication::setDesktopFileName(QStringLiteral("pytorch-studio"));

//     QApplication a(argc, argv);

//     preloadOllamaModel("qwen-chat-7b"); // Или qwen-code-3b

//     // Сборка контейнера для заголовка окна (внутри qrc ресурсов суффиксы допустимы)
//     //QIcon appIcon;
//     // appIcon.addFile(QStringLiteral(":/Data/app_icons/pytorch-studio_16.png"), QSize(16, 16));
//     // appIcon.addFile(QStringLiteral(":/Data/app_icons/pytorch-studio_32.png"), QSize(32, 32));
//     // appIcon.addFile(QStringLiteral(":/Data/app_icons/pytorch-studio_48.png"), QSize(48, 48));
//     // appIcon.addFile(QStringLiteral(":/Data/app_icons/pytorch-studio_64.png"), QSize(64, 64));
//     // appIcon.addFile(QStringLiteral(":/Data/app_icons/pytorch-studio_256.png"), QSize(256, 256));

//     //a.setWindowIcon(appIcon);

//     // КРИТИЧЕСКИ ДЛЯ WAYLAND: Задаем AppID, который Wayland-композитор сопоставит с ярлыком
//     a.setDesktopFileName(QStringLiteral("pytorch-studio"));

//     // =========================================================================
//     // УЛЬТИМАТИВНЫЙ ХАК ДЛЯ СТИЛЯ FUSION: РАСТВОРЯЕМ КРАЕВУЮ БЕЛУЮ ЛИНИЮ
//     // =========================================================================
//     QPalette globalPalette = a.palette();
//     QColor breezeLightColor(239, 240, 241); // Наш эталонный #eff0f1

//     // Насильно подменяем цвета всех краевых линий, рамок и бликов
//     globalPalette.setColor(QPalette::Light, breezeLightColor);
//     globalPalette.setColor(QPalette::Midlight, breezeLightColor);
//     globalPalette.setColor(QPalette::Dark, breezeLightColor);
//     globalPalette.setColor(QPalette::Shadow, breezeLightColor);

//     // Применяем палитру глобально ко всей программе
//     a.setPalette(globalPalette);
//     // =========================================================================

//     QFont globalFixedFont;
//     globalFixedFont.setFamily("Liberation Mono"); // Ваш проверенный шрифт
//     globalFixedFont.setStyleHint(QFont::TypeWriter);
//     globalFixedFont.setFixedPitch(true);
//     globalFixedFont.setPointSize(10);

//     // Накатываем шрифт глобально на все будущие виджеты программы
//     a.setFont(globalFixedFont);

//     // Формируем строковую версию из макросов сборщика: "2026.1-LTS"
//     QString appVersion = QString("%1.%2-%3")
//                              .arg(APP_VERSION_MAJOR)
//                              .arg(APP_VERSION_MINOR)
//                              .arg(APP_VERSION_PATCH);
//     QApplication::setApplicationVersion(appVersion);

//     qRegisterMetaType<QList<QuickFixAction>>("QList<QuickFixAction>");

//     // =========================================================================
//     // АВТОМАТИЧЕСКИЙ ДИНАМИЧЕСКИЙ ПОИСК КОРНЯ ПРОЕКТА (БЕЗ МАКРОСОВ И СТРОК)
//     // =========================================================================
//     QFileInfo mainFileInfo(__FILE__);
//     QDir currentDir = mainFileInfo.absoluteDir();
//     QString projectPath = currentDir.absolutePath();

//     // На случай, если main.cpp лежит в подпапке (например, src/), поднимемся до корня репозитория
//     for (int i = 0; i < 5; ++i)
//     {
//         if (currentDir.exists("pyTorch-Studio.pro") ||
//             currentDir.exists("CMakeLists.txt") ||
//             currentDir.dirName() == "pyTorch-Studio")
//         {
//             projectPath = currentDir.absolutePath(); // Нашли реальный корень репозитория!
//             break;
//         }
//         if (!currentDir.cdUp()) {
//             break;
//         }
//     }

//     QString logDirPath = projectPath + "/Logs";
//     QDir logDir(logDirPath);

//     // 2. Создаем папку, если она не существует
//     if (!logDir.exists()) {
//         logDir.mkpath(".");
//     }

//     // 3. Формируем имя файла внутри этой папки
//     QString logFileName = QString("%1/application_log_%2.txt")
//                               .arg(logDirPath)
//                               .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));

//     // =========================================================================
//     // ШАГ 1.3: ПРИВЯЗЫВАЕМ ИМЯ И ПРИНУДИТЕЛЬНО ОТКРЫВАЕМ ПОТОК НА ЗАПИСЬ
//     // =========================================================================
//     logFile.setFileName(logFileName);
//     if (logFile.exists()) {
//         (void)logFile.remove();
//     }

//     // ОТКРЫТИЕ ФАЙЛА В РЕЖИМЕ ТЕКСТА НА ЗАПИСЬ
//     if (!logFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
//         std::cerr << "КРИТИЧЕСКАЯ ОШИБКА: Не удалось открыть файл для записи логов!" << std::endl;
//     }

//     // Устанавливаем наш обработчик сообщений
//     qInstallMessageHandler(linuxConsoleMessageHandler);

//     qInfo() << "PyTorch Studio запуск... Сетевые и графические интерфейсы инициализированы.";

//     // =========================================================================
//     // ИЗМЕНЕНИЕ: Сбор и перехват внешних аргументов запуска ОС
//     // =========================================================================
//     QString startupPath = "";
//     QStringList args = QApplication::arguments();

//     // Если размер аргументов больше 1, значит ОС передала путь к открываемому файлу
//     if (args.size() > 1) {
//         startupPath = args.at(1);
//         qInfo() << "[SYSTEM_START] Обнаружен внешний аргумент пути запуска:" << startupPath;
//     }

//     // Передаем перехваченный путь в конструктор главного окна IDE
//     Neuro_programm w(startupPath);
//     w.showMaximized();

//     int execResult = QApplication::exec();

//     // =========================================================================
//     // ШАГ 1.4: ВЕЖЛИВО ЗАКРЫВАЕМ ФАЙЛ ПРИ ВЫХОДЕ ИЗ ПРИЛОЖЕНИЯ
//     // =========================================================================
//     if (logFile.isOpen()) {
//         logFile.close();
//     }

//     return execResult;
// }

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORMTHEME", "kde");
    qputenv("XDG_CURRENT_DESKTOP", "KDE");
    qputenv("FONTCONFIG_FILE", "/etc/fonts/fonts.conf");
    qputenv("FONTCONFIG_PATH", "/etc/fonts");
    qputenv("QTWEBENGINE_DISABLE_SANDBOX", "1");

    // Разрешаем Chromium загружать JS-модули xterm.js напрямую с жесткого диска
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-web-security --allow-file-access-from-files");

    // Отключаем размытие шрифтов при масштабировании интерфейса
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::Round);
#endif

    QCoreApplication::setOrganizationName(QStringLiteral("elf"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("io.github.elf"));
    QCoreApplication::setApplicationName(QStringLiteral("pytorch-studio"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("pytorch-studio"));
    QGuiApplication::setDesktopFileName(QStringLiteral("pytorch-studio"));

    QApplication a(argc, argv);

    // ИНИЦИАЛИЗИРУЕМ ГЛОБАЛЬНЫЙ ШРИФТ ДЛЯ ВСЕХ БУДУЩИХ ВИДЖЕТОВ И ЛОГОВ ЗАСТАВКИ
    QFont globalFixedFont;
    globalFixedFont.setFamily("Liberation Mono"); // Ваш проверенный шрифт
    globalFixedFont.setStyleHint(QFont::TypeWriter);
    globalFixedFont.setFixedPitch(true);
    globalFixedFont.setPointSize(10);
    a.setFont(globalFixedFont);

    // КРИТИЧЕСКИ ДЛЯ WAYLAND: Задаем AppID для сопоставления с ярлыком
    a.setDesktopFileName(QStringLiteral("pytorch-studio"));

    // =========================================================================
    // УЛЬТИМАТИВНЫЙ ХАК ДЛЯ СТИЛЯ FUSION: РАСТВОРЯЕМ КРАЕВУЮ БЕЛУЮ ЛИНИЮ
    // =========================================================================
    QPalette globalPalette = a.palette();
    QColor breezeLightColor(239, 240, 241);

    globalPalette.setColor(QPalette::Light, breezeLightColor);
    globalPalette.setColor(QPalette::Midlight, breezeLightColor);
    globalPalette.setColor(QPalette::Dark, breezeLightColor);
    globalPalette.setColor(QPalette::Shadow, breezeLightColor);
    a.setPalette(globalPalette);

    // Формируем строковую версию из макросов сборщика: "2026.1-LTS"
    QString appVersion = QString("%1.%2-%3")
                             .arg(APP_VERSION_MAJOR)
                             .arg(APP_VERSION_MINOR)
                             .arg(APP_VERSION_PATCH);
    QApplication::setApplicationVersion(appVersion);

    qRegisterMetaType<QList<QuickFixAction>>("QList<QuickFixAction>");

    // =========================================================================
    // АВТОМАТИЧЕСКИЙ ДИНАМИЧЕСКИЙ ПОИСК КОРНЯ ПРОЕКТА
    // =========================================================================
    QFileInfo mainFileInfo(__FILE__);
    QDir currentDir = mainFileInfo.absoluteDir();
    QString projectPath = currentDir.absolutePath();

    for (int i = 0; i < 5; ++i)
    {
        if (currentDir.exists("pyTorch-Studio.pro") ||
            currentDir.exists("CMakeLists.txt") ||
            currentDir.dirName() == "pyTorch-Studio")
        {
            projectPath = currentDir.absolutePath();
            break;
        }
        if (!currentDir.cdUp()) {
            break;
        }
    }

    // =========================================================================
    // ЭТАП ИНИЦИАЛИЗАЦИИ ЗАСТАВКИ И ОПТИМИЗАЦИИ РАЗМЕРА (ПОРЯДОК ИСПРАВЛЕН)
    // =========================================================================
    // Собираем динамический путь к файлу на диске с помощью projectPath
    QString splashPath = projectPath + "/Data/Icons/splash_screen.jpg";
    QPixmap originalPixmap(splashPath);
    QPixmap splashPixmap;

    if (originalPixmap.isNull()) {
        qWarning() << "[SPLASH] Ошибка: Не удалось загрузить готовую заставку по пути:" << splashPath;
        // Компактный фолбэк-размер, если картинка не найдена
        splashPixmap = QPixmap(600, 450);
        splashPixmap.fill(QColor("#040814"));
    } else {
        // Уменьшаем заставку Kittl до аккуратных 600 пикселей по ширине.
        // Высота отмасштабируется сама, а SmoothTransformation уберет лесенки.
        splashPixmap = originalPixmap.scaled(600, 450, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    MySplashScreen *splash = new MySplashScreen(splashPixmap);
    splash->setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    splash->show();

    // Ламбда-хелпер для динамического вывода бегущих логов поверх картинки
    auto updateSplashMessage = [&](const QString &text) {
        // Выравнивание текста: снизу справа (Qt::AlignRight), чтобы не перекрывать иконку слева
        int alignment = Qt::AlignBottom | Qt::AlignRight | Qt::AlignAbsolute;
        QColor textColor("#00aaff"); // Наш неоново-синий цвет для логов

        splash->showMessage(text, alignment, textColor);
        a.processEvents(); // Принудительно перерисовываем окно заставки в Linux
    };

    // =========================================================================
    // ПОСЛЕДОВАТЕЛЬНЫЙ ВЫВОД СТРОК ЗАГРУЗКИ МОДУЛЕЙ И РЕСУРСОВ
    // =========================================================================
    // Модели Ollama НЕ предзагружаются при старте. Управление загрузкой/выгрузкой
    // выполняется вручную из меню кнопки btnAiMemoryToggle (справа от миникарты).
    updateSplashMessage("Инициализация ИИ-моста...  \n ");

    updateSplashMessage("Подготовка окружения и структуры директорий...  \n ");
    QString logDirPath = projectPath + "/Logs";
    QDir logDir(logDirPath);

    if (!logDir.exists()) {
        logDir.mkpath(".");
    }

    QString logFileName = QString("%1/application_log_%2.txt")
                              .arg(logDirPath)
                              .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));

    // ШАГ 1.3: ПРИВЯЗЫВАЕМ ИМЯ И ПРИНУДИТЕЛЬНО ОТКРЫВАЕМ ПОТОК НА ЗАПИСЬ
    logFile.setFileName(logFileName);
    if (logFile.exists()) {
        (void)logFile.remove();
    }

    if (!logFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        std::cerr << "КРИТИЧЕСКАЯ ОШИБКА: Не удалось открыть файл для записи логов!" << std::endl;
    } else {
        // ИИ-чат читает хвост лога, когда включена настройка readLog.
        Neuro_programm::s_currentLogFilePath = logFileName;
    }

    updateSplashMessage("Перехват стандартного вывода консоли Linux...  \n ");
    qInstallMessageHandler(linuxConsoleMessageHandler);

    updateSplashMessage("Конфигурация ядра и сборка модулей IDE...  \n ");
    qInfo() << "PyTorch Studio запуск... Сетевые и графические интерфейсы инициализированы.";

    // Сбор и перехват внешних аргументов запуска ОС
    QString startupPath = "";
    QStringList args = QApplication::arguments();

    if (args.size() > 1) {
        startupPath = args.at(1);
        qInfo() << "[SYSTEM_START] Обнаружен внешний аргумент пути запуска:" << startupPath;
    }

    // Передаем перехваченный путь в конструктор главного окна IDE
    updateSplashMessage("Построение интерфейса рабочей среды...  \n ");
    Neuro_programm w(startupPath);

    updateSplashMessage("Отрисовка главного окна приложения...  \n ");
    w.showMaximizedOnScreen();



    // Плавный финиш заставки: она закроется ровно в тот момент, когда окно w полностью отрисуется
    splash->finish(&w);
    delete splash;

#ifndef NDEBUG
    // ---------------------------------------------------------------------
    // Инструмент приёмки (только debug-сборка, только по env-флагу).
    //
    //   PTS_OPEN_FILE=<path>     открыть файл после старта как по двойному
    //                            клику в дереве проекта (для приёмочных
    //                            прогонов tools/py_baseline_check.py и
    //                            tools/nb_runner_smoke.py);
    //   PTS_QUIT_AFTER_MS=<ms>   корректно закрыть окно через N мс.
    //
    // В релизной сборке кода нет (#ifndef NDEBUG), поэтому ни на поведение,
    // ни на размер релиза не влияет.
    // ---------------------------------------------------------------------
    if (const QByteArray openFile = qgetenv("PTS_OPEN_FILE"); !openFile.isEmpty()) {
        const QString path = QString::fromLocal8Bit(openFile);
        QTimer::singleShot(1200, &w, [&w, path]() { w.openFileForDiagnostics(path); });
        qInfo() << "[ACCEPTANCE] автооткрытие файла:" << path;
    }
    if (const QByteArray quitAfter = qgetenv("PTS_QUIT_AFTER_MS"); !quitAfter.isEmpty()) {
        QTimer::singleShot(quitAfter.toInt(), &w, [&w]() { w.close(); });
    }
    // Приёмка 🎲 на РЕАЛЬНОМ файле: поставить курсор на строку и нажать
    // «Мне повезёт», затем снять снимок окна.
    //   PTS_DOCS_FILE=<path>    файл, который открывает PTS_OPEN_FILE
    //   PTS_DOCS_LINE=1-based   строка курсора
    //   PTS_DOCS_COL=1-based    колонка курсора
    //   PTS_GRAB_WINDOW=<png>   снимок окна после открытия дока
    if (qEnvironmentVariableIsSet("PTS_DOCS_LINE")) {
        const int line = qgetenv("PTS_DOCS_LINE").toInt();
        const int col = qMax(1, qgetenv("PTS_DOCS_COL").toInt());
        QTimer::singleShot(4000, &w, [&w, line, col]() {
            auto *ed = w.getCurrentEditor();
            if (!ed) {
                qWarning() << "[ACCEPTANCE] активный редактор не найден";
                return;
            }
            // Ставим курсор на конкретную позицию по НОМЕРУ СИМВОЛА в
            // документе — без MoveAnchor-навигации по строкам (она уезжала
            // на соседнюю строку из-за разных символов перевода строки).
            const QTextBlock targetBlock = ed->document()->findBlockByNumber(line - 1);
            QTextCursor c = ed->textCursor();
            c.setPosition(qMin(targetBlock.position() + col - 1,
                               targetBlock.position() + qMax(0, targetBlock.length() - 1)));
            ed->setTextCursor(c);
            qInfo().noquote() << "[ACCEPTANCE] 🎲 на строке" << line
                              << "символ:" << w.chainUnderCursor(ed);
            w.showDocs(QString());
        });
    }
    // Снимок строки файлового меню с полем «Поиск по проекту» из ЖИВОГО окна.
    // Нужен для приёмки вёрстки: внешний скриншот под Xvfb не снимается
    // (нет оконного менеджера), а grab() работает всегда.
    if (const QByteArray grabPath = qgetenv("PTS_GRAB_MENUBAR"); !grabPath.isEmpty()) {
        const QString path = QString::fromLocal8Bit(grabPath);
        QTimer::singleShot(2500, &w, [&w, path]() {
            if (QWidget *row = w.findChild<QWidget*>(QStringLiteral("menuBarRow"))) {
                row->grab().save(path);
                qInfo() << "[ACCEPTANCE] снимок строки меню:" << path
                        << "размер:" << row->size();
            } else {
                qWarning() << "[ACCEPTANCE] menuBarRow не найден";
            }
        });
    }
    // Сквозная приёмка поля: ввести текст в поле меню, нажать Enter и
    // проверить, что док поиска открылся и вернул совпадения.
    //   PTS_MENUBAR_QUERY=<текст>   запрос
    //   PTS_GRAB_WINDOW=<файл>      снимок всего окна после поиска
    if (const QByteArray query = qgetenv("PTS_MENUBAR_QUERY"); !query.isEmpty()) {
        const QString text = QString::fromLocal8Bit(query);
        QTimer::singleShot(2000, &w, [&w, text]() {
            auto *field = w.findChild<TabSearchField*>(QStringLiteral("tabSearchField"));
            if (!field) {
                qWarning() << "[ACCEPTANCE] поле в строке меню не найдено";
                return;
            }
            // Корень проекта для приёмки: без открытого проекта искать негде.
            // Док создаётся по showProjectSearch(), поэтому корень ставим уже
            // после того, как поле его открыло.
            field->setText(text);
            QMetaObject::invokeMethod(field, [field]() { emit field->returnPressed(); });
            qInfo() << "[ACCEPTANCE] запрос из поля меню:" << text;

            if (const QByteArray rootDir = qgetenv("PTS_MENUBAR_ROOT"); !rootDir.isEmpty()) {
                if (auto *panel = field->window()->findChild<ProjectSearchPanel*>()) {
                    panel->setProjectRoot(QString::fromLocal8Bit(rootDir));
                    panel->setQuery(text);
                    qInfo() << "[ACCEPTANCE] корень поиска:" << panel->projectRoot();
                }
            }
        });
    }
    if (const QByteArray winPath = qgetenv("PTS_GRAB_WINDOW"); !winPath.isEmpty()) {
        const QString path = QString::fromLocal8Bit(winPath);
        QTimer::singleShot(6000, &w, [&w, path]() {
            w.grab().save(path);
            if (auto *dock = w.findChild<QDockWidget*>(QStringLiteral("projectSearchDock")))
                qInfo() << "[ACCEPTANCE] док поиска:"
                        << (dock->isVisible() ? "ОТКРЫТ" : "ЗАКРЫТ")
                        << "снимок окна:" << path;
            else
                qWarning() << "[ACCEPTANCE] док поиска не создан";
        });
    }
#endif

    int execResult = QApplication::exec();

    // ШАГ 1.4: ВЕЖЛИВО ЗАКРЫВАЕМ ФАЙЛ ПРИ ВЫХОДЕ ИЗ ПРИЛОЖЕНИЯ
    if (logFile.isOpen()) {
        logFile.close();
    }

    return execResult;
}



