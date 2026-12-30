#pragma once

#include <QString>

/**
 * @brief Verifies downloaded update packages and sanitizes target names.
 */
namespace UpdatePackageVerifier {

/**
 * @brief Returns true when hash is a 64-character hexadecimal SHA-256 value.
 */
bool isValidSha256(const QString &hash);

/**
 * @brief Computes the lowercase SHA-256 hex digest of a file, empty on failure.
 */
QString sha256OfFile(const QString &filePath);

/**
 * @brief Derives a safe local file name from a download URL.
 */
QString safeFileName(const QString &urlString, const QString &fallback);

} // namespace UpdatePackageVerifier
