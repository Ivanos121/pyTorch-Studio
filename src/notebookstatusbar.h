// notebookstatusbar.h
#ifndef NOTEBOOKSTATUSBAR_H
#define NOTEBOOKSTATUSBAR_H

// =========================================================================
// Третья строка общего заголовка блокнота:
//
//     Python 3.14.10  ·  CPU: активен
//     Python 3.14.10  ·  GPU: активен (NVIDIA RTX A4000)
//
// Зачем отдельная строка: раньше версия Python пряталась в бейдже ядра
// («Python 3 · Готово») — захардкоженная «3», которая ничего не говорила
// о настоящем интерпретаторе проекта. Теперь бейдж сообщает только
// СОСТОЯНИЕ («Готово», «Выполняется»), а факты о среде живут здесь.
//
// Правило про устройство (заказчик): «делай код универсальным, если только
// CPU — так и пиши, если есть видюха — GPU и её марка».
// Поэтому вердикт берётся ТОЛЬКО из torch.cuda.is_available():
//   * True  -> «GPU: активен (<torch.cuda.get_device_name(0)>)»;
//   * False -> «CPU: активен» (даже если в системе воткнут дискретный
//     адаптер: без работающего драйвера и сборки torch он не поедет).
// Проверено на практике: nvidia-smi может существовать в /usr/bin и при
// этом не отвечать (нет драйвера) — наличие файла ничего не доказывает.
//
// Стоимость: импорт torch — 1–2 с, поэтому запрос идёт в фоне, а UI
// показывает «Python X · определение устройства…» и заменяет текст по
// готовности. Результат кэшируется на процесс и на конкретный python:
// переключение вкладок блокнотов не запускает проверку заново.
// =========================================================================

#include <QMetaType>
#include <QString>
#include <QWidget>

class QFrame;
class QLabel;

// Результат определения среды. Отдельная структура, чтобы логика
// проверялась тестами без виджета и без реального torch.
struct EnvironmentInfo
{
    QString pythonVersion;   // «3.14.10» или пусто, если узнать не удалось
    QString deviceText;      // «CPU: активен» / «GPU: активен (NVIDIA RTX A4000)»
    bool gpuActive = false;

    // Готовая подпись строки. Отдельной функцией — тестируется без GUI.
    QString summary() const;
    bool isValid() const { return !pythonVersion.isEmpty() || !deviceText.isEmpty(); }
};

Q_DECLARE_METATYPE(EnvironmentInfo)

class NotebookStatusBar : public QWidget
{
    Q_OBJECT

public:
    explicit NotebookStatusBar(QWidget *parent = nullptr);

    // Интерпретатор, которым будет исполняться код. Пустой — «python3» из PATH.
    void setPythonPath(const QString &pythonPath);
    QString pythonPath() const { return m_pythonPath; }

    // Текст, который сейчас виден (для тестов).
    QString text() const;

    // Применить готовый результат (для тестов и повторной отрисовки).
    void applyForTest(const EnvironmentInfo &info) { apply(info); }

    // Определить среду прямо сейчас, синхронно. Тесты и «обновить».
    EnvironmentInfo detect(const QString &pythonPath);

    // Кэш на процесс: один и тот же python не опрашивается дважды.
    // Ключ — путь; значение — уже посчитанная среда.
    static EnvironmentInfo cachedFor(const QString &pythonPath);
    static void rememberFor(const QString &pythonPath, const EnvironmentInfo &info);
    static void clearCache();

private:
    void refreshAsync();
    void apply(const EnvironmentInfo &info);

    QLabel *m_label = nullptr;
    // Линия по нижнему краю строки (отбивает заголовок от ячеек).
    QFrame *m_bottomLine = nullptr;
    QString m_pythonPath;
};

#endif // NOTEBOOKSTATUSBAR_H
