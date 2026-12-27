#include "platform/update/UpdateInstaller.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUuid>

namespace {

QString quoteShell(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

class LinuxUpdateInstaller : public UpdateInstaller
{
public:
    explicit LinuxUpdateInstaller(QObject *parent = nullptr)
        : UpdateInstaller(parent)
    {
    }

    bool canSelfInstall(QString *reason) const override
    {
        if (QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty()) {
            if (reason)
                *reason = QStringLiteral("未找到 pkexec，无法自动安装；请手动安装下载的 deb 包。");
            return false;
        }
        if (QStandardPaths::findExecutable(QStringLiteral("apt-get")).isEmpty()) {
            if (reason)
                *reason = QStringLiteral("未找到 apt-get，无法自动安装；请手动安装下载的 deb 包。");
            return false;
        }
        if (QStandardPaths::findExecutable(QStringLiteral("sh")).isEmpty()) {
            if (reason)
                *reason = QStringLiteral("未找到 shell，无法自动安装。");
            return false;
        }
        return true;
    }

    bool installOnExit(const QString &packagePath, const UpdateInfo &info,
                       QString *error) override
    {
        if (!QFileInfo::exists(packagePath)) {
            if (error)
                *error = QStringLiteral("更新包不存在");
            return false;
        }
        const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
        const QString aptGet = QStandardPaths::findExecutable(QStringLiteral("apt-get"));
        const QString shell = QStandardPaths::findExecutable(QStringLiteral("sh"));
        if (pkexec.isEmpty() || aptGet.isEmpty() || shell.isEmpty()) {
            if (error)
                *error = QStringLiteral("当前系统缺少 pkexec 或 apt-get");
            return false;
        }
        const QString scriptDir = QDir::temp().filePath(
            QStringLiteral("DNote-update-%1-%2")
                .arg(QCoreApplication::applicationPid())
                .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
        if (!QDir().mkpath(scriptDir)) {
            if (error)
                *error = QStringLiteral("无法创建更新脚本目录");
            return false;
        }
        const QString scriptPath = QDir(scriptDir).filePath(QStringLiteral("apply-update.sh"));
        const QString executable = QCoreApplication::applicationFilePath();
        const QString package = QFileInfo(packagePath).absoluteFilePath();
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "pid=%1\n"
            "while kill -0 \"$pid\" 2>/dev/null; do sleep 0.5; done\n"
            "if %2 %3 install -y %4; then\n"
            "  nohup %5 >/dev/null 2>&1 &\n"
            "fi\n"
            "rm -f -- \"$0\"\n")
            .arg(QString::number(QCoreApplication::applicationPid()),
                 quoteShell(pkexec),
                 quoteShell(aptGet),
                 quoteShell(package),
                 quoteShell(executable));
        QFile scriptFile(scriptPath);
        if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = QStringLiteral("无法写入更新脚本");
            return false;
        }
        scriptFile.write(script.toUtf8());
        scriptFile.close();

        if (!QProcess::startDetached(shell, QStringList{scriptPath})) {
            if (error)
                *error = QStringLiteral("无法启动更新脚本");
            return false;
        }
        Q_UNUSED(info);
        return true;
    }
};

} // namespace

UpdateInstaller *createUpdateInstaller(QObject *parent)
{
    return new LinuxUpdateInstaller(parent);
}
