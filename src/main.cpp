#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDebug>
#include <QFileInfo>
#include <QIcon>

#include "DNoteVersion.h"
#include "app/AppController.h"
#include "app/SingleInstance.h"
#include "app/SmokeTest.h"
#include "platform/Console.h"
#include "platform/UserIdentity.h"
#include "ui/Theme.h"
#include "util/Logging.h"

int main(int argc, char *argv[])
{
    Platform::Console::attachParent();
    Logging::install();
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("DNote"));
    QApplication::setApplicationVersion(QStringLiteral(DNOTE_VERSION));
    QApplication::setOrganizationName(QStringLiteral("DNote"));
    QApplication::setDesktopFileName(QStringLiteral("dnote"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app/dnote.ico")));
    Theme::ensureFontsLoaded();
    QApplication::setFont(Theme::uiFont());

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("DNote - desktop sticky notes"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption smokeOption(QStringLiteral("smoke-test"), QStringLiteral("Run headless smoke test"));
    QCommandLineOption newOption(QStringLiteral("new"), QStringLiteral("Create a new note"));
    QCommandLineOption showAllOption(QStringLiteral("show-all"), QStringLiteral("Show all notes"));
    QCommandLineOption hideAllOption(QStringLiteral("hide-all"), QStringLiteral("Hide all notes"));
    QCommandLineOption toggleOption(QStringLiteral("toggle"), QStringLiteral("Toggle all notes"));
    QCommandLineOption libraryOption(QStringLiteral("library"), QStringLiteral("Open the note library"));
    QCommandLineOption archiveOption(QStringLiteral("archive"),
                                     QStringLiteral("Alias for --library"));
    archiveOption.setFlags(QCommandLineOption::HiddenFromHelp);
    QCommandLineOption importLibraryOption(QStringLiteral("import-library"),
                                           QStringLiteral("Import a Markdown folder into the note library"),
                                           QStringLiteral("directory"));
    QCommandLineOption preferencesOption(QStringLiteral("preferences"), QStringLiteral("Open preferences"));
    QCommandLineOption recallOption(QStringLiteral("recall"), QStringLiteral("Open memory recall"));
    QCommandLineOption quitOption(QStringLiteral("quit"), QStringLiteral("Quit the running instance"));
    parser.addOptions({smokeOption, newOption, showAllOption, hideAllOption, toggleOption,
                       libraryOption, archiveOption, importLibraryOption,
                       preferencesOption, recallOption, quitOption});
    parser.process(app);

    QString command;
    if (parser.isSet(newOption))
        command = QStringLiteral("new");
    else if (parser.isSet(showAllOption))
        command = QStringLiteral("show-all");
    else if (parser.isSet(hideAllOption))
        command = QStringLiteral("hide-all");
    else if (parser.isSet(toggleOption))
        command = QStringLiteral("toggle");
    else if (parser.isSet(libraryOption) || parser.isSet(archiveOption))
        command = QStringLiteral("library");
    else if (parser.isSet(importLibraryOption)) {
        const QString folder = parser.value(importLibraryOption);
        const QString absolute = folder.isEmpty() ? QString()
                                                  : QFileInfo(folder).absoluteFilePath();
        command = QStringLiteral("import-library:") + absolute;
    }
    else if (parser.isSet(preferencesOption))
        command = QStringLiteral("preferences");
    else if (parser.isSet(recallOption))
        command = QStringLiteral("recall");
    else if (parser.isSet(quitOption))
        command = QStringLiteral("quit");

    if (parser.isSet(smokeOption))
        return SmokeTest::run();

    const QString instanceKey = QStringLiteral("DNote-") + Platform::currentUserToken();
    SingleInstance instance(instanceKey);
    if (!instance.acquire()) {
        if (!instance.notifyExisting(command.isEmpty() ? QStringLiteral("show-all") : command)) {
            qWarning() << "DNote: another instance is running but could not be reached";
            return 1;
        }
        return 0;
    }

    AppController controller;
    QObject::connect(&instance, &SingleInstance::commandReceived,
                     &controller, &AppController::handleCommand);
    controller.start();
    if (!command.isEmpty())
        controller.handleCommand(command);
    return app.exec();
}
