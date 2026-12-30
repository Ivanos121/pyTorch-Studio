#include "aipromptwidget.h"
#include "localaimanager.h"
#include "neuro_programm.h"
#include "ui_ai_panel.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QUrl>
#include <QEventLoop>
#include <QTimer>
#include <QDebug>
#include <QJsonArray>
#include <QNetworkReply>

LocalAiManager::LocalAiManager(QObject *parent)
    : QObject(parent)
    , m_currentMode("base")
    , m_modelReady(true)
{
    //m_serverProcess = new QProcess(this);
    m_networkManager = new QNetworkAccessManager(this);

    // Логирование вывода Python-сервера напрямую в отладку Qt Creator
    // m_serverProcess->setProcessChannelMode(QProcess::MergedChannels);
    // connect(m_serverProcess, &QProcess::readyReadStandardOutput, this, [this]() {
    //     qDebug() << "[AI Server System Log]:" << m_serverProcess->readAllStandardOutput().trimmed();
    // });
}

LocalAiManager::~LocalAiManager()
{
    this->stopServer();
}

void LocalAiManager::startServer() {

    emit statusChanged("ИИ: Проверка подключения к Ollama...", "#FFA500");

    // Пингуем Ollama напрямую на стандартном порту 11434
    QNetworkRequest request(QUrl("http://127.0.0.1:11434/api/tags"));
    QNetworkReply *reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            qDebug() << ">>> [AI Bridge]: Сервер Ollama активен и готов к работе!";
            emit statusChanged("ИИ: Автодополнение активно", "#555555");
            m_modelReady = true;
            emit modelLoadedAndReady();
        } else {
            qWarning() << ">>> [AI Bridge]: Ollama не запущена! Выполните: systemctl --user start ollama";
            emit statusChanged("ИИ: Ошибка подключения к Ollama", "red");
            m_modelReady = false;
        }
    });
}

void LocalAiManager::stopServer() {
    // if (!m_serverProcess) return;
    // this->disconnect();

    // if (m_serverProcess->state() != QProcess::NotRunning) {
    //     qDebug() << ">>> [AI Bridge]: Посылаем SIGTERM процессу Python...";
    //     m_serverProcess->terminate();
    //     if (!m_serverProcess->waitForFinished(500)) {
    //         qWarning() << ">>> [AI Bridge]: Python завис. Выжигаем процесс через SIGKILL...";
    //         m_serverProcess->kill();
    //         m_serverProcess->waitForFinished(300);
    //     }
    // }

    // Перед закрытием приложения проверяем, что реально лежит в памяти Ollama,
    // и выгружаем только присутствующие модели. D-Bus-уведомлений здесь нет.
    this->unloadAllPresentModelsOnShutdown();

    m_modelReady = false;
}

void LocalAiManager::switchMode(const QString &mode)
{
    m_currentMode = mode;

    if (mode == "instruct") {
        emit statusChanged("ИИ: Чат готов (qwen-chat-7b)", "green");
        emit aiReadyForChat();
    } else {
        emit statusChanged("ИИ: Автодополнение активно (qwen-code-3b)", "#555555");
    }
}

void LocalAiManager::sendChatCommand(const QString &prompt, const QString &context) {
    const QString chatModel = QStringLiteral("qwen-chat-7b");
    // Не допускаем скрытой загрузки модели: она должна быть загружена вручную.
    if (!this->isModelLoaded(chatModel)) {
        qWarning().noquote() << QStringLiteral("[AI] sendChatCommand: модель %1 не загружена — запрос отменён").arg(chatModel);
        emit statusChanged(QStringLiteral("ИИ: модель %1 не загружена в память").arg(chatModel), "red");
        return;
    }

    QJsonObject json;
    json["model"] = chatModel; // Вторая модель для общения/консультаций
    json["stream"] = false;

    QJsonArray messages;
    if (!context.trimmed().isEmpty()) {
        QJsonObject ctxMsg;
        ctxMsg["role"] = "user";
        ctxMsg["content"] = QString("Контекст проекта:\n%1").arg(context);
        messages.append(ctxMsg);
    }

    QJsonObject userMsg;
    userMsg["role"] = "user";
    userMsg["content"] = prompt;
    messages.append(userMsg);

    json["messages"] = messages;

    QUrl url("http://127.0.0.1:11434/v1/chat/completions");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QNetworkReply *reply = m_networkManager->post(request, QJsonDocument(json).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            QJsonObject resDoc = QJsonDocument::fromJson(reply->readAll()).object();
            QJsonArray choices = resDoc.value("choices").toArray();
            if (!choices.isEmpty()) {
                QString answer = choices.first().toObject()
                .value("message").toObject()
                    .value("content").toString();
                emit codeGenerated(answer);
            }
        } else {
            qCritical() << "❌ Ошибка отправки сообщения чата:" << reply->errorString();
        }
    });
}

