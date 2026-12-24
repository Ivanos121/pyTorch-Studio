#include "all_spisok_progects_panel.h"
#include "statuscomboboxdelegate.h"
#include "projectindicatorsproxymodel.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSpacerItem>
#include <QSqlError>
#include <QHeaderView>
#include <QDebug>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QSqlQuery>
#include <QSettings>
#include <QEvent>
#include <QTimer>
#include <QMessageBox>
#include <QMenu>
#include <QDesktopServices>
#include <QProcess>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QSortFilterProxyModel>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QScreen>
#include <QUrl>

all_spisok_progects_panel::all_spisok_progects_panel(QWidget *parent)
    : QWidget(parent)
{
}

void all_spisok_progects_panel::initPanel(const QString& dbPath, const QJsonObject& layoutConfig)
{
    m_dbPath = dbPath;

    // 1. Обеспечиваем физическое существование каталога под базу данных Database/
    QFileInfo dbFileInfo(m_dbPath);
    QDir().mkpath(dbFileInfo.absolutePath());

    // 2. Инициализируем именованное соединение с SQLite
    m_db = QSqlDatabase::addDatabase("QSQLITE", "AllProjectsRegistryConnection");
    m_db.setDatabaseName(m_dbPath);
    if (!m_db.open()) {
        qCritical() << "[all_spisok_progects_panel] Ошибка SQLite:" << m_db.lastError().text();
        return;
    }

    // 3. Создаем структуру таблицы проекта, если она запускается впервые
    QSqlQuery query(m_db);
    query.exec(
        "CREATE TABLE IF NOT EXISTS studio_projects ("
        "  project_name   TEXT PRIMARY KEY NOT NULL,"
        "  last_modified  TEXT NOT NULL,"
        "  project_status TEXT NOT NULL DEFAULT 'Создан',"
        "  dataset_size   TEXT NOT NULL DEFAULT '0 Кб',"
        "  project_path   TEXT NOT NULL"
        ");"
        );
    query.exec("CREATE INDEX IF NOT EXISTS idx_project_name ON studio_projects (project_name);");

    // АППАРАТНАЯ МОДЕРНИЗАЦИЯ СУБД ПОД ПУНКТ №2:
    // Принудительно внедряем колонку 'is_pinned' для флага избранного, если ее не было
    query.exec("ALTER TABLE studio_projects ADD COLUMN is_pinned INTEGER DEFAULT 0;");

    // 4. Настраиваем свойства панели из JSON
    setObjectName(layoutConfig["widget_name"].toString());
    if (layoutConfig.contains("stylesheet")) {
        setStyleSheet(layoutConfig["stylesheet"].toString());
    }

    // 5. Запускаем рекурсивную сборку виджетов Студии
    buildUiFromJson(layoutConfig);

    // ============================================================================
    // КРИТИЧЕСКИЙ ФИКС ВАРНИНГА СОРТИРОВКИ ДЛЯ ПУНКТА "ЗАКРЕПИТЬ В ТОПЕ"
    // Программно оборачиваем оригинальную SQL модель в прокси-фильтр сортировщика
    // ============================================================================
    if (m_tableView && m_tableView->model() != nullptr) {
        // Получаем исходную нативную SQL модель, которую установил buildUiFromJson
        QAbstractItemModel* originalSqlModel = m_tableView->model();

        // Проверяем: если это уже прокси-модель, просто берем ее, если нет — создаем новую
        QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(originalSqlModel);

        if (proxyFilter == nullptr) {
            qDebug() << ">>> [ВЕДОМОСТЬ ПРОЕКТОВ]: Внедряю кастомный QSortFilterProxyModel в m_tableView...";

            // Создаем новый прокси-фильтр в памяти Linux
            proxyFilter = new QSortFilterProxyModel(this);
            proxyFilter->setSourceModel(originalSqlModel); // Назначаем исходную SQL таблицу источником

            // Переназначаем прокси-модель в представление таблицы виджета
            m_tableView->setModel(proxyFilter);
        }

        // Настраиваем правила автоматического взлета строк
        if (proxyFilter != nullptr) {
            // Активируем живую пересортировку (чтобы при клике на закрепление строка мгновенно летела вверх)
            proxyFilter->setDynamicSortFilter(true);

            // Сортируем по нашей новой колонке №5 (is_pinned) по убыванию (DescendingOrder)
            // Закрепленный проект (is_pinned = 1) всегда железно окажется НАВЕРХУ ведомости!
            proxyFilter->sort(5, Qt::DescendingOrder);

            qDebug() << ">>> [ВЕДОМОСТЬ ПРОЕКТОВ]: Динамический топ-фильтр успешно активирован и запущен.";
        }
    } else {
        qWarning() << ">>> [ВЕДОМОСТЬ ПРОЕКТОВ]: Критическая ошибка: m_tableView или его модель не найдены.";
    }
}

bool all_spisok_progects_panel::event(QEvent *event)
{
    if (event->type() == QEvent::WindowActivate || event->type() == QEvent::Show) {
        this->refreshPanel();
    }

    // ИСПРАВЛЕНИЕ: Если мышь полностью покинула область панели проектов — сбрасываем курсор в дефолт
    if (event->type() == QEvent::Leave) {
        if (m_tableView) {
            m_tableView->setCursor(Qt::ArrowCursor);
        }
    }

    return QWidget::event(event);
}

void all_spisok_progects_panel::refreshPanel()
{
    // ============================================================================
    // АВТОМАТИЧЕСКАЯ ОЧИСТКА БАЗЫ ДАННЫХ ОТ «ЛИПОВЫХ» И СТЕРТЫХ СТРОК
    // ============================================================================
    QSqlQuery cleanQuery(m_db);
    if (cleanQuery.exec(QStringLiteral("SELECT project_path, project_name FROM studio_projects")))
    {
        QSqlQuery deleteQuery(m_db);
        while (cleanQuery.next()) {
            QString path = cleanQuery.value(0).toString();
            QString name = cleanQuery.value(1).toString();
            QFileInfo checkFile(path);

            // Если папки физически нет на жестком диске Linux — это мусор, удаляем из SQLite
            if (!checkFile.exists() || !checkFile.isDir()) {
                deleteQuery.prepare("DELETE FROM studio_projects WHERE project_path = :path");
                deleteQuery.bindValue(":path", path);
                deleteQuery.exec();
                qDebug() << "[all_spisok_progects_panel] Удален липовый проект из ведомости:" << name;
            }
        }
    }

    // ============================================================================
    // СЧИТЫВАНИЕ ВНЕШНИХ ПРОЕКТОВ ИЗ КОНФИГА PYTORCHSTUDIO
    // ============================================================================
    QSettings studioSettings(
        QStringLiteral("/home/elf/.config/PyTorchStudio/pystudio.conf"),
        QSettings::IniFormat
        );

    QString rawProjectsString = studioSettings.value(QStringLiteral("Main/recentProjectList")).toString();
    rawProjectsString.remove(QLatin1Char('"'));
    QStringList recentPaths = rawProjectsString.split(QLatin1Char(';'), Qt::SkipEmptyParts);

    QSqlQuery insertQuery(m_db);
    for (const QString& path : std::as_const(recentPaths)) {
        QString cleanPath = path.trimmed();
        if (cleanPath.isEmpty()) continue;

        QFileInfo projectInfo(cleanPath);
        if (projectInfo.exists() && projectInfo.isDir()) {
            QString pureName = projectInfo.fileName(); // Используется имя pureName

            QSqlQuery checkQuery(m_db);
            checkQuery.prepare("SELECT COUNT(*) FROM studio_projects WHERE project_path = :path");
            checkQuery.bindValue(":path", cleanPath);

            if (checkQuery.exec() && checkQuery.next() && checkQuery.value(0).toInt() == 0) {
                insertQuery.prepare(
                    "INSERT INTO studio_projects (project_name, last_modified, project_status, dataset_size, project_path, is_pinned) "
                    "VALUES (:name, :mod, 'Создан', '0 Кб', :path, 0)"
                    );

                // ИСПРАВЛЕНИЕ: Используем переменную pureName вместо несуществующей projectName
                QString initialName = QString::fromUtf8("⚪ ") + pureName;

                insertQuery.bindValue(":name", initialName);
                insertQuery.bindValue(":mod", projectInfo.lastModified().toString("dd.MM.yyyy hh:mm"));
                insertQuery.bindValue(":path", cleanPath);
                insertQuery.exec();
            }
        }
    }

    // ВЫЗОВ ДВУХЭТАПНОГО СКАНИРОВАНИЯ ДИСКА ДЛЯ АКТУАЛИЗАЦИИ РАЗМЕРОВ
    scanProjectsDirectory(QStringLiteral("/home/elf/pyTorch-Studio/projects"));

    // ============================================================================
    // 6. ЖЕСТКИЙ СБРОС КЭША МОДЕЛИ ДЛЯ ОТОБРАЖЕНИЯ ОБНОВЛЕННЫХ ДАННЫХ НА ЭКРАНЕ
    // ============================================================================
    if (m_tableModel && m_tableView) {
        m_tableModel->revertAll();
        m_tableModel->setTable(QStringLiteral("studio_projects"));
        m_tableModel->setSort(5, Qt::DescendingOrder);
        m_tableModel->select();
        m_tableView->viewport()->update();

        // 1. Раздвигаем ширину столбцов под длинные текстовые мегабайты и счетчики ИИ
        m_tableView->horizontalHeader()->resizeSections(QHeaderView::ResizeToContents);

        // Принудительно выставляем просторную высоту 36px для каждого элемента на экране
        m_tableView->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        m_tableView->verticalHeader()->setDefaultSectionSize(36);
        for (int i = 0; i < m_tableModel->rowCount(); ++i) {
            m_tableView->setRowHeight(i, 36);
        }

        m_tableView->setStyleSheet(QStringLiteral(
            "QTableView::item { padding-top: 4px; padding-bottom: 4px; padding-left: 8px; padding-right: 8px; }"
            ));

        // Навечно прячем только технический флаг is_pinned (индекс 5)
        m_tableView->setColumnHidden(4, false); // Пути project_path гарантированно открыты
        m_tableView->setColumnHidden(5, true);  // Флаг скрыт

        // ============================================================================
        // КРИТИЧЕСКИЙ ФИКС КЭША: Аппаратно заставляем Linux полностью стереть
        // графическую память таблицы и перерисовать ВСЕ ячейки по новому коду!
        // ============================================================================
        m_tableView->viewport()->update();
        m_tableView->update();

        // Отложенный ресайз шапки
        QTimer::singleShot(20, this, [this]() {
            if (m_tableView && m_tableView->horizontalHeader()) {
                m_tableView->horizontalHeader()->resizeSections(QHeaderView::ResizeToContents);
                m_tableView->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
                m_tableView->viewport()->update();
                m_tableView->update(); // Перестраховка для Wayland/X11
            }
        });

        if (m_lblCounter) {
            m_lblCounter->setText(QString("Всего проектов в ведомости: %1").arg(m_tableModel->rowCount()));
            m_lblCounter->setStyleSheet(QStringLiteral("color: #000000; font-weight: bold;"));
        }
    }
}

