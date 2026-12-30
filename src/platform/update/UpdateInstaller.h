#pragma once

#include "update/UpdateTypes.h"

#include <QObject>
#include <QString>

/**
 * @brief Platform-neutral updater installation hook.
 *
 * The updater prepares the installation when the current process is still
 * running; the platform implementation schedules replacement/install for
 * after DNote exits.
 */
class UpdateInstaller : public QObject
{
    Q_OBJECT
public:
    explicit UpdateInstaller(QObject *parent = nullptr)
        : QObject(parent)
    {
    }
    ~UpdateInstaller() override = default;

    /**
     * @brief Returns true when the current install can be updated automatically.
     * @param reason Optional user-facing explanation when false.
     */
    virtual bool canSelfInstall(QString *reason = nullptr) const = 0;

    /**
     * @brief Schedules installation after the current process exits.
     * @param packagePath Verified update package path.
     * @param info Manifest info for diagnostics.
     * @param error Optional error message on failure.
     */
    virtual bool installOnExit(const QString &packagePath, const UpdateInfo &info,
                               QString *error = nullptr) = 0;
};

/**
 * @brief Creates the platform-specific update installer.
 */
UpdateInstaller *createUpdateInstaller(QObject *parent = nullptr);
