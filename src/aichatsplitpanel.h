#ifndef AICHATSPLITPANEL_H
#define AICHATSPLITPANEL_H

#include <QWidget>

class QStackedWidget;
class AiChatWidget;

// Правая половина режима «3. ИИ-Ассистент»:
//   [ центральный стек (редактор/приветствие) | контейнер чата ]
// Внутри контейнера — QStackedWidget:
//   • страница 0 — пустая (будет заполнена позже);
//   • страница 1 — интерфейс чата (AiChatWidget).
class AiChatSplitPanel : public QWidget {
    Q_OBJECT

public:
    explicit AiChatSplitPanel(QWidget *parent = nullptr);

    // Контейнер правой части (внутри — QStackedWidget).
    QWidget *chatHost() const { return m_chatHost; }
    // Собственно стек страниц чата.
    QStackedWidget *stack() const { return m_stack; }
    // Интерфейс чата (страница 1; создаётся лениво при первом обращении).
    AiChatWidget *chatWidget() const;

    // Вызывается IDE: передаёт контекст активного редактора в чат
    // (path — путь файла, fullText — весь текст, selection — выделение).
    void deliverEditorContext(const QString &path, const QString &fullText,
                              const QString &selection, bool wantSelection);

signals:
    // «✕» в шапке чата — закрить режим «3. ИИ-Ассистент».
    void closeRequested();
    // «+ Add Chat» в шапке — начать новый чат (сброс на выбор агента).
    void newChatRequested();
    // Проброс сигнала из AiChatWidget: открыть окно настроек ИИ.
    void settingsRequested();
    // Проброс: чат запросил контекст редактора (wantSelection — только выделение).
    void editorContextRequested(bool wantSelection);
    // Проброс: меню вложений вот-вот откроется (обновить флаги доступности).
    void attachMenuAboutToOpen();
    // Проброс: в шапке выбран другой провайдер/агент (id агента).
    void providerSelected(const QString &agentId);

    // Этапы старта чата, проброшенные из AiChatWidget.
    void agentSelected(const QString &agentId);
    void addAgentRequested();
    void manageAgentsRequested();
    void sessionsRequested();

    // --- Чат ---
    void sendRequested(const QString &text);
    void cancelRequested();
    // Кнопка «Build» — повторить последний запрос.
    void buildRequested();
    // Комбобокс моделей — выбранная модель.
    void modelChanged(const QString &model);
    // Кнопка Plan/Build — режим агента ("plan" | "build").
    void agentModeChanged(const QString &modeKey);
    // Комбобокс «недавние сессии» — выбранная сессия.
    void recentSessionSelected(const QString &sessionId);

    // --- Сессии ---
    void sessionActivated(const QString &sessionId);
    // Корзина в строке сессии: удалить сессию (подтверждение уже получено).
    void sessionDeleteRequested(const QString &sessionId);
    void newSessionRequested(const QString &cwd);
    void newSessionInDirectoryRequested();

private:
    QWidget        *m_chatHost = nullptr;
    QStackedWidget *m_stack    = nullptr;
    mutable AiChatWidget *m_chatWidget = nullptr;
};

#endif // AICHATSPLITPANEL_H