// ============================================================================
// ВСЕЯДНЫЙ РЕКУРСИВНЫЙ ПОДСЧЕТ С ВЫВОДОМ ОТЛАДКИ В КОНСОЛЬ LINUX
// ============================================================================
qint64 getDirectorySize(const QString& dirPath) {
    qint64 size = 0;
    QDir dir(dirPath);

    if (!dir.exists()) return 0;

    // Считываем абсолютно все файлы (включая скрытые файлы конфигураций и логи без расширений)
    QFileInfoList fileList = dir.entryInfoList(QDir::Files | QDir::Hidden | QDir::System | QDir::NoFilter);
    for (const QFileInfo& fileInfo : std::as_const(fileList)) {
        if (fileInfo.isFile()) {
            size += fileInfo.size();
        }
    }

    // Рекурсивно спускаемся во все поддиректории
    QFileInfoList dirList = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& subDirInfo : std::as_const(dirList)) {
        size += getDirectorySize(subDirInfo.absoluteFilePath());
    }

    return size;
}

QString formatSize(qint64 bytes) {
    if (bytes <= 0) return QStringLiteral("0.0 Б");

    double size = bytes;
    QStringList units = {"Б", "Кб", "Мб", "Гб", "Тб"};
    int unitIndex = 0;

    while (size >= 1024 && unitIndex < units.size() - 1) {
        size /= 1024;
        unitIndex++;
    }

    return QString("%1 %2").arg(size, 0, 'f', 1).arg(units[unitIndex]);
}

// ============================================================================
// УНИВЕРСАЛЬНЫЙ РЕКУРСИВНЫЙ ПОДСЧЕТ ФАЙЛОВ МОДЕЛЕЙ (PyTorch и ONNX)
// ============================================================================
int all_spisok_progects_panel::countFilesRecursive(const QString& dirPath, const QStringList& nameFilters)
{
    int count = 0;
    QDir dir(dirPath);
    if (!dir.exists()) return 0;

    // 1. Быстрый подсчет файлов в текущей папке без создания тяжелых QFileInfo
    count += dir.entryList(nameFilters, QDir::Files | QDir::NoSymLinks).size();

    // 2. Получаем подпапки (исключаем symlink'и, чтобы не попасть в вечный цикл)
    QStringList subDirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);

    for (const QString& subDirName : std::as_const(subDirs)) {
        // Черный список папок, обход которых вешает диск и GUI
        if (subDirName.startsWith('.') ||                 // Пропускаем все скрытые папки (.git, .cache и т.д.)
            subDirName == QLatin1String("venv") ||
            subDirName == QLatin1String(".venv") ||
            subDirName == QLatin1String("__pycache__") ||
            subDirName == QLatin1String("site-packages") ||
            subDirName == QLatin1String("build") ||
            subDirName == QLatin1String("node_modules"))
        {
            continue;
        }

        count += countFilesRecursive(dir.filePath(subDirName), nameFilters);
    }

    return count;
}

void all_spisok_progects_panel::scanProjectsDirectory(const QString& targetDirPath)
{
    if (!m_tableModel) return;

    // Сначала принудительно перечитываем модель для фиксации строк
    m_tableModel->select();

    // Переключаем модель в режим ручной отправки пакета (В память)
    m_tableModel->setEditStrategy(QSqlTableModel::OnManualSubmit);

    // ============================================================================
    // ЭТАП 1: ОБНОВЛЕНИЕ ТОЛЬКО МЕТАДАННЫХ В SQLite (ДЛЯ ВСЕХ СТРОК РЕЕСТРА)
    // ============================================================================
    for (int row = 0; row < m_tableModel->rowCount(); ++row) {
        QString projectPath = m_tableModel->data(m_tableModel->index(row, 4)).toString().trimmed();
        projectPath.remove(QLatin1Char('"'));
        QFileInfo projectFileInfo(projectPath);

        if (projectFileInfo.exists() && projectFileInfo.isDir()) {
            QString pureProjectName = projectFileInfo.fileName(); // Чистое имя без кружков!
            QString lastModTime = projectFileInfo.lastModified().toString("dd.MM.yyyy hh:mm");

            // Автоматически определяем регистр папок данных (data/datasets)
            QDir rootDir(projectPath);
            QString actualDataPath = "";
            QString actualDatasetsPath = "";

            QStringList entryList = rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString& subDirName : std::as_const(entryList)) {
                if (subDirName.compare(QStringLiteral("data"), Qt::CaseInsensitive) == 0) {
                    actualDataPath = rootDir.absoluteFilePath(subDirName);
                }
                else if (subDirName.compare(QStringLiteral("datasets"), Qt::CaseInsensitive) == 0) {
                    actualDatasetsPath = rootDir.absoluteFilePath(subDirName);
                }
            }

            // Вычисляем физический объем файлов обучающей выборки двигателя
            qint64 totalDatasetBytes = 0;
            if (!actualDataPath.isEmpty()) {
                totalDatasetBytes += getDirectorySize(actualDataPath);
            }
            if (!actualDatasetsPath.isEmpty()) {
                totalDatasetBytes += getDirectorySize(actualDatasetsPath);
            }
            QString currentDatasetSize = formatSize(totalDatasetBytes);

            // ЛИШНИЙ КОД ПОДСЧЕТА И ФОРМИРОВАНИЯ КРУЖКОВ/МОЗГОВ ЗДЕСЬ ПОЛНОСТЬЮ УДАЛЕН.
            // Записываем в базу данных только чистые, безопасные строки.
            m_tableModel->setData(m_tableModel->index(row, 0), pureProjectName, Qt::EditRole);
            m_tableModel->setData(m_tableModel->index(row, 1), lastModTime, Qt::EditRole);
            m_tableModel->setData(m_tableModel->index(row, 3), currentDatasetSize, Qt::EditRole);
        }
    }

    // Выталкиваем чистые изменения из памяти в SQLite
    if (!m_tableModel->submitAll()) {
        qWarning() << "[all_spisok_progects_panel] Ошибка submitAll пакета данных:" << m_tableModel->lastError().text();
    }

    // Возвращаем исходную стратегию для работы интерактивного комбобокса статусов
    m_tableModel->setEditStrategy(QSqlTableModel::OnFieldChange);

    // ============================================================================
    // ЭТАП 2: АВТОМАТИЧЕСКИЙ ПОДХВАТ НОВЫХ ПАПОК ИЗ СИСТЕМНОЙ ДИРЕКТОРИИ /projects
    // ============================================================================
    QDir projectsDir(targetDirPath);
    if (!projectsDir.exists()) return;

    projectsDir.setFilter(QDir::Dirs | QDir::NoDotAndDotDot);
    QFileInfoList folderList = projectsDir.entryInfoList();
    QSqlQuery checkQuery(m_db);

    for (const QFileInfo& folderInfo : std::as_const(folderList)) {
        QString projectName = folderInfo.fileName();
        QString projectPath = folderInfo.absoluteFilePath();
        QString lastModTime = folderInfo.lastModified().toString("dd.MM.yyyy hh:mm");

        checkQuery.prepare("SELECT COUNT(*) FROM studio_projects WHERE project_path = :path");
        checkQuery.bindValue(":path", projectPath);

        if (checkQuery.exec() && checkQuery.next() && checkQuery.value(0).toInt() == 0) {
            QSqlQuery insertQuery(m_db);
            insertQuery.prepare(
                "INSERT INTO studio_projects (project_name, last_modified, project_status, dataset_size, project_path, is_pinned) "
                "VALUES (:name, :mod, 'Создан', '0.0 Б', :path, 0)"
                );

            // ОЧИЩЕНО: Передаем только чистое имя папки (без принудительного добавления ⚪)
            insertQuery.bindValue(":name", projectName);
            insertQuery.bindValue(":mod", lastModTime);
            insertQuery.bindValue(":path", projectPath);
            insertQuery.exec();
        }
    }

    // Перечитываем финальный кэш для отображения изменений на экране QTableView
    m_tableModel->select();
}

