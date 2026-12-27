#include <QtTest>

#include "Settings.h"

#include <QTemporaryDir>

class TestSettings : public QObject
{
    Q_OBJECT
private slots:
    void defaultsAndPersistence()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QCOMPARE(settings.newShortcut(), QKeySequence(QStringLiteral("Alt+1")));
        QCOMPARE(settings.showAllShortcut(), QKeySequence(QStringLiteral("Alt+2")));
        QCOMPARE(settings.hideAllShortcut(), QKeySequence(QStringLiteral("Alt+3")));
        QCOMPARE(settings.firstRun(), true);

        settings.setNewShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+N")));
        settings.setShowAllShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
        settings.setHideAllShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+H")));
        settings.setFirstRun(false);
        settings.sync();

        Settings reloaded(path);
        QCOMPARE(reloaded.newShortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+N")));
        QCOMPARE(reloaded.showAllShortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+S")));
        QCOMPARE(reloaded.hideAllShortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+H")));
        QCOMPARE(reloaded.firstRun(), false);

        reloaded.restoreShortcutDefaults();
        QCOMPARE(reloaded.newShortcut(), QKeySequence(QStringLiteral("Alt+1")));
        QCOMPARE(reloaded.showAllShortcut(), QKeySequence(QStringLiteral("Alt+2")));
        QCOMPARE(reloaded.hideAllShortcut(), QKeySequence(QStringLiteral("Alt+3")));
    }

    // Clearing a shortcut must survive a restart; only a missing key may fall
    // back to the default.
    void clearedShortcutStaysCleared()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        settings.setNewShortcut(QKeySequence());
        settings.sync();

        Settings reloaded(path);
        QVERIFY(reloaded.newShortcut().isEmpty());
        QCOMPARE(reloaded.showAllShortcut(), QKeySequence(QStringLiteral("Alt+2")));
    }
    // Edge docking is on by default and its state survives a restart.
    void dockAtEdgesSetting()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QVERIFY(settings.dockAtEdges());

        settings.setDockAtEdges(false);
        QVERIFY(!settings.dockAtEdges());

        Settings reloaded(path);
        QVERIFY(!reloaded.dockAtEdges());
        reloaded.setDockAtEdges(true);
        QVERIFY(reloaded.dockAtEdges());
    }

    // An empty default font means "follow the theme" and must clear the key.
    void defaultFontFamilySetting()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QVERIFY(settings.defaultFontFamily().isEmpty());

        settings.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
        QCOMPARE(settings.defaultFontFamily(), QStringLiteral("DejaVu Sans"));
        Settings reloaded(path);
        QCOMPARE(reloaded.defaultFontFamily(), QStringLiteral("DejaVu Sans"));

        reloaded.setDefaultFontFamily(QString());
        QVERIFY(reloaded.defaultFontFamily().isEmpty());
    }

    void memoryEnabledSetting()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QVERIFY(settings.memoryEnabled());
        settings.setMemoryEnabled(false);
        QVERIFY(!settings.memoryEnabled());
        Settings reloaded(path);
        QVERIFY(!reloaded.memoryEnabled());
        reloaded.setMemoryEnabled(true);
        QVERIFY(Settings(path).memoryEnabled());
    }

    void recallShortcutSettings()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QCOMPARE(settings.recallShortcut(), QKeySequence(QStringLiteral("Ctrl+I")));
        settings.setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+J")));
        QCOMPARE(Settings(path).recallShortcut(), QKeySequence(QStringLiteral("Ctrl+J")));
        settings.restoreShortcutDefaults();
        QCOMPARE(Settings(path).recallShortcut(), QKeySequence(QStringLiteral("Ctrl+I")));
    }

    void featureCenterShortcutSettings()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QCOMPARE(settings.featureCenterShortcut(), QKeySequence(QStringLiteral("Alt+6")));
        settings.setFeatureCenterShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        QCOMPARE(Settings(path).featureCenterShortcut(),
                 QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        settings.restoreShortcutDefaults();
        QCOMPARE(Settings(path).featureCenterShortcut(), QKeySequence(QStringLiteral("Alt+6")));

        settings.setFeatureCenterShortcut(QKeySequence());
        QVERIFY(Settings(path).featureCenterShortcut().isEmpty());
    }

    void aiShortcutSettings()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QCOMPARE(settings.aiTranslateShortcut(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(settings.aiExplainShortcut(), QKeySequence(QStringLiteral("Alt+5")));

        settings.setAiTranslateShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+4")));
        settings.setAiExplainShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+5")));
        Settings reloaded(path);
        QCOMPARE(reloaded.aiTranslateShortcut(), QKeySequence(QStringLiteral("Ctrl+Alt+4")));
        QCOMPARE(reloaded.aiExplainShortcut(), QKeySequence(QStringLiteral("Ctrl+Alt+5")));

        reloaded.restoreShortcutDefaults();
        Settings defaults(path);
        QCOMPARE(defaults.aiTranslateShortcut(), QKeySequence(QStringLiteral("Alt+4")));
        QCOMPARE(defaults.aiExplainShortcut(), QKeySequence(QStringLiteral("Alt+5")));

        // Existing aiSummarize shortcut values migrate to aiExplain on read.
        QSettings legacy(path, QSettings::IniFormat);
        legacy.remove(QStringLiteral("shortcuts"));
        legacy.setValue(QStringLiteral("shortcuts/aiSummarize"),
                        QKeySequence(QStringLiteral("Ctrl+Alt+5")).toString(QKeySequence::PortableText));
        legacy.sync();
        Settings migrated(path);
        QCOMPARE(migrated.aiExplainShortcut(), QKeySequence(QStringLiteral("Ctrl+Alt+5")));
        migrated.setAiExplainShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+5")));
        QSettings afterWrite(path, QSettings::IniFormat);
        QVERIFY(!afterWrite.contains(QStringLiteral("shortcuts/aiSummarize")));
        QCOMPARE(afterWrite.value(QStringLiteral("shortcuts/aiExplain")).toString(),
                 QKeySequence(QStringLiteral("Ctrl+Shift+5")).toString(QKeySequence::PortableText));
    }
};

QTEST_MAIN(TestSettings)
#include "tst_settings.moc"
