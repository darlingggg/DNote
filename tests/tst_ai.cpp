#include <QtTest>

#include "ai/AiClient.h"
#include "ai/AiPrompts.h"
#include "ai/AiSelectionStore.h"
#include "ai/OpenCodeConfig.h"
#include "controller/AiController.h"
#include "mockhttpserver.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTimer>

namespace {

struct ClientOutcome
{
    bool done = false;
    bool finished = false;
    AiError error = AiError::None;
    QString message;
    QString content;
};

ClientOutcome runClient(AiClient *client, const std::function<void()> &start)
{
    ClientOutcome outcome;
    QEventLoop loop;
    QObject::connect(client, &AiClient::finished, &loop,
                     [&](quint64, AiAction, const QString &markdown) {
                         outcome.done = true;
                         outcome.finished = true;
                         outcome.content = markdown;
                         loop.quit();
                     });
    QObject::connect(client, &AiClient::failed, &loop,
                     [&](quint64, AiAction, AiError error, const QString &message) {
                         outcome.done = true;
                         outcome.error = error;
                         outcome.message = message;
                         loop.quit();
                     });
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    start();
    loop.exec();
    return outcome;
}

void writeTextFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
    file.close();
}

} // namespace

class TestAi : public QObject
{
    Q_OBJECT
private slots:
    void promptsDescribeActions()
    {
        const QString translatePrompt = aiSystemPrompt(AiAction::Translate);
        const QString explainPrompt = aiSystemPrompt(AiAction::TranslateExplain);
        QVERIFY(!translatePrompt.isEmpty());
        QVERIFY(!explainPrompt.isEmpty());
        QVERIFY(translatePrompt != explainPrompt);
        QVERIFY(translatePrompt.contains(QStringLiteral("翻译")));
        QVERIFY(explainPrompt.contains(QStringLiteral("句型结构")));
        QVERIFY(explainPrompt.contains(QStringLiteral("一词多义")));
        QVERIFY(explainPrompt.contains(QStringLiteral("例句")));
        QVERIFY(aiActionTitle(AiAction::Translate).contains(QStringLiteral("翻译")));
        QVERIFY(aiActionTitle(AiAction::TranslateExplain).contains(QStringLiteral("讲解")));
    }

    void openCodeConfigLoadsCompatibleProviders()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        qputenv("DNOTE_TEST_AI_KEY", "env-key-value");
        const QByteArray config = QByteArrayLiteral(
            "{\"provider\": {"
            "\"good\": {\"name\": \"Good\", \"npm\": \"@ai-sdk/openai-compatible\","
            "\"options\": {\"baseURL\": \"https://example.com/v1/\", \"apiKey\": \"inline-key\"},"
            "\"models\": {\"model-a\": {}, \"model-b\": {}}},"
            "\"fromEnv\": {\"npm\": \"@ai-sdk/openai-compatible\","
            "\"options\": {\"baseURL\": \"https://env.example.com/v1\","
            "\"apiKey\": \"{env:DNOTE_TEST_AI_KEY}\"},"
            "\"models\": {\"env-model\": {}}},"
            "\"google\": {\"npm\": \"@ai-sdk/google\","
            "\"options\": {\"baseURL\": \"https://google.example/v1\", \"apiKey\": \"x\"},"
            "\"models\": {\"g\": {}}},"
            "\"missingEnv\": {\"npm\": \"@ai-sdk/openai-compatible\","
            "\"options\": {\"baseURL\": \"https://missing.example/v1\","
            "\"apiKey\": \"{env:DNOTE_TEST_MISSING_AI_KEY}\"},"
            "\"models\": {\"m\": {}}}"
            "}}");
        const QString path = directory.path() + QStringLiteral("/opencode.json");
        writeTextFile(path, config);

