#include "Paths.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace {

#ifndef Q_OS_WIN
QString xdgDir(const char *variable, const QString &fallback)
{
    const QString base = qEnvironmentVariable(variable);
    return base.isEmpty() ? QDir::homePath() + fallback : base;
}
#endif

#ifdef Q_OS_WIN
QString windowsAppDataDir(const char *variable, const QString &fallbackSuffix)
{
    QString base = qEnvironmentVariable(variable);
    if (base.isEmpty())
        base = QDir::homePath() + fallbackSuffix;
    return base;
}
#endif

} // namespace

namespace Paths {

QString dataRoot()
{
#ifdef Q_OS_WIN
    QString base = windowsAppDataDir("LOCALAPPDATA", QStringLiteral("/AppData/Local"));
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(base).filePath(QStringLiteral("DNote"));
#else
    return xdgDir("XDG_DATA_HOME", QStringLiteral("/.local/share")) + QStringLiteral("/DNote");
#endif
}

QString webCacheDir()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
        .filePath(QStringLiteral("WebView2"));
}

QString configFile()
{
#ifdef Q_OS_WIN
    const QString base = windowsAppDataDir("APPDATA", QStringLiteral("/AppData/Roaming"));
    return QDir(base).filePath(QStringLiteral("DNote/DNote.conf"));
#else
    return xdgDir("XDG_CONFIG_HOME", QStringLiteral("/.config")) + QStringLiteral("/DNote/DNote.conf");
#endif
}

bool ensureDir(const QString &path)
{
    if (path.isEmpty())
        return false;
    QDir dir;
    if (!dir.mkpath(path))
        return false;
#ifndef Q_OS_WIN
    // Notes are private: keep the directories accessible to the owner only.
    // Windows relies on the ACL of the per-user profile directory instead.
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
#endif
    return true;
}

} // namespace Paths
