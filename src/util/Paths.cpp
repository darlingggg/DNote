#include "Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

QString xdgDir(const char *variable, const QString &fallback)
{
    const QString base = qEnvironmentVariable(variable);
    return base.isEmpty() ? QDir::homePath() + fallback : base;
}

} // namespace

namespace Paths {

QString dataRoot()
{
    return xdgDir("XDG_DATA_HOME", QStringLiteral("/.local/share")) + QStringLiteral("/DNote");
}

QString configFile()
{
    return xdgDir("XDG_CONFIG_HOME", QStringLiteral("/.config")) + QStringLiteral("/DNote/DNote.conf");
}

bool ensureDir(const QString &path)
{
    if (path.isEmpty())
        return false;
    QDir dir;
    if (!dir.mkpath(path))
        return false;
    // Notes are private: keep the directories accessible to the owner only.
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return true;
}

} // namespace Paths
