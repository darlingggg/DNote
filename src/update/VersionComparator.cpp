#include "update/VersionComparator.h"

#include <QList>
#include <QStringList>

namespace {

bool parseVersion(const QString &value, QList<int> *parts)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty() || trimmed != value)
        return false;
    const QStringList segments = trimmed.split(QLatin1Char('.'));
    if (segments.size() != 3)
        return false;
    QList<int> parsed;
    for (const QString &segment : segments) {
        if (segment.isEmpty() || segment.size() > 6)
            return false;
        for (const QChar ch : segment) {
            if (!ch.isDigit())
                return false;
        }
        bool ok = false;
        const int number = segment.toInt(&ok);
        if (!ok || number < 0)
            return false;
        parsed.append(number);
    }
    if (parts)
        *parts = parsed;
    return true;
}

} // namespace

namespace VersionComparator {

bool isValidVersion(const QString &value)
{
    return parseVersion(value, nullptr);
}

int compare(const QString &left, const QString &right)
{
    QList<int> leftParts;
    QList<int> rightParts;
    if (!parseVersion(left, &leftParts) || !parseVersion(right, &rightParts))
        return -2;
    for (int i = 0; i < 3; ++i) {
        if (leftParts.at(i) < rightParts.at(i))
            return -1;
        if (leftParts.at(i) > rightParts.at(i))
            return 1;
    }
    return 0;
}

bool isNewer(const QString &candidate, const QString &current)
{
    return compare(candidate, current) > 0;
}

} // namespace VersionComparator