        QString error;
        const QList<OpenCodeProvider> providers = OpenCodeConfig::load(path, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(providers.size(), 2);
        bool foundGood = false;
        bool foundEnv = false;
        for (const OpenCodeProvider &provider : providers) {
            if (provider.id == QLatin1String("good")) {
                foundGood = true;
                QCOMPARE(provider.displayName, QStringLiteral("Good"));
                QCOMPARE(provider.apiKey, QStringLiteral("inline-key"));
                QVERIFY(provider.models.contains(QStringLiteral("model-a")));
                QVERIFY(provider.models.contains(QStringLiteral("model-b")));
            } else if (provider.id == QLatin1String("fromEnv")) {
                foundEnv = true;
                QCOMPARE(provider.apiKey, QStringLiteral("env-key-value"));
                QCOMPARE(provider.models, QStringList{QStringLiteral("env-model")});
            }
        }
        QVERIFY(foundGood);
        QVERIFY(foundEnv);

        OpenCodeProvider selected;
        QVERIFY(OpenCodeConfig::findProvider(providers, QStringLiteral("good"),
                                             QStringLiteral("model-a"), &selected, &error));
        QCOMPARE(selected.id, QStringLiteral("good"));
        QVERIFY(!OpenCodeConfig::findProvider(providers, QStringLiteral("good"),
                                              QStringLiteral("missing"), &selected, &error));
        QVERIFY(error.contains(QStringLiteral("不存在模型")));
        QVERIFY(!OpenCodeConfig::findProvider(providers, QStringLiteral("missing"),
                                              QStringLiteral("model-a"), &selected, &error));
        QVERIFY(error.contains(QStringLiteral("不存在 provider")));

        QVERIFY(OpenCodeConfig::load(directory.path() + QStringLiteral("/missing.json"), &error)
                    .isEmpty());
        QVERIFY(error.contains(QStringLiteral("未找到")));
        writeTextFile(path, "{bad json");
        QVERIFY(OpenCodeConfig::load(path, &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("格式错误")));
        writeTextFile(path, QByteArrayLiteral(
            "{\"provider\": {\"google\": {\"npm\": \"@ai-sdk/google\"}}}"));
        QVERIFY(OpenCodeConfig::load(path, &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("没有可用")));
        writeTextFile(path, QByteArrayLiteral(
            "{\"provider\": {\"badKey\": {\"npm\": \"@ai-sdk/openai-compatible\","
            "\"options\": {\"baseURL\": \"https://example.com/v1\", \"apiKey\": \"bad\\nkey\"},"
            "\"models\": {\"m\": {}}}}}"));
        QVERIFY(OpenCodeConfig::load(path, &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("非法字符")));
        qunsetenv("DNOTE_TEST_AI_KEY");
    }

    void openCodeConfigDefaultPathUsesPlatformRules()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configBase = QDir(directory.path()).filePath(QStringLiteral("xdg"));
        const QByteArray savedOverride = qgetenv("OPENCODE_CONFIG");
        const QByteArray savedConfigDir = qgetenv("OPENCODE_CONFIG_DIR");
        const QByteArray savedXdg = qgetenv("XDG_CONFIG_HOME");
        const bool hadOverride = qEnvironmentVariableIsSet("OPENCODE_CONFIG");
        const bool hadConfigDir = qEnvironmentVariableIsSet("OPENCODE_CONFIG_DIR");
        const bool hadXdg = qEnvironmentVariableIsSet("XDG_CONFIG_HOME");

        qunsetenv("OPENCODE_CONFIG");
        qunsetenv("OPENCODE_CONFIG_DIR");
        qputenv("XDG_CONFIG_HOME", configBase.toUtf8());

        const QString configFile =
            QDir(configBase).filePath(QStringLiteral("opencode/opencode.json"));
        QCOMPARE(OpenCodeConfig::defaultPath(), configFile);

        const QString overridePath = QDir(directory.path()).filePath(QStringLiteral("custom.json"));
        qputenv("OPENCODE_CONFIG", overridePath.toUtf8());
        QCOMPARE(OpenCodeConfig::defaultPath(), QDir::cleanPath(overridePath));

