// notebooklspbridge.cpp
#include "notebooklspbridge.h"
#include "celllinemap.h"
#include "notebookdiagnosticfilter.h"
#include "pyflakescodes.h"

#include "neuro_programm.h"

#include <QDebug>

#include <algorithm>

#include <QCryptographicHash>
#include <QSet>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QDirIterator>

// ---------------------------------------------------------------------------
// Вспомогательные функции
// ---------------------------------------------------------------------------
namespace {

// Короткий стабильный хэш пути — имя подкаталога overlay.
QString shortHash(const QString &text)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha1)
            .toHex()
            .left(16));
}

int countLines(const QString &text)
{
    if (text.isEmpty())
        return 0;
    int n = 1;
    for (const QChar ch : text)
        if (ch == QLatin1Char('\n'))
            ++n;
    if (text.endsWith(QLatin1Char('\n')))
        --n;
    return qMax(0, n);
}

} // namespace

// ---------------------------------------------------------------------------
// Конструктор/деструктор
// ---------------------------------------------------------------------------
NotebookLspBridge::NotebookLspBridge(QObject *parent)
    : QObject(parent)
{
}

NotebookLspBridge::~NotebookLspBridge()
{
    // При уничтожении закрываем документы, чтобы pylsp не держал мёртвые URI.
    // Не вызываем closeAllCells() целиком (там удаление каталога) — только
    // didClose, потому что каталог может ещё быть нужен при повторном открытии
    // (NotebookWidget решает этот вопрос сам через closeAllCells()).
    if (!m_openedCells.isEmpty() && Neuro_programm::self) {
        for (const QString &cellId : std::as_const(m_openedCells)) {
            QJsonObject td;
            td.insert(QStringLiteral("uri"), overlayUri(cellId));
            QJsonObject params;
            params.insert(QStringLiteral("textDocument"), td);
            Neuro_programm::self->sendLspNotification(
                QStringLiteral("textDocument/didClose"), params);
        }
        m_openedCells.clear();
    }
}

// ---------------------------------------------------------------------------
// Пути и каталоги
// ---------------------------------------------------------------------------
QString NotebookLspBridge::overlayHashForPath(const QString &notebookPath) const
{
    const QString canonical = QFileInfo(notebookPath).canonicalFilePath();
    return shortHash(canonical.isEmpty() ? notebookPath : canonical);
}

void NotebookLspBridge::setNotebookPath(const QString &notebookPath)
{
    if (m_notebookPath == notebookPath)
        return;
    // Смена ноутбука — старые документы закрываем.
    if (!m_notebookPath.isEmpty())
        closeAllCells();
    m_notebookPath = notebookPath;
    m_overlayDir = notebookPath.isEmpty()
                       ? QString()
                       : QDir(QStandardPaths::writableLocation(
                                  QStandardPaths::CacheLocation))
                                 .filePath(QStringLiteral("nb/%1")
                                               .arg(overlayHashForPath(notebookPath)));
    Q_UNUSED(m_overlayDir);
}

QString NotebookLspBridge::overlayDirectory() const
{
    if (m_notebookPath.isEmpty())
        return QString();
    return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
        .filePath(QStringLiteral("nb/%1").arg(overlayHashForPath(m_notebookPath)));
}

bool NotebookLspBridge::ensureOverlayDirectory()
{
    const QString dir = overlayDirectory();
    if (dir.isEmpty())
        return false;
    QDir d;
    if (!d.mkpath(dir)) {
        qWarning() << "[NB-LSP] Не удалось создать каталог overlay:" << dir;
        return false;
    }
    m_overlayDir = dir;
    return true;
}

QString NotebookLspBridge::overlayPathFor(const QString &cellId) const
{
    if (m_overlayDir.isEmpty() || cellId.isEmpty())
        return QString();
    // cellId уже санитизирован ([A-Za-z0-9_-]) в NotebookDocument.
    return QDir(m_overlayDir).filePath(QStringLiteral("cell_%1.py").arg(cellId));
}

