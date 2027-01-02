// projectsearchdock.h
#ifndef PROJECTSEARCHDOCK_H
#define PROJECTSEARCHDOCK_H

// =========================================================================
// ProjectSearchDock — док «Поиск по проекту».
//
// Требование заказчика: результаты открываются отдельной вертикальной
// панелью у правого края экрана, но её можно перетащить к левому.
// Поэтому это самостоятельный QDockWidget (Movable | Floatable | Closable),
// а НЕ страница внутри leftDockWidget: тот намертво заперт
// (setFeatures(NoDockWidgetFeatures)) и перетаскиванию не подлежит.
//
// objectName обязателен: без него QMainWindow не восстановит ни область дока,
// ни его размер между запусками.
//
// Своё состояние (видимость, область, ширина) панель хранит в QSettings
// с ASCII-ключами — остальные настройки IDE (Editor/FontFamily и т.п.) не
// затрагиваются.
// =========================================================================

#include <QDockWidget>

class ProjectSearchPanel;

class ProjectSearchDock : public QDockWidget
{
    Q_OBJECT
public:
    explicit ProjectSearchDock(QWidget *parent = nullptr);
    ~ProjectSearchDock() override;

    ProjectSearchPanel *panel() const { return m_panel; }

    // Показать док и активировать поле запроса.
    // Сначала создаётся в правой области (если док раньше не открывали),
    // дальше — там, куда его перетащил пользователь.
    void activate(const QString &selectedText = QString());

    // Корень проекта проксируется в панель.
    void setProjectRoot(const QString &root);

    void setDarkTheme(bool dark);

    // Запрос из строки меню: подставить в панель и выполнить поиск.
    void setQuery(const QString &text);

    // Сохранить/восстановить область дока (ширина общая — IdePaneWidth).
    void saveState() const;
    void restoreState();

    // Жёстко закрепляет ширину IdePaneWidth::kPaneWidth (как у ИИ-чата).
    void applyFixedPaneWidth();

signals:
    // Переход к совпадению (пробрасывается из панели в Neuro_programm).
    void revealRequested(const QString &path, int line0, int startCol, int endCol,
                        const QString &cellId);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    ProjectSearchPanel *m_panel = nullptr;
    bool m_activatedOnce = false;
};

#endif // PROJECTSEARCHDOCK_H
