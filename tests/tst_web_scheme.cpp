#include "DnoteUrlSchemeHandler.h"
#include "util/Paths.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

class TestWebScheme : public QObject
{
    Q_OBJECT
private slots:
    void appResourcePathRejectsTraversal()
    {
        QCOMPARE(DnoteUrlSchemeHandler::appResourcePath(QUrl(QStringLiteral("dnote://app/index.html"))),
                 QStringLiteral(":/web/index.html"));
        QCOMPARE(DnoteUrlSchemeHandler::appResourcePath(QUrl(QStringLiteral("dnote://app/"))),
                 QStringLiteral(":/web/index.html"));
        QCOMPARE(DnoteUrlSchemeHandler::appResourcePath(QUrl(QStringLiteral("dnote://app/assets/app.js"))),
                 QStringLiteral(":/web/assets/app.js"));
        QVERIFY(DnoteUrlSchemeHandler::appResourcePath(QUrl(QStringLiteral("dnote://app/../secret"))).isEmpty());
        QVERIFY(DnoteUrlSchemeHandler::appResourcePath(QUrl(QStringLiteral("dnote://app/a\\b"))).isEmpty());
    }

    void mediaFilePathServesOnlyAttachments()
    {
        QTemporaryDir home;
        QVERIFY(home.isValid());
#ifdef Q_OS_WIN
        qputenv("LOCALAPPDATA", home.path().toUtf8());
#else
        qputenv("XDG_DATA_HOME", home.path().toUtf8());
#endif
        const QString directory = Paths::dataRoot() + QStringLiteral("/attachments/note-a");
        QVERIFY(QDir().mkpath(directory));
        const QString filePath = directory + QStringLiteral("/image.png");
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("png");
        file.close();

        const QString canonical = QFileInfo(filePath).canonicalFilePath();
        QCOMPARE(DnoteUrlSchemeHandler::mediaFilePath(QUrl(QStringLiteral("dnote://media/note-a/image.png"))),
                 canonical);
        QVERIFY(DnoteUrlSchemeHandler::mediaFilePath(QUrl(QStringLiteral("dnote://media/note-a/missing.png"))).isEmpty());
        QVERIFY(DnoteUrlSchemeHandler::mediaFilePath(QUrl(QStringLiteral("dnote://media/note-a/../note-b/image.png"))).isEmpty());
        QVERIFY(DnoteUrlSchemeHandler::mediaFilePath(QUrl(QStringLiteral("dnote://media/note-a/sub/image.png"))).isEmpty());
        QVERIFY(DnoteUrlSchemeHandler::mediaFilePath(QUrl(QStringLiteral("dnote://media/../image.png"))).isEmpty());
    }
};

QTEST_MAIN(TestWebScheme)
#include "tst_web_scheme.moc"