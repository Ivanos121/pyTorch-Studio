// notebooknotifier.h
#ifndef NOTEBOOKNOTIFIER_H
#define NOTEBOOKNOTIFIER_H

// =========================================================================
// NotebookNotifier — системные уведомления о прогонах блокнота (D-Bus).
//
// Зачем: «Запустить все» может идти минутами (обучение модели), а IDE при
// этом свернута. Пользователь должен узнать о результате не моргая в консоль,
// а привычным уведомлением рабочего стола — с возможностью вернуться к
// проблемной ячейке одним кликом.
//
// Контракт (см. ТЗ, п. 2В):
//   * одно уведомление на блокнот и FIXED replaces_id — не плодим стопку из
//     20 уведомлений при каждом прогоне;
//   * уведомляем, когда окно неактивно/свернуто, прогон занял > 5 с или
//     произошёл сбой;
//   * клик по уведомлению фокусирует окно и прокручивает к первой упавшей
//     ячейке.
//
// Класс сознательно не наследует QWidget и не знает про NotebookWidget:
// он принимает только «что случилось», а фокусировку делает хост через
// сигнал focusCellRequested(cellId).
// =========================================================================

#include <QObject>
#include <QString>

class QWidget;

class NotebookNotifier : public QObject
{
    Q_OBJECT

public:
    explicit NotebookNotifier(QWidget *hostWindow, QObject *parent = nullptr);

    // Пакетный прогон завершён.
    //   notebookName  — имя файла для заголовка;
    //   total/failed  — сколько всего и сколько упало;
    //   durationMs    — длительность всего прогона (порог 5 с);
    //   firstFailedCellId — куда перейти по клику (может быть пустым).
    void notifyBatchFinished(const QString &notebookName, int total, int failed,
                             qint64 durationMs, const QString &firstFailedCellId);

    // Прогон остановлен пользователем / ядро упало. Всегда показываем:
    // это не результат, а аварийное состояние.
    void notifyInterrupted(const QString &notebookName, const QString &reason);

    // true — D-Bus-сервис уведомлений доступен, отправка имеет смысл.
    bool isAvailable() const;

    // Порог «долго выполнялось» из ТЗ.
    static constexpr qint64 kLongRunThresholdMs = 5000;

signals:
    // Пользователь кликнул по уведомлению. cellId == "" — просто активировать.
    void focusCellRequested(const QString &cellId);

private:
    // Возвращает true, если уведомление надо показать в любом случае.
    bool shouldNotify(bool failed, qint64 durationMs) const;

    void sendNotification(const QString &summary, const QString &body,
                          const QString &cellId, const QString &icon = QString());

    QWidget       *m_hostWindow = nullptr;
    bool           m_actionsBound = false;
    QString        m_lastActionKey;   // ключ действия последнего уведомления
    QString        m_clickableKey;    // cellId для клика (пусто — только фокус)

private slots:
    void onNotificationAction(uint id, const QString &key);
};

#endif // NOTEBOOKNOTIFIER_H