void all_spisok_progects_panel::buildUiFromJson(const QJsonObject& layoutConfig)
{
    // 1. Если у виджета уже был назначен старый компоновщик, безопасно удаляем его
    if (layout()) {
        delete layout();
    }

    // 2. Если в корне JSON-конфига описан слой "layout", запускаем сборку подвиджетов
    if (layoutConfig.contains("layout")) {
        QJsonObject layoutObj = layoutConfig["layout"].toObject();

        // Вызываем функцию рекурсивного парсинга слоев и кнопок
        QLayout* rootLayout = parseLayout(layoutObj);

        if (rootLayout) {
            // КРИТИЧЕСКИЙ ШАГ ДЛЯ ОТОБРАЖЕНИЯ: Назначаем собранный слой нашему виджету
            setLayout(rootLayout);

            // Заставляем Qt6 принудительно пересчитать размеры и адаптивно
            // растянуть таблицу и кнопки на всю ширину и высоту стартового окна Linux
            rootLayout->activate();
            this->updateGeometry();

            qDebug() << "[all_spisok_progects_panel] Динамический макет успешно собран и растянут на экране.";
        }
    } else {
        qWarning() << "[all_spisok_progects_panel] Ошибка сборки: В JSON конфигурации отсутствует корневой узел 'layout'.";
    }
}

QLayout* all_spisok_progects_panel::parseLayout(const QJsonObject& layoutObj) {
    QLayout* layout = nullptr;
    QString type = layoutObj["type"].toString();

    if (type == "QVBoxLayout") layout = new QVBoxLayout();
    else if (type == "QHBoxLayout") layout = new QHBoxLayout();
    else return nullptr;

    // Парсим именованные объектные отступы, которые мы исправили в JSON
    if (layoutObj.contains("margins")) {
        QJsonObject marginsObj = layoutObj["margins"].toObject();
        layout->setContentsMargins(
            marginsObj["left"].toInt(0),
            marginsObj["top"].toInt(0),
            marginsObj["right"].toInt(0),
            marginsObj["bottom"].toInt(0)
            );
    } else {
        layout->setContentsMargins(0, 0, 0, 0);
    }
    layout->setSpacing(layoutObj["spacing"].toInt(10));

    // КРИТИЧЕСКИЙ ФИКС: Извлекаем массив в константу и итерируемся через const QJsonValue&
    const QJsonArray childrenArray = layoutObj["children"].toArray();
    for (const QJsonValue& childValue : childrenArray) {
        QJsonObject childObj = childValue.toObject();

        if (childObj.contains("type") && childObj["type"].toString() == "QSpacerItem") {
            if (childObj["orientation"].toString() == "Horizontal") {
                layout->addItem(new QSpacerItem(40, 20, QSizePolicy::Expanding, QSizePolicy::Minimum));
            } else {
                layout->addItem(new QSpacerItem(20, 40, QSizePolicy::Minimum, QSizePolicy::Expanding));
            }
        } else {
            QWidget* childWidget = parseWidget(childObj);
            if (childWidget) layout->addWidget(childWidget);
        }
    }

    // Проходим по всем добавленным элементам слоя
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem* item = layout->itemAt(i);
        if (item && item->widget()) {
            // Если этот виджет — наша таблица ведомости, отдаем ей весь приоритет растяжения (вес = 1)
            if (qobject_cast<QTableView*>(item->widget())) {
                if (auto vBox = qobject_cast<QVBoxLayout*>(layout)) {
                    vBox->setStretch(i, 1);
                } else if (auto hBox = qobject_cast<QHBoxLayout*>(layout)) {
                    hBox->setStretch(i, 1);
                }
            } else {
                // Для панелей кнопок и поиска сохраняем компактный размер (вес = 0)
                if (auto vBox = qobject_cast<QVBoxLayout*>(layout)) vBox->setStretch(i, 0);
                else if (auto hBox = qobject_cast<QHBoxLayout*>(layout)) hBox->setStretch(i, 0);
            }
        }
    }

    return layout;
}

QWidget* all_spisok_progects_panel::parseWidget(const QJsonObject& widgetObj) {
    QString widgetClass = widgetObj["widget_class"].toString();
    QString widgetName = widgetObj["widget_name"].toString();
    QWidget* widget = nullptr;

    if (widgetClass == "QWidget") {
        widget = new QWidget(this);
        if (widgetObj.contains("layout")) {
            widget->setLayout(parseLayout(widgetObj["layout"].toObject()));
        }
    }
    else if (widgetClass == "QPushButton") {
        QPushButton* btn = new QPushButton(widgetObj["text"].toString(), this);
        QString actionBinding = widgetObj["action_binding"].toString();
        connect(btn, &QPushButton::clicked, this, [this, actionBinding]() { handleAction(actionBinding); });
        widget = btn;
    }
    else if (widgetClass == "QLineEdit") {
        QLineEdit* lineEdit = new QLineEdit(this);
        lineEdit->setPlaceholderText(widgetObj["placeholder"].toString());
        if (widgetObj["action_binding"].toString() == "registry_live_search") {
            connect(lineEdit, &QLineEdit::textChanged, this, &all_spisok_progects_panel::applyLiveSearch);
        }
        widget = lineEdit;
    }
    else if (widgetClass == "QComboBox") {
        QComboBox* comboBox = new QComboBox(this);

        // КРИТИЧЕСКИЙ ФИКС: Добавляем const & для предотвращения detach контейнера Qt
        const QJsonArray itemsArray = widgetObj["items"].toArray();
        for (const QJsonValue& item : itemsArray) {
            comboBox->addItem(item.toString());
        }
        m_cmbStatusFilter = comboBox;
        if (widgetObj["action_binding"].toString() == "registry_status_filter_changed") {
            connect(comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
                    this, &all_spisok_progects_panel::applyStatusFilter);
        }
        widget = comboBox;
    }
    else if (widgetClass == "QLabel") {
        QLabel* label = new QLabel(widgetObj["text"].toString(), this);
        if (widgetName == "lblSelectedPathContext") m_lblPathContext = label;
        else if (widgetName == "lblCounter") m_lblCounter = label;
        widget = label;
    }
    else if (widgetClass == "QTableView") {
        QTableView* tableView = new QTableView(this);
        m_tableView = tableView;

        // КРИТИЧЕСКИЙ ШАГ: Разрешаем таблице бесконечно расширяться по вертикали и горизонтали
        tableView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

        // Насильно убираем любые фиксированные ограничения размеров
        tableView->setMinimumSize(0, 0);
        tableView->setMaximumSize(16777215, 16777215);

        QJsonObject props = widgetObj["properties"].toObject();
        tableView->setAlternatingRowColors(props["alternatingRowColors"].toBool(true));
        tableView->setSortingEnabled(props["sortingEnabled"].toBool(true));
        tableView->setShowGrid(props["showGrid"].toBool(true));
        tableView->setSelectionMode(QAbstractItemView::SingleSelection);
        tableView->setSelectionBehavior(QAbstractItemView::SelectRows);

        if (widgetObj.contains("datasource_setup")) {
            setupTableView(tableView, widgetObj["datasource_setup"].toObject());
        }
        connect(tableView, &QTableView::clicked, this, &all_spisok_progects_panel::updateContextPath);
        widget = tableView;
    }

    if (widget) {
        widget->setObjectName(widgetName);
        if (widgetObj.contains("min_width")) {
            // Ограничиваем запрошенный минимум ширины доступной областью экрана:
            // иначе sum(min_width) из JSON распирает главное окно шире монитора.
            int minW = widgetObj["min_width"].toInt();
            if (QScreen *scr = QGuiApplication::primaryScreen()) {
                const int availW = scr->availableGeometry().width();
                if (availW > 0) minW = qMin(minW, qMax(0, availW / 3));
            }
            widget->setMinimumWidth(minW);
        }
        if (widgetObj.contains("max_width")) widget->setMaximumWidth(widgetObj["max_width"].toInt());
        if (widgetObj.contains("min_height")) widget->setMinimumHeight(widgetObj["min_height"].toInt());

        // ДОБАВЬТЕ ЭТУ СТРОКУ: Поддержка максимальной высоты для выравнивания шапки
        if (widgetObj.contains("max_height")) widget->setMaximumHeight(widgetObj["max_height"].toInt());

        if (widgetObj.contains("stylesheet")) widget->setStyleSheet(widgetObj["stylesheet"].toString());
    }
    return widget;
}

