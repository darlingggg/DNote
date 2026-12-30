#include <QtTest>

#include "mockhttpserver.h"
#include "update/UpdateManifestParser.h"
#include "update/UpdatePackageVerifier.h"
#include "update/UpdateService.h"
#include "update/VersionComparator.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QSignalSpy>
#include <QTemporaryDir>

namespace {

QByteArray payload(const QString &version, const QString &downloadUrl, qint64 size,
                   const QString &sha256, const QString &platform = QStringLiteral("windows"),
                   const QString &arch = QStringLiteral("x64"),
                   const QString &channel = QStringLiteral("stable"),
                   const QString &notes = QStringLiteral("修复问题"))
{
    QJsonObject package;
    package.insert(QStringLiteral("url"), downloadUrl);
    package.insert(QStringLiteral("size"), static_cast<double>(size));
    package.insert(QStringLiteral("sha256"), sha256);
    QJsonObject root;
    root.insert(QStringLiteral("version"), version);
    root.insert(QStringLiteral("channel"), channel);
    root.insert(QStringLiteral("platform"), platform);
    root.insert(QStringLiteral("arch"), arch);
    root.insert(QStringLiteral("publishedAt"), QStringLiteral("2026-12-27T10:00:00Z"));
    root.insert(QStringLiteral("mandatory"), false);
    root.insert(QStringLiteral("package"), package);
    root.insert(QStringLiteral("releaseNotes"), notes);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QString sha256Hex(const QByteArray &bytes)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

bool parseFails(const QByteArray &data, const QString &expectedCode,
                const QString &platform = QStringLiteral("windows"),
                const QString &arch = QStringLiteral("x64"),
                const QString &channel = QStringLiteral("stable"))
{
    UpdateInfo info;
    UpdateError error;
    if (UpdateManifestParser::parse(data, platform, arch, channel, &info, &error))
        return false;
    return error.code == expectedCode;
}

UpdateInfo validInfo(const QString &downloadUrl, const QByteArray &bytes)
{
    UpdateInfo info;
    info.version = QStringLiteral("0.7.0");
    info.channel = QStringLiteral("stable");
    info.platform = QStringLiteral("windows");
    info.arch = QStringLiteral("x64");
    info.downloadUrl = downloadUrl;
    info.sha256 = sha256Hex(bytes);
    info.packageSize = bytes.size();
    info.releaseNotes = QStringLiteral("修复问题");
    return info;
}

} // namespace

class TestUpdate : public QObject
{
    Q_OBJECT
private slots:
    void versionComparison()
    {
        QVERIFY(VersionComparator::isValidVersion(QStringLiteral("0.6.53")));
        QVERIFY(VersionComparator::isValidVersion(QStringLiteral("10.20.30")));
        QVERIFY(!VersionComparator::isValidVersion(QStringLiteral("v0.6.53")));
        QVERIFY(!VersionComparator::isValidVersion(QStringLiteral("0.6")));
        QVERIFY(!VersionComparator::isValidVersion(QStringLiteral("0.6.x")));
        QVERIFY(!VersionComparator::isValidVersion(QStringLiteral(" 0.6.53")));
        QVERIFY(VersionComparator::isNewer(QStringLiteral("0.7.0"), QStringLiteral("0.6.53")));
        QVERIFY(VersionComparator::isNewer(QStringLiteral("0.10.0"), QStringLiteral("0.9.9")));
        QVERIFY(!VersionComparator::isNewer(QStringLiteral("0.6.53"), QStringLiteral("0.6.53")));
        QVERIFY(!VersionComparator::isNewer(QStringLiteral("0.6.52"), QStringLiteral("0.6.53")));
        QVERIFY(!VersionComparator::isNewer(QStringLiteral("0.7"), QStringLiteral("0.6.53")));
        QCOMPARE(VersionComparator::compare(QStringLiteral("1.2.3"), QStringLiteral("1.2.4")), -1);
        QCOMPARE(VersionComparator::compare(QStringLiteral("1.2.4"), QStringLiteral("1.2.4")), 0);
        QCOMPARE(VersionComparator::compare(QStringLiteral("1.2.5"), QStringLiteral("1.2.4")), 1);
        QCOMPARE(VersionComparator::compare(QStringLiteral("bad"), QStringLiteral("1.2.4")), -2);
    }