bool NotebookLspBridge::isOverlayPath(const QString &path)
{
    if (path.isEmpty())
        return false;
    // Формат: <CacheLocation>/nb/<hash>/cell_<id>.py
    // CacheLocation уже содержит имя приложения (~/.cache/elf/pytorch-studio).
    static const QRegularExpression rx(
        QStringLiteral("[/\\\\]nb[/\\\\][0-9a-f]{8,}"
                       "[/\\\\]cell_[^/\\\\]+\\.py$"));
    return rx.match(QDir::fromNativeSeparators(path)).hasMatch();
}

QString NotebookLspBridge::overlayUri(const QString &cellId) const
{
    const QString path = overlayPathFor(cellId);
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString();
}

bool NotebookLspBridge::isOverlayUri(const QString &path) const
{
    if (m_overlayDir.isEmpty() || path.isEmpty())
        return false;
    // Проверяем, что файл лежит именно в нашем overlay-каталоге, а не
    // в произвольном месте с похожим именем.
    const QString canonicalDir = QFileInfo(m_overlayDir).canonicalFilePath();
    const QString canonicalFile = QFileInfo(path).canonicalFilePath();
    if (canonicalDir.isEmpty())
        return false;
    return canonicalFile.startsWith(canonicalDir + QLatin1Char('/'));
}

QString NotebookLspBridge::cellIdFromOverlayPath(const QString &path) const
{
    static const QRegularExpression rx(QStringLiteral("^cell_(.+)\\.py$"));
    const QRegularExpressionMatch m = rx.match(QFileInfo(path).fileName());
    return m.hasMatch() ? m.captured(1) : QString();
}

// ---------------------------------------------------------------------------
// Запись overlay-файла
// ---------------------------------------------------------------------------
bool NotebookLspBridge::writeOverlay(const QString &cellId, const QString &text)
{
    const QString path = overlayPathFor(cellId);
    if (path.isEmpty())
        return false;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "[NB-LSP] Не удалось записать overlay:" << path
                   << file.errorString();
        return false;
    }
    file.write(text.toUtf8());
    file.close();
    return true;
}

// ---------------------------------------------------------------------------
// didOpen / didChange / didClose
// ---------------------------------------------------------------------------
QVector<NotebookLspBridge::CellDiagnostic>
NotebookLspBridge::diagnosticsFor(const QString &cellId) const
{
    // Отдаём то, что соответствует ТЕКУЩЕМУ флагу стиля. Диагностики могли
    // прийти, когда слой был выключен (тогда стилевых записей в кэше нет) —
    // повторно фильтровать нечего, вернём как есть.
    const QVector<CellDiagnostic> raw = m_diagnostics.value(cellId);
    if (m_styleEnabled)
        return raw;   // кэш уже содержит и стиль (см. handlePublishDiagnostics)

    QVector<CellDiagnostic> shown;
    shown.reserve(raw.size());
    for (const CellDiagnostic &cd : raw) {
        if (cd.isStyle)
            continue;
        shown.append(cd);
    }
    return shown;
}

void NotebookLspBridge::refreshCellDisplay(const QString &cellId)
{
    if (!m_diagnostics.contains(cellId))
        return;
    emit diagnosticsRefreshed(cellId);
}

void NotebookLspBridge::setStyleEnabled(bool on)
{
    m_styleEnabled = on;
}

void NotebookLspBridge::setSourceMap(const VirtualDocumentManager *map)
{
    m_sourceMap = map;
}

void NotebookLspBridge::openAllCells()
{
    if (!m_sourceMap || m_notebookPath.isEmpty())
        return;
    if (!ensureOverlayDirectory()) {
        qWarning() << "[NB-LSP] Overlay-каталог недоступен — диагностика по ячейкам "
                      "не будет работать";
        return;
    }

    for (const CellRange &range : m_sourceMap->ranges()) {
        if (range.markerLine < 0)
            continue;   // markdown/yaml не в LSP
        if (m_openedCells.contains(range.cellId))
            continue;

        const auto overlay = m_sourceMap->buildCellOverlay(range.cellIndex);
        if (!overlay.valid)
            continue;

        if (!writeOverlay(range.cellId, overlay.text))
            continue;

        const QString uri = overlayUri(range.cellId);
        if (uri.isEmpty())
            continue;

        m_cellVersions[range.cellId] = 1;

        QJsonObject td;
        td.insert(QStringLiteral("uri"), uri);
        td.insert(QStringLiteral("languageId"), QStringLiteral("python"));
        td.insert(QStringLiteral("version"), 1);
        td.insert(QStringLiteral("text"), overlay.text);

        QJsonObject params;
        params.insert(QStringLiteral("textDocument"), td);

        if (Neuro_programm::self) {
            Neuro_programm::self->sendLspNotification(
                QStringLiteral("textDocument/didOpen"), params);
        }
        m_openedCells.insert(range.cellId);

        qInfo() << "[NB-LSP] didOpen ячейки" << range.cellId << "→" << uri;
    }
}

