// notebooklspbridge.h
#ifndef NOTEBOOKLSPBRIDGE_H
#define NOTEBOOKLSPBRIDGE_H

// =========================================================================
// NotebookLspBridge — мост между кодовыми ячейками блокнота и pylsp.
//
// Проблема: pylsp (jedi/pyflakes) работает с ФАЙЛОМ, а не с набором фрагментов.
// Если отправить ему склеенный virtual_notebook.py, диагностика придёт
// строками виртуального файла — их надо разложить по ячейкам. Если же
// отправлять каждую ячейку отдельно, пропадёт контекст импортов сверху.
//
// Решение (из согласованного плана):
//   * Для КАЖДОЙ кодовой ячейки создаётся overlay-файл на диске:
//       ~/.cache/pytorch-studio/nb/<hash ноутбука>/cell_<cellId>.py
//     Содержимое = «замороженный контекст» вышестоящих ячеек + код самой
//     ячейки (см. VirtualDocumentManager::buildCellOverlay). Compatibility:
//     pylsp видит нормальный .py с общим контекстом, но диагностика по
//     верхним ячейкам приходит и в текущую ячейку — её отсекаем по
//     contextLineCount: строки ниже контекста относятся к самой ячейке.
//   * Для didOpen/didChange/didClose используется существующий lspProcess
//     Neuro_programm (через публичный sendLspNotification). Новых процессов
//     и правок в neuro_programm.cpp НЕ требуется.
//   * Обратный маппинг: при получении publishDiagnostics для overlay-файла
//     NotebookLspBridge сам находит CellWidget по cellId и применяет к нему
//     волны + плашку, а NOT применяет к обычным вкладкам.
//
// Класс намеренно НЕ знает ни NotebookDocument, ни CellWidget изнутри —
// он работает через интерфейс callbacks (см. hooks()): это позволяет
// тестировать маппинг без GUI.
// =========================================================================

#include <QHash>
#include <QSet>
#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QVector>

#include "celllinemap.h"
#include "virtualdocumentmanager.h"

class NotebookLspBridge : public QObject
{
    Q_OBJECT

public:
    explicit NotebookLspBridge(QObject *parent = nullptr);
    ~NotebookLspBridge() override;

    // Привязка к ноутбуку: путь к .ipynb. Все overlay-файлы размещаются
    // в подкаталоге, xascom-зависимом от этого пути.
    void setNotebookPath(const QString &notebookPath);
    QString notebookPath() const { return m_notebookPath; }
    QString overlayDirectory() const;

    // Ссылка на текущий SourceMap. Мост не владеет им (владелец — NotebookWidget),
    // но должен переживать rebuild.
    void setSourceMap(const VirtualDocumentManager *map);
    const VirtualDocumentManager *sourceMap() const { return m_sourceMap; }

    // Гарантирует, что каталог overlay создан. Возвращает false при ошибке
    // (например, read-only FS) — в этом случае диагностика будет работать
    // только по виртуальному файлу, но без изоляции по ячейкам.
    bool ensureOverlayDirectory();

    // --- didOpen / didChange / didClose -----------------------------------
    // Открыть ВСЕ кодовые ячейки в pylsp (при открытии ноутбука).
    void openAllCells();

    // Уведомить об изменении конкретной ячейки (didChange). Пишет новое
    // содержимое overlay-файла и отправляет содержимое целиком (full sync).
    void cellChanged(const QString &cellId);

    // Ячейка добавлена/удалена/сменила тип — полная пересинхронизация списка
    // открытых документов (закрыть исчезнувшие, открыть новые).
    void resyncOpenDocuments();

    // Закрыть все overlay-документы и удалить каталог (при закрытии ноутбука).
    void closeAllCells();

    // --- Обработка диагностик ---------------------------------------------
    // Применяет publishDiagnostics для overlay-файла. Возвращает true, если
    // URI принадлежит нам (в этом случае вызывающий НЕ должен обрабатывать
    // диагностику по обычному пути).
    bool handlePublishDiagnostics(const QString &uri, const QJsonArray &diagnostics);

    // Приводка (cellId, localLine) → реальная строка ячейки для диагностики.
    struct CellDiagnostic {
        int     line = 0;        // 0-based строка внутри ячейки
        int     startChar = 0;
        int     endChar = 0;
        int     severity = 1;    // 1 = ошибка, 2 = предупреждение
        bool    isStyle = false; // PEP8-слой: серый, скрыт по умолчанию
        QString message;
        QString code;
        QString source;          // pyflakes / pycodestyle / ...
    };
    // Чистая функция для тестов: разбирает диагностику виртуальной строки
    // overlay с учётом contextLineCount. Возвращает false, если строка в
    // контексте (лежит выше самой ячейки).
    static bool mapOverlayLine(int overlayLine, int contextLineCount,
                               int *localLine);

