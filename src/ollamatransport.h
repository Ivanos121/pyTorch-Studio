#ifndef OLLAMATRANSPORT_H
#define OLLAMATRANSPORT_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <functional>

class QTimer;

class QNetworkReply;

// ---------------------------------------------------------------------------
//  OllamaTransport — HTTP-клиент локального Ollama (/api/chat).
//
//  Зачем отдельный класс, а не LocalAiManager: там стрим заточен под
//  «вставить код в редактор» (сигнал codeGenerated) и жизнь процесса сервера.
//  Чату нужен нейтральный поток текста, как у AcpTransport:
//  ├── start()          → проверка /api/version (агент «готов»)
//  ├── listModels()     → /api/tags
//  ├── prompt()         → /api/chat со stream=true (NDJSON поток)
//  ├── cancel()         → abort текущего QNetworkReply
//  └── isModelLoadedAsync()  → /api/ps (не грузим модель молча)
//      (проверка асинхронная: синхронный wait в GUI-потоке подвешивал UI)
//
//  Сигналы повторяют AcpTransport настолько, насколько это нужно контроллеру:
//  ready / logLine / errorOccurred / updateReceived / promptFinished /
//  sessionsListed / modelsListed / stopped.
// ---------------------------------------------------------------------------
class OllamaTransport : public QObject {
    Q_OBJECT

public:
    explicit OllamaTransport(QObject *parent = nullptr);
    ~OllamaTransport() override;

    // baseUrl: "http://127.0.0.1:11434" (без /v1 и /api).
    void start(const QString &baseUrl, int timeoutMs = 8000);

    // Параметры генерации (из настроек). Применяются со следующего промпта.
    // numCtx — окно контекста Ollama; idleTimeoutMs — сколько ждать без данных
    // до обрыва стрима (0 = без ограничения).
    void setNumCtx(int numCtx);
    void setIdleTimeout(int idleTimeoutMs);
    int numCtx() const { return this->m_numCtx; }
    int idleTimeout() const { return this->m_idleTimeoutMs; }
    void stop();
    bool isRunning() const { return this->m_ready; }
    QString baseUrl() const { return this->m_baseUrl; }

    // Список локальных моделей (/api/tags) → modelsListed.
    void listModels();
    // Занятые модели и их размер (/api/ps) → sessionsListed (для «сессий»
    // локальной модели: каждая модель = «сессия» чата).
    void listLoadedModels();

    // Отправить промпт. context — те же текстовые блоки, что у ACP.
    // Историю диалога держит контроллер: она передаётся в messages[].
    void prompt(const QString &model, const QJsonArray &history,
                const QJsonArray &context);
    void cancel();

    void isModelLoadedAsync(const QString &model,
                            std::function<void(bool)> callback,
                            int timeoutMs = 1500);

signals:
    void ready();
    void logLine(const QString &line);
    void errorOccurred(const QString &message);
    void stopped(int exitCode, const QString &reason);

    // Список моделей (id, размер и пр.) — страница «Sessions»/комбобокс.
    void sessionsListed(const QJsonArray &sessions);
    void modelsListed(const QStringList &models);

    // Поток генерации в формате ACP-подобного update:
    //   { "sessionUpdate": "agent_message_chunk",
    //     "content": { "type": "text", "text": "..." } }
    void updateReceived(const QString &sessionId, const QJsonObject &update);
    // sessionId здесь — имя модели (у Ollama нет id сессии).
    void promptFinished(const QString &sessionId, const QString &stopReason,
                        const QJsonObject &usage);

private:
    void handleStreamChunk(const QByteArray &line);
    void finishPrompt(const QString &stopReason, bool ok);
    QJsonObject buildOptions() const;
    // Перезапустить сторож «нет данных» (idle-таймаут стрима).
    void armIdleGuard(QNetworkReply *reply);

    QNetworkAccessManager *m_net = nullptr;
    QString  m_baseUrl;
    bool     m_ready = false;
    // Параметры генерации из настроек (см. setNumCtx/setIdleTimeout).
    int      m_numCtx        = 16384;
    int      m_idleTimeoutMs = 0;
    QTimer  *m_idleGuard     = nullptr;   // сторож «нет данных» во время стрима
    // Текущий стрим /api/chat.
    QNetworkReply *m_chatReply = nullptr;
    QString  m_activeModel;
    QByteArray m_streamBuffer;      // накопитель NDJSON (неполные строки)
    int      m_inputTokens  = 0;
    int      m_outputTokens = 0;
    bool     m_cancelled    = false;
};

#endif // OLLAMATRANSPORT_H