        const auto restore = [](const char *name, const QByteArray &value, bool hadValue) {
            if (hadValue)
                qputenv(name, value);
            else
                qunsetenv(name);
        };
        restore("OPENCODE_CONFIG", savedOverride, hadOverride);
        restore("OPENCODE_CONFIG_DIR", savedConfigDir, hadConfigDir);
        restore("XDG_CONFIG_HOME", savedXdg, hadXdg);
    }

    void openCodeEndpointValidation()
    {
        QString error;
        QCOMPARE(OpenCodeConfig::chatCompletionsUrl(QStringLiteral("https://api.example.com/v1///"),
                                                    &error),
                 QStringLiteral("https://api.example.com/v1/chat/completions"));
        QVERIFY(error.isEmpty());
        QVERIFY(!OpenCodeConfig::chatCompletionsUrl(QStringLiteral("http://127.0.0.1:1234/v1"),
                                                    &error)
                     .isEmpty());
        QVERIFY(OpenCodeConfig::chatCompletionsUrl(QStringLiteral("http://example.com/v1"), &error)
                    .isEmpty());
        QVERIFY(error.contains(QStringLiteral("HTTPS")));
        QVERIFY(OpenCodeConfig::chatCompletionsUrl(QStringLiteral("https://user:pass@example.com/v1"),
                                                   &error)
                    .isEmpty());
        QVERIFY(error.contains(QStringLiteral("用户名")));
        QVERIFY(OpenCodeConfig::chatCompletionsUrl(QStringLiteral("https://example.com/v1?x=1"),
                                                   &error)
                    .isEmpty());
        QVERIFY(error.contains(QStringLiteral("query")));
    }

    void selectionStoreRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/ai.json");
        AiSelectionStore store(path);
        AiSelection selection;
        QString error;
        QVERIFY(store.load(&selection, &error));
        QVERIFY(error.isEmpty());
        QVERIFY(!selection.isValid());

        selection.provider = QStringLiteral("good");
        selection.model = QStringLiteral("model-a");
        QVERIFY2(store.save(selection, &error), qPrintable(error));
        QVERIFY(QFile::exists(path));
#ifndef Q_OS_WIN
        QVERIFY((QFileInfo(path).permissions()
                 & (QFileDevice::ReadGroup | QFileDevice::WriteGroup
                    | QFileDevice::ReadOther | QFileDevice::WriteOther)) == 0);
