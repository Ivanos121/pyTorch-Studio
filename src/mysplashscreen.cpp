#include "mysplashscreen.h"
#include <QPainter>
#include <QColor>
#include <QFont>
#include <QApplication>
#include <QMetaObject>
#include <thread>
#include <chrono>

MySplashScreen::MySplashScreen(const QPixmap &pixmap) : QSplashScreen(pixmap) {
    // Настраиваем ультимативные флаги окна для Linux (Wayland / X11)
    // Это уберет рамки и зафиксирует заставку поверх других окон при старте
    // Убираем рамки окна
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);

    // Задаем моноширинный шрифт для выводимых логов, чтобы они смотрелись по-гиковски
    QFont logFont("Liberation Mono", 10);
    this->setFont(logFont);}

void MySplashScreen::updateProgress(const QString &message) {
    // Выводим текст в нижней части заставки
    showMessage(message, Qt::AlignBottom | Qt::AlignHCenter, QColor("#a6adc8"));
    qApp->processEvents(); // Принудительно обновляем UI-цикл Linux
}

void MySplashScreen::startInitialization(QWidget *targetMainWindow) {
    m_mainWindow = targetMainWindow;

    show();
    updateProgress("Запуск ядра приложения...");

    // Запускаем фоновый поток для инициализации
    std::thread initThread(&MySplashScreen::runHeavyTasks, this);
    initThread.detach(); // Отсоединяем поток, чтобы он работал независимо
}

void MySplashScreen::runHeavyTasks() {
    // Имитация этапа 1
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    QMetaObject::invokeMethod(qApp, [this]() {
        updateProgress("Загрузка конфигурационных файлов...");
    });

    // Имитация этапа 2
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    QMetaObject::invokeMethod(qApp, [this]() {
        updateProgress("Подключение к базе данных...");
    });

    // Имитация этапа 3
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    QMetaObject::invokeMethod(qApp, [this]() {
        updateProgress("Финальная настройка интерфейса...");
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // Все готово! Передаем команду в главный поток для открытия основного окна
    QMetaObject::invokeMethod(qApp, [this]() {
        if (m_mainWindow) {
            m_mainWindow->show();
            finish(m_mainWindow); // Закрываем заставку, когда главное окно отрисуется
        }
        this->deleteLater(); // Безопасно удаляем объект заставки из памяти
    });
}