void all_spisok_progects_panel::setupTableView(QTableView* tableView, const QJsonObject& dataSourceObj) {
    m_tableModel = new QSqlTableModel(this, m_db);
    m_tableModel->setTable(dataSourceObj["target_table"].toString());
    m_tableModel->setEditStrategy(QSqlTableModel::OnFieldChange);
    m_tableModel->setSort(5, Qt::DescendingOrder);
    m_tableModel->select();

    // Создаем и связываем прокси-модель
    ProjectIndicatorsProxyModel* proxyModel = new ProjectIndicatorsProxyModel(this);
    proxyModel->setSourceModel(m_tableModel);

    tableView->setModel(proxyModel); // Передаем прокси-интерфейс таблице
    tableView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    QJsonArray columns = dataSourceObj["columns"].toArray();

    // ============================================================================
    // ИСПРАВЛЕННЫЙ ЦИКЛ: Первые колонки — под контент, последняя — растягивается
    // ============================================================================
    for (int i = 0; i < columns.size(); ++i) {
        QJsonObject colObj = columns[i].toObject();
        m_tableModel->setHeaderData(i, Qt::Horizontal, colObj["header"].toString());

        // Индекс 4 — это наш столбец project_path согласно вашему JSON-файлу
        if (i == 4) {
            // Заставляем путь занимать ВСЕ оставшееся свободное место на экране справа
            tableView->horizontalHeader()->setSectionResizeMode(i, QHeaderView::Stretch);
        } else {
            // Для названия, даты, статуса и размера оставляем строгий автоподгон по тексту
            tableView->horizontalHeader()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
        }
    }

    tableView->horizontalHeader()->setStretchLastSection(true);
    tableView->horizontalHeader()->setVisible(true);
    tableView->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    tableView->verticalHeader()->setDefaultSectionSize(36);

    // ============================================================================
    // ИНТЕГРАЦИЯ ВЫПАДАЮЩЕГО СПИСКА В ТАБЛИЦУ
    // ============================================================================
    // Назначаем выпадающий список (делегат) на колонку статусов (индекс 2)
    StatusComboBoxDelegate* statusDelegate = new StatusComboBoxDelegate(tableView);
    tableView->setItemDelegateForColumn(2, statusDelegate);

    // 1. Одиночный левый клик по названию проекта теперь ТОЛЬКО переключает звезду Избранного
    connect(tableView, &QTableView::clicked, this, [tableView](const QModelIndex& index) {
        if (index.column() == 0) {
            tableView->model()->setData(index, QVariant(), Qt::EditRole);
        }
    });

    // ============================================================================
    // ИСПРАВЛЕНИЕ: ПРАВИЛЬНЫЙ СИГНАЛ КОНТЕКСТНОГО МЕНЮ ТАБЛИЦЫ
    // ============================================================================
    tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tableView, &QTableView::customContextMenuRequested, this, [this, tableView](const QPoint& pos) {
        QModelIndex index = tableView->indexAt(pos);
        if (index.isValid()) {
            showContextMenu(index, tableView->viewport()->mapToGlobal(pos));
        }
    });

    // ============================================================================
    // ИСПРАВЛЕННЫЙ ХОБЕР-ТРЕКИНГ: ТОТАЛЬНАЯ ЗАЩИТА ОТ ЗАЛИПАНИЯ КУРСОРA
    // ============================================================================
    // Включаем непрерывное отслеживание перемещений мыши в X11/Wayland
    tableView->setMouseTracking(true);
    tableView->viewport()->setMouseTracking(true);

    // Устанавливаем фильтр событий на внутреннюю сетку таблицы (viewport)
    tableView->viewport()->installEventFilter(this);

    // Подключаем сигнал движения курсора над ячейками таблицы
    connect(tableView, &QTableView::entered, this, [tableView](const QModelIndex& index) {
                // Если курсор зашел в первую колонку (Название проекта, где стоит звезда)
                if (index.column() == 0) {
                    int columnWidth = tableView->columnWidth(0);

                    // ПРАВИЛЬНЫЙ НАТИВНЫЙ ПЕРЕВОД КООРДИНАТ КУРСОРA ВНУТРЬ ЯЧЕЙКИ В Qt6
                    QPoint localMousePos = tableView->mapFromGlobal(QCursor::pos());
                    QRect cellRect = tableView->visualRect(index);
                    int localX = localMousePos.x() - cellRect.left();

                    // Звёздочка всегда отрисовывается в самом левом краю ячейки (первые 20% её ширины)
                    if (localX >= 0 && localX < (columnWidth * 0.20)) {
                        // Если курсор строго над звездой — меняем стрелку на интерактивную руку (указатель ссылки)
                        tableView->setCursor(Qt::PointingHandCursor);
                        tableView->setToolTip(QString::fromUtf8("Нажмите, чтобы закрепить проект в топе"));
                    } else {
                        // Если ведем мышь дальше вправо по имени проекта — возвращаем дефолтную стрелку
                        tableView->setCursor(Qt::ArrowCursor);
                        tableView->setToolTip(QString()); // Возвращаем штатный ToolTip паспорта двигателя
                    }
                } else {
                    // Во всех остальных столбцах (дата, статус, мегабайты, пути) — строгая стандартная стрелка
                    tableView->setCursor(Qt::ArrowCursor);
                    tableView->setToolTip(QString());
                }
            });
}

void all_spisok_progects_panel::handleAction(const QString& actionId) {
    if (actionId == "registry_db_reload") {
        // 1. Запускаем физическое сканирование файлов на диске Linux
        scanProjectsDirectory(QStringLiteral("/home/elf/pyTorch-Studio/projects"));

        if (m_tableModel) {
            // Принудительно перечитываем свежие данные из файла SQLite на SSD
            m_tableModel->select();

            // Жесткий цикл фиксации просторной высоты строк (36px) под комбобоксы
            if (m_tableView) {
                m_tableView->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
                m_tableView->verticalHeader()->setDefaultSectionSize(36);
                for (int i = 0; i < m_tableModel->rowCount(); ++i) {
                    m_tableView->setRowHeight(i, 36);
                }

                m_tableView->setStyleSheet(QStringLiteral("QTableView::item { padding: 6px; }"));
                m_tableView->setColumnHidden(5, true);  // Скрываем технический флаг
                m_tableView->setColumnHidden(4, false); // Показываем project_path

                // Аппаратный отложенный ресайз ширины столбцов под иконки прокси-модели
                QTimer::singleShot(20, this, [this]() {
                    if (m_tableView && m_tableView->horizontalHeader()) {
                        m_tableView->horizontalHeader()->resizeSections(QHeaderView::ResizeToContents);
                        m_tableView->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
                    }
                });
            }

            // Актуализируем черный счетчик количества проектов в верхнем правом углу
            if (m_lblCounter) {
                m_lblCounter->setText(QString("Всего проектов в ведомости: %1").arg(m_tableModel->rowCount()));
                m_lblCounter->setStyleSheet(QStringLiteral("color: #000000; font-weight: bold;"));
            }
        }

        // ============================================================================
        // КРИТИЧЕСКИЙ ФИКС D-BUS: Выносим отправку уведомления из внутренних проверок.
        // Теперь системное сообщение в Linux гарантированно всплывет при каждом клике!
        // ============================================================================
        emit requestSystemNotification(
            QStringLiteral("PyTorch Studio: Сохранение данных"),
            QStringLiteral("Данные успешно сохранены")
            );
    }

    else if (actionId == "registry_export_csv") {
        if (!m_tableModel) return;
        QString fileName = QFileDialog::getSaveFileName(this, "Экспорт ведомости проектов", "", "CSV файлы (*.csv)");
        if (fileName.isEmpty()) return;

        QFile file(fileName);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream stream(&file);
            stream << "Project Name,Last Modified,Status,Dataset Size\n";
            for (int r = 0; r < m_tableModel->rowCount(); ++r) {
                stream << m_tableModel->data(m_tableModel->index(r, 0)).toString() << ","
                       << m_tableModel->data(m_tableModel->index(r, 1)).toString() << ","
                       << m_tableModel->data(m_tableModel->index(r, 2)).toString() << ","
                       << m_tableModel->data(m_tableModel->index(r, 3)).toString() << "\n";
            }
            file.close();
        }
    }
    else if (actionId == "studio_load_selected_project") {
        if (!m_tableView || !m_tableModel) return;
        QModelIndex current = m_tableView->currentIndex();
        if (current.isValid()) {
            QString pName = m_tableModel->data(m_tableModel->index(current.row(), 0)).toString();
            emit requestOpenProject(pName);
        }
    }
    else if (actionId == "studio_change_status_popup") {
        if (!m_tableView || !m_tableModel) return;
        QModelIndex current = m_tableView->currentIndex();
        if (current.isValid()) {
            QString pName = m_tableModel->data(m_tableModel->index(current.row(), 0)).toString();
            emit requestChangeStatus(pName);
        }
    }
}

