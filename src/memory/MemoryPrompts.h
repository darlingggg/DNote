#pragma once

#include "memory/MemoryTypes.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

/**
 * @brief One note or note chunk sent to the memory extraction model.
 */
struct MemoryExtractionInput
{
    QString key;        ///< Opaque key echoed back by the model.
    QString title;      ///< Note display title.
    QString location;   ///< Note library folder/category, when available.
    QString text;       ///< Plain-text note content (or chunk).
    QDateTime createdAt;
    QDateTime updatedAt;
    int chunkIndex = 0;
    int chunkCount = 1;
};

/**
 * @brief Parsed extraction result for one input key.
 */
struct ParsedMemoryEntry
{
    QString summary;
    QString eventTime;
    QStringList keywords;
    QList<MemoryItem> memories;
};

/**
 * @brief Result of parsing one model response.
 */
struct MemoryParseResult
{
    bool ok = false;
    QString error;
    QHash<QString, ParsedMemoryEntry> entries;
};

/**
 * @brief Returns the system prompt used for automatic note memory extraction.
 */
QString memoryExtractionSystemPrompt();

/**
 * @brief Serializes note inputs into the compact JSON user payload.
 */
QString memoryExtractionUserPayload(const QList<MemoryExtractionInput> &inputs);

/**
 * @brief Parses and validates the model's strict JSON response.
 * @param content Raw model message content, fences/prose tolerated.
 * @param expectedKeys Input keys that may be returned.
 */
MemoryParseResult parseMemoryExtractionResponse(const QString &content,
                                                const QStringList &expectedKeys);
