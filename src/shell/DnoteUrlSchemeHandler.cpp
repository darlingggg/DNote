#include "DnoteUrlSchemeHandler.h"

#include "util/Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QResource>
#include <QUrl>
#include <QWebEngineUrlRequestJob>

#include <QStringList>

namespace {

QString mimeForPath(const QString &path)
{
    QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("js") || suffix == QLatin1String("mjs"))
        return QStringLiteral("text/javascript");
    if (suffix == QLatin1String("css"))
        return QStringLiteral("text/css");
    if (suffix == QLatin1String("html"))
        return QStringLiteral("text/html");
    if (suffix == QLatin1String("json"))
        return QStringLiteral("application/json");
    if (suffix == QLatin1String("svg"))
        return QStringLiteral("image/svg+xml");
    return QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
}

bool hasTraversal(const QString &path)
{
    return path.contains(QStringLiteral("..")) || path.contains(QLatin1Char('\\'));
}

} // namespace

DnoteUrlSchemeHandler::DnoteUrlSchemeHandler(QObject *parent)
    : QWebEngineUrlSchemeHandler(parent)
{
}

void DnoteUrlSchemeHandler::requestStarted(QWebEngineUrlRequestJob *job)
{
    const QUrl url = job->requestUrl();
    if (url.host() == QLatin1String("app"))
        handleApp(job, url);
    else if (url.host() == QLatin1String("media"))
        handleMedia(job, url);
    else
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
}

QString DnoteUrlSchemeHandler::appResourcePath(const QUrl &url)
{
    QString path = url.path();
    if (path.isEmpty() || path == QLatin1String("/"))
        path = QStringLiteral("/index.html");
    if (!path.startsWith(QLatin1Char('/')) || hasTraversal(path))
        return QString();
    return QStringLiteral(":/web") + path;
}

QString DnoteUrlSchemeHandler::mediaFilePath(const QUrl &url)
{
    const QString path = url.path();
    if (!path.startsWith(QLatin1Char('/')) || hasTraversal(path))
        return QString();
    const QStringList parts = path.mid(1).split(QLatin1Char('/'));
    if (parts.size() != 2 || parts.at(0).isEmpty() || parts.at(1).isEmpty())
        return QString();
    const QString noteId = parts.at(0);
    const QString filename = parts.at(1);
    if (noteId == QLatin1String(".") || noteId == QLatin1String("..")
        || filename.contains(QLatin1Char('/')) || filename == QLatin1String(".")
        || filename == QLatin1String(".."))
        return QString();

    const QString directory = QDir(Paths::dataRoot()).filePath(QStringLiteral("attachments/") + noteId);
    const QFileInfo directoryInfo(directory);
    const QFileInfo fileInfo(QDir(directory).filePath(filename));
    const QString canonicalDir = directoryInfo.canonicalFilePath();
    const QString canonicalFile = fileInfo.canonicalFilePath();
    if (canonicalDir.isEmpty() || canonicalFile.isEmpty()
        || !canonicalFile.startsWith(canonicalDir + QLatin1Char('/')))
        return QString();
    if (!fileInfo.isFile())
        return QString();
    return canonicalFile;
}

void DnoteUrlSchemeHandler::handleApp(QWebEngineUrlRequestJob *job, const QUrl &url)
{
    const QString resourcePath = appResourcePath(url);
    if (resourcePath.isEmpty()) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }
    auto *file = new QFile(resourcePath);
    if (!file->exists() || !file->open(QIODevice::ReadOnly)) {
        delete file;
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }
    job->reply(mimeForPath(resourcePath).toUtf8(), file);
}

void DnoteUrlSchemeHandler::handleMedia(QWebEngineUrlRequestJob *job, const QUrl &url)
{
    const QString path = mediaFilePath(url);
    if (path.isEmpty()) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }
    auto *file = new QFile(path);
    if (!file->open(QIODevice::ReadOnly)) {
        delete file;
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }
    job->reply(mimeForPath(path).toUtf8(), file);
}
