// docsdock.h
#ifndef DOCSDOCK_H
#define DOCSDOCK_H

// =========================================================================
// DocsDock — встроенный просмотр документации (кнопка 🎲 «Мне повезёт»).
//
// Что это: перетаскиваемый QDockWidget с QWebEngineView внутри, плюс тонкая
// панель навигации (← → ⟳) и строка «Где я» с названием источника
// («Документация PyTorch»), чтобы переход не был магией.
//
// ПОЧЕМУ БЕЛЫЙ СПИСОК. В main.cpp у WebEngine отключён sandbox
// (--no-sandbox) и выставлены --disable-web-security
// --allow-file-access-from-files. Пускать такой браузер на произвольные
// сайты нельзя: чужая страница получила бы доступ к локальным файлам.
// Поэтому внутрь пускаем только домены из DocsLookup::allowedHosts();
// всё остальное открывается в системном браузере.
//
// Создание ленивое: QWebEngineView весит десятки мегабайт и поднимает
// отдельный процесс. Док строится при первом вызове openDocs(), а до этого
// в IDE ничего не существует.
// =========================================================================

#include <QDockWidget>
#include <functional>

class QLabel;
class QToolButton;
class QVBoxLayout;
class QWebEngineView;

class DocsDock : public QDockWidget
{
    Q_OBJECT
public:
    explicit DocsDock(QWidget *parent = nullptr);
    ~DocsDock() override;

    // Открыть адрес. Домен вне белого списка уходит в системный браузер,
    // а док показывает пояснение и остаётся на текущей странице.
    void open(const QString &url, const QString &source);

    // Честное сообщение вместо посторонней страницы: показать пояснение,
    // почему символ не определён. Используется, когда DocsLookup не смог
    // угадать источник (Target::ok == false).
    void showMessage(const QString &text, const QString &source = QString());

    // Показать док, не меняя страницу (повторный клик по 🎲).
    void activate();

    void saveState() const;

    // Жёстко закрепляет ширину IdePaneWidth::kPaneWidth (как у ИИ-чата).
    void applyFixedPaneWidth();

signals:
    // Адрес, который нельзя открыть внутри (показан пользователю).
    void blockedUrlRequested(const QString &url);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUiIfNeeded();
    void updateNavState();
    void loadAllowed(const QUrl &url);

    QWebEngineView *m_view = nullptr;
    QLabel *m_sourceLabel = nullptr;
    QToolButton *m_back = nullptr;
    QToolButton *m_forward = nullptr;
    QToolButton *m_reload = nullptr;
    QVBoxLayout *m_root = nullptr;
};

#endif // DOCSDOCK_H