void LocalAiManager::notifyTrainingStart() {
    qInfo() << "🧹 [AI]: Выгружаю модели LLM из VRAM перед стартом тренировки нейросети...";

    // Посылаем Ollama сигнал keep_alive: 0 для мгновенного освобождения GPU
    const QStringList models = {"qwen-code-3b", "qwen-chat-7b"};
    for (const QString &model : models) {
        this->unloadModel(model);
    }

    emit statusChanged("ИИ: Приостановлен (Идет обучение)", "red");
}

void LocalAiManager::notifyTrainingStop() {
    emit statusChanged("ИИ: Автодополнение активно", "#555555");
}

void LocalAiManager::loadModel(const QString &modelName, const QString &keepAlive)
{
    qInfo().noquote() << QStringLiteral("[AI] Загрузка модели %1 в память (keep_alive=%2)...")
                             .arg(modelName, keepAlive);

    QUrl url(QStringLiteral("http://127.0.0.1:11434/api/generate"));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    QJsonObject body;
    body["model"] = modelName;
    body["keep_alive"] = keepAlive;
    // prompt не передаём — Ollama только прочитает веса в память

    QNetworkReply *reply = m_networkManager->post(req, QJsonDocument(body).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply, modelName]() {
        reply->deleteLater();

        if (reply->error() == QNetworkReply::NoError) {
            qInfo().noquote() << QStringLiteral("[AI] Итог: модель %1 загружена в память.").arg(modelName);
            emit statusChanged(QStringLiteral("ИИ: Модель %1 загружена в память").arg(modelName), "green");
            emit modelOperationFinished(modelName, true, true, QString());
        } else {
            const QString err = reply->errorString();
            qWarning().noquote() << QStringLiteral("[AI] Итог: ошибка загрузки модели %1: %2").arg(modelName, err);
            emit statusChanged(QStringLiteral("ИИ: Ошибка загрузки %1").arg(modelName), "red");
            emit modelOperationFinished(modelName, true, false, err);
        }
    });
}

void LocalAiManager::unloadModel(const QString &modelName)
{
    qInfo().noquote() << QStringLiteral("[AI] Выгрузка модели %1 из памяти...").arg(modelName);

    QUrl url(QStringLiteral("http://127.0.0.1:11434/api/generate"));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    QJsonObject body;
    body["model"] = modelName;
    body["keep_alive"] = 0; // 0 = немедленно выгрузить из ОЗУ/VRAM

    QNetworkReply *reply = m_networkManager->post(req, QJsonDocument(body).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply, modelName]() {
        reply->deleteLater();

        if (reply->error() == QNetworkReply::NoError) {
            qInfo().noquote() << QStringLiteral("[AI] Итог: модель %1 выгружена из памяти.").arg(modelName);
            emit statusChanged(QStringLiteral("ИИ: Модель %1 выгружена из памяти").arg(modelName), "#555555");
            emit modelOperationFinished(modelName, false, true, QString());
        } else {
            const QString err = reply->errorString();
            qWarning().noquote() << QStringLiteral("[AI] Итог: ошибка выгрузки модели %1: %2").arg(modelName, err);
            emit statusChanged(QStringLiteral("ИИ: Ошибка выгрузки %1").arg(modelName), "red");
            emit modelOperationFinished(modelName, false, false, err);
        }
    });
}

void LocalAiManager::unloadAllModels()
{
    this->unloadModel(QStringLiteral("qwen-chat-7b"));
    this->unloadModel(QStringLiteral("qwen-code-3b"));
}

bool LocalAiManager::isModelLoaded(const QString &modelName, int timeoutMs)
{
    // Синхронный опрос /api/ps: возвращает true, если модель присутствует в памяти Ollama.
    QNetworkAccessManager localMgr;
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/ps")));
    QNetworkReply *reply = localMgr.get(req);

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();

    bool loaded = false;
    if (reply->isFinished() && reply->error() == QNetworkReply::NoError) {
        const QJsonArray arr = QJsonDocument::fromJson(reply->readAll())
                                   .object().value("models").toArray();
        for (const QJsonValue &v : arr) {
            // Ollama может возвращать "qwen-chat-7b" или "qwen-chat-7b:latest"
            const QString name = v.toObject().value("name").toString();
            if (name == modelName || name.startsWith(modelName + QLatin1Char(':'))) {
                loaded = true;
                break;
            }
        }
    } else if (reply->isRunning()) {
        reply->abort();
    }
    reply->deleteLater();
    return loaded;
}

