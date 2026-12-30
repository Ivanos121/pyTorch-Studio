#include "aipermissiondialog.h"
#include "acptransport.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QJsonArray>
#include <QFileInfo>

namespace {
const char *kBorder = "#d8dee4";
const char *kText   = "#334155";
const char *kMuted  = "#64748b";
const char *kGreen  = "#16a34a";
const char *kRed    = "#dc2626";
const char *kMono   = "font-family:'JetBrains Mono',monospace;";

QString buttonStyle(const char *accent, bool filled)
{
    if (filled) {
        return QStringLiteral(
            "QPushButton { background:%1; color:#ffffff; border:1px solid %1;"
            " border-radius:4px; padding:6px 18px; font-size:12px; }"
            "QPushButton:hover { background:%2; }")
            .arg(QLatin1String(accent), QLatin1String(accent));
    }
    return QStringLiteral(
        "QPushButton { background:#ffffff; color:%1; border:1px solid %2;"
        " border-radius:4px; padding:6px 18px; font-size:12px; }"
        "QPushButton:hover { background:#f1f5f9; }")
        .arg(QLatin1String(accent), QLatin1String(kBorder));
}
} // namespace

AiPermissionDialog::AiPermissionDialog(const QJsonObject &params, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Разрешение для агента"));
    setModal(true);
    setMinimumWidth(560);
    this->buildUi(params);
}

