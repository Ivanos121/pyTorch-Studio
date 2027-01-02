// notebookheaderdatasource.h
#ifndef NOTEBOOKHEADERDATASOURCE_H
#define NOTEBOOKHEADERDATASOURCE_H

// =========================================================================
// Интерфейс «поставщик данных» для второй строки общего заголовка окна.
//
// Зачем отдельный интерфейс, а не прямо NotebookWidget:
//
//  * NotebookHeaderBar стоит над NotebookWidget в главном окне и не должна
//    тянуть neuro_programm.h (циклическая зависимость), а значит не может
//    включать notebookwidget.h — иначе тестовая цель не соберётся;
//  * NotebookWidget реализует интерфейс и отдаётся панели указателем
//    как NotebookHeaderDataSource *.
//
// Класс НЕ наследует QObject: NotebookWidget уже QObject, второй базовый
// QObject сделал бы наследование неоднозначным, а moc не умеет генерировать
// методы интерфейса. Сигналы панель подключает напрямую по типам
// NotebookWidget::* через signalFor(), а данные берёт через виртуальные
// функции — тестам достаточно маленькой заглушки.
// =========================================================================

#include <QMetaObject>
#include <QString>

class QMenu;

class NotebookHeaderDataSource
{
public:
    // Фильтр видимости карточек. Значения общие для NotebookWidget,
    // NotebookHeaderBar и сигнала фильтра. QMetaType регистрируется
    // у встроенного enum'а NotebookHeaderBar::Filter — их значения совпадают.
    enum class Filter { All, Failed, Passed, Stale };

    virtual ~NotebookHeaderDataSource() = default;

    virtual QString activeCellName() const = 0;
    virtual int errorCount() const = 0;
    virtual int warningCount() const = 0;
    virtual Filter notebookFilter() const = 0;
    virtual int visibleCellCount() const = 0;
    virtual QMenu *buildProblemsMenu() = 0;
    virtual void setNotebookFilter(Filter filter) = 0;
};

#endif // NOTEBOOKHEADERDATASOURCE_H
