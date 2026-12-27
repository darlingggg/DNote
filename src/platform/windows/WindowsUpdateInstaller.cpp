#include "platform/update/UpdateInstaller.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUuid>

namespace {

QString quotePowerShell(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString findPowerShell()
{
    const QString systemRoot = qEnvironmentVariable("SystemRoot");
    if (!systemRoot.isEmpty()) {
        const QString bundled = QDir(systemRoot).filePath(
            QStringLiteral("System32/WindowsPowerShell/v1.0/powershell.exe"));
        if (QFileInfo::exists(bundled))
            return bundled;
    }
    return QStandardPaths::findExecutable(QStringLiteral("powershell"));
}

bool installDirectoryWritable(const QString &directory)
{
    QTemporaryFile probe(QDir(directory).filePath(
        QStringLiteral(".dnote-update-write-test-XXXXXX")));
    if (!probe.open())
        return false;
    probe.close();
    return true;
}

class WindowsUpdateInstaller : public UpdateInstaller
{
public:
    explicit WindowsUpdateInstaller(QObject *parent = nullptr)
        : UpdateInstaller(parent)
    {
    }

    bool canSelfInstall(QString *reason) const override
    {
        if (findPowerShell().isEmpty()) {
            if (reason)
                *reason = QStringLiteral("未找到 PowerShell，无法自动安装更新。");
            return false;
        }
        const QString installDir = QCoreApplication::applicationDirPath();
        if (installDir.isEmpty() || !installDirectoryWritable(installDir)) {
            if (reason)
                *reason = QStringLiteral("安装目录不可写，请以管理员身份运行或手动解压更新包。");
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
        const QString powershell = findPowerShell();
        if (powershell.isEmpty()) {
            if (error)
                *error = QStringLiteral("未找到 PowerShell");
            return false;
        }
        const QString executable = QCoreApplication::applicationFilePath();
        const QString installDir = QFileInfo(executable).absolutePath();
        const QString executableName = QFileInfo(executable).fileName();
        if (executableName.isEmpty() || installDir.isEmpty()) {
            if (error)
                *error = QStringLiteral("无法确定当前程序路径");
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
        const QString scriptPath = QDir(scriptDir).filePath(QStringLiteral("apply-update.ps1"));
        const QString stageDir = QDir(scriptDir).filePath(QStringLiteral("stage"));
        const QString logPath = QDir::temp().filePath(QStringLiteral("DNote-update-error.log"));
        const QString exePath = QDir(installDir).filePath(executableName);
        const QString backupPath =
            QDir(installDir).filePath(executableName + QStringLiteral(".bak"));
        const QString package = QDir::toNativeSeparators(QFileInfo(packagePath).absoluteFilePath());
        const QString targetDir = QDir::toNativeSeparators(installDir);
        const QString targetExe = QDir::toNativeSeparators(exePath);
        const QString targetBackup = QDir::toNativeSeparators(backupPath);
        const QString stage = QDir::toNativeSeparators(stageDir);
        const QString log = QDir::toNativeSeparators(logPath);

        const QString script = QStringLiteral(
            "$ErrorActionPreference = 'Stop'\n"
            "$pidToWait = %1\n"
            "$stage = %2\n"
            "$installDir = %3\n"
            "$targetExe = %4\n"
            "$targetName = %5\n"
            "$backup = %6\n"
            "$package = %7\n"
            "$log = %8\n"
            "try {\n"
            "  $waited = 0\n"
            "  while ((Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) -and ($waited -lt 60)) {\n"
            "    Start-Sleep -Milliseconds 500\n"
            "    $waited = $waited + 0.5\n"
            "  }\n"
            "  Start-Sleep -Milliseconds 400\n"
            "  if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }\n"
            "  Expand-Archive -LiteralPath $package -DestinationPath $stage -Force\n"
            "  $source = $stage\n"
            "  $topDirs = @(Get-ChildItem -LiteralPath $stage -Directory)\n"
            "  $root = $topDirs |\n"
            "    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName $targetName) } |\n"
            "    Select-Object -First 1\n"
            "  if ($root) { $source = $root.FullName }\n"
            "  elseif ($topDirs.Count -eq 1) { $source = $topDirs[0].FullName }\n"
            "  if (Test-Path -LiteralPath $targetExe) {\n"
            "    Copy-Item -LiteralPath $targetExe -Destination $backup -Force -ErrorAction SilentlyContinue\n"
            "  }\n"
            "  Get-ChildItem -LiteralPath $source -Recurse -File | ForEach-Object {\n"
            "    $relative = $_.FullName.Substring($source.Length).TrimStart([char]92)\n"
            "    $destination = Join-Path $installDir $relative\n"
            "    $parent = Split-Path -Parent $destination\n"
            "    if ($parent -and -not (Test-Path -LiteralPath $parent)) {\n"
            "      New-Item -ItemType Directory -Path $parent -Force | Out-Null\n"
            "    }\n"
            "    Copy-Item -LiteralPath $_.FullName -Destination $destination -Force\n"
            "  }\n"
            "  Start-Process -FilePath $targetExe -WorkingDirectory $installDir\n"
            "} catch {\n"
            "  Add-Content -LiteralPath $log -Value ((Get-Date).ToString('s') + ' ' + $_.Exception.Message)\n"
            "} finally {\n"
            "  if (Test-Path -LiteralPath $stage) {\n"
            "    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue\n"
            "  }\n"
            "  Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue\n"
            "}\n")
            .arg(QString::number(QCoreApplication::applicationPid()),
                 quotePowerShell(stage),
                 quotePowerShell(targetDir),
                 quotePowerShell(targetExe),
                 quotePowerShell(executableName),
                 quotePowerShell(targetBackup),
                 quotePowerShell(package),
                 quotePowerShell(log));

        QFile scriptFile(scriptPath);
        if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = QStringLiteral("无法写入更新脚本");
            return false;
        }
        scriptFile.write(script.toUtf8());
        scriptFile.close();

        const bool started = QProcess::startDetached(
            powershell,
            QStringList{QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                        QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
                        QStringLiteral("-File"), scriptPath},
            installDir);
        if (!started) {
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
    return new WindowsUpdateInstaller(parent);
}
