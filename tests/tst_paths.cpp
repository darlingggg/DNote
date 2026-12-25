#include <QtTest>

#include "Paths.h"

#include <QDir>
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
};

QTEST_GUILESS_MAIN(TestPaths)
#include "tst_paths.moc"