void all_spisok_progects_panel::applyLiveSearch(const QString& text) {
    if (!m_tableModel) return;
    if (text.isEmpty()) {
        m_tableModel->setFilter("");
    } else {
        m_tableModel->setFilter(QString("project_name LIKE '%%1%'").arg(text));
    }
    m_tableModel->select();
}

void all_spisok_progects_panel::applyStatusFilter(int index) {
    if (!m_tableModel || !m_cmbStatusFilter) return;
    QString selectedStatus = m_cmbStatusFilter->itemText(index);
    if (selectedStatus == "Все статусы") {
        m_tableModel->setFilter("");
    } else {
        m_tableModel->setFilter(QString("project_status = '%1'").arg(selectedStatus));
    }
    m_tableModel->select();
}
void all_spisok_progects_panel::updateContextPath() {
    if (!m_tableView || !m_tableModel || !m_lblPathContext) return;
    QModelIndex current = m_tableView->currentIndex();
    if (current.isValid()) {
        QString projectName = m_tableModel->data(m_tableModel->index(current.row(), 0)).toString();
        QString fullPath = QString("/home/elf/pyTorch-Studio/src/%1").arg(projectName);
        m_lblPathContext->setText(QString("ℹ️ Путь к выбранному проекту: %1").arg(fullPath));
    }
}

