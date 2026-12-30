#ifndef OPENAITRANSPORT_H
#define OPENAITRANSPORT_H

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
//  OpenAiTransport — HTTP-клиент внешнего OpenAI-совместимого API
//  (RouterAI, OpenRouter и т.п.), endpoint POST {baseUrl}/chat/completions.
//
//  Повторяет контракт OllamaTransport один в один (start/prompt/cancel/
//  isModelLoadedAsync и те же сигналы), поэтому AiChatController работает с
//  внешней моделью тем же кодом, что и с локальной:
//  ├── start()              → проверка /models + валидация ключа (агент «готов»)
//  ├── prompt()             → /chat/completions со stream=true (SSE-поток)
//  ├── cancel()             → abort текущего QNetworkReply
//  └── isModelLoadedAsync() → всегда true (внешнюю модель нечем «загружать»)
//
//  Отличия формата от Ollama:
//    • поток — Server-Sent Events: строки "data: {...}" и терминатор
//      "data: [DONE]" (у Ollama — NDJSON, объект на строку);
//    • текст чанка — choices[0].delta.content;
//    • usage — usage.prompt_tokens / usage.completion_tokens;
//    • авторизация — заголовок Authorization: Bearer <ключ>.
// ---------------------------------------------------------------------------
class OpenAiTransport : public QObject {
    Q_OBJECT

public:
    explicit OpenAiTransport(QObject *parent = nullptr);
    ~OpenAiTransport() override;

    // API-ключ (из системного хранилища AiSecrets). Пустой — 401 от сервера.
    void setApiKey(const QString &key);
    QString apiKey() const { return this->m_apiKey; }

    // baseUrl: "https://routerai.ru/api/v1" или ".../v1" — нормализуется.
    // model — для проверки доступности в /models (может быть пустым).
    void start(const QString &baseUrl, const QString &model,
               int timeoutMs = 15000);

    void setTemperature(double temperature);
    void setIdleTimeout(int idleTimeoutMs);
    int idleTimeout() const { return this->m_idleTimeoutMs; }

    void stop();
    bool isRunning() const { return this->m_ready; }
    QString baseUrl() const { return this->m_baseUrl; }

    // Список моделей провайдера (GET /models) → modelsListed.
    void listModels();

    void prompt(const QString &model, const QJsonArray &history,
                const QJsonArray &context);
    void cancel();

    // Внешняя модель не требует «загрузки в память» — сразу true.
    void isModelLoadedAsync(const QString &model,
                            std::function<void(bool)> callback,
                            int timeoutMs = 1500);

signals:
    void ready();
    void logLine(const QString &line);
    void errorOccurred(const QString &message);
    void stopped(int exitCode, const QString &reason);

    void modelsListed(const QStringList &models);

    // Тот же формат обновления, что у OllamaTransport/AcpTransport.
    void updateReceived(const QString &sessionId, const QJsonObject &update);
    void promptFinished(const QString &sessionId, const QString &stopReason,
                        const QJsonObject &usage);

private:
    // Разбор одной строки SSE-потока ("data: ..." / пустая строка-разделитель).
    void handleSseLine(const QByteArray &line);
    // Разбор JSON-полезной нагрузки одного события.
    void handlePayload(const QByteArray &payload);
    void finishPrompt(const QString &stopReason);
    void armIdleGuard(QNetworkReply *reply);
    // Читаемое описание ошибки HTTP (401/429/5xx → подсказка пользователю).
    QString describeHttpError(QNetworkReply *reply) const;
    QString completionUrl() const;

    QNetworkAccessManager *m_net = nullptr;
    QString  m_baseUrl;
    QString  m_apiKey;
    bool     m_ready = false;
    double   m_temperature = 0.2;
    int      m_idleTimeoutMs = 0;

    QTimer  *m_idleGuard = nullptr;
    QNetworkReply *m_chatReply = nullptr;
    QString  m_activeModel;
    QByteArray m_streamBuffer;   // накопитель неполных SSE-строк
    int      m_inputTokens  = 0;
    int      m_outputTokens = 0;
    bool     m_cancelled    = false;
    bool     m_doneSeen     = false;
};

#endif // OPENAITRANSPORT_H