#endif
        QFile savedFile(path);
        QVERIFY(savedFile.open(QIODevice::ReadOnly));
        const QByteArray json = savedFile.readAll();
        savedFile.close();
        QVERIFY(!json.contains("apiKey"));
        QVERIFY(json.contains("good"));

        AiSelection loaded;
        QVERIFY(store.load(&loaded, &error));
        QCOMPARE(loaded.provider, selection.provider);
        QCOMPARE(loaded.model, selection.model);

        writeTextFile(path, "{broken");
        QVERIFY(!store.load(&loaded, &error));
        QVERIFY(!error.isEmpty());
        QFile::remove(path);
        QVERIFY(store.save(AiSelection(), &error));
        QVERIFY(!QFile::exists(path));
    }

    void aiClientSendsRequestAndParsesResult()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        server.response.status = 200;
        server.response.body = apiSuccessBody(QStringLiteral("Hello 世界")).toUtf8();

        AiClient client;
        const ClientOutcome outcome = runClient(&client, [&] {
            client.send(7, AiAction::Translate, QStringLiteral("你好 world"),
                        QStringLiteral("http://127.0.0.1:%1/v1/").arg(server.port()),
                        QStringLiteral("secret-key"), QStringLiteral("model-x"));
        });
        QVERIFY(outcome.done);
        QVERIFY(outcome.finished);
        QCOMPARE(outcome.content, QStringLiteral("Hello 世界"));
        QCOMPARE(server.requests.size(), 1);
        QVERIFY(server.lastRequestLine.startsWith("POST /v1/chat/completions HTTP/1.1"));
        const QString headers = QString::fromLatin1(server.lastRequestHeaders).toLower();
        QVERIFY2(headers.contains(QStringLiteral("authorization: bearer secret-key")),
                 server.lastRequestHeaders.constData());
        QVERIFY(headers.contains(QStringLiteral("content-type: application/json")));
        const QJsonObject body = requestJson(server);
        QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("model-x"));
        const QJsonArray messages = body.value(QStringLiteral("messages")).toArray();
        QCOMPARE(messages.size(), 2);
        QCOMPARE(messages.at(0).toObject().value(QStringLiteral("role")).toString(),
                 QStringLiteral("system"));
        QVERIFY(messages.at(0).toObject().value(QStringLiteral("content")).toString()
                    .contains(QStringLiteral("翻译")));
        QCOMPARE(messages.at(1).toObject().value(QStringLiteral("content")).toString(),
                 QStringLiteral("你好 world"));
    }

    void aiClientFiltersErrorsAndRedirects()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        const QString endpoint = QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port());

        auto runStatus = [&](int status, const QByteArray &body = QByteArray(),
                             const QByteArray &location = QByteArray()) {
            server.requests.clear();
            server.response = MockResponse{status, body, location, 0};
            AiClient client;
            return runClient(&client, [&] {
                client.send(11, AiAction::TranslateExplain, QStringLiteral("text"), endpoint,
                            QStringLiteral("key"), QStringLiteral("model"));
            });
        };

        const ClientOutcome unauthorized = runStatus(401);
        QVERIFY(unauthorized.done);
        QVERIFY(!unauthorized.finished);
        QCOMPARE(unauthorized.error, AiError::Auth);
        const ClientOutcome forbidden = runStatus(403);
        QVERIFY(forbidden.done);
        QCOMPARE(forbidden.error, AiError::Auth);
        const ClientOutcome notFound = runStatus(404);
        QVERIFY(notFound.done);
        QCOMPARE(notFound.error, AiError::NotFound);
        const ClientOutcome rateLimited = runStatus(429);
        QVERIFY(rateLimited.done);
        QCOMPARE(rateLimited.error, AiError::RateLimit);
        const ClientOutcome serverError =
            runStatus(500, QByteArrayLiteral("{\"error\":{\"message\":\"boom\"}}"));
        QVERIFY(serverError.done);
        QVERIFY(!serverError.finished);
        QCOMPARE(serverError.error, AiError::Server);
        QVERIFY(serverError.message.contains(QStringLiteral("boom")));
        server.requests.clear();
        server.response = MockResponse{302, QByteArray(), "https://evil.example/v1", 0};
        AiClient redirectClient;
        const ClientOutcome redirect = runClient(&redirectClient, [&] {
            redirectClient.send(12, AiAction::Translate, QStringLiteral("text"), endpoint,
                                QStringLiteral("key"), QStringLiteral("model"));
        });
        QVERIFY(redirect.done);
        QVERIFY(!redirect.finished);
        QCOMPARE(redirect.error, AiError::Redirect);
        QCOMPARE(server.requests.size(), 1);

        server.requests.clear();
        server.response = MockResponse{200, "{bad json", QByteArray(), 0};
        AiClient badClient;
        const ClientOutcome malformed = runClient(&badClient, [&] {
            badClient.send(13, AiAction::Translate, QStringLiteral("text"), endpoint,
                           QStringLiteral("key"), QStringLiteral("model"));
        });
        QVERIFY(malformed.done);
        QCOMPARE(malformed.error, AiError::Protocol);

        server.requests.clear();
        server.response = MockResponse{200, QByteArrayLiteral("{\"choices\":[]}"),
                                       QByteArray(), 0};
        AiClient emptyClient;
        const ClientOutcome empty = runClient(&emptyClient, [&] {
            emptyClient.send(14, AiAction::TranslateExplain, QStringLiteral("text"), endpoint,
                             QStringLiteral("key"), QStringLiteral("model"));
        });
        QVERIFY(empty.done);
        QCOMPARE(empty.error, AiError::Protocol);
    }

    void aiClientTimeoutCancelAndSizeLimit()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        const QString endpoint = QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port());

        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("late")).toUtf8(),
                                       QByteArray(), 400};
        AiClient timeoutClient;
        timeoutClient.setTimeoutMs(100);
        const ClientOutcome timeout = runClient(&timeoutClient, [&] {
            timeoutClient.send(21, AiAction::Translate, QStringLiteral("text"), endpoint,
                               QStringLiteral("key"), QStringLiteral("model"));
        });
        QVERIFY(timeout.done);
        QVERIFY(!timeout.finished);
        QCOMPARE(timeout.error, AiError::Timeout);

        server.requests.clear();
        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("late")).toUtf8(),
                                       QByteArray(), 400};
        AiClient cancelClient;
        ClientOutcome cancelled;
        QEventLoop loop;
        QObject::connect(&cancelClient, &AiClient::failed, &loop,
                         [&](quint64, AiAction, AiError error, const QString &message) {
                             cancelled.done = true;
                             cancelled.error = error;
                             cancelled.message = message;
                             loop.quit();
                         });
        QObject::connect(&cancelClient, &AiClient::finished, &loop,
                         [&](quint64, AiAction, const QString &) {
                             cancelled.done = true;
                             cancelled.finished = true;
                             loop.quit();
                         });
        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        const quint64 requestId = 22;
        QTimer::singleShot(40, &loop, [&] { cancelClient.cancel(requestId); });
        cancelClient.send(requestId, AiAction::TranslateExplain, QStringLiteral("text"), endpoint,
                          QStringLiteral("key"), QStringLiteral("model"));
        loop.exec();
        QVERIFY(cancelled.done);
        QVERIFY(!cancelled.finished);
        QCOMPARE(cancelled.error, AiError::Cancelled);

        server.requests.clear();
        server.response = MockResponse{200, QByteArray(1024 * 1024 + 1024, 'x'),
                                       QByteArray(), 0};
        AiClient largeClient;
        const ClientOutcome oversized = runClient(&largeClient, [&] {
            largeClient.send(23, AiAction::Translate, QStringLiteral("text"), endpoint,
                             QStringLiteral("key"), QStringLiteral("model"));
        });
        QVERIFY(oversized.done);
        QVERIFY(!oversized.finished);
        QCOMPARE(oversized.error, AiError::Protocol);

        // Client-side input guards never hit the mock server.
        server.requests.clear();
        AiClient guardClient;
        const ClientOutcome emptyInput = runClient(&guardClient, [&] {
            guardClient.send(24, AiAction::Translate, QStringLiteral("   "), endpoint,
                             QStringLiteral("key"), QStringLiteral("model"));
        });
        QVERIFY(emptyInput.done);
        QCOMPARE(emptyInput.error, AiError::Input);
        QCOMPARE(server.requests.size(), 0);
    }

    void aiClientCancelAllAbortsEveryPendingRequest()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        const QString endpoint = QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port());
        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("late")).toUtf8(),
                                       QByteArray(), 500};

        AiClient client;
        int failedCount = 0;
        int finishedCount = 0;
        bool allCancelled = true;
        QObject::connect(&client, &AiClient::failed, &client,
                         [&](quint64, AiAction, AiError error, const QString &) {
                             ++failedCount;
                             if (error != AiError::Cancelled)
                                 allCancelled = false;
                         });
        QObject::connect(&client, &AiClient::finished, &client,
                         [&](quint64, AiAction, const QString &) { ++finishedCount; });
        client.send(31, AiAction::Translate, QStringLiteral("one"), endpoint,
                    QStringLiteral("key"), QStringLiteral("model"));
        client.send(32, AiAction::TranslateExplain, QStringLiteral("two"), endpoint,
                    QStringLiteral("key"), QStringLiteral("model"));
        QTRY_COMPARE_WITH_TIMEOUT(server.requests.size(), 2, 1000);
        client.cancelAll();
        QTRY_COMPARE_WITH_TIMEOUT(failedCount, 2, 1000);
        QVERIFY(allCancelled);
        QTest::qWait(550);
        QCOMPARE(finishedCount, 0);
    }

    void aiControllerResolvesSelectionAndReportsConfigErrors()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.path() + QStringLiteral("/opencode.json");
        const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
        QByteArray config = QJsonDocument(QJsonObject{
            {QStringLiteral("provider"), QJsonObject{
                {QStringLiteral("good"), QJsonObject{
                    {QStringLiteral("name"), QStringLiteral("Good")},
                    {QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible")},
                    {QStringLiteral("options"), QJsonObject{
                        {QStringLiteral("baseURL"), QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port())},
                        {QStringLiteral("apiKey"), QStringLiteral("controller-key")}}},
                    {QStringLiteral("models"), QJsonObject{{QStringLiteral("model-a"), QJsonObject{}}}}}}}}})
            .toJson(QJsonDocument::Compact);
        writeTextFile(configPath, config);

        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("summary")).toUtf8(),
                                       QByteArray(), 0};
        AiController controller;
        controller.setOpenCodeConfigPath(configPath);
        controller.setSelectionStorePath(selectionPath);

        ClientOutcome missingSelection;
        QEventLoop firstLoop;
        QTimer::singleShot(3000, &firstLoop, &QEventLoop::quit);
        const quint64 firstId = controller.request(AiAction::TranslateExplain, QStringLiteral("text"));
        QObject::connect(&controller, &AiController::failed, &firstLoop,
                         [&](quint64 id, AiAction, AiError error, const QString &message) {
                             if (id != firstId)
                                 return;
                             missingSelection.done = true;
                             missingSelection.error = error;
                             missingSelection.message = message;
                             firstLoop.quit();
                         });
        firstLoop.exec();
        QVERIFY(missingSelection.done);
        QCOMPARE(missingSelection.error, AiError::Configuration);
        QVERIFY(missingSelection.message.contains(QStringLiteral("偏好设置")));

        QString error;
        QVERIFY2(controller.saveSelection(QStringLiteral("good"), QStringLiteral("model-a"), &error),
                 qPrintable(error));
        QVERIFY(controller.availableProviders(&error).size() == 1);
        QVERIFY(error.isEmpty());

        ClientOutcome success;
        QEventLoop secondLoop;
        QTimer::singleShot(3000, &secondLoop, &QEventLoop::quit);
        const quint64 secondId = controller.request(AiAction::TranslateExplain, QStringLiteral("text"));
        QObject::connect(&controller, &AiController::finished, &secondLoop,
                         [&](quint64 id, AiAction, const QString &markdown) {
                             if (id != secondId)
                                 return;
                             success.done = true;
                             success.finished = true;
                             success.content = markdown;
                             secondLoop.quit();
                         });
        secondLoop.exec();
        QVERIFY(success.done);
        QVERIFY(success.finished);
        QCOMPARE(success.content, QStringLiteral("summary"));
        QCOMPARE(server.requests.size(), 1);
        const QString headers = QString::fromLatin1(server.lastRequestHeaders).toLower();
        QVERIFY2(headers.contains(QStringLiteral("authorization: bearer controller-key")),
                 server.lastRequestHeaders.constData());
        QCOMPARE(requestJson(server).value(QStringLiteral("model")).toString(),
                 QStringLiteral("model-a"));

        QVERIFY2(controller.saveSelection(QStringLiteral("missing"), QStringLiteral("model-a"),
                                          &error),
                 qPrintable(error));
        ClientOutcome badProvider;
        QEventLoop thirdLoop;
        QTimer::singleShot(3000, &thirdLoop, &QEventLoop::quit);
        const quint64 thirdId = controller.request(AiAction::Translate, QStringLiteral("text"));
        QObject::connect(&controller, &AiController::failed, &thirdLoop,
                         [&](quint64 id, AiAction, AiError errorCode, const QString &message) {
                             if (id != thirdId)
                                 return;
                             badProvider.done = true;
                             badProvider.error = errorCode;
                             badProvider.message = message;
                             thirdLoop.quit();
                         });
        thirdLoop.exec();
        QVERIFY(badProvider.done);
        QCOMPARE(badProvider.error, AiError::Configuration);
        QVERIFY(badProvider.message.contains(QStringLiteral("不存在 provider")));
    }
};

QTEST_MAIN(TestAi)
#include "tst_ai.moc"