    void manifestParsingAndUrls()
    {
        QString normalized;
        QString error;
        QVERIFY(UpdateManifestParser::normalizeServerUrl(QStringLiteral("https://8.141.113.19/"),
                                                         &normalized, &error));
        QCOMPARE(normalized, QStringLiteral("https://8.141.113.19"));
        QVERIFY(UpdateManifestParser::normalizeServerUrl(QStringLiteral("http://127.0.0.1:8080"),
                                                         &normalized, &error));
        QCOMPARE(normalized, QStringLiteral("http://127.0.0.1:8080"));
        QVERIFY(!UpdateManifestParser::normalizeServerUrl(QStringLiteral("http://example.com"),
                                                          &normalized, &error));
        QVERIFY(!UpdateManifestParser::normalizeServerUrl(QStringLiteral("https://a.com/path"),
                                                          &normalized, &error));
        QVERIFY(!UpdateManifestParser::normalizeServerUrl(QStringLiteral("https://u@a.com"),
                                                          &normalized, &error));

        const QUrl latest = UpdateManifestParser::latestUrl(
            QStringLiteral("https://8.141.113.19"), QStringLiteral("windows"),
            QStringLiteral("x64"), QStringLiteral("stable"), &error);
        QVERIFY2(latest.isValid(), qPrintable(error));
        QCOMPARE(latest.path(), QStringLiteral("/api/v1/update/latest"));
        QVERIFY(latest.query().contains(QStringLiteral("platform=windows")));
        QVERIFY(latest.query().contains(QStringLiteral("arch=x64")));
        QVERIFY(latest.query().contains(QStringLiteral("channel=stable")));

        const QString sha = QString(64, QLatin1Char('a'));
        const QString url = QStringLiteral("https://8.141.113.19/downloads/DNote-0.7.0-windows-x64.zip");
        const QByteArray good = payload(QStringLiteral("0.7.0"), url, 12345, sha);
        UpdateInfo info;
        UpdateError parseError;
        QVERIFY2(UpdateManifestParser::parse(good, QStringLiteral("windows"),
                                             QStringLiteral("x64"), QStringLiteral("stable"),
                                             &info, &parseError),
                 qPrintable(parseError.message));
        QCOMPARE(info.version, QStringLiteral("0.7.0"));
        QCOMPARE(info.downloadUrl, url);
        QCOMPARE(info.sha256, sha);
        QCOMPARE(info.packageSize, 12345);
        QCOMPARE(info.releaseNotes, QStringLiteral("修复问题"));
        QVERIFY(!info.mandatory);

        // Uppercase SHA is normalized to lowercase.
        QByteArray upper = good;
        upper.replace(sha.toUtf8(), sha.toUpper().toUtf8());
        QVERIFY(UpdateManifestParser::parse(upper, QStringLiteral("windows"),
                                            QStringLiteral("x64"), QStringLiteral("stable"),
                                            &info, &parseError));
        QCOMPARE(info.sha256, sha);

        QVERIFY(parseFails(QByteArrayLiteral("not-json"), QStringLiteral("invalid_manifest")));
        QVERIFY(parseFails(payload(QStringLiteral("0.7"), url, 12345, sha),
                           QStringLiteral("invalid_version")));
        QVERIFY(parseFails(payload(QStringLiteral("0.7.0"), url, 12345, sha,
                                   QStringLiteral("linux")),
                           QStringLiteral("unsupported_platform")));
        QVERIFY(parseFails(payload(QStringLiteral("0.7.0"), url, 12345, sha,
                                   QStringLiteral("windows"), QStringLiteral("x64"),
                                   QStringLiteral("beta")),
                           QStringLiteral("unsupported_platform")));
        QVERIFY(parseFails(payload(QStringLiteral("0.7.0"),
                                   QStringLiteral("http://example.com/a.zip"), 12345, sha),
                           QStringLiteral("invalid_url")));
        QVERIFY(parseFails(payload(QStringLiteral("0.7.0"), url, 0, sha),
                           QStringLiteral("invalid_size")));
        QVERIFY(parseFails(payload(QStringLiteral("0.7.0"), url, 12345,
                                   QStringLiteral("abc")),
                           QStringLiteral("invalid_sha256")));
        QVERIFY(parseFails(QByteArray(UpdateManifestParser::MaxManifestBytes + 1, 'x'),
                           QStringLiteral("response_too_large")));
        QJsonObject noPackage;
        noPackage.insert(QStringLiteral("version"), QStringLiteral("0.7.0"));
        noPackage.insert(QStringLiteral("channel"), QStringLiteral("stable"));
        noPackage.insert(QStringLiteral("platform"), QStringLiteral("windows"));
        noPackage.insert(QStringLiteral("arch"), QStringLiteral("x64"));
        QVERIFY(parseFails(QJsonDocument(noPackage).toJson(QJsonDocument::Compact),
                           QStringLiteral("invalid_manifest")));

        // Unknown fields are ignored for forward compatibility.
        QJsonObject extended = QJsonDocument::fromJson(good).object();
        extended.insert(QStringLiteral("futureField"), QStringLiteral("ok"));
        QVERIFY(UpdateManifestParser::parse(QJsonDocument(extended).toJson(QJsonDocument::Compact),
                                            QStringLiteral("windows"), QStringLiteral("x64"),
                                            QStringLiteral("stable"), &info, &parseError));
        QVERIFY(!info.hasDelta());

        // Optional incremental package metadata.
        const QString deltaSha = QString(64, QLatin1Char('c'));
        QJsonObject delta;
        delta.insert(QStringLiteral("fromVersion"), QStringLiteral("0.6.53"));
        delta.insert(QStringLiteral("url"),
                     QStringLiteral("https://8.141.113.19/downloads/DNote-0.7.0-from-0.6.53.zip"));
        delta.insert(QStringLiteral("size"), 4096);
        delta.insert(QStringLiteral("sha256"), deltaSha.toUpper());
        extended.insert(QStringLiteral("delta"), delta);
        QVERIFY2(UpdateManifestParser::parse(QJsonDocument(extended).toJson(QJsonDocument::Compact),
                                             QStringLiteral("windows"), QStringLiteral("x64"),
                                             QStringLiteral("stable"), &info, &parseError),
                 qPrintable(parseError.message));
        QVERIFY(info.hasDelta());
        QCOMPARE(info.deltaFromVersion, QStringLiteral("0.6.53"));
        QCOMPARE(info.deltaUrl,
                 QStringLiteral("https://8.141.113.19/downloads/DNote-0.7.0-from-0.6.53.zip"));
        QCOMPARE(info.deltaSize, 4096);
        QCOMPARE(info.deltaSha256, deltaSha);

        auto parseDeltaFails = [&](const QJsonObject &badDelta, const QString &code) {
            QJsonObject broken = extended;
            broken.insert(QStringLiteral("delta"), badDelta);
            UpdateInfo parsed;
            UpdateError failure;
            if (UpdateManifestParser::parse(QJsonDocument(broken).toJson(QJsonDocument::Compact),
                                            QStringLiteral("windows"), QStringLiteral("x64"),
                                            QStringLiteral("stable"), &parsed, &failure)) {
                return false;
            }
            return failure.code == code;
        };
        QJsonObject badDelta = delta;
        badDelta.insert(QStringLiteral("fromVersion"), QStringLiteral("bad"));
        QVERIFY(parseDeltaFails(badDelta, QStringLiteral("invalid_version")));
        badDelta = delta;
        badDelta.insert(QStringLiteral("url"), QStringLiteral("http://example.com/a.zip"));
        QVERIFY(parseDeltaFails(badDelta, QStringLiteral("invalid_url")));
        badDelta = delta;
        badDelta.insert(QStringLiteral("sha256"), QStringLiteral("abc"));
        QVERIFY(parseDeltaFails(badDelta, QStringLiteral("invalid_sha256")));
        badDelta = delta;
        badDelta.insert(QStringLiteral("size"), 0);
        QVERIFY(parseDeltaFails(badDelta, QStringLiteral("invalid_size")));
    }

