#ifndef DOCUMENTMANAGER_H
#define DOCUMENTMANAGER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QHash>
#include <QDir>
#include <QFileInfo>
#include <QListWidget>
#include <QComboBox>
#include <QLabel>
#include <QMainWindow>
#include "codeeditor.h"

class DocumentManager : public QObject
{
    Q_OBJECT
public:
    explicit DocumentManager(QMainWindow *mainWindow, QComboBox *fileCombo, QListWidget *openFilesList, QLabel *titleLbl, QObject *parent = nullptr);

    // Точки входа при действиях с файлами
    void registerNewOpenFile(const QString &absoluteFilePath, CodeEditor *editor);
    void handleFileActivation(const QString &absoluteFilePath);
    void handleFileClosed(const QString &absoluteFilePath);
    void handleDocumentModificationChanged(const QString &absoluteFilePath, bool isModified);

    // Делает документ «текущим»: подсвечивает строку в списке и обновляет заголовки.
    // Используется как для левой, так и для правой панели сплит-режима.
    void setActiveDocument(const QString &absoluteFilePath);

    // Снимает флаг модификации (*) для пути после сохранения файла
    void clearModifiedState(const QString &absoluteFilePath);

    // Регистрирует строку в секции «Открытые документы», если её там ещё нет
    void ensureFileListed(const QString &absoluteFilePath);

    // Служебный метод принудительного обновления всего UI заголовков
    void updateUiTitles(const QString &absoluteFilePath);

    // true, если в «Открытые документы» есть хотя бы один реальный файл (не служебная страница)
    bool hasRealDocuments() const;
    // Убирает из комбобокса и списка все служебные строки (MAIN_SCREEN / AI_CHAT_SCREEN /
    // плейсхолдер), оставляя UI корректно пустым, когда файлов не открыто
    void purgeServiceEntries();

    QString activeFilePath() const { return m_activeFilePath; }
    bool isDocumentModified(const QString &absoluteFilePath) const;

private:
    QMainWindow *m_window;
    QComboBox *m_fileCombo;
    QListWidget *m_filesListWidget;
    QLabel *m_titleLabel;

    QString m_activeFilePath;
    QStringList m_openedFiles;
    QHash<QString, int> m_modifiedRefs; // путь -> сколько редакторов этого файла изменено

    QString getCleanProjectName() const;

    void highlightActiveFileItem();
    void updateComboStar(const QString &absoluteFilePath, bool isModified);
    void updateListStar(const QString &absoluteFilePath, bool isModified);
    void composeTitle(const QString &absoluteFilePath, bool isModified,
                      QString *sysTitle, QString *labelTitle) const;
};

#endif // DOCUMENTMANAGER_H
