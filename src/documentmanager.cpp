#include "documentmanager.h"
#include "neuro_programm.h"
#include <QProcess>
#include <QDebug>
#include <QStackedWidget>

DocumentManager::DocumentManager(QMainWindow *mainWindow, QComboBox *fileCombo, QListWidget *openFilesList, QLabel *titleLbl, QObject *parent)
    : QObject(parent), m_window(mainWindow), m_fileCombo(fileCombo), m_filesListWidget(openFilesList), m_titleLabel(titleLbl)
{
    // =========================================================================
    // СИНХРОНИЗАЦИЯ СТАРТОВЫХ ИМЕН СЕРВИСНЫХ СТРАНИЦ
    // =========================================================================
    if (m_filesListWidget && m_fileCombo) {
        m_filesListWidget->clear();
        m_fileCombo->clear();

        // 1. Вкладка "Панель управления"
        m_openedFiles.append("MAIN_SCREEN");
        QListWidgetItem *mainItem = new QListWidgetItem(m_filesListWidget);
        mainItem->setText(" Панель управления");
        mainItem->setData(Qt::UserRole, QString("MAIN_SCREEN"));
        mainItem->setIcon(QIcon(":/Data/system_icons/configure.svg"));
        m_filesListWidget->addItem(mainItem);
        m_fileCombo->addItem(" Панель управления", QString("MAIN_SCREEN"));

        // 2. Вкладка "AI-ассистент"
        m_openedFiles.append("AI_CHAT_SCREEN");
        QListWidgetItem *chatItem = new QListWidgetItem(m_filesListWidget);
        chatItem->setText(" AI-ассистент");
        chatItem->setData(Qt::UserRole, QString("AI_CHAT_SCREEN"));
        chatItem->setIcon(QIcon(":/Data/system_icons/edit-find.svg"));
        m_filesListWidget->addItem(chatItem);
        m_fileCombo->addItem(" AI-ассистент", QString("AI_CHAT_SCREEN"));

        // =====================================================================
        // ЖЕСТКИЙ АППАРАТНЫЙ UX-ФИКС: ОПРЕДЕЛЯЕМ СТИЛЬ ПОДСВЕТКИ ВЫДЕЛЕНИЯ
        // =====================================================================
        m_filesListWidget->setStyleSheet(
            "QListWidget {"
            "   background-color: #ffffff;"
            "   border: none;"
            "   outline: 0;" /* Полностью убирает пунктирную рамку фокуса */
            "}"
            "QListWidget::item {"
            "   padding-top: 4px;"
            "   padding-bottom: 4px;"
            "   color: #232629;"
            "   border-radius: 4px;"
            "}"
            "QListWidget::item:hover {"
            "   background-color: #e4e5e6;"
            "}"
            "QListWidget::item:selected {"
            "   background-color: #93cee9 !important;"
            "   color: #000000 !important;"
            "   font-weight: bold;"
            "}"
            // ИСПРАВЛЕНО: Заменен некорректный !active на валидный :!active
            "QListWidget::item:selected:!active {"
            "   background-color: #93cee9 !important;"
            "   color: #000000 !important;"
            "   font-weight: bold;"
            "}"
            );

        m_activeFilePath = "MAIN_SCREEN";
        m_filesListWidget->setCurrentRow(0); // Сразу подсвечиваем синим первую строку
    }
}

QString DocumentManager::getCleanProjectName() const
{
    if (!m_window) return QString();
    QString projectPath = m_window->property("currentOpenProjectPath").toString().trimmed();

    if (projectPath.isEmpty() && !m_activeFilePath.isEmpty()) {
        QFileInfo info(m_activeFilePath);
        QDir d(info.absolutePath());
        d.cdUp();
        return d.dirName();
    }
    if (projectPath.isEmpty()) return QString();
    return QDir(projectPath).dirName();
}

bool DocumentManager::isDocumentModified(const QString &absoluteFilePath) const
{
    return m_modifiedRefs.value(absoluteFilePath.trimmed(), 0) > 0;
}