    void packageVerifier()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/sample.bin");
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("abc");
        }
        QCOMPARE(UpdatePackageVerifier::sha256OfFile(path),
                 QStringLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
        QVERIFY(UpdatePackageVerifier::isValidSha256(QString(64, QLatin1Char('A'))));
        QVERIFY(!UpdatePackageVerifier::isValidSha256(QStringLiteral("not-sha")));
        QVERIFY(UpdatePackageVerifier::sha256OfFile(directory.path() + QStringLiteral("/missing"))
                    .isEmpty());

        QCOMPARE(UpdatePackageVerifier::safeFileName(
                     QStringLiteral("https://example.com/downloads/DNote%200.7.0.zip?x=1"),
                     QStringLiteral("fallback.bin")),
                 QStringLiteral("DNote_0.7.0.zip"));
        QCOMPARE(UpdatePackageVerifier::safeFileName(QStringLiteral("https://example.com/"),
                                                     QStringLiteral("fallback.bin")),
                 QStringLiteral("fallback.bin"));
        QCOMPARE(UpdatePackageVerifier::safeFileName(
                     QStringLiteral("https://example.com/downloads/.."),
                     QStringLiteral("fallback.bin")),
                 QStringLiteral("fallback.bin"));
    }

    void checkUpdateFlow()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
        const QString downloadUrl =
            QStringLiteral("https://8.141.113.19/downloads/DNote-0.7.0-windows-x64.zip");
        const QString sha = QString(64, QLatin1Char('b'));

