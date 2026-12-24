#pragma once

#include "memory/MemoryTypes.h"
#include "model/Note.h"

#include <QDateTime>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

inline constexpr qint64 CloudMaxAttachmentBytes = 10 * 1024 * 1024;
inline constexpr qint64 CloudMaxSnapshotBytes = 64 * 1024 * 1024;

/**
 * @brief One attachment file referenced by a snapshot manifest.
 */
struct CloudAttachment {
    QString noteId;
    QString filename;
    QString sha256;
    qint64 size = 0;
};

/**
 * @brief Local source of one attachment blob during snapshot export/upload.
 */
struct CloudBlobSource {
    QString sha256;
    qint64 size = 0;
    QString filePath;
};

/**
 * @brief Portable representation of a DNote snapshot.
 *
 * Notes in this structure use relative attachment filenames and portable
 * `dnote-attachment://` placeholders in contentHtml; the store converts them
 * to local file URLs during export/restore.
 */
struct CloudSnapshot {
    int formatVersion = 1;
    QString dnoteVersion;
    QString exportedAt;
    QList<Note> notes;
    QList<NoteProcessing> processing;
    QList<MemoryItem> memories;
    QList<CloudAttachment> attachments;
};

/**
 * @brief Result of building a snapshot from the local store.
 */
struct CloudExportData {
    CloudSnapshot snapshot;
    QByteArray manifestJson;
    QString manifestSha256;
    QList<CloudBlobSource> blobs;
};

/**
 * @brief Server snapshot status returned by GET /sync/status.
 */
struct CloudSnapshotStatus {
    qint64 revision = 0;
    bool hasSnapshot = false;
    QString updatedAt;
    QString sha256;
    int notes = 0;
    int noteProcessing = 0;
    int memories = 0;
    int attachments = 0;
    qint64 blobBytes = 0;
};

/**
 * @brief Error reported by cloud operations.
 */
struct CloudError {
    QString code;
    QString message;
    int httpStatus = 0;
    qint64 currentRevision = -1;
    bool isError() const { return !code.isEmpty(); }
    void clear()
    {
        code.clear();
        message.clear();
        httpStatus = 0;
        currentRevision = -1;
    }
};

/**
 * @brief Authenticated cloud session (never contains a plaintext password).
 */
struct CloudAuthSession {
    QString serverUrl;
    QString username;
    QString token;
    QDateTime expiresAt;
    QString userId;
    bool isValid() const { return !serverUrl.isEmpty() && !token.isEmpty(); }
};

/**
 * @brief Snapshot upload result metadata.
 */
struct CloudUploadResult {
    qint64 revision = 0;
    QString updatedAt;
    QString sha256;
    int notes = 0;
    int noteProcessing = 0;
    int memories = 0;
    int attachments = 0;
    qint64 blobBytes = 0;
};

/**
 * @brief Snapshot restore result metadata.
 */
struct CloudRestoreResult {
    qint64 revision = 0;
    QString updatedAt;
    QString backupPath;
    int notes = 0;
    int noteProcessing = 0;
    int memories = 0;
    int attachments = 0;
};

Q_DECLARE_METATYPE(CloudError)
Q_DECLARE_METATYPE(CloudAuthSession)
Q_DECLARE_METATYPE(CloudUploadResult)
Q_DECLARE_METATYPE(CloudRestoreResult)
