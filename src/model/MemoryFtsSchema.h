#pragma once

#include <QString>
#include <QStringList>

/**
 * @brief Version stored in store_meta to detect stale FTS tokenizers/indexes.
 */
inline constexpr auto kMemoryFtsVersion = "4";

/**
 * @brief Returns the DDL for the memory FTS5 table and its delete trigger.
 *
 * Shared by NoteStore migrations and MemoryStore index rebuilds so tokenizer
 * changes stay identical in both places.
 */
inline QStringList memoryFtsSchemaStatements()
{
    return {
        QStringLiteral(
            "CREATE VIRTUAL TABLE IF NOT EXISTS memories_fts USING fts5("
            "memory_id UNINDEXED, note_id UNINDEXED, title_tokens, content_tokens, "
            "keywords_tokens, tokenize=\"unicode61 tokenchars '+#._'\")"),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS memories_fts_delete AFTER DELETE ON memories "
            "BEGIN DELETE FROM memories_fts WHERE memory_id = old.id; END"),
    };
}
