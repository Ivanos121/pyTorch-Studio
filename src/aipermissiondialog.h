#ifndef AIPERMISSIONDIALOG_H
#define AIPERMISSIONDIALOG_H

#include <QDialog>
#include <QString>
#include <QJsonObject>

class QLabel;
class QPlainTextEdit;

// ---------------------------------------------------------------------------
//  Диалог разрешения действия агента (ACP session/request_permission).
//
//  Показывает, что именно агент собирается сделать (инструмент, путь,
//  diff для правки файла), и три варианта:
//    • Allow once    → optionId из kind "allow_once"
//    • Always allow  → optionId из kind "allow_always"
//    • Reject        → optionId из kind "reject_once"/"reject_always"
//
//  Результат: acceptedOptionId() — выбранный optionId, пустой при отказе.
// ---------------------------------------------------------------------------
class AiPermissionDialog : public QDialog {
    Q_OBJECT

public:
    // params — целиком params нотификации session/request_permission.
    explicit AiPermissionDialog(const QJsonObject &params, QWidget *parent = nullptr);

    // Выбранный optionId ("" — если пользователь отказал/закрыл диалог).
    QString acceptedOptionId() const { return this->m_optionId; }

private:
    void buildUi(const QJsonObject &params);
    void choose(const QString &kind);

    QLabel         *m_title    = nullptr;
    QLabel         *m_subtitle = nullptr;
    QPlainTextEdit *m_preview  = nullptr;

    QString m_optionId;
    // optionId по виду разрешения (allow_once / allow_always / reject_*).
    QString m_allowOnce;
    QString m_allowAlways;
    QString m_reject;
};

#endif // AIPERMISSIONDIALOG_H