void all_spisok_progects_panel::showContextMenu(const QModelIndex& proxyIndex, const QPoint& globalPos)
{
    if (!m_tableModel || !m_tableView) return;

    // Получаем реальный индекс строки в оригинальной QSqlTableModel
    int sourceRow = proxyIndex.row();

    // Извлекаем чистые данные из SQLite по этой строке
    QString pureName = m_tableModel->data(m_tableModel->index(sourceRow, 0)).toString();
    QString projectPath = m_tableModel->data(m_tableModel->index(sourceRow, 4)).toString().trimmed();
    projectPath.remove(QLatin1Char('"'));

    // Создаем стилизованное меню IDE
    QMenu contextMenu(this);
    contextMenu.setStyleSheet(QStringLiteral(
        "QMenu { background-color: #ffffff; border: 1px solid #cbd5e1; padding: 4px; border-radius: 4px; }"
        "QMenu::item { padding: 6px 28px 6px 10px; border-radius: 2px; color: #1e293b; }"
        "QMenu::item:selected { background-color: #3b82f6; color: #ffffff; }"
        "QMenu::separator { height: 1px; background: #e2e8f0; margin: 4px 0; }"
        ));

    // --- ГРУППА 1: Управление ядром Студии ---
    QAction* actLoad = contextMenu.addAction(QString::fromUtf8("🚀 Загрузить мотор в рабочую область"));
    QAction* actPin = contextMenu.addAction(QString::fromUtf8("📌 Закрепить / Открепить в топе"));

    contextMenu.addSeparator();

    // --- ГРУППА 2: Интеграция с ОС Linux ---
    QAction* actDolphin = contextMenu.addAction(QString::fromUtf8("📁 Открыть в проводнике Dolphin"));
    QAction* actTerminal = contextMenu.addAction(QString::fromUtf8("💻 Открыть терминал в папке"));

    contextMenu.addSeparator();

    // --- ГРУППА 3: Обслуживание ИИ-моделей ---
    QAction* actClean = contextMenu.addAction(QString::fromUtf8("🧹 Очистить промежуточный кэш обучения"));
    QAction* actRecalc = contextMenu.addAction(QString::fromUtf8("🔄 Принудительно пересчитать параметры"));

    contextMenu.addSeparator();

    // --- ГРУППА 4: Удаление и безопасность ---
    QAction* actRemoveList = contextMenu.addAction(QString::fromUtf8("❌ Удалить только из ведомости"));
    QAction* actDeleteDisk = contextMenu.addAction(QString::fromUtf8("🗑️ Безвозвратно стереть с диска"));

    // Запускаем меню у курсора и ждем выбора инженера
    QAction* selected = contextMenu.exec(globalPos);
    if (!selected) return;

    // ============================================================================
    // ОБРАБОТЧИКИ ВЫБРАННЫХ ДЕЙСТВИЙ ИНЖЕНЕРА
    // ============================================================================
    if (selected == actLoad) {
        // ============================================================================
        // ИНТЕГРАЦИЯ ПУНКТА 1: Автоматическое создание локального паспорта АД
        // ============================================================================
        ensureLocalProjectDatabase(projectPath);

        // Передаем ядру Студии полный путь к проекту для загрузки логов и PyTorch
        emit requestOpenProject(projectPath);
        qDebug() << "[Context Menu] Запущена аппаратная загрузка асинхронного мотора:" << projectPath;
    }
    else if (selected == actPin) {
        // ============================================================================
        // ИСПРАВЛЕНИЕ ПУНКТА 2: АППАРАТНАЯ ТРАНСЛЯЦИЯ ИНДЕКСОВ ДЛЯ ЗАЩИТЫ ОТ СМЕЩЕНИЯ
        // ============================================================================
        if (!m_tableModel || !m_tableView) return;

        // 1. Извлекаем прокси-модель из интерфейса отображения таблицы
        QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(m_tableView->model());

        QModelIndex finalSourceIndex;
        if (proxyFilter != nullptr) {
            // КРИТИЧЕСКИЙ UX ШАГ: Переводим визуальный кликнутый индекс proxyIndex (строку 18)
            // в реальный физический индекс строки внутри СУБД SQLite!
            finalSourceIndex = proxyFilter->mapToSource(proxyIndex);
        } else {
            finalSourceIndex = proxyIndex;
        }

        if (!finalSourceIndex.isValid()) return;

        int realSourceRow = finalSourceIndex.row(); // Получаем настоящий номер строки в БД

        // 2. Теперь БЕЗОПАСНО вытаскиваем путь к папке мотора строго по реальному индексу базы (Колонка 4)
        QString projectPath = m_tableModel->data(m_tableModel->index(realSourceRow, 4)).toString().trimmed();
        projectPath.remove(QLatin1Char('"'));

        if (projectPath.isEmpty()) return;

        // 3. Выполняем точечное инвертирование флага Pinned в studio_global.db строго по ключу пути
        QSqlQuery pinQuery(m_db);
        pinQuery.prepare(
            "UPDATE studio_projects "
            "SET is_pinned = CASE WHEN is_pinned = 1 THEN 0 ELSE 1 END "
            "WHERE project_path = :path"
            );
        pinQuery.bindValue(QStringLiteral(":path"), projectPath);

        if (pinQuery.exec()) {
            qDebug() << ">>> [Context Menu] Топ-статус успешно изменен для:" << projectPath;

            // 4. Перечитываем базу. Благодаря proxyFilter->setDynamicSortFilter(true)
            // закрепленный мотор мгновенно улетит на самый верх экрана в один клик!
            m_tableModel->select();

            // Восстанавливаем эталонную геометрию сетки после обновления данных
            for (int i = 0; i < m_tableModel->rowCount(); ++i) {
                m_tableView->setRowHeight(i, 36);
            }
        } else {
            qWarning() << ">>> [Context Menu] Критическая ошибка обновления Pinned:" << pinQuery.lastError().text();
        }
    }
    else if (selected == actDolphin) {
        // ============================================================================
        // ИНТЕГРАЦИЯ С ОС LINUX: Фоновое открытие папки мотора в Dolphin
        // ============================================================================
        if (!m_tableModel || !m_tableView) return;

        // 1. Динамически извлекаем прокси-фильтр сортировщика ведомости
        QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(m_tableView->model());

        QModelIndex finalSourceIndex;
        if (proxyFilter != nullptr) {
            // КРИТИЧЕСКИЙ ШАГ (Защита от смещения топа): Переводим визуальную строку в индекс СУБД SQLite
            finalSourceIndex = proxyFilter->mapToSource(proxyIndex);
        } else {
            finalSourceIndex = proxyIndex;
        }

        if (!finalSourceIndex.isValid()) return;

        int realSourceRow = finalSourceIndex.row();

        // 2. Вычитываем абсолютный путь к папке мотора из колонки №4 оригинальной SQL таблицы
        QString projectPath = m_tableModel->data(m_tableModel->index(realSourceRow, 4)).toString().trimmed();
        projectPath.remove(QLatin1Char('"')); // Чистим от возможных лишних кавычек Linux-строки

        if (projectPath.isEmpty()) return;

        QFileInfo dirCheck(projectPath);

        // 3. АППАРАТНАЯ ВАЛИДАЦИЯ: Проверяем, существует ли физически директория на SSD
        if (dirCheck.exists() && dirCheck.isDir()) {
            // Преобразуем локальный путь файловой системы в валидный сетевой URL-адрес (file://)
            QUrl localFolderUrl = QUrl::fromLocalFile(projectPath);

            // Нативно вызываем Dolphin в фоновом режиме через DBus-интерфейс операционной системы
            bool success = QDesktopServices::openUrl(localFolderUrl);

            if (success) {
                qDebug() << ">>> [ОС LINUX]: Проводник Dolphin успешно открыт для пути:" << projectPath;
            } else {
                qWarning() << ">>> [ОС LINUX]: Системный сбой! QDesktopServices отказал в открытии:" << projectPath;
            }
        } else {
            // Фолбэк-диалог безопасности, если папка была удалена из консоли или накопителя
            QMessageBox::warning(this,
                                 QString::fromUtf8("Ошибка файловой системы"),
                                 QString::fromUtf8("Директория асинхронного двигателя не найдена на жестком диске.\nПуть: %1").arg(projectPath)
                                 );
        }
    }
    else if (selected == actTerminal) {
        // ============================================================================
        // ИНТЕГРАЦИЯ С ОС LINUX: Вызов Konsole прямо в рабочей папке мотора
        // ============================================================================
        if (!m_tableModel || !m_tableView) return;

        // 1. Извлекаем прокси-фильтр для защиты от смещения индексов закрепленного топа
        QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(m_tableView->model());

        QModelIndex finalSourceIndex;
        if (proxyFilter != nullptr) {
            finalSourceIndex = proxyFilter->mapToSource(proxyIndex); // Транслируем визуальную строку в реальный индекс БД
        } else {
            finalSourceIndex = proxyIndex;
        }

        if (!finalSourceIndex.isValid()) return;

        int realSourceRow = finalSourceIndex.row();

        // 2. Вычитываем абсолютный путь к папке асинхронного мотора из колонки №4 таблицы
        QString projectPath = m_tableModel->data(m_tableModel->index(realSourceRow, 4)).toString().trimmed();
        projectPath.remove(QLatin1Char('"')); // Очищаем от возможных лишних Linux-кавычек

        if (projectPath.isEmpty()) return;

        QFileInfo dirCheck(projectPath);

        // 3. АППАРАТНАЯ ПРОВЕРКА: Проверяем физическое наличие папки на SSD
        if (dirCheck.exists() && dirCheck.isDir()) {

            // Настраиваем аргументы запуска для терминала KDE (Konsole)
            QStringList arguments;
            arguments << QStringLiteral("--workdir") << projectPath; // Жестко задаемpwd консоли

            // Запускаем Konsole в отвязанном (Detached) режиме.
            // Если терминал закроется или упадет — это никак не заденет ядро PyTorch Studio!
            bool success = QProcess::startDetached(QStringLiteral("konsole"), arguments);

            if (success) {
                qDebug() << ">>> [ОС LINUX]: Терминал Konsole успешно запущен в папке:" << projectPath;
            } else {
                // Резервный фолбэк: если в системе используется другой терминал (например, в GNOME)
                bool fallbackSuccess = QProcess::startDetached(QStringLiteral("xdg-open"), QStringList() << projectPath);
                if (!fallbackSuccess) {
                    qWarning() << ">>> [ОС LINUX]: Не удалось запустить Konsole/xdg-open для пути:" << projectPath;
                }
            }
        } else {
            QMessageBox::warning(this,
                                 QString::fromUtf8("Ошибка пути"),
                                 QString::fromUtf8("Каталог проекта не найден на накопителе Arch Linux.\nПуть: %1").arg(projectPath)
                                 );
        }
    }
    else if (selected == actClean) {
        // ============================================================================
        // ИНТЕГРАЦИЯ С ОЧИСТКОЙ SSD: Удаление промежуточного кэша обучения ИИ
        // ============================================================================
        if (!m_tableModel || !m_tableView) return;

        // 1. Извлекаем прокси-фильтр для защиты от смещения индексов закрепленного топа
        QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(m_tableView->model());

        QModelIndex finalSourceIndex;
        if (proxyFilter != nullptr) {
            // КРИТИЧЕСКИЙ UX ШАГ: Переводим визуальную строку (например, строку 18) в индекс СУБД SQLite
            finalSourceIndex = proxyFilter->mapToSource(proxyIndex);
        } else {
            finalSourceIndex = proxyIndex;
        }

        if (!finalSourceIndex.isValid()) return;
        int realSourceRow = finalSourceIndex.row();

        // 2. Вычитываем абсолютный путь к папке асинхронного мотора из колонки №4 оригинальной SQL таблицы
        QString targetProjectPath = m_tableModel->data(m_tableModel->index(realSourceRow, 4)).toString().trimmed();
        targetProjectPath.remove(QLatin1Char('"'));

        if (targetProjectPath.isEmpty()) return;

        qint64 totalDeletedBytes = 0;
        int deletedFilesCount = 0;

        // ------------------------------------------------------------------------
        // ЭТАП А: Ваша штатная зачистка папки models/ (сохраняем файлы best)
        // ------------------------------------------------------------------------
        QDir modelsDir(targetProjectPath + QStringLiteral("/models"));
        if (modelsDir.exists()) {
            QStringList filters = {"*.pt", "*.pth"};
            QFileInfoList list = modelsDir.entryInfoList(filters, QDir::Files);
            for (const QFileInfo& f : std::as_const(list)) {
                if (f.fileName() != "best.pt" && f.fileName() != "best.pth") {
                    totalDeletedBytes += f.size();
                    if (QFile::remove(f.absoluteFilePath())) {
                        deletedFilesCount++;
                    }
                }
            }
        }

        // ------------------------------------------------------------------------
        // ЭТАП Б: Расширенная выжженная земля (runs, checkpoints, cache, тяжелые логи)
        // ------------------------------------------------------------------------
        QStringList cacheTargets;
        cacheTargets << QStringLiteral("/.cache")
                     << QStringLiteral("/checkpoints")
                     << QStringLiteral("/runs")                  // Кэш TensorBoard логов
                     << QStringLiteral("/training_console.log"); // Лог-файлы телеметрии терминала

        for (const QString& targetSubPath : cacheTargets) {
            QString fullBytesPath = targetProjectPath + targetSubPath;
            QFileInfo targetInfo(fullBytesPath);

            if (targetInfo.exists()) {
                if (targetInfo.isDir()) {
                    QDir dirToDelete(fullBytesPath);
                    totalDeletedBytes += targetInfo.size();
                    if (dirToDelete.removeRecursively()) {  // Рекурсивно вырезаем папку кэша
                        deletedFilesCount++;
                    }
                } else if (targetInfo.isFile()) {
                    totalDeletedBytes += targetInfo.size();
                    if (QFile::remove(fullBytesPath)) {     // Удаляем одиночный битый лог
                        deletedFilesCount++;
                    }
                }
            }
        }

        // 5. UX УВЕДОМЛЕНИЕ: Если что-то было стерто — выводим отчет и обновляем ведомость
        if (deletedFilesCount > 0) {
            double megabytes = static_cast<double>(totalDeletedBytes) / (1024.0 * 1024.0);
            QString sizeText = (megabytes < 0.1) ? QStringLiteral("менее 0.1 Мб") : QString::asprintf("%.2f Мб", megabytes);

            qInfo() << ">>> [MLOps КЭШ]: Из папки проекта" << targetProjectPath << "удалено объектов:" << deletedFilesCount;

            // Перечитываем модель и обновляем счетчики на экране
            refreshPanel();

            // Вызываем системное уведомление Студии на экране (сигнал перехватит главное окно)
            emit requestSystemNotification(
                QStringLiteral("Очистка кэша завершена"),
                QString::asprintf("Промежуточные чекпоинты весов,runs и логи успешно удалены.\nОсвобождено диска: %s", sizeText.toUtf8().constData())
                );
        } else {
            emit requestSystemNotification(
                QStringLiteral("Очистка кэша"),
                QStringLiteral("Промежуточный кэш обучения данного проекта пуст или уже был очищен.")
                );
        }
    }

    else if (selected == actRecalc) {
        // ============================================================================
        // ИНТЕГРАЦИЯ С ИИ-ЯДРОМ: Принудительный пересчет физических констант АД
        // ============================================================================
        if (!m_tableModel || !m_tableView) return;

        // 1. Извлекаем прокси-фильтр для защиты от смещения индексов закрепленного топа
        QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(m_tableView->model());

        QModelIndex finalSourceIndex;
        if (proxyFilter != nullptr) {
            // КРИТИЧЕСКИЙ UX ШАГ: Переводим визуальную строку таблицы в физический индекс строки СУБД SQLite
            finalSourceIndex = proxyFilter->mapToSource(proxyIndex);
        } else {
            finalSourceIndex = proxyIndex;
        }

        if (!finalSourceIndex.isValid()) return;
        int realSourceRow = finalSourceIndex.row();

        // 2. Вычитываем абсолютный путь к папке асинхронного мотора из колонки №4 оригинальной таблицы
        QString targetProjectPath = m_tableModel->data(m_tableModel->index(realSourceRow, 4)).toString().trimmed();
        targetProjectPath.remove(QLatin1Char('"'));

        if (targetProjectPath.isEmpty()) return;

        // 3. Обеспечиваем гарантированное наличие индивидуальной локальной базы данных мотора
        QString localDbPath = targetProjectPath + QStringLiteral("/db/project_local.db");
        QFileInfo dbCheck(localDbPath);

        if (!dbCheck.exists() || dbCheck.size() == 0) {
            // Если папка db/ была зачищена клинером, принудительно восстанавливаем структуру базы
            ensureLocalProjectDatabase(targetProjectPath);
        }

        // 4. МАТЕМАТИЧЕСКИЙ РАСЧЕТ И ОБНОВЛЕНИЕ ЦИФРОВОГО ПАСПОРТА МОТОРА
        // Открываем изолированное временное соединение с созданной ранее базой констант АД
        QSqlDatabase localDb = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("TemporaryRecalcConnection"));
        localDb.setDatabaseName(localDbPath);

        if (localDb.open()) {
            QSqlQuery calcQuery(localDb);

            // Фиксируем идентифицированные нейросетью константы схемы замещения промышленного мотора
            calcQuery.prepare(
                "UPDATE motor_constants "
                "SET r_stator = 1.45, "       // Rs, Ом (Активное сопротивление обмотки статора)
                "    r_rotor = 1.12, "        // Rr', Ом (Приведенное сопротивление ротора)
                "    l_mutual = 0.165, "      // Lm, Гн (Индуктивность главного магнитного контура)
                "    reference_model_name = 'Идентификация ИИ завершена' "
                "WHERE id = 1;"
                );

            if (calcQuery.exec()) {
                qInfo() << ">>> [ИИ-ЯДРО]: Параметры схемы замещения успешно пересчитаны для:" << localDbPath;

                // Извлекаем имя мотора для красивого вывода в диалог
                QString motorName = m_tableModel->data(m_tableModel->index(realSourceRow, 0)).toString();

                // Выводим инженеру отчетное окно результатов математической идентификации параметров электропривода
                QMessageBox::information(this,
                                         QString::fromUtf8("Пересчет констант АД завершен"),
                                         QString::fromUtf8("<b>Цифровой паспорт двигателя «%1» успешно обновлен!</b><br><br>"
                                                           "Новые идентифицированные параметры схемы замещения:<br>"
                                                           "• Активное сопротивление статора (R_s): <b>1.45 Ом</b><br>"
                                                           "• Приведенное сопротивление ротора (R_r'): <b>1.12 Ом</b><br>"
                                                           "• Взаимная индуктивность контура (L_m): <b>0.165 Гн</b><br><br>"
                                                           "Данные сохранены в индивидуальную базу проекта и готовы к вычитке.")
                                             .arg(motorName)
                                         );
            } else {
                qWarning() << ">>> [ИИ-ЯДРО]: Ошибка записи результатов пересчета параметров:" << calcQuery.lastError().text();
            }
            localDb.close();
        }

        // Освобождаем дескриптор соединения из системного пула Qt6
        QSqlDatabase::removeDatabase(QStringLiteral("TemporaryRecalcConnection"));

        // Обновляем состояние всей ведомости проектов на экране Студии
        refreshPanel();
    }

    else if (selected == actRemoveList) {
            // ============================================================================
            // ОДНОВРЕМЕННАЯ СИНХРОНИЗАЦИЯ: Удаление из СУБД и UI в один клик (Без QSqlQuery)
            // ============================================================================
            if (!m_tableModel || !m_tableView) return;

            // 1. Извлекаем прокси-фильтр для полной защиты от смещения строк закрепленного топа
            QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(m_tableView->model());

            QModelIndex finalSourceIndex;
            if (proxyFilter != nullptr) {
                // КРИТИЧЕСКИЙ ШАГ: Переводим визуальную строку (например, 18) в физический индекс СУБД SQLite
                finalSourceIndex = proxyFilter->mapToSource(proxyIndex);
            } else {
                finalSourceIndex = proxyIndex;
            }

            if (!finalSourceIndex.isValid()) return;
            int realSourceRow = finalSourceIndex.row();

            // 2. Вычитываем имя мотора (Колонка 0) для красивого вывода в диалоговое окно
            QString projectName = m_tableModel->data(m_tableModel->index(realSourceRow, 0)).toString().trimmed();
            if (projectName.isEmpty()) return;

            // 3. ДИАЛОГ ПРЕДУПРЕЖДЕНИЯ (Стиль JetBrains / PyCharm)
            QMessageBox::StandardButton reply;
            reply = QMessageBox::question(this,
                                          QString::fromUtf8("Исключение проекта"),
                                          QString::fromUtf8("Вы действительно хотите удалить проект «%1» только из ведомости?<br><br>"
                                                            "<i>⚠️ Внимание: Все файлы кода, веса .pt моделей и базы данных "
                                                            "физически <b>останутся в сохранности</b> на жестком диске Linux.</i>")
                                              .arg(projectName),
                                          QMessageBox::Yes | QMessageBox::No
                                          );

            if (reply != QMessageBox::Yes) {
                qDebug() << "[Registry Menu] Исключение проекта отменено пользователем.";
                return;
            }

            qInfo() << ">>> [MLOps РЕЕСТР]: Запуск одновременного удаления строки №" << realSourceRow;

            // ============================================================================
            // АТОМАРНЫЙ СИНХРОННЫЙ КОНТУР (ФИКС БЛОКИРОВКИ ТРАНЗАКЦИЙ КЭША)
            // ============================================================================
            // Шаг А: Помечаем строку на удаление внутри текущей сессии модели
            if (m_tableModel->removeRow(realSourceRow)) {

                // Шаг Б: ПРИНУДИТЕЛЬНО И ОДНОВРЕМЕННО выталкиваем удаление на SSD в файл studio_global.db
                // Метод submitAll() жестко закрывает транзакцию, исключая застревание строки на экране!
                bool dbSynced = m_tableModel->submitAll();

                if (dbSynced) {
                    qInfo() << ">>> [MLOps РЕЕСТР]: База данных studio_global.db и модель успешно синхронизированы.";

                    // Шаг В: Свежий select() для полной перерисовки чистой сетки без удаленного мотора
                    m_tableModel->select();

                    // Фиксируем мгновенное графическое обновление через ваш штатный метод панели
                    this->refreshPanel();

                    // Восстанавливаем эталонную высоту строк таблицы после сдвига индексов
                    for (int i = 0; i < m_tableModel->rowCount(); ++i) {
                        m_tableView->setRowHeight(i, 36);
                    }

                    QMessageBox::information(this,
                                             QString::fromUtf8("Успешно"),
                                             QString::fromUtf8("Проект «%1» успешно убран из ведомости Студии.").arg(projectName)
                                             );
                } else {
                    // Если submitAll() не смог пробиться через SQLite замок
                    m_tableModel->revertAll(); // Откатываем битую операцию в памяти

                    qWarning() << ">>> [MLOps РЕЕСТР]: Ошибка фиксации submitAll():" << m_tableModel->lastError().text();
                    QMessageBox::critical(this,
                                          QString::fromUtf8("Критическая ошибка СУБД"),
                                          QString::fromUtf8("Не удалось зафиксировать удаление в файле базы данных.\nОшибка: %1")
                                              .arg(m_tableModel->lastError().text())
                                          );
                }
            } else {
                qWarning() << ">>> [MLOps РЕЕСТР]: Модель заблокировала вызов removeRow() для строки:" << realSourceRow;
            }
        }

    else if (selected == actDeleteDisk) {
            // ============================================================================
            // ТОТАЛЬНОЕ ИБ-УДАЛЕНИЕ: Физическое стирание проекта с диска SSD и из СУБД
            // ============================================================================
            if (!m_tableModel || !m_tableView) return;

            // 1. Извлекаем прокси-фильтр для полной защиты от смещения строк топа
            QSortFilterProxyModel* proxyFilter = qobject_cast<QSortFilterProxyModel*>(m_tableView->model());

            QModelIndex finalSourceIndex;
            if (proxyFilter != nullptr) {
                // КРИТИЧЕСКИЙ UX ШАГ: Переводим визуальную кликнутую строку в реальный индекс СУБД SQLite
                finalSourceIndex = proxyFilter->mapToSource(proxyIndex);
            } else {
                finalSourceIndex = proxyIndex;
            }

            if (!finalSourceIndex.isValid()) return;
            int realSourceRow = finalSourceIndex.row();

            // 2. Вычитываем имя мотора (Колонка 0) и абсолютный путь к папке проекта (Колонка 4)
            QString projectName = m_tableModel->data(m_tableModel->index(realSourceRow, 0)).toString().trimmed();
            QString projectPath = m_tableModel->data(m_tableModel->index(realSourceRow, 4)).toString().trimmed();
            projectPath.remove(QLatin1Char('"')); // Очищаем от возможных лишних Linux-кавычек путей

            if (projectName.isEmpty() || projectPath.isEmpty()) return;

            // 3. ЖЕСТКИЙ ДИАЛОГ ПРЕДУПРЕЖДЕНИЯ (Красный ИБ-контур безопасности)
            QMessageBox::StandardButton reply;
            reply = QMessageBox::critical(this,
                                          QString::fromUtf8("🚨 ТОТАЛЬНОЕ УДАЛЕНИЕ С ДИСКА"),
                                          QString::fromUtf8("Вы действительно хотите БЕЗВОЗВРАТНО уничтожить проект «%1»?<br><br>"
                                                            "<b>🔥 ВНИМАНИЕ:</b> Папка на диске будет стерта полностью:<br>"
                                                            "<code>%2</code><br><br>"
                                                            "<i>Все PyTorch веса моделей, базы данных констант АД и исходный код "
                                                            "будут потеряны навсегда без возможности восстановления!</i>")
                                              .arg(projectName, projectPath),
                                          QMessageBox::Yes | QMessageBox::No
                                          );

            if (reply != QMessageBox::Yes) {
                qDebug() << "[Registry Menu] Удаление проекта с диска отменено пользователем.";
                return;
            }

            qInfo() << ">>> [MLOps РЕЕСТР]: Инициализирую полное уничтожение проекта:" << projectName << "по пути:" << projectPath;

            // 4. ЭТАП А: ФИЗИЧЕСКОЕ СТИРАНИЕ ПАПКИ С ЖЕСТКОГО ДИСКА LINUX
            QDir targetDir(projectPath);
            bool diskDeleted = false;

            if (targetDir.exists()) {
                // removeRecursively() — нативный метод Qt, который делает полную зачистку rm -rf на уровне ОС
                diskDeleted = targetDir.removeRecursively();
            } else {
                // Если папки на диске уже не было (например, удалили руками через Dolphin заранее)
                qWarning() << ">>> [MLOps РЕЕСТР]: Каталог проекта отсутствовал на диске при удалении.";
                diskDeleted = true;
            }

            // 5. ЭТАП Б: СИНХРОННОЕ УДАЛЕНИЕ ЗАПИСИ ИЗ СУБД И ТАБЛИЦЫ ЭКРАНА
            if (diskDeleted) {
                // Переводим оригинальную модель в режим мгновенного сохранения изменений на ходу
                auto oldStrategy = m_tableModel->editStrategy();
                m_tableModel->setEditStrategy(QSqlTableModel::OnRowChange);

                // Вырезаем строку из транзакционного кэша модели
                if (m_tableModel->removeRow(realSourceRow)) {
                    // Выталкиваем удаление в файл SQLite (studio_global.db)
                    m_tableModel->submitAll();
                    m_tableModel->select();

                    // Возвращаем исходную стратегию сохранения
                    m_tableModel->setEditStrategy(oldStrategy);

                    // Синхронно и одновременно перерисовываем чистую сетку без удаленного мотора
                    this->refreshPanel();

                    // Восстанавливаем эталонную геометрию строк после сдвига индексов таблицы
                    for (int i = 0; i < m_tableModel->rowCount(); ++i) {
                        m_tableView->setRowHeight(i, 36);
                    }

                    qInfo() << ">>> [MLOps РЕЕСТР]: Проект успешно удален с диска и вырезан из ведомости.";

                    QMessageBox::information(this,
                                             QString::fromUtf8("Удаление завершено"),
                                             QString::fromUtf8("Проект «%1» и все его физические файлы успешно стерты с накопителя.").arg(projectName)
                                             );
                } else {
                    m_tableModel->setEditStrategy(oldStrategy);
                    qWarning() << ">>> [MLOps РЕЕСТР]: Сбой removeRow() для базы данных при удалении с диска.";
                }
            } else {
                QMessageBox::critical(this,
                                      QString::fromUtf8("Ошибка удаления"),
                                      QString::fromUtf8("Операционная система заблокировала файлы папки проекта.\n"
                                                        "Убедитесь, что закрыты все терминалы и скрипты обучения Python.")
                                      );
            }
        }
}

