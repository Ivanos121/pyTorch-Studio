#pragma once

#include <QSplashScreen>
#include <QPixmap>
#include <QString>
#include <QWidget>

class MySplashScreen : public QSplashScreen {
    Q_OBJECT

public:
    explicit MySplashScreen(const QPixmap &pixmap);
    ~MySplashScreen() = default;

    // Метод, который запускает процесс загрузки
    void startInitialization(QWidget *targetMainWindow);

private:
    void updateProgress(const QString &message);
    void runHeavyTasks();

    QWidget *m_mainWindow = nullptr;
};
