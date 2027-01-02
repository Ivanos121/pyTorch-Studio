// notebooknotifier.cpp
#include "notebooknotifier.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDateTime>
#include <QDebug>
#include <QWidget>

namespace {

const QString kService    = QStringLiteral("org.freedesktop.Notifications");
const QString kPath       = QStringLiteral("/org/freedesktop/Notifications");
const QString kInterface  = QStringLiteral("org.freedesktop.Notifications");
const char *const kAppName = "pytorch-studio";

// Фиксированный replaces_id: все уведомления блокнотов обновляют одно окно.
// 0 означает «создать новое», поэтому берём заведомо неиспользуемый id.
constexpr uint kFixedReplacesId = 0x4E425345; // 'NBSE'

} // namespace

NotebookNotifier::NotebookNotifier(QWidget *hostWindow, QObject *parent)
    : QObject(parent)
    , m_hostWindow(hostWindow)
{
}

bool NotebookNotifier::isAvailable() const
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    // Не дёргаем вызывающий код синхронно на каждый прогон: GetCapabilities
    // дешевле полноценного Notify, а кэшировать состояние сессии нельзя —
    // демон уведомлений может перезапуститься.
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kInterface,
                                                      QStringLiteral("GetServerInformation"));
    const QDBusMessage reply = bus.call(msg, QDBus::Block, 300);
    return reply.type() == QDBusMessage::ReplyMessage;
}

bool NotebookNotifier::shouldNotify(bool failed, qint64 durationMs) const
{
    if (failed)
        return true;
    if (durationMs >= kLongRunThresholdMs)
        return true;
    if (m_hostWindow) {
        const bool hidden = m_hostWindow->isMinimized() || !m_hostWindow->isVisible();
        const bool inactive = !m_hostWindow->isActiveWindow();
        if (hidden || inactive)
            return true;
    }
    return false;
}

void NotebookNotifier::notifyBatchFinished(const QString &notebookName, int total,
                                           int failed, qint64 durationMs,
                                           const QString &firstFailedCellId)
{
    if (!shouldNotify(failed > 0, durationMs))
        return;

    const double seconds = durationMs / 1000.0;
    QString summary;
    QString body;

    if (failed > 0) {
        summary = tr("Блокнот %1: %2 из %3 упало").arg(notebookName)
                      .arg(failed).arg(total);
        body = tr("Выполнено за %1 с. Нажмите, чтобы перейти к упавшей ячейке.")
                   .arg(seconds, 0, 'f', 1);
    } else {
        summary = tr("Блокнот %1: все %2 ячеек выполнены").arg(notebookName).arg(total);
        body = tr("За %1 с, ошибок нет.").arg(seconds, 0, 'f', 1);
    }

    sendNotification(summary, body, firstFailedCellId,
                     failed > 0 ? QStringLiteral("dialog-error")
                                : QStringLiteral("dialog-information"));
}

void NotebookNotifier::notifyInterrupted(const QString &notebookName, const QString &reason)
{
    sendNotification(tr("Блокнот %1: выполнение прервано").arg(notebookName),
                     reason, QString(), QStringLiteral("dialog-warning"));
}

void NotebookNotifier::onNotificationAction(uint id, const QString &key)
{
    // Signal ActionInvoked(uint id, string action_key). Сравниваем действия
    // только по ключу: id у нас фиксированный, и повторный клик по старому
    // уведомлению не должен переносить фокус в чужой блокнот.
    Q_UNUSED(id);
    if (key.isEmpty() || key != m_lastActionKey)
        return;
    emit focusCellRequested(m_clickableKey);
}

void NotebookNotifier::sendNotification(const QString &summary, const QString &body,
                                        const QString &cellId, const QString &icon)
{
    if (!isAvailable()) {
        qInfo() << "[NB-NOTIFY] демон уведомлений недоступен:" << summary;
        return;
    }

    // Действие для клика. Ключ уникален на вызов (метка времени), чтобы старые
    // ActionInvoked не срабатывали на новое уведомление.
    const QString actionKey = cellId.isEmpty()
                                  ? QStringLiteral("default")
                                  : QStringLiteral("focus-%1")
                                        .arg(QDateTime::currentMSecsSinceEpoch());
    m_lastActionKey = actionKey;
    m_clickableKey  = cellId;

    if (!m_actionsBound) {
        m_actionsBound = true;
        QDBusConnection::sessionBus().connect(
            kService, kPath, kInterface, QStringLiteral("ActionInvoked"),
            this, SLOT(onNotificationAction(uint,QString)));   // NOLINT
    }

    // Notify(app_name, replaces_id, app_icon, summary, body,
    //        actions, hints, expire_timeout)
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kInterface,
                                                      QStringLiteral("Notify"));
    msg << QString::fromLatin1(kAppName)
        << kFixedReplacesId
        << icon
        << summary
        << body
        << QStringList{actionKey, tr("Перейти к ячейке")}
        << QVariantMap{}                      // hints: пусто — без категории
        << 8000;                              // авто-скрытие, мс

    // Асинхронно: прогон уже закончился, UX не страдает, а зависший
    // notification-демон не подвесит UI-поток.
    QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
}
