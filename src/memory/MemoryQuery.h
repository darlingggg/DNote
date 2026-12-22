#pragma once

#include <QDate>
#include <QString>
#include <QStringList>

/**
 * @brief Parsed natural-language recall query for local memory search.
 */
struct MemoryQuery
{
    QString original;     ///< Original user question.
    QString searchText;   ///< Cleaned keywords joined with spaces.
    QStringList keywords; ///< Significant terms extracted from the question.
    QDate from;           ///< Inclusive start date when a time clue was found.
    QDate to;             ///< Inclusive end date when a time clue was found.

    /**
     * @brief Returns whether a date range was extracted.
     */
    bool hasDate() const { return from.isValid() && to.isValid(); }
};

/**
 * @brief Parses date clues and significant keywords from a recall question.
 * @param question Natural-language question.
 * @param today Reference date used for relative expressions.
 */
MemoryQuery parseMemoryQuery(const QString &question, const QDate &today);

/**
 * @brief Splits a query into search tokens: CJK bigrams/single chars and words.
 *
 * Latin/digit tokens preserve symbols such as C++, C# and R.
 */
QStringList memorySearchTokens(const QString &text);

/**
 * @brief Splits indexed text into tokens including CJK unigrams and bigrams.
 */
QStringList memoryIndexTokens(const QString &text);

/**
 * @brief Returns memoryIndexTokens() joined with spaces for FTS storage.
 */
QString memoryIndexTokenText(const QString &text);
