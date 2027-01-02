// tabsearchfield.h
#ifndef TABSEARCHFIELD_H
#define TABSEARCHFIELD_H

// =========================================================================
// TabSearchField — поле «Поиск по проекту» в панели файлового меню.
//
// Где живёт: внутри QMenuBar (см. Neuro_programm, сразу после пункта
// «Справка»), у правого края строки меню. Внутри поля — три кнопки
// (QLineEdit::addAction, TrailingPosition), а не отдельные виджеты рядом:
// иначе строка меню получает лишние дети и разъезжается с «Файл…Справка».
//
// Кнопки справа налево (порядок добавления — слева направо):
//   1. ⌕  лупа — «Поиск по проекту», открывает док поиска;
//   2. 💬 чат  — «ИИ-чат», переключает IDE в режим 1:1 (редактор | чат);
//   3. 🎲 кубик — «Мне повезёт»: открывает документацию по контексту.
//
// Зачем отдельный класс, а не голый QLineEdit в neuro_programm.cpp:
//   * файл neuro_programm.cpp уже ~1.4 МБ, а поле нужно ещё снимкам/тестам;
//   * у поля своё оформление (светлая панель меню #eff0f1, «таблетка»),
//     которое удобнее держать в одном месте.
//
// Геометрия (утверждена по макету):
//   ширина 200 px, высота 20 px = kMenuBarH(26) - 3 - 3;
//   отступ справа до края окна 9 px — как у «Файла» слева
//   (kRowSideMargin 5 + QMenuBar::item padding 4).
//
// Тёмную тему IDE поле не поддерживает: customMenuBar по коду всегда
// светлый (#eff0f1), поэтому и поле всегда светлое.
// =========================================================================

#include <QLineEdit>

class QAction;

class TabSearchField : public QLineEdit
{
    Q_OBJECT
public:
    explicit TabSearchField(QWidget *parent = nullptr);

    // Кнопки внутри поля. Нужны тестам и снимкам.
    QAction *searchAction() const { return m_searchAction; }
    QAction *chatAction() const { return m_chatAction; }
    QAction *luckyAction() const { return m_luckyAction; }

    // Запрос, пригодный для передачи наружу: обрезанный по краям.
    QString query() const;

    // Размер жёстко 240x20. Переопределяем, а не вызываем setFixedSize():
    // глобальный QSS родителя (QWidget { border:none !important }) иначе
    // пересчитывает высоту QLineEdit и ломает строку меню (26px).
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    // Пользователь запустил поиск: Enter или клик по лупе.
    // Пустой запрос ТОЖЕ испускается — док поиска должен открыться,
    // чтобы запрос можно было набрать уже в нём.
    void submitRequested(const QString &text);
    // Клик по кнопке ИИ-чата.
    void chatRequested();
    // Клик по кнопке «Мне повезёт»: открыть документацию по контексту.
    // text может быть пустым — тогда источник угадывается по редактору.
    void docsRequested(const QString &text);

protected:
    void showEvent(QShowEvent *event) override;
    bool event(QEvent *e) override;

private:
    // Возвращает жёсткий размер 200x20 после того, как QLineEdit его
    // пересчитал по метрикам стиля/шрифта.
    void enforceFixedSize();

    QAction *m_searchAction = nullptr;
    QAction *m_chatAction = nullptr;
    QAction *m_luckyAction = nullptr;
};

#endif // TABSEARCHFIELD_H