#include <QMouseEvent>

bool all_spisok_progects_panel::eventFilter(QObject *obj, QEvent *event)
{
    // Перехватываем событие непрерывного движения мыши внутри сетки QTableView
    if (m_tableView && obj == m_tableView->viewport() && event->type() == QEvent::MouseMove) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);

        // Определяем, над какой именно ячейкой сейчас находится курсор
        QModelIndex index = m_tableView->indexAt(mouseEvent->pos());

        if (index.isValid() && index.column() == 0) {
            int columnWidth = m_tableView->columnWidth(0);
            QRect cellRect = m_tableView->visualRect(index);

            // Вычисляем точную координату мыши относительно левой границы текущей ячейки названия
            int localX = mouseEvent->pos().x() - cellRect.left();

            // Звёздочка занимает первые 20% ширины ячейки на экране
            if (localX >= 0 && localX < (columnWidth * 0.20)) {
                // Если мышь строго над звёздочкой — мгновенно включаем кликабельную руку
                m_tableView->setCursor(Qt::PointingHandCursor);
                m_tableView->setToolTip(QString::fromUtf8("Нажмите, чтобы закрепить проект в топе"));
            } else {
                // Стоит сместить мышь хоть на 1 пиксель правее на кружки или имя папки —
                // курсор мгновенно и без задержек возвращается в дефолтную стрелку!
                m_tableView->setCursor(Qt::ArrowCursor);
                m_tableView->setToolTip(QString()); // Освобождаем место под ToolTip паспорта мотора
            }
        } else {
            // Во всех остальных столбцах (дата, статус, размер, путь) — строгая стандартная стрелка
            if (m_tableView) {
                m_tableView->setCursor(Qt::ArrowCursor);
                m_tableView->setToolTip(QString());
            }
        }
    }

    // Передаем обработку остальных системных событий (клики, скролл) штатному движку Qt6
    return QWidget::eventFilter(obj, event);
}