void AiPermissionDialog::buildUi(const QJsonObject &params)
{
    // --- Что агент собирается делать ---
    const QJsonObject tool = params.value("toolCall").toObject();
    const QString toolName = tool.value("name").toString();
    const QString toolKind = tool.value("kind").toString();
    const QString title    = tool.value("title").toString();

    QStringList paths;
    for (const QJsonValue &v : tool.value("locations").toArray()) {
        const QString p = v.toObject().value("path").toString();
        if (!p.isEmpty() && !paths.contains(p)) paths << p;
    }

    QString headline;
    QString accent = "#0ea5e9";   // нейтральный голубой по умолчанию
    if (toolKind == QLatin1String("edit")) {
        headline = QStringLiteral("Агент хочет изменить файл");
        accent = "#d97706";
    } else if (toolKind == QLatin1String("execute") || toolName == QLatin1String("bash")) {
        headline = QStringLiteral("Агент хочет выполнить команду");
        accent = kRed;
    } else if (!toolName.isEmpty()) {
        headline = QStringLiteral("Агент хочет выполнить действие: %1").arg(toolName);
    } else {
        headline = QStringLiteral("Агент запрашивает разрешение");
    }

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(20, 18, 20, 16);
    lay->setSpacing(10);

    this->m_title = new QLabel(headline, this);
    this->m_title->setStyleSheet(QStringLiteral(
        "QLabel { color:%1; font-size:13px; font-weight:600; }").arg(accent));
    lay->addWidget(this->m_title);

    QString subtitle = title;
    if (!paths.isEmpty()) {
        // Для правки файла показываем имя, полный путь — в подсказке.
        const QString shown = (paths.size() == 1) ? QFileInfo(paths.first()).fileName()
                                                  : paths.join(QStringLiteral(", "));
        subtitle = subtitle.isEmpty() ? shown : QStringLiteral("%1 — %2").arg(shown, subtitle);
    }
    if (!subtitle.isEmpty()) {
        this->m_subtitle = new QLabel(subtitle, this);
        this->m_subtitle->setWordWrap(true);
        this->m_subtitle->setStyleSheet(QStringLiteral(
            "QLabel { color:%1; %2 font-size:12px; }")
            .arg(QLatin1String(kText), QLatin1String(kMono)));
        if (!paths.isEmpty()) this->m_subtitle->setToolTip(paths.join(QLatin1Char('\n')));
        lay->addWidget(this->m_subtitle);
    }

    // --- Предпросмотр (diff для правки, команда для bash) ---
    QString preview;
    for (const QJsonValue &v : tool.value("content").toArray()) {
        const QJsonObject block = v.toObject();
        if (block.value("type").toString() == QLatin1String("diff")) {
            const QString oldText = block.value("oldText").toString();
            const QString newText = block.value("newText").toString();
            if (!oldText.isEmpty()) {
                for (const QString &l : oldText.split(QLatin1Char('\n')))
                    if (!l.isEmpty() || true) preview += QStringLiteral("- %1\n").arg(l);
            }
            for (const QString &l : newText.split(QLatin1Char('\n')))
                preview += QStringLiteral("+ %1\n").arg(l);
        } else if (block.value("type").toString() == QLatin1String("content")) {
            const QJsonObject inner = block.value("content").toObject();
            preview += inner.value("text").toString() + QLatin1Char('\n');
        }
    }
    if (preview.isEmpty()) {
        // Запасной вариант: rawInput (например, bash-команда).
        const QJsonObject raw = tool.value("rawInput").toObject();
        if (raw.contains("command"))
            preview = QStringLiteral("$ %1").arg(raw.value("command").toString());
        else if (raw.contains("content"))
            preview = raw.value("content").toString();
    }

    if (!preview.isEmpty()) {
        this->m_preview = new QPlainTextEdit(this);
        this->m_preview->setReadOnly(true);
        this->m_preview->setPlainText(preview.trimmed());
        this->m_preview->setFrameShape(QFrame::NoFrame);
        this->m_preview->setMaximumHeight(220);
        this->m_preview->setStyleSheet(QStringLiteral(
            "QPlainTextEdit { background:#f8fafc; color:%1; border:1px solid %2;"
            " border-radius:4px; padding:8px; %3 font-size:11px; }")
            .arg(QLatin1String(kText), QLatin1String(kBorder), QLatin1String(kMono)));
        lay->addWidget(this->m_preview, 1);
    }

    // --- Варианты ответа из options[] ---
    QString allowOnceName   = QStringLiteral("Разрешить");
    QString allowAlwaysName = QStringLiteral("Разрешить всегда");
    QString rejectName      = QStringLiteral("Отклонить");

    for (const QJsonValue &v : params.value("options").toArray()) {
        const QJsonObject o = v.toObject();
        const QString id   = o.value("optionId").toString();
        const QString kind = o.value("kind").toString();
        if (id.isEmpty()) continue;

        if (kind == QLatin1String("allow_once")) {
            this->m_allowOnce = id;
            if (!o.value("name").toString().isEmpty()) allowOnceName = o.value("name").toString();
        } else if (kind == QLatin1String("allow_always")) {
            this->m_allowAlways = id;
            if (!o.value("name").toString().isEmpty())
                allowAlwaysName = o.value("name").toString();
        } else if (kind.startsWith(QLatin1String("reject"))) {
            if (this->m_reject.isEmpty()) {
                this->m_reject = id;
                if (!o.value("name").toString().isEmpty()) rejectName = o.value("name").toString();
            }
        } else if (this->m_allowOnce.isEmpty()) {
            this->m_allowOnce = id;
        }
    }

    auto *btnRow = new QHBoxLayout;
    btnRow->setContentsMargins(0, 6, 0, 0);
    btnRow->setSpacing(8);

    if (!this->m_reject.isEmpty()) {
        auto *btnReject = new QPushButton(rejectName, this);
        btnReject->setCursor(Qt::PointingHandCursor);
        btnReject->setStyleSheet(buttonStyle(kRed, false));
        connect(btnReject, &QPushButton::clicked, this, [this]() {
            this->m_optionId = this->m_reject;
            this->reject();
        });
        btnRow->addWidget(btnReject, 0);
    }

    btnRow->addStretch(1);

    if (!this->m_allowAlways.isEmpty()) {
        auto *btnAlways = new QPushButton(allowAlwaysName, this);
        btnAlways->setCursor(Qt::PointingHandCursor);
        btnAlways->setStyleSheet(buttonStyle(kGreen, false));
        connect(btnAlways, &QPushButton::clicked, this, [this]() {
            this->m_optionId = this->m_allowAlways;
            this->accept();
        });
        btnRow->addWidget(btnAlways, 0);
    }

    if (!this->m_allowOnce.isEmpty()) {
        auto *btnOnce = new QPushButton(allowOnceName, this);
        btnOnce->setCursor(Qt::PointingHandCursor);
        btnOnce->setDefault(true);
        btnOnce->setStyleSheet(buttonStyle(kGreen, true));
        connect(btnOnce, &QPushButton::clicked, this, [this]() {
            this->m_optionId = this->m_allowOnce;
            this->accept();
        });
        btnRow->addWidget(btnOnce, 0);
    }

    lay->addLayout(btnRow);
}

void AiPermissionDialog::choose(const QString &kind)
{
    // '' или 'default' — то же, что «Разрешить» (кнопка по умолчанию).
    if (kind.isEmpty() || kind == QLatin1String("default") ||
        kind == QLatin1String("allow_once"))
        this->m_optionId = this->m_allowOnce;
    else if (kind == QLatin1String("allow_always"))
        this->m_optionId = this->m_allowAlways;
    else
        this->m_optionId = this->m_reject;

    if (this->m_optionId.isEmpty()) this->reject();
    else                            this->accept();
}