void NotebookLspBridge::cellChanged(const QString &cellId)
{
    if (!m_sourceMap || cellId.isEmpty())
        return;
    if (!m_openedCells.contains(cellId)) {
        // Ячейка не была открыта (добавлена позже) — открываем целиком.
        resyncOpenDocuments();
        return;
    }

    const int index = m_sourceMap->ranges().isEmpty()
                          ? -1
                          : [&]() {
                                for (const CellRange &r : m_sourceMap->ranges())
                                    if (r.cellId == cellId)
                                        return r.cellIndex;
                                return -1;
                            }();
    if (index < 0)
        return;

    const auto overlay = m_sourceMap->buildCellOverlay(index);
    if (!overlay.valid)
        return;

    if (!writeOverlay(cellId, overlay.text))
        return;

    const int nextVersion = ++m_cellVersions[cellId];

    QJsonObject identifier;
    identifier.insert(QStringLiteral("uri"), overlayUri(cellId));
    identifier.insert(QStringLiteral("version"), nextVersion);

    QJsonObject change;
    change.insert(QStringLiteral("text"), overlay.text);

    QJsonArray changes;
    changes.append(change);

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), identifier);
    params.insert(QStringLiteral("contentChanges"), changes);

    if (Neuro_programm::self) {
        Neuro_programm::self->sendLspNotification(
            QStringLiteral("textDocument/didChange"), params);
    }
}

void NotebookLspBridge::resyncOpenDocuments()
{
    if (!m_sourceMap)
        return;

    // Собираем актуальный список кодовых ячеек (по cellId).
    QSet<QString> current;
    for (const CellRange &r : m_sourceMap->ranges())
        if (r.markerLine >= 0)
            current.insert(r.cellId);

    // 1) Закрываем документы, которых больше нет.
    const QSet<QString> opened = m_openedCells;
    for (const QString &cellId : opened) {
        if (current.contains(cellId))
            continue;

        QJsonObject td;
        td.insert(QStringLiteral("uri"), overlayUri(cellId));
        QJsonObject params;
        params.insert(QStringLiteral("textDocument"), td);
        if (Neuro_programm::self) {
            Neuro_programm::self->sendLspNotification(
                QStringLiteral("textDocument/didClose"), params);
        }
        m_openedCells.remove(cellId);
        m_cellVersions.remove(cellId);
        m_diagnostics.remove(cellId);
        const QString path = overlayPathFor(cellId);
        if (!path.isEmpty())
            QFile::remove(path);
    }

    // 2) Открываем новые и обновляем существующие (содержимое могло измениться
    //    из-за сдвига маркеров после вставки/удаления верхней ячейки).
    //    openAllCells() идемпотентен: уже открытые ячейки пропускает.
    for (const QString &cellId : std::as_const(current)) {
        if (m_openedCells.contains(cellId))
            cellChanged(cellId);
    }
    openAllCells();
}

void NotebookLspBridge::closeAllCells()
{
    if (Neuro_programm::self) {
        for (const QString &cellId : std::as_const(m_openedCells)) {
            QJsonObject td;
            td.insert(QStringLiteral("uri"), overlayUri(cellId));
            QJsonObject params;
            params.insert(QStringLiteral("textDocument"), td);
            Neuro_programm::self->sendLspNotification(
                QStringLiteral("textDocument/didClose"), params);
        }
    }
    m_openedCells.clear();
    m_cellVersions.clear();
    m_diagnostics.clear();

    // Удаляем кэш-каталог, чтобы не копить мусор. Если ноутбук снова откроют,
    // overlay-файлы создадутся заново.
    const QString dir = overlayDirectory();
    if (!dir.isEmpty()) {
        QDir d(dir);
        d.removeRecursively();
    }
    m_overlayDir.clear();
}