void DocumentManager::registerNewOpenFile(const QString &absoluteFilePath, CodeEditor *editor)
{
    if (absoluteFilePath.isEmpty() || m_openedFiles.contains(absoluteFilePath)) return;
    m_openedFiles.append(absoluteFilePath);
    QFileInfo info(absoluteFilePath);

    // Сохраняем иконку рядом с именем, чтобы текст (со звёздочкой) оставался чистым
    const QIcon fileIcon(":/Data/system_icons/text-x-python.svg");

    // 1. АППАРАТНО СОЗДАЕМ ЯЧЕЙКУ В ЛЕВОМ СПИСКЕ "ОТКРЫТЫЕ ДОКУМЕНТЫ"
    QListWidgetItem *item = new QListWidgetItem(m_filesListWidget);
    item->setIcon(fileIcon);
    item->setText(info.fileName());
    item->setData(Qt::UserRole, absoluteFilePath);
    m_filesListWidget->addItem(item);

    // 2. ДОБАВЛЯЕМ ЭЛЕМЕНТ В ЦЕНТРАЛЬНЫЙ ВЕРХНИЙ КОМБОБОКС (передаем полный путь как userData)
    if (m_fileCombo) {
        int comboIdx = m_fileCombo->findData(absoluteFilePath);
        if (comboIdx == -1) {
            m_fileCombo->addItem(info.fileName(), absoluteFilePath);
        } else {
            m_fileCombo->setItemText(comboIdx, info.fileName());
        }
    }

    // Восстанавливаем звёздочку, если документ уже помечен как изменённый
    const bool modified = isDocumentModified(absoluteFilePath);
    updateListStar(absoluteFilePath, modified);
    updateComboStar(absoluteFilePath, modified);

    // 3. ПОДПИСЫВАЕМСЯ НА ФЛАГ ИЗМЕНЕНИЯ ТЕКСТА РЕДАКТОРА (ДЛЯ ЗВЕЗДОЧЕК)
    if (editor && editor->document()) {
        disconnect(editor->document(), &QTextDocument::modificationChanged, this, nullptr);
        connect(editor->document(), &QTextDocument::modificationChanged, this, [this, absoluteFilePath](bool changed) {
            this->handleDocumentModificationChanged(absoluteFilePath, changed);
        });
    }

    // Активируем синхронизацию комбобокса и перерисовку шапки
    setActiveDocument(absoluteFilePath);
}

void DocumentManager::ensureFileListed(const QString &absoluteFilePath)
{
    const QString path = absoluteFilePath.trimmed();
    if (path.isEmpty()) return;

    // Служебные страницы (панель управления, AI-ассистент, экран-заглушка шорткатов)
    // НЕ являются открытыми документами и не должны попадать в fileComboBox/список.
    static const QStringList servicePages = {
        QStringLiteral("MAIN_SCREEN"),
        QStringLiteral("AI_CHAT_SCREEN"),
        QStringLiteral("JETBRAINS_PLACEHOLDER"),
        QStringLiteral("<нет документа>")
    };
    if (servicePages.contains(path)) return;

    // Регистрируем путь как открытый (без редактора — используется правой панелью сплита)
    if (!m_openedFiles.contains(path)) {
        m_openedFiles.append(path);
    }

    if (m_filesListWidget) {
        bool found = false;
        for (int i = 0; i < m_filesListWidget->count(); ++i) {
            QListWidgetItem *item = m_filesListWidget->item(i);
            if (item && item->data(Qt::UserRole).toString().trimmed() == path) {
                found = true;
                break;
            }
        }
        if (!found) {
            QFileInfo info(path);
            QListWidgetItem *item = new QListWidgetItem(m_filesListWidget);
            item->setIcon(QIcon(":/Data/system_icons/text-x-python.svg"));
            item->setText(info.fileName());
            item->setData(Qt::UserRole, path);
            m_filesListWidget->addItem(item);
            updateListStar(path, isDocumentModified(path));
        }
    }

    if (m_fileCombo) {
        QFileInfo info(path);
        int comboIdx = m_fileCombo->findData(path);
        if (comboIdx == -1) {
            m_fileCombo->blockSignals(true);
            m_fileCombo->addItem(info.fileName(), path);
            m_fileCombo->blockSignals(false);
            updateComboStar(path, isDocumentModified(path));
        }
    }
}

