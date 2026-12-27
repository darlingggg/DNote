#include "Settings.h"

#include "util/Paths.h"

#include <QFileInfo>

Settings::Settings(const QString &filePath)
    : m_filePath(filePath.isEmpty() ? Paths::configFile() : filePath)
    , m_settings(m_filePath, QSettings::IniFormat)
{
    Paths::ensureDir(QFileInfo(m_filePath).absolutePath());
}

QKeySequence Settings::readShortcut(const QString &key, const QKeySequence &fallback) const
{
    // A cleared shortcut is stored as an empty string and must stay cleared;
    // only a missing key falls back to the default.
    if (!m_settings.contains(key))
        return fallback;
    return QKeySequence::fromString(m_settings.value(key).toString());
}

void Settings::writeShortcut(const QString &key, const QKeySequence &sequence)
{
    m_settings.setValue(key, sequence.toString(QKeySequence::PortableText));
    m_settings.sync();
}

QKeySequence Settings::newShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/new"), QKeySequence(QStringLiteral("Alt+1")));
}

QKeySequence Settings::showAllShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/showAll"), QKeySequence(QStringLiteral("Alt+2")));
}

QKeySequence Settings::hideAllShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/hideAll"), QKeySequence(QStringLiteral("Alt+3")));
}

void Settings::setNewShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/new"), sequence);
}

void Settings::setShowAllShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/showAll"), sequence);
}

void Settings::setHideAllShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/hideAll"), sequence);
}

QKeySequence Settings::aiTranslateShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/aiTranslate"),
                        QKeySequence(QStringLiteral("Alt+4")));
}

QKeySequence Settings::aiExplainShortcut() const
{
    const QKeySequence fallback(QStringLiteral("Alt+5"));
    if (!m_settings.contains(QStringLiteral("shortcuts/aiExplain"))
        && m_settings.contains(QStringLiteral("shortcuts/aiSummarize"))) {
        return readShortcut(QStringLiteral("shortcuts/aiSummarize"), fallback);
    }
    return readShortcut(QStringLiteral("shortcuts/aiExplain"), fallback);
}

void Settings::setAiTranslateShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/aiTranslate"), sequence);
}

void Settings::setAiExplainShortcut(const QKeySequence &sequence)
{
    m_settings.remove(QStringLiteral("shortcuts/aiSummarize"));
    writeShortcut(QStringLiteral("shortcuts/aiExplain"), sequence);
}

QKeySequence Settings::recallShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/recall"),
                        QKeySequence(QStringLiteral("Ctrl+I")));
}

void Settings::setRecallShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/recall"), sequence);
}

QKeySequence Settings::featureCenterShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/featureCenter"),
                        QKeySequence(QStringLiteral("Alt+6")));
}

void Settings::setFeatureCenterShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/featureCenter"), sequence);
}

void Settings::restoreShortcutDefaults()
{
    m_settings.remove(QStringLiteral("shortcuts"));
    m_settings.sync();
}

bool Settings::dockAtEdges() const
{
    return m_settings.value(QStringLiteral("behavior/dockAtEdges"), true).toBool();
}

void Settings::setDockAtEdges(bool enabled)
{
    m_settings.setValue(QStringLiteral("behavior/dockAtEdges"), enabled);
    m_settings.sync();
}

QString Settings::defaultFontFamily() const
{
    return m_settings.value(QStringLiteral("appearance/defaultFontFamily")).toString();
}

void Settings::setDefaultFontFamily(const QString &family)
{
    if (family.isEmpty())
        m_settings.remove(QStringLiteral("appearance/defaultFontFamily"));
    else
        m_settings.setValue(QStringLiteral("appearance/defaultFontFamily"), family);
    m_settings.sync();
}

bool Settings::firstRun() const
{
    return m_settings.value(QStringLiteral("app/firstRun"), true).toBool();
}

void Settings::setFirstRun(bool firstRun)
{
    m_settings.setValue(QStringLiteral("app/firstRun"), firstRun);
    m_settings.sync();
}

bool Settings::memoryEnabled() const
{
    return m_settings.value(QStringLiteral("memory/enabled"), true).toBool();
}

void Settings::setMemoryEnabled(bool enabled)
{
    m_settings.setValue(QStringLiteral("memory/enabled"), enabled);
    m_settings.sync();
}

bool Settings::autoCheckUpdates() const
{
    return m_settings.value(QStringLiteral("update/autoCheck"), true).toBool();
}

void Settings::setAutoCheckUpdates(bool enabled)
{
    m_settings.setValue(QStringLiteral("update/autoCheck"), enabled);
    m_settings.sync();
}

QString Settings::updateChannel() const
{
    const QString channel =
        m_settings.value(QStringLiteral("update/channel"), QStringLiteral("stable"))
            .toString()
            .trimmed();
    return channel.isEmpty() ? QStringLiteral("stable") : channel;
}

void Settings::setUpdateChannel(const QString &channel)
{
    const QString normalized = channel.trimmed();
    if (normalized.isEmpty())
        m_settings.remove(QStringLiteral("update/channel"));
    else
        m_settings.setValue(QStringLiteral("update/channel"), normalized);
    m_settings.sync();
}

QString Settings::updateServerUrl() const
{
    const QString url =
        m_settings.value(QStringLiteral("update/serverUrl"),
                         QStringLiteral("https://8.141.113.19"))
            .toString()
            .trimmed();
    return url.isEmpty() ? QStringLiteral("https://8.141.113.19") : url;
}

void Settings::setUpdateServerUrl(const QString &url)
{
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty())
        m_settings.remove(QStringLiteral("update/serverUrl"));
    else
        m_settings.setValue(QStringLiteral("update/serverUrl"), trimmed);
    m_settings.sync();
}

QString Settings::skippedUpdateVersion() const
{
    return m_settings.value(QStringLiteral("update/skippedVersion")).toString().trimmed();
}

void Settings::setSkippedUpdateVersion(const QString &version)
{
    const QString trimmed = version.trimmed();
    if (trimmed.isEmpty())
        m_settings.remove(QStringLiteral("update/skippedVersion"));
    else
        m_settings.setValue(QStringLiteral("update/skippedVersion"), trimmed);
    m_settings.sync();
}

QDateTime Settings::lastUpdateCheck() const
{
    const QString raw = m_settings.value(QStringLiteral("update/lastCheckAt")).toString();
    if (raw.isEmpty())
        return QDateTime();
    QDateTime parsed = QDateTime::fromString(raw, Qt::ISODate);
    if (parsed.isValid())
        parsed = parsed.toUTC();
    return parsed;
}

void Settings::setLastUpdateCheck(const QDateTime &time)
{
    if (!time.isValid())
        m_settings.remove(QStringLiteral("update/lastCheckAt"));
    else
        m_settings.setValue(QStringLiteral("update/lastCheckAt"),
                            time.toUTC().toString(Qt::ISODate));
    m_settings.sync();
}

void Settings::sync()
{
    m_settings.sync();
}