        // Newer version available.
        {
            UpdateService service;
            server.response = MockResponse();
            server.response.body = payload(QStringLiteral("0.7.0"), downloadUrl, 12345, sha);
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(serverUrl, QStringLiteral("0.6.53"),
                                    QStringLiteral("windows"), QStringLiteral("x64"),
                                    QStringLiteral("stable"));
            QVERIFY2(spy.wait(5000), "checkFinished timeout");
            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.at(0).at(0).value<UpdateCheckResult>(),
                     UpdateCheckResult::UpdateAvailable);
            const UpdateInfo info = spy.at(0).at(1).value<UpdateInfo>();
            QCOMPARE(info.version, QStringLiteral("0.7.0"));
            QCOMPARE(info.sha256, sha);
            QVERIFY(!spy.at(0).at(2).value<UpdateError>().isError());
            QVERIFY(server.lastRequestLine.contains("/api/v1/update/latest?"));
            QVERIFY(server.lastRequestLine.contains("platform=windows"));
            QVERIFY(server.lastRequestLine.contains("arch=x64"));
            QVERIFY(server.lastRequestLine.contains("channel=stable"));
            QVERIFY(server.lastRequestHeaders.toLower().contains("user-agent: dnote-updater/1"));
        }

        // Already up to date.
        {
            UpdateService service;
            server.response = MockResponse();
            server.response.body = payload(QStringLiteral("0.6.53"), downloadUrl, 12345, sha);
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(serverUrl, QStringLiteral("0.6.53"),
                                    QStringLiteral("windows"), QStringLiteral("x64"),
                                    QStringLiteral("stable"));
            QVERIFY(spy.wait(5000));
            QCOMPARE(spy.at(0).at(0).value<UpdateCheckResult>(),
                     UpdateCheckResult::UpToDate);
        }

        // HTTP error.
        {
            UpdateService service;
            server.response = MockResponse();
            server.response.status = 500;
            server.response.body = QByteArrayLiteral("server error");
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(serverUrl, QStringLiteral("0.6.53"),
                                    QStringLiteral("windows"), QStringLiteral("x64"),
                                    QStringLiteral("stable"));
            QVERIFY(spy.wait(5000));
            QCOMPARE(spy.at(0).at(0).value<UpdateCheckResult>(), UpdateCheckResult::Error);
            QCOMPARE(spy.at(0).at(2).value<UpdateError>().code,
                     QStringLiteral("http_status"));
        }

        // Invalid JSON.
        {
            UpdateService service;
            server.response = MockResponse();
            server.response.body = QByteArrayLiteral("not-json");
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(serverUrl, QStringLiteral("0.6.53"),
                                    QStringLiteral("windows"), QStringLiteral("x64"),
                                    QStringLiteral("stable"));
            QVERIFY(spy.wait(5000));
            QCOMPARE(spy.at(0).at(2).value<UpdateError>().code,
                     QStringLiteral("invalid_manifest"));
        }

        // Oversized response.
        {
            UpdateService service;
            server.response = MockResponse();
            server.response.body = QByteArray(UpdateManifestParser::MaxManifestBytes + 64, 'x');
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(serverUrl, QStringLiteral("0.6.53"),
                                    QStringLiteral("windows"), QStringLiteral("x64"),
                                    QStringLiteral("stable"));
            QVERIFY(spy.wait(5000));
            QCOMPARE(spy.at(0).at(2).value<UpdateError>().code,
                     QStringLiteral("response_too_large"));
        }

        // Timeout.
        {
            UpdateService service;
            service.setTimeoutMs(80);
            server.response = MockResponse();
            server.response.delayMs = 400;
            server.response.body = payload(QStringLiteral("0.7.0"), downloadUrl, 12345, sha);
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(serverUrl, QStringLiteral("0.6.53"),
                                    QStringLiteral("windows"), QStringLiteral("x64"),
                                    QStringLiteral("stable"));
            QVERIFY(spy.wait(5000));
            QCOMPARE(spy.at(0).at(2).value<UpdateError>().code,
                     QStringLiteral("timeout"));
        }

        // Redirect to another manifest URL.
        {
            UpdateService service;
            server.response = MockResponse();
            server.responder = [&server, serverUrl, downloadUrl, sha](const QByteArray &) {
                if (server.lastRequestLine.contains("/api/v1/update/latest")) {
                    MockResponse redirect;
                    redirect.status = 302;
                    redirect.location = (serverUrl + "/manifest.json").toUtf8();
                    return redirect;
                }
                MockResponse ok;
                ok.body = payload(QStringLiteral("0.7.0"), downloadUrl, 12345, sha);
                return ok;
            };
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(serverUrl, QStringLiteral("0.6.53"),
                                    QStringLiteral("windows"), QStringLiteral("x64"),
                                    QStringLiteral("stable"));
            QVERIFY(spy.wait(5000));
            QCOMPARE(spy.at(0).at(0).value<UpdateCheckResult>(),
                     UpdateCheckResult::UpdateAvailable);
            server.responder = nullptr;
        }

        // Invalid server URL is rejected before any request.
        {
            UpdateService service;
            QSignalSpy spy(&service, &UpdateService::checkFinished);
            service.checkForUpdates(QStringLiteral("http://example.com"),
                                    QStringLiteral("0.6.53"), QStringLiteral("windows"),
                                    QStringLiteral("x64"), QStringLiteral("stable"));
            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.at(0).at(2).value<UpdateError>().code, QStringLiteral("invalid_url"));
        }
    }

    // A desktop proxy environment that drops the NoteServer connection must
    // not affect update checks; the updater reaches the server directly.
    void updateCheckIgnoresEnvironmentProxy()
    {
        UpdateService service;
        QNetworkAccessManager *manager = service.findChild<QNetworkAccessManager *>();
        QVERIFY(manager);
        QCOMPARE(manager->proxy().type(), QNetworkProxy::NoProxy);
    }

    void downloadUpdateFlow()
    {
        MockHttpServer server;
        QVERIFY(server.listen());
        const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
        const QString downloadUrl = serverUrl + QStringLiteral("/downloads/DNote-0.7.0-windows-x64.zip");
        const QByteArray bytes("DNote update package bytes v1");

        // Successful download and verification.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.body = bytes;
            UpdateService service;
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            QSignalSpy progressSpy(&service, &UpdateService::downloadProgress);
            const UpdateInfo info = validInfo(downloadUrl, bytes);
            service.downloadPackage(info, directory.path());
            QVERIFY2(finishedSpy.wait(5000), "downloadFinished timeout");
            const QString path = finishedSpy.at(0).at(0).toString();
            const UpdateError error = finishedSpy.at(0).at(1).value<UpdateError>();
            QVERIFY2(!error.isError(), qPrintable(error.message));
            QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("DNote-0.7.0-windows-x64.zip"));
            QVERIFY(QFileInfo::exists(path));
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), bytes);
            QVERIFY(progressSpy.count() >= 1);
            QVERIFY(service.isBusy() == false);
        }

        // SHA-256 mismatch removes the downloaded file.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.body = bytes;
            UpdateService service;
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            UpdateInfo info = validInfo(downloadUrl, bytes);
            info.sha256 = QString(64, QLatin1Char('0'));
            service.downloadPackage(info, directory.path());
            QVERIFY(finishedSpy.wait(5000));
            QCOMPARE(finishedSpy.at(0).at(0).toString(), QString());
            QCOMPARE(finishedSpy.at(0).at(1).value<UpdateError>().code,
                     QStringLiteral("sha256_mismatch"));
            QVERIFY(QDir(directory.path()).entryList(QDir::Files).isEmpty());
        }

        // Oversized payload aborts and is removed.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.body = bytes + QByteArray(128, 'x');
            UpdateService service;
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            UpdateInfo info = validInfo(downloadUrl, bytes);
            info.packageSize = bytes.size();
            service.downloadPackage(info, directory.path());
            QVERIFY(finishedSpy.wait(5000));
            QCOMPARE(finishedSpy.at(0).at(1).value<UpdateError>().code,
                     QStringLiteral("size_mismatch"));
            QVERIFY(QDir(directory.path()).entryList(QDir::Files).isEmpty());
        }

        // Short payload fails size verification.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.body = bytes;
            UpdateService service;
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            UpdateInfo info = validInfo(downloadUrl, bytes);
            info.packageSize = bytes.size() + 32;
            service.downloadPackage(info, directory.path());
            QVERIFY(finishedSpy.wait(5000));
            QCOMPARE(finishedSpy.at(0).at(1).value<UpdateError>().code,
                     QStringLiteral("size_mismatch"));
            QVERIFY(QDir(directory.path()).entryList(QDir::Files).isEmpty());
        }

        // HTTP 404 fails with http_status.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.status = 404;
            UpdateService service;
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            service.downloadPackage(validInfo(downloadUrl, bytes), directory.path());
            QVERIFY(finishedSpy.wait(5000));
            QCOMPARE(finishedSpy.at(0).at(1).value<UpdateError>().code,
                     QStringLiteral("http_status"));
            QVERIFY(QDir(directory.path()).entryList(QDir::Files).isEmpty());
        }

        // Cancel while downloading cleans up the partial file.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.delayMs = 500;
            server.response.body = bytes;
            UpdateService service;
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            service.downloadPackage(validInfo(downloadUrl, bytes), directory.path());
            QTest::qWait(50);
            service.cancel();
            QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 5000);
            QCOMPARE(finishedSpy.at(0).at(1).value<UpdateError>().code,
                     QStringLiteral("cancelled"));
            QVERIFY(QDir(directory.path()).entryList(QDir::Files).isEmpty());
        }

        // A slow but steady download longer than the timeout still succeeds:
        // the download timeout is an idle timeout reset by incoming bytes.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.body = bytes;
            server.response.chunkSize = 8;
            server.response.chunkDelayMs = 40;
            UpdateService service;
            service.setTimeoutMs(100);
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            service.downloadPackage(validInfo(downloadUrl, bytes), directory.path());
            QVERIFY2(finishedSpy.wait(5000), "slow download finished timeout");
            const UpdateError error = finishedSpy.at(0).at(1).value<UpdateError>();
            QVERIFY2(!error.isError(), qPrintable(error.message));
            QVERIFY(QFileInfo::exists(finishedSpy.at(0).at(0).toString()));
        }

        // A stalled download aborts after the idle timeout and removes the file.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            server.response = MockResponse();
            server.response.body = bytes;
            server.response.chunkSize = 8;
            server.response.chunkDelayMs = 250;
            UpdateService service;
            service.setTimeoutMs(80);
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            service.downloadPackage(validInfo(downloadUrl, bytes), directory.path());
            QVERIFY(finishedSpy.wait(5000));
            QCOMPARE(finishedSpy.at(0).at(0).toString(), QString());
            QCOMPARE(finishedSpy.at(0).at(1).value<UpdateError>().code,
                     QStringLiteral("timeout"));
            QVERIFY(QDir(directory.path()).entryList(QDir::Files).isEmpty());
        }

        // Non-HTTPS remote URL is rejected synchronously.
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            UpdateService service;
            QSignalSpy finishedSpy(&service, &UpdateService::downloadFinished);
            UpdateInfo info = validInfo(downloadUrl, bytes);
            info.downloadUrl = QStringLiteral("http://example.com/DNote.zip");
            service.downloadPackage(info, directory.path());
            QCOMPARE(finishedSpy.count(), 1);
            QCOMPARE(finishedSpy.at(0).at(1).value<UpdateError>().code,
                     QStringLiteral("invalid_url"));
        }
    }
};

QTEST_MAIN(TestUpdate)
#include "tst_update.moc"
