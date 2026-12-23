#include "Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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

QString configFile()
{
#ifdef Q_OS_WIN
    const QString base = windowsAppDataDir("APPDATA", QStringLiteral("/AppData/Roaming"));
    return QDir(base).filePath(QStringLiteral("DNote/DNote.conf"));
#else
    return xdgDir("XDG_CONFIG_HOME", QStringLiteral("/.config")) + QStringLiteral("/DNote/DNote.conf");
#endif
}

QString openCodeConfigPath()
{
    const QString explicitFile = qEnvironmentVariable("OPENCODE_CONFIG");
    if (!explicitFile.isEmpty())
        return QDir::cleanPath(explicitFile);

    const QString explicitDir = qEnvironmentVariable("OPENCODE_CONFIG_DIR");
    if (!explicitDir.isEmpty()) {
        const QDir directory(QDir::cleanPath(explicitDir));
        const QString json = directory.filePath(QStringLiteral("opencode.json"));
        if (QFileInfo::exists(json))
            return json;
        const QString jsonc = directory.filePath(QStringLiteral("opencode.jsonc"));
        if (QFileInfo::exists(jsonc))
            return jsonc;
        return json;
    }

    QString configRoot = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (configRoot.isEmpty())
        configRoot = QDir::homePath() + QStringLiteral("/.config");
    const QDir primary(QDir(configRoot).filePath(QStringLiteral("opencode")));
    const QString primaryJson = primary.filePath(QStringLiteral("opencode.json"));
    if (QFileInfo::exists(primaryJson))
        return primaryJson;
    const QString primaryJsonc = primary.filePath(QStringLiteral("opencode.jsonc"));
    if (QFileInfo::exists(primaryJsonc))
        return primaryJsonc;

#ifdef Q_OS_WIN
    // Some OpenCode builds and wrappers also probe APPDATA/LOCALAPPDATA.
    const QString appData = windowsAppDataDir("APPDATA", QStringLiteral("/AppData/Roaming"));
    const QString localAppData = windowsAppDataDir("LOCALAPPDATA", QStringLiteral("/AppData/Local"));
    const QStringList legacyDirs = {
        QDir(appData).filePath(QStringLiteral("opencode")),
        QDir(localAppData).filePath(QStringLiteral("opencode")),
    };
    for (const QString &root : legacyDirs) {
        const QDir directory(root);
        const QString json = directory.filePath(QStringLiteral("opencode.json"));
        if (QFileInfo::exists(json))
            return json;
        const QString jsonc = directory.filePath(QStringLiteral("opencode.jsonc"));
        if (QFileInfo::exists(jsonc))
            return jsonc;
    }
#endif
    return primaryJson;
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
