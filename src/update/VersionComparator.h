#pragma once

#include <QString>

/**
 * @brief Compares numeric DNote release versions.
 */
namespace VersionComparator {

/**
 * @brief Returns true when value is a strict major.minor.patch version.
 */
bool isValidVersion(const QString &value);

/**
 * @brief Compares two versions; returns -1, 0, 1, or -2 when either is invalid.
 */
int compare(const QString &left, const QString &right);

/**
 * @brief Returns true when candidate is a valid version newer than current.
 */
bool isNewer(const QString &candidate, const QString &current);

} // namespace VersionComparator