    // Показывать ли слой стиля (меню «Отображение → Проверять стиль PEP8»).
    // При выключенном флаге PEP8-коды отбрасываются ещё до маппинга, поэтому
    // не попадают ни в волны, ни в счётчики пилюль.
    void setStyleEnabled(bool on);

    // Диагностики ячейки как они есть в последнем publishDiagnostics (уже
    // смапленные на строки ячейки, со стилем и без него — решение о показе
    // принимается при отдаче). Нужны, чтобы смена слоя стиля пересчитывалась
    // локально, не дёргая pylsp.
    QVector<CellDiagnostic> diagnosticsFor(const QString &cellId) const;
    bool isStyleEnabled() const { return m_styleEnabled; }

    // Пересчитать показ ячейки под текущий флаг стиля и отдать то, что
    // должно быть нарисовано. Сигнал diagnosticsRefreshed сообщает виджету,
    // что надо идти в diagnosticsFor() — он НЕ перестраивает карточки
    // (см. useStableCellLook()), иначе редактор ячейки пересоздавался бы
    // и стилевые волны терялись вместе с ним.
    void refreshCellDisplay(const QString &cellId);

    // Итог диагностик по конкретной ячейке (для плашки).
    struct CellVerdict {
        int errors = 0;
        int warnings = 0;
        int infos = 0;          // уровень 3: «информация»
        int hints = 0;          // уровень 4: «подсказка»
        int styles = 0;         // PEP8-слой (не входит в errors/warnings)
        QString firstMessage;
        QString firstCode;      // «E0602» — для бейджа в шапке карточки
        int firstLine = -1;
        // Уровень САМОЙ важной проблемы в ячейке (1 ошибка > 2 предупреждение
        // > 3 информация > 4 подсказка). По нему карточка красит плашку,
        // бейдж и точку в шапке.
        int firstSeverity = 1;

        // ВСЕ проблемы ячейки, а не только первая: под карточкой они
        // показываются столбиком, и человеку нужен весь список, а не
        // «что-нибудь одно». PEP8-слой (isStyle) сюда не попадает —
        // отдельный фильтр выше по коду.
        struct Item {
            int line = 0;        // 1-based строка в ячейке
            int severity = 1;
            QString code;
            QString message;
        };
        QVector<Item> items;
    };
    CellVerdict verdictFor(const QString &cellId) const;
    void clearVerdicts();

    // Путь overlay-файла ячейки (для отладки/тестов).
    QString overlayPathFor(const QString &cellId) const;

    // Является ли путь overlay-файлом ячейки ЛЮБОГО блокнота (по расположению
    // в кэш-каталоге). Нужно главному окну, чтобы не класть диагностику
    // overlay в общий кэш и не засорять статусбар/таблицу проблем.
    static bool isOverlayPath(const QString &path);

signals:
    // Диагностика ячейки обновилась.
    // cellId — id ячейки; diagnostics — уже перемапленные строки внутри ячейки.
    void cellDiagnosticsReady(const QString &cellId,
                             const QVector<CellDiagnostic> &diagnostics);
    // Сводный вердикт по ячейке (для плашки/гуттера).
    // firstSeverity — уровень самой важной проблемы (1..4), см. CellVerdict.
    void cellVerdictChanged(const QString &cellId, int errors, int warnings,
                            const QString &firstMessage, int firstLine1Based,
                            const QString &firstCode, int firstSeverity);
    // Полный список проблем ячейки (для столбика под карточкой).
    // Отдельно от вердикта: карточке нужны ВСЕ строки, а не только первая.
    void cellProblemsChanged(const QString &cellId,
                             const QVector<CellVerdict::Item> &items);
    // Слой стиля переключили: волны надо применить заново из diagnosticsFor().
    void diagnosticsRefreshed(const QString &cellId);

private:
    bool writeOverlay(const QString &cellId, const QString &text);
    QString overlayUri(const QString &cellId) const;
    bool isOverlayUri(const QString &path) const;
    QString cellIdFromOverlayPath(const QString &path) const;
    QString overlayHashForPath(const QString &notebookPath) const;

    bool    m_styleEnabled = false;   // слой стиля выключен по умолчанию
    QString m_notebookPath;
    QString m_overlayDir;
    const VirtualDocumentManager *m_sourceMap = nullptr;

    // Уже отправленные didOpen'ы (cellId → true); нужны, чтобы не дублировать.
    QSet<QString> m_openedCells;
    // Версии документов для didChange (LSP требует монотонного роста).
    QHash<QString, int> m_cellVersions;
    // Кэш перемапленных диагностик по ячейкам (для verdictFor).
    QHash<QString, QVector<CellDiagnostic>> m_diagnostics;
};

#endif // NOTEBOOKLSPBRIDGE_H
