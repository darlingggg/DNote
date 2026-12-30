#include "util/Logging.h"

#include "util/Paths.h"

#include <tiny_log/Logging.h>

#include <QDir>
#include <QMessageLogContext>
#include <QString>

#include <cstdio>
#include <memory>
#include <string>

namespace {

constexpr std::size_t kMaxLogBytes = 5 * 1024 * 1024;
constexpr std::size_t kMaxLogFiles = 3;

QtMessageHandler g_previousHandler = nullptr;
QString g_logPath;
bool g_installed = false;

logging::Level toTinyLevel(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return logging::Level::Debug;
    case QtInfoMsg:
        return logging::Level::Info;
    case QtWarningMsg:
        return logging::Level::Warn;
    case QtCriticalMsg:
        return logging::Level::Error;
    case QtFatalMsg:
        return logging::Level::Critical;
    }
    return logging::Level::Info;
}

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    QString text = message;
    if (context.category && qstrcmp(context.category, "default") != 0) {
        text = QStringLiteral("[%1] %2")
                   .arg(QString::fromUtf8(context.category), message);
    }
    const std::string utf8 = text.toUtf8().toStdString();
    const logging::SourceLocation location{
        context.file ? context.file : "qt",
        context.line,
        context.function ? context.function : "qt",
    };
    logging::GetDefaultLogger()->Print(toTinyLevel(type), utf8, location);

    if (g_previousHandler) {
        g_previousHandler(type, context, message);
    } else {
        std::fprintf(stderr, "%s\n", utf8.c_str());
        std::fflush(stderr);
    }
}

} // namespace

namespace Logging {

void install()
{
    if (g_installed)
        return;
    g_installed = true;

    const QString logDir = QDir(Paths::dataRoot()).filePath(QStringLiteral("logs"));
    QDir().mkpath(logDir);
    const QString path = QDir(logDir).filePath(QStringLiteral("dnote.log"));
    g_logPath = path;

    // TinyLogLibrary's sinks use std::ofstream with narrow paths, so pass the
    // path in the native local encoding.
    const std::string nativePath =
        QDir::toNativeSeparators(path).toLocal8Bit().toStdString();

    logging::Logger *logger = logging::GetDefaultLogger();
    logger->ClearSinks();
    logger->AddSink(std::make_shared<logging::RotatingFileSinkMT>(
        nativePath, kMaxLogBytes, kMaxLogFiles));
    logger->SetLevel(logging::Level::Debug);
    // Warning/Error/Critical flush immediately so diagnostics survive crashes.
    logger->SetFlushOnLevel(logging::Level::Warn);

    g_previousHandler = qInstallMessageHandler(messageHandler);
}

QString logFilePath()
{
    return g_logPath;
}

} // namespace Logging
