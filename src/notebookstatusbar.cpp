// notebookstatusbar.cpp
#include "notebookstatusbar.h"

#include "uimetrics.h"

#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// Кэш «путь к python -> среда». Живёт всё время работы приложения:
// переключение вкладок не должно заново загружать torch (это 1–2 с).
QHash<QString, EnvironmentInfo> &cache()
{
    static QHash<QString, EnvironmentInfo> store;
    return store;
}

// Скрипт вердикта. Единственный источник правды об устройстве — torch:
// наличие nvidia-smi/железа без драйвера не означает рабочую CUDA.
const char *kProbeScript = R"PY(
import sys
version = "%d.%d.%d" % (sys.version_info.major,
                        sys.version_info.minor,
                        sys.version_info.micro)
device = "CPU: активен"
gpu = "0"
try:
    import torch
    if torch.cuda.is_available():
        name = torch.cuda.get_device_name(0)
        device = "GPU: активен (%s)" % name
        gpu = "1"
except Exception:
    pass
print("VERSION\t" + version)
print("DEVICE\t" + device)
print("GPU\t" + gpu)
)PY";

} // namespace

QString EnvironmentInfo::summary() const
{
    QStringList parts;
    if (!pythonVersion.isEmpty())
        parts << QStringLiteral("Python %1").arg(pythonVersion);
    if (!deviceText.isEmpty())
        parts << deviceText;
    return parts.join(QStringLiteral("  ·  "));
}

// ---------------------------------------------------------------------------

NotebookStatusBar::NotebookStatusBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("NotebookStatusBar"));
    // Высота ровно как у двух верхних рядов шапки: третья строка — часть
    // одного заголовка, а не «приписка» снизу. Заказчик: «выровнять её по
    // высоте с остальными двумя».
    setFixedHeight(UiMetrics::kControlHeight);

    // Вертикальная раскладка: строка текста, под ней — линия.
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);

    auto *row = new QHBoxLayout();
    row->setContentsMargins(8, 0, 8, 0);
    row->setSpacing(UiMetrics::kRowSpacing);
    column->addLayout(row, 1);

    // Тонкая линия по нижнему краю строки — та же, что отделяет шапку
    // карточки от её тела (#eceff1). Отбивает заголовок блокнота от полотна
    // с ячейками, чтобы карточки не «прилипали» к строке среды.
    m_bottomLine = new QFrame(this);
    m_bottomLine->setObjectName(QStringLiteral("NotebookStatusBarLine"));
    m_bottomLine->setFrameShape(QFrame::NoFrame);
    m_bottomLine->setFixedHeight(1);
    m_bottomLine->setStyleSheet(QStringLiteral("background:#eceff1;"));
    column->addWidget(m_bottomLine);

    m_label = new QLabel(this);
    m_label->setObjectName(QStringLiteral("NotebookEnvironment"));
    m_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // Вторичный текст: это справка о среде, а не действие.
    m_label->setStyleSheet(QStringLiteral("color:#5f6368; font-size:11px;"));
    m_label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    row->addWidget(m_label, 1, Qt::AlignVCenter);
}

QString NotebookStatusBar::text() const
{
    return m_label ? m_label->text() : QString();
}

void NotebookStatusBar::apply(const EnvironmentInfo &info)
{
    if (!m_label || !info.isValid())
        return;
    m_label->setText(info.summary());
    // Полная подпись в подсказке: строка может обрезаться в узком окне.
    m_label->setToolTip(info.summary());
}

void NotebookStatusBar::setPythonPath(const QString &pythonPath)
{
    if (m_pythonPath == pythonPath)
        return;
    m_pythonPath = pythonPath.trimmed();
    refreshAsync();
}

EnvironmentInfo NotebookStatusBar::detect(const QString &pythonPath)
{
    EnvironmentInfo info;

    QString program = pythonPath.trimmed();
    if (program.isEmpty())
        program = QStringLiteral("python3");
    else if (program.contains(QLatin1Char('/')) && !QFileInfo(program).isExecutable())
        program = QStringLiteral("python3");

    QProcess process;
    process.setProgram(program);
    // -I: изолированный режим — не подхватывать sitecustomize пользователя,
    // который мог бы напечатать лишнее в stdout и сломать разбор.
    process.setArguments({ QStringLiteral("-I"), QStringLiteral("-c"),
                           QString::fromUtf8(kProbeScript) });
    process.start();

    // Быстрый отказ: интерпретатора нет — сообщать нечего.
    if (!process.waitForStarted(4000)) {
        info.deviceText = QStringLiteral("CPU: активен");
        return info;
    }
    // Импорт torch холодный — до 2 с. Дальше ждать смысла нет: покажем
    // то, что успели (как минимум версию), и не задержим окно.
    if (!process.waitForFinished(8000)) {
        process.kill();
        process.waitForFinished(200);
    }

    const QString out = QString::fromUtf8(process.readAllStandardOutput());
    for (const QString &line : out.split(QLatin1Char('\n'))) {
        const int tab = line.indexOf(QLatin1Char('\t'));
        if (tab < 0)
            continue;
        const QString tag = line.left(tab);
        const QString value = line.mid(tab + 1).trimmed();
        if (tag == QLatin1String("VERSION"))
            info.pythonVersion = value;
        else if (tag == QLatin1String("DEVICE"))
            info.deviceText = value;
        else if (tag == QLatin1String("GPU"))
            info.gpuActive = (value == QLatin1String("1"));
    }
    // Ничего не разобрали — это не повод молчать: устройство неизвестно,
    // но CPU работает всегда.
    if (info.deviceText.isEmpty())
        info.deviceText = QStringLiteral("CPU: активен");
    return info;
}

EnvironmentInfo NotebookStatusBar::cachedFor(const QString &pythonPath)
{
    return cache().value(pythonPath);
}

void NotebookStatusBar::rememberFor(const QString &pythonPath, const EnvironmentInfo &info)
{
    if (!pythonPath.isEmpty() && info.isValid())
        cache().insert(pythonPath, info);
}

void NotebookStatusBar::clearCache()
{
    cache().clear();
}

void NotebookStatusBar::refreshAsync()
{
    if (!m_label)
        return;

    // Пока идёт опрос — честно сообщаем, что показывать ещё нечего.
    m_label->setText(tr("Python · определение устройства…"));
    m_label->setToolTip(QString());

    const QString path = m_pythonPath;

    // Уже опрашивали — показываем мгновенно, без процесса.
    if (const EnvironmentInfo known = cachedFor(path); known.isValid()) {
        apply(known);
        return;
    }

    // Запрос синхронный, но идёт из таймера, а не из paint/конструктора:
    // окно успевает отрисоваться до того, как начнётся импорт torch.
    // Небольшая задержка вдобавок склеивает быстрый переход по вкладкам
    // в один опрос, а не в N.
    QPointer<NotebookStatusBar> self(this);
    QTimer::singleShot(0, this, [self, path]() {
        if (!self)
            return;
        const EnvironmentInfo info = self->detect(path);
        NotebookStatusBar::rememberFor(path, info);
        // Пока шёл опрос, пользователь мог переключить интерпретатор —
        // устаревший результат не применяем.
        if (self->m_pythonPath == path)
            self->apply(info);
    });
}
