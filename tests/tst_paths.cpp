#include <QtTest>

#include "Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

namespace {

class ScopedEnv
{
public:
    explicit ScopedEnv(const char *name)
        : m_name(name)
        , m_saved(qgetenv(name))
        , m_hadValue(!m_saved.isEmpty() || qEnvironmentVariableIsSet(name))
    {
    }

    ~ScopedEnv()
    {
        if (m_hadValue)
            qputenv(m_name, m_saved);
        else
            qunsetenv(m_name);
    }

private:
    const char *m_name;
    QByteArray m_saved;
    bool m_hadValue = false;
};

} // namespace

class TestPaths : public QObject
{
    Q_OBJECT
private slots:
    void dataAndConfigRootsFollowPlatformRules()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString dataBase = QDir(directory.path()).filePath(QStringLiteral("data"));
        const QString configBase = QDir(directory.path()).filePath(QStringLiteral("config"));
        const QString localBase = QDir(directory.path()).filePath(QStringLiteral("local"));
        const QString roamingBase = QDir(directory.path()).filePath(QStringLiteral("roaming"));

        ScopedEnv dataHome("XDG_DATA_HOME");
        ScopedEnv configHome("XDG_CONFIG_HOME");
        ScopedEnv localAppData("LOCALAPPDATA");
        ScopedEnv appData("APPDATA");
        qputenv("XDG_DATA_HOME", dataBase.toUtf8());
        qputenv("XDG_CONFIG_HOME", configBase.toUtf8());
        qputenv("LOCALAPPDATA", localBase.toUtf8());
        qputenv("APPDATA", roamingBase.toUtf8());

#ifdef Q_OS_WIN
        QCOMPARE(Paths::dataRoot(), QDir(localBase).filePath(QStringLiteral("DNote")));
        QCOMPARE(Paths::configFile(),
                 QDir(roamingBase).filePath(QStringLiteral("DNote/DNote.conf")));
#else
        QCOMPARE(Paths::dataRoot(), QDir(dataBase).filePath(QStringLiteral("DNote")));
        QCOMPARE(Paths::configFile(),
                 QDir(configBase).filePath(QStringLiteral("DNote/DNote.conf")));
#endif
    }

    void ensureDirCreatesNestedDirectories()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString nested = QDir(directory.path()).filePath(QStringLiteral("a/b/c"));
        QVERIFY(Paths::ensureDir(nested));
        QVERIFY(QDir(nested).exists());
        QVERIFY(!Paths::ensureDir(QString()));
    }

    void openCodeConfigPathUsesPlatformRules()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configBase = QDir(directory.path()).filePath(QStringLiteral("xdg"));
        const QString explicitDir = QDir(directory.path()).filePath(QStringLiteral("opencode-dir"));

        ScopedEnv explicitPath("OPENCODE_CONFIG");
        ScopedEnv explicitConfigDir("OPENCODE_CONFIG_DIR");
        ScopedEnv configHome("XDG_CONFIG_HOME");
        qunsetenv("OPENCODE_CONFIG");
        qunsetenv("OPENCODE_CONFIG_DIR");
        qputenv("XDG_CONFIG_HOME", configBase.toUtf8());

        // OpenCode uses ~/.config/opencode (or XDG_CONFIG_HOME/opencode) on
        // Linux and Windows alike, so the default path follows the same rule.
        const QString configFile =
            QDir(configBase).filePath(QStringLiteral("opencode/opencode.json"));
        QVERIFY(Paths::ensureDir(QFileInfo(configFile).absolutePath()));
        QFile file(configFile);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{}");
        file.close();
        QCOMPARE(Paths::openCodeConfigPath(), configFile);

        const QString overridePath = QDir(directory.path()).filePath(QStringLiteral("custom.json"));
        qputenv("OPENCODE_CONFIG", overridePath.toUtf8());
        QCOMPARE(Paths::openCodeConfigPath(), QDir::cleanPath(overridePath));
        qunsetenv("OPENCODE_CONFIG");

        const QString dirConfig = QDir(explicitDir).filePath(QStringLiteral("opencode.json"));
        QVERIFY(Paths::ensureDir(explicitDir));
        QFile dirFile(dirConfig);
        QVERIFY(dirFile.open(QIODevice::WriteOnly));
        dirFile.write("{}");
        dirFile.close();
        qputenv("OPENCODE_CONFIG_DIR", explicitDir.toUtf8());
        QCOMPARE(Paths::openCodeConfigPath(), dirConfig);
    }
};

QTEST_GUILESS_MAIN(TestPaths)
#include "tst_paths.moc"