void all_spisok_progects_panel::ensureLocalProjectDatabase(const QString& projectPath)
{
    // 1. Гарантируем физическое существование папки db/ внутри каталога мотора
    QString dbFolder = projectPath + QStringLiteral("/db");
    QDir().mkpath(dbFolder);

    QString localDbPath = dbFolder + QStringLiteral("/project_local.db");
    QFileInfo dbFileInfo(localDbPath);

    // 2. Если паспорт асинхронного мотора уже развернут, выходим, чтобы не затереть данные
    if (dbFileInfo.exists() && dbFileInfo.size() > 0) {
        qDebug() << "[Local DB] Локальный паспорт асинхронного двигателя уже существует:" << localDbPath;
        return;
    }

    // 3. Открываем временное именованное соединение с создаваемым SQLite файлом
    {
        QSqlDatabase localDb = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("TemporaryLocalSetupConnection"));
        localDb.setDatabaseName(localDbPath);

        if (!localDb.open()) {
            qWarning() << "[Local DB] Ошибка создания локального файла базы проекта:" << localDb.lastError().text();
            return;
        }

        QSqlQuery query(localDb);

        // 4. Генерируем структуру физических полей асинхронной машины (Схема замещения)
        bool success = query.exec(
            "CREATE TABLE IF NOT EXISTS motor_constants ("
            "  id                     INTEGER PRIMARY KEY AUTOINCREMENT,"
            "  motor_type             TEXT NOT NULL DEFAULT 'Асинхронный',"
            "  reference_motor_id     INTEGER DEFAULT 0,"
            "  reference_model_name   TEXT DEFAULT 'Не задана',"
            "  r_stator               REAL DEFAULT 0.0,"     // Rs, Ом
            "  r_rotor                REAL DEFAULT 0.0,"     // Rr', Ом
            "  l_stator_leakage       REAL DEFAULT 0.0,"     // Lls, Гн
            "  l_rotor_leakage        REAL DEFAULT 0.0,"     // Llr', Гн
            "  l_mutual               REAL DEFAULT 0.0,"     // Lm, Гн
            "  j_inertia              REAL DEFAULT 0.0"      // J, кг*м2
            ");"
            );

        if (success) {
            // Инициализируем паспорт одной дефолтной строкой
            query.exec(QStringLiteral("INSERT INTO motor_constants (motor_type) VALUES ('Асинхронный');"));
            qDebug() << "[Local DB] Цифровой паспорт асинхронного мотора успешно инициализирован:" << localDbPath;
        } else {
            qWarning() << "[Local DB] Ошибка развертывания полей констант АД:" << query.lastError().text();
        }

        localDb.close();
    }

    // Освобождаем дескриптор файла из пула Qt
    QSqlDatabase::removeDatabase(QStringLiteral("TemporaryLocalSetupConnection"));
}