// ---------------------------------------------------------------------------
// Обратный маппинг диагностик
// ---------------------------------------------------------------------------
bool NotebookLspBridge::mapOverlayLine(int overlayLine, int contextLineCount,
                                       int *localLine)
{
    return CellLineMap::overlayLineToLocal(overlayLine, contextLineCount, localLine);
}

bool NotebookLspBridge::handlePublishDiagnostics(const QString &uri,
                                                 const QJsonArray &diagnostics)
{
    if (uri.isEmpty() || !m_sourceMap)
        return false;

    const QString path = QUrl(uri).toLocalFile();
    if (!isOverlayUri(path))
        return false;

    const QString cellId = cellIdFromOverlayPath(path);
    if (cellId.isEmpty())
        return false;

    // Находим диапазон ячейки в SourceMap, чтобы узнать contextLineCount.
    const CellRange *range = nullptr;
    for (const CellRange &r : m_sourceMap->ranges()) {
        if (r.cellId == cellId) {
            range = &r;
            break;
        }
    }
    if (!range || range->markerLine < 0)
        return false;

    const auto overlay = m_sourceMap->buildCellOverlay(range->cellIndex);
    if (!overlay.valid)
        return false;

    QVector<CellDiagnostic> mapped;   // то, что показываем при текущем флаге
    QVector<CellDiagnostic> rawAll;   // то же + стиль: для повторного фильтра
    mapped.reserve(diagnostics.size());
    rawAll.reserve(diagnostics.size());
    int errors = 0;
    int warnings = 0;
    int styles = 0;
    QString firstMessage;
    QString firstCode;      // «E0602» — для бейджа в шапке карточки
    int firstLine = -1;
    int firstSeverity = 99; // уровень самой важной проблемы

    // Дедупликация: pyflakes и pycodestyle присылают НЕКОТОРЫЕ записи дважды
    // (W291/W293 одним текстом), а главное окно раньше разбирало один пакет
    // дважды. Ключ — всё, что видит пользователь; разные сообщения на одной
    // строке (например E501 и E261) остаются оба.
    QSet<QString> seen;

    for (const QJsonValue &v : diagnostics) {
        if (!v.isObject())
            continue;
        const QJsonObject diag = v.toObject();
        const QJsonObject rng = diag.value(QStringLiteral("range")).toObject();
        const QJsonObject start = rng.value(QStringLiteral("start")).toObject();
        const QJsonObject end = rng.value(QStringLiteral("end")).toObject();

        const int overlayStartLine = start.value(QStringLiteral("line")).toInt(0);
        int localLine = -1;
        if (!mapOverlayLine(overlayStartLine, overlay.contextLineCount, &localLine))
            continue;   // диагностика про код в верхних ячейках — не в этой

        CellDiagnostic cd;
        cd.line = localLine;
        cd.startChar = start.value(QStringLiteral("character")).toInt(0);
        cd.endChar = end.value(QStringLiteral("character")).toInt(cd.startChar + 1);
        cd.severity = diag.value(QStringLiteral("severity")).toInt(1);
        cd.message = diag.value(QStringLiteral("message")).toString();
        cd.source = diag.value(QStringLiteral("source")).toString();
        const QJsonValue codeVal = diag.value(QStringLiteral("code"));
        cd.code = codeVal.isString() ? codeVal.toString()
                                     : codeVal.toVariant().toString();

        // Классификация для блокнота (см. notebookdiagnosticfilter.h):
        // PEP8-слой — отдельно, E402 — артефакт склейки ячеек.
        //
        // ВАЖНО: pylsp присылает код НЕ в поле "code", а только текстом
        // сообщения («E501 line too long…», source=pycodestyle). Поле "code"
        // у него пустое, поэтому классифицировать по нему нельзя — вытаскиваем
        // код из начала сообщения. Иначе весь стиль проходит как «логика».
        QString codeFromMessage;
        {
            static const QRegularExpression rx(
                QStringLiteral("\\b([EWF]\\d{2,4})\\b"));
            const QRegularExpressionMatch m = rx.match(cd.message);
            if (m.hasMatch())
                codeFromMessage = m.captured(1);
        }
        if (cd.code.isEmpty())
            cd.code = codeFromMessage;
        // pyflakes не присылает код вообще: «'pandas as pd' imported but
        // unused» — это W0611. Без этого бейдж над ячейкой оставался без
        // кода, и человек не знал, какое правило нарушено.
        if (cd.code.isEmpty())
            cd.code = PyflakesCodes::codeForMessage(cd.message);

        // Классификация считается ДЛЯ ВЫКЛЮЧЕННОГО стиля: кэш хранит и стиль,
        // и логику, а решение о показе принимается в diagnosticsFor() по
        // текущему флагу. Иначе стиль терялся бы как «Drop», и включение
        // галочки после прихода диагностики не показывало бы ничего.
        const NotebookDiagnosticFilter::Verdict verdict =
            NotebookDiagnosticFilter::classify(cd.code, cd.severity, true);
        if (verdict == NotebookDiagnosticFilter::Verdict::Drop)
            continue;   // артефакт блокнота (E402) — в кэш не кладём
        cd.isStyle = (verdict == NotebookDiagnosticFilter::Verdict::Style);

        const QString key = QStringLiteral("%1|%2|%3|%4|%5|%6")
                                .arg(cd.severity)
                                .arg(cd.code)
                                .arg(cd.line)
                                .arg(cd.startChar)
                                .arg(cd.endChar)
                                .arg(cd.message);
        if (seen.contains(key))
            continue;
        seen.insert(key);

        // В кэш (rawAll) кладём всё, что пережило артефакт-фильтр, включая
        // стиль: при включении галочки покажем его без похода в pylsp.
        rawAll.append(cd);
        if (cd.isStyle && !m_styleEnabled)
            continue;   // сейчас стиль скрыт — ни в волны, ни в пилюли
        mapped.append(cd);

        if (cd.isStyle) {
            ++styles;
            continue;   // стиль не идёт ни в пилюли, ни в плашку
        }
        if (cd.severity == 1) ++errors;
        else if (cd.severity == 2) ++warnings;
        // «Первая» проблема — самая важная, а не самая ранняя: ошибка важнее
        // предупреждения, даже если стоит ниже по тексту.
        if (firstLine < 0 || cd.severity < firstSeverity) {
            firstLine = cd.line;
            firstMessage = cd.message;
            firstCode = cd.code;
            firstSeverity = cd.severity;
        }
    }

    m_diagnostics[cellId] = rawAll;
    Q_UNUSED(styles);
    emit cellDiagnosticsReady(cellId, mapped);
    emit cellVerdictChanged(cellId, errors, warnings, firstMessage, firstLine + 1,
                            firstCode, firstLine < 0 ? 1 : firstSeverity);
    // Полный список — тем же проходом, без повторного разбора диагностик.
    emit cellProblemsChanged(cellId, verdictFor(cellId).items);
    return true;
}

