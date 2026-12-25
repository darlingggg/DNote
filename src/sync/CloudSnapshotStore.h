#pragma once

#include "sync/CloudTypes.h"

#include <QHash>
#include <QString>

#include <atomic>
#include <memory>

/**
 * @brief Builds portable snapshots and atomically restores them into a store.
 */
class CloudSnapshotStore
{
public:
    /**
     * @brief Builds a manifest and attachment blob sources from a local store.
     *
     * Reads notes, note_processing, memories and managed attachment files from
     * rootPath. Fails if a listed attachment is missing, outside its note's
     * attachment directory, or larger than the attachment limit.
     * @param cancel Optional cancellation flag checked between files/notes.
     */
    static bool exportSnapshot(const QString &rootPath, const QString &dnoteVersion,
                               CloudExportData *data, QString *error = nullptr,
                               const std::shared_ptr<std::atomic_bool> &cancel = nullptr);

    /**
     * @brief Restores a parsed portable snapshot into rootPath.
     *
     * Expects blobFiles to map each referenced SHA-256 to a verified local file
     * (typically downloaded into a temporary directory). The current database
     * and attachments are backed up under backup/cloud-restore-* before any
     * change; any failure leaves the previous data intact.
     *
     * @param backupPath Optional output for the created backup directory.
     * @param cancel Optional cancellation flag checked before irreversible steps.
     */
    static bool restoreSnapshot(const QString &rootPath, const CloudSnapshot &portable,
                                const QHash<QString, QString> &blobFiles,
                                QString *backupPath = nullptr, QString *error = nullptr,
                                const std::shared_ptr<std::atomic_bool> &cancel = nullptr);
};