void LocalAiManager::unloadAllPresentModelsOnShutdown()
{
    qInfo() << "[AI] Закрытие: проверка моделей в памяти Ollama (/api/ps)...";

    // Синхронный опрос /api/ps с коротким таймаутом. Используем локальный
    // менеджер и event loop, так как метод может вызываться из деструктора,
    // когда основной m_networkManager уже готов к разрушению.
    auto presentModels = [](int timeoutMs) -> QStringList {
        QStringList names;
        QNetworkAccessManager localMgr;
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/ps")));
        QNetworkReply *reply = localMgr.get(req);

        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        timer.start(timeoutMs);
        loop.exec();

        if (reply->isFinished() && reply->error() == QNetworkReply::NoError) {
            const QJsonArray arr = QJsonDocument::fromJson(reply->readAll())
                                       .object().value("models").toArray();
            for (const QJsonValue &v : arr) {
                const QString name = v.toObject().value("name").toString();
                if (!name.isEmpty()) names.append(name);
            }
        } else if (reply->isRunning()) {
            reply->abort();
        }
        reply->deleteLater();
        return names;
    };

    const QStringList loaded = presentModels(1500);
    if (loaded.isEmpty()) {
        qInfo() << "[AI] В памяти нет загруженных моделей — выгрузка не требуется.";
        return;
    }

    qInfo().noquote() << QStringLiteral("[AI] В памяти обнаружены модели: %1. Выгружаю...")
                             .arg(loaded.join(QStringLiteral(", ")));

    for (const QString &name : loaded) {
        QNetworkAccessManager localMgr;
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:11434/api/generate")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

        QJsonObject body;
        body["model"] = name;
        body["keep_alive"] = 0;

        QNetworkReply *reply = localMgr.post(req, QJsonDocument(body).toJson());

        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        timer.start(1500);
        loop.exec();

        if (reply->isFinished() && reply->error() == QNetworkReply::NoError) {
            qInfo().noquote() << QStringLiteral("[AI] Закрытие: модель %1 выгружена.").arg(name);
        } else {
            if (reply->isRunning()) reply->abort();
            qWarning().noquote() << QStringLiteral("[AI] Закрытие: не удалось выгрузить %1: %2")
                                        .arg(name, reply->errorString());
        }
        reply->deleteLater();
    }
}

void LocalAiManager::requestAutocomplete(const QString &prefix, const QString &suffix)
{
    // 1. Формируем FIM-запрос (Fill-In-the-Middle) для Ollama
    QJsonObject json;
    json["model"] = "qwen-code-3b";       // Ваша модель кода в Ollama
    json["prompt"] = prefix.right(1500);  // Код до курсора
    json["suffix"] = suffix.left(1500);   // Код после курсора
    json["stream"] = false;

    QJsonObject options;
    options["temperature"] = 0.1;         // Минимальная вариативность для точности синтаксиса
    options["num_predict"] = 64;          // Небольшой лимит длины токенов для быстрого автокомплита
    json["options"] = options;

    // 2. Нативный эндпоинт Ollama для генерации и FIM
    QUrl url("http://127.0.0.1:11434/api/generate");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    // 3. Отправка POST-запроса
    QNetworkReply* reply = m_networkManager->post(request, QJsonDocument(json).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            qCritical() << "❌ Ошибка ИИ-автодополнения:" << reply->errorString();
            return;
        }

        QByteArray rawData = reply->readAll();
        QJsonObject resDoc = QJsonDocument::fromJson(rawData).object();

        // Ollama на эндпоинте /api/generate возвращает результат в поле "response"
        QString autocompleteText = resDoc.value("response").toString();

        if (!autocompleteText.isEmpty()) {
            emit autocompleteReceived(autocompleteText);
        }
    });
}

void LocalAiManager::abortChatGeneration()
{
    if (m_currentChatReply && m_currentChatReply->isRunning()) {
        qInfo() << "🛑 [AI NETWORK]: Пользователь нажал Отмену. Жестко обрываю HTTP-канал...";
        m_currentChatReply->abort(); // Принудительный сброс сокета на уровне ядра ОС
        m_currentChatReply = nullptr;
    }
}