void DocumentManager::setActiveDocument(const QString &absoluteFilePath)
{
    m_activeFilePath = absoluteFilePath.trimmed();

    // 1. Синхронизация верхнего комбобокса (без запуска переключения страниц)
    if (m_fileCombo) {
        if (m_activeFilePath.isEmpty()) {
            // Нет активного документа — снимаем выбор, чтобы не подсвечивать закрытый файл
            m_fileCombo->blockSignals(true);
            m_fileCombo->setCurrentIndex(-1);
            m_fileCombo->blockSignals(false);
        } else {
            int comboIdx = m_fileCombo->findData(m_activeFilePath);
            if (comboIdx != -1) {
                m_fileCombo->blockSignals(true);
                m_fileCombo->setCurrentIndex(comboIdx);
                m_fileCombo->blockSignals(false);
            }
        }
    }

    // 2. Подсветка строки в секции «Открытые документы»
    highlightActiveFileItem();

    // 3. Обновляем строку заголовка главного окна ОС Linux
    updateUiTitles(m_activeFilePath);
}

void DocumentManager::highlightActiveFileItem()
{
    if (!m_filesListWidget) return;

    for (int i = 0; i < m_filesListWidget->count(); ++i) {
        QListWidgetItem *item = m_filesListWidget->item(i);
        if (!item) continue;

        // Сравниваем очищенные ключи метаданных
        if (item->data(Qt::UserRole).toString().trimmed() == m_activeFilePath) {
            m_filesListWidget->blockSignals(true);
            // ИСПРАВЛЕНО: Задаем индекс строки! Это нативно зажжет синий цвет Qt6
            m_filesListWidget->setCurrentRow(i);
            item->setSelected(true);
            m_filesListWidget->scrollToItem(item);
            m_filesListWidget->blockSignals(false);
            break;
        }
    }
    m_filesListWidget->update(); // Форсируем моментальный рендер
}

void DocumentManager::handleFileActivation(const QString &absoluteFilePath)
{
    setActiveDocument(absoluteFilePath);
}

void DocumentManager::updateComboStar(const QString &absoluteFilePath, bool isModified)
{
    if (!m_fileCombo) return;

    int comboIdx = m_fileCombo->findData(absoluteFilePath);
    if (comboIdx == -1) return;

    QFileInfo info(absoluteFilePath);
    const QString baseName = info.fileName();
    const QString displayName = isModified ? (baseName + " *") : baseName;

    if (m_fileCombo->itemText(comboIdx) != displayName) {
        m_fileCombo->blockSignals(true);
        m_fileCombo->setItemText(comboIdx, displayName);
        m_fileCombo->blockSignals(false);
        m_fileCombo->update();
    }
}

void DocumentManager::updateListStar(const QString &absoluteFilePath, bool isModified)
{
    if (!m_filesListWidget) return;

    QFileInfo info(absoluteFilePath);
    const QString displayName = isModified ? (info.fileName() + " *") : info.fileName();

    for (int i = 0; i < m_filesListWidget->count(); ++i) {
        QListWidgetItem *item = m_filesListWidget->item(i);
        if (!item) continue;

        // Строго по ключу пути, чтобы не зацепить чужой файл с похожим именем
        if (item->data(Qt::UserRole).toString().trimmed() == absoluteFilePath) {
            if (item->text() != displayName) {
                item->setText(displayName);
                m_filesListWidget->update();
            }
            break;
        }
    }
}

void DocumentManager::clearModifiedState(const QString &absoluteFilePath)
{
    const QString path = absoluteFilePath.trimmed();
    if (path.isEmpty()) return;

    m_modifiedRefs.remove(path);
    updateComboStar(path, false);
    updateListStar(path, false);

    if (m_activeFilePath == path) {
        updateUiTitles(path);
    }
}