NotebookLspBridge::CellVerdict NotebookLspBridge::verdictFor(const QString &cellId) const
{
    CellVerdict verdict;
    const auto it = m_diagnostics.constFind(cellId);
    if (it == m_diagnostics.constEnd())
        return verdict;

    int best = 99;
    for (const CellDiagnostic &cd : it.value()) {
        if (cd.isStyle) {
            ++verdict.styles;
            continue;
        }
        if (cd.severity == 1) ++verdict.errors;
        else if (cd.severity == 2) ++verdict.warnings;
        else if (cd.severity == 3) ++verdict.infos;
        else ++verdict.hints;
        // Каждую проблему — в общий список: карточка покажет их столбиком.
        verdict.items.append({ cd.line + 1, cd.severity, cd.code, cd.message });
        if (verdict.firstLine < 0 || cd.severity < best) {
            best = cd.severity;
            verdict.firstSeverity = cd.severity;
            verdict.firstLine = cd.line + 1;
            verdict.firstMessage = cd.message;
            verdict.firstCode = cd.code;
        }
    }
    // Сверху — самые важные, внутри уровня — в порядке строк: читается
    // как список проблем, а не как случайный набор от сервера.
    std::sort(verdict.items.begin(), verdict.items.end(),
              [](const CellVerdict::Item &a, const CellVerdict::Item &b) {
                  if (a.severity != b.severity)
                      return a.severity < b.severity;
                  return a.line < b.line;
              });
    return verdict;
}

void NotebookLspBridge::clearVerdicts()
{
    m_diagnostics.clear();
}