void DocumentManager::handleDocumentModificationChanged(const QString &absoluteFilePath, bool isModified)
{
    const QString path = absoluteFilePath.trimmed();
    if (path.isEmpty() || path == "MAIN_SCREEN" || path == "AI_CHAT_SCREEN")
        return;

    // 1. УЧЁТ МОДИФИКАЦИИ ПО ПУТИ (один файл может быть открыт в двух панелях сплита).
    //    Если ни один редактор файла не изменён — снимаем блокировку и гасим звёздочку.
    if (isModified) {
        m_modifiedRefs.insert(path, 1);
    } else {
        m_modifiedRefs.remove(path);
    }

    const bool documentModified = isDocumentModified(path);

    // 2. ОБНОВЛЕНИЕ ВЕРХНЕГО КОМБОБОКСА
    updateComboStar(path, documentModified);

    // 3. ОБНОВЛЕНИЕ НИЖНЕГО СПИСКА "ОТКРЫТЫЕ ДОКУМЕНТЫ"
    updateListStar(path, documentModified);

    // 4. ОБНОВЛЕНИЕ ЗАГОЛОВКА ОКНА, если изменён именно текущий документ
    if (m_activeFilePath == path) {
        updateUiTitles(path);
    }
}

bool DocumentManager::hasRealDocuments() const
{
    static const QStringList servicePages = {
        QStringLiteral("MAIN_SCREEN"),
        QStringLiteral("AI_CHAT_SCREEN"),
        QStringLiteral("JETBRAINS_PLACEHOLDER"),
        QStringLiteral("<нет документа>")
    };

    for (const QString &path : m_openedFiles) {
        if (!servicePages.contains(path.trimmed())) return true;
    }
    return false;
}

void DocumentManager::purgeServiceEntries()
{
    // Реальные файлы ещё остались — служебные строки трогать нельзя
    if (hasRealDocuments()) return;

    // Список «Открытые документы» → пустой
    if (m_filesListWidget) {
        m_filesListWidget->blockSignals(true);
        m_filesListWidget->clear();
        m_filesListWidget->blockSignals(false);
    }

    // fileComboBox → пустой (без каких-либо пунктов-заглушек)
    if (m_fileCombo) {
        m_fileCombo->blockSignals(true);
        m_fileCombo->clear();
        m_fileCombo->setCurrentIndex(-1);
        m_fileCombo->blockSignals(false);
    }

    m_openedFiles.clear();
    m_activeFilePath.clear();
}

void DocumentManager::handleFileClosed(const QString &absoluteFilePath)
{
    const QString path = absoluteFilePath.trimmed();

    m_openedFiles.removeAll(path);
    m_modifiedRefs.remove(path);

    int comboIdx = m_fileCombo ? m_fileCombo->findData(path) : -1;
    if (comboIdx != -1) m_fileCombo->removeItem(comboIdx);

    if (m_filesListWidget) {
        for (int i = 0; i < m_filesListWidget->count(); ++i) {
            QListWidgetItem *item = m_filesListWidget->item(i);
            if (!item) continue;
            const QVariant key = item->data(Qt::UserRole);
            const QVariant fullKey = item->data(Qt::UserRole + 1);
            if ((key.isValid() && key.toString().trimmed() == path)
                || (fullKey.isValid() && fullKey.toString().trimmed() == path)) {
                delete m_filesListWidget->takeItem(i);
                break;
            }
        }
    }

    if (m_activeFilePath == path) {
        // Следующий активный документ — последний реальный файл из реестра.
        const QString nextPath = m_openedFiles.isEmpty() ? QString() : m_openedFiles.last();
        m_activeFilePath = nextPath;
        setActiveDocument(nextPath);
    }

    // Если реальных документов не осталось — вычищаем служебные строки,
    // чтобы «Открытые документы» и fileComboBox были полностью пустыми.
    purgeServiceEntries();
}

void DocumentManager::composeTitle(const QString &absoluteFilePath, bool isModified,
                                   QString *sysTitle, QString *labelTitle) const
{
    QString realFullPath = absoluteFilePath.trimmed();
    QString projectPath = m_window ? m_window->property("currentOpenProjectPath").toString().trimmed() : QString();

    QString fallbackTitle = "PyTorch Studio";
    QString projName;

    // =========================================================================
    // СЦЕНАРИЙ А: ПРОЕКТ НЕ ОТКРЫТ (ЧИСТЫЙ СТАРТ)
    // =========================================================================
    if (projectPath.isEmpty()) {
        if (sysTitle) *sysTitle = fallbackTitle;
        if (labelTitle) *labelTitle = fallbackTitle;
        return;
    }

    // Извлекаем чистое имя проекта (например, "z1")
    projName = QDir(projectPath).dirName();

    // Имя процесса программы (строго по ТЗ: "pytorch-studio")
    const QString appProcName = QCoreApplication::applicationName().isEmpty()
                                    ? QStringLiteral("pytorch-studio")
                                    : QCoreApplication::applicationName();

    // =========================================================================
    // СЦЕНАРИЙ Б: ПРОЕКТ ОТКРЫТ, НО НЕТ АКТИВНЫХ ФАЙЛОВ КОДА
    // (Или открыты сервисные страницы, или все файлы только что закрыты)
    // =========================================================================
    const bool noRealFile = realFullPath.isEmpty() ||
                            realFullPath == "MAIN_SCREEN" ||
                            realFullPath == "AI_CHAT_SCREEN" ||
                            realFullPath == "JETBRAINS_PLACEHOLDER" ||
                            realFullPath == "<нет документа>";

    if (noRealFile) {
        const QString baseProjectTitle = QString("[%1.pystudio] - PyTorch Studio").arg(projName);
        if (sysTitle) *sysTitle = baseProjectTitle;
        if (labelTitle) *labelTitle = baseProjectTitle;
        return;
    }

    // =========================================================================
    // СЦЕНАРИЙ В: ОТКРЫТ РЕАЛЬНЫЙ ФАЙЛ
    // Формула: имя_файла (папка_файла@имя_процесса) [проект.pystudio] - PyTorch Studio
    // =========================================================================
    QFileInfo fileInfo(realFullPath);
    const QString fileName = fileInfo.fileName();

    // Имя папки, где лежит файл (например, "scripts")
    const QString parentFolderName = fileInfo.dir().dirName();
    const QString visualMarker = isModified ? " *" : "";

    // 1. Формат для системной шапки ОС с маркером [*]
    if (sysTitle) {
        *sysTitle = QString("%1[*] (%2@%3) [%4.pystudio] - PyTorch Studio")
                        .arg(fileName, parentFolderName, appProcName, projName);
    }

    // 2. Формат для QLabel шапки IDE
    if (labelTitle) {
        *labelTitle = QString("%1%2 (%3@%4) [%5.pystudio] - PyTorch Studio")
                          .arg(fileName, visualMarker, parentFolderName, appProcName, projName);
    }
}

void DocumentManager::updateUiTitles(const QString &absoluteFilePath)
{
    if (!m_window) return;

    QLabel *liveTitleLabel = m_window->findChild<QLabel*>("titleLabel");

    // Если путь не передан — считаем текущим документом активный
    QString path = absoluteFilePath.trimmed();
    if (path.isEmpty()) {
        path = m_activeFilePath.trimmed();
    }

    // Если активной страницы нет — снимаем «звёздочку» проекта, чтобы [*] не висел вхолостую
    if (path.isEmpty()
        || path == "MAIN_SCREEN"
        || path == "AI_CHAT_SCREEN"
        || path == "JETBRAINS_PLACEHOLDER"
        || path == "<нет документа>") {
        m_window->setWindowModified(false);
    }

    const bool isModified = isDocumentModified(path);

    QString sysTitle;
    QString labelTitle;
    composeTitle(path, isModified, &sysTitle, &labelTitle);

    m_window->setWindowTitle(sysTitle);

    if (liveTitleLabel) {
        liveTitleLabel->setText(labelTitle);
        liveTitleLabel->update();
    }
}
