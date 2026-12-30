#pragma once

#include <QDateTime>
#include <QKeySequence>
#include <QSettings>
#include <QString>

/**
 * @brief Application settings backed by an INI file.
 */
class Settings
{
public:
    /**
     * @brief Opens settings at filePath, or the default config path.
     * @param filePath Optional custom INI path used by tests.
     */
    explicit Settings(const QString &filePath = QString());

    /**
     * @brief Returns the INI file currently in use.
     */
    QString filePath() const { return m_filePath; }

    /**
     * @brief Returns the shortcut for creating a note.
     */
    QKeySequence newShortcut() const;

    /**
     * @brief Returns the shortcut for showing all notes.
     */
    QKeySequence showAllShortcut() const;

    /**
     * @brief Returns the shortcut for hiding all notes.
     */
    QKeySequence hideAllShortcut() const;

    /**
     * @brief Stores the shortcut for creating a note.
     */
    void setNewShortcut(const QKeySequence &sequence);

    /**
     * @brief Stores the shortcut for showing all notes.
     */
    void setShowAllShortcut(const QKeySequence &sequence);

    /**
     * @brief Stores the shortcut for hiding all notes.
     */
    void setHideAllShortcut(const QKeySequence &sequence);

    /**
     * @brief Returns the window-scoped shortcut for translating selected text.
     */
    QKeySequence aiTranslateShortcut() const;

    /**
     * @brief Returns the window-scoped shortcut for translation explanations.
     */
    QKeySequence aiExplainShortcut() const;

    /**
     * @brief Stores the window-scoped translate shortcut.
     */
    void setAiTranslateShortcut(const QKeySequence &sequence);

    /**
     * @brief Stores the window-scoped translation explanation shortcut.
     */
    void setAiExplainShortcut(const QKeySequence &sequence);

    /**
     * @brief Returns the global shortcut that opens the memory recall window.
     */
    QKeySequence recallShortcut() const;

    /**
     * @brief Stores the global shortcut that opens the memory recall window.
     */
    void setRecallShortcut(const QKeySequence &sequence);

    /**
     * @brief Returns the global shortcut that wakes the feature center window.
     */
    QKeySequence featureCenterShortcut() const;

    /**
     * @brief Stores the global shortcut that wakes the feature center window.
     */
    void setFeatureCenterShortcut(const QKeySequence &sequence);

    /**
     * @brief Restores all shortcuts to their factory defaults.
     */
    void restoreShortcutDefaults();

    /**
     * @brief Returns whether dragging a note to a screen edge docks it.
     */
    bool dockAtEdges() const;

    /**
     * @brief Stores the edge-docking preference.
     */
    void setDockAtEdges(bool enabled);

    /**
     * @brief Returns the default body font family, empty for the built-in default font.
     */
    QString defaultFontFamily() const;

    /**
     * @brief Stores the default body font family; empty restores the built-in default font.
     */
    void setDefaultFontFamily(const QString &family);

    /**
     * @brief Returns true until the welcome note has been created.
     */
    bool firstRun() const;

    /**
     * @brief Marks the welcome note as created.
     */
    void setFirstRun(bool firstRun);

    /**
     * @brief Returns whether automatic note memory extraction is enabled.
     */
    bool memoryEnabled() const;

    /**
     * @brief Stores whether automatic note memory extraction is enabled.
     */
    void setMemoryEnabled(bool enabled);

    /**
     * @brief Returns whether startup update checks are enabled.
     */
    bool autoCheckUpdates() const;

    /**
     * @brief Stores whether startup update checks are enabled.
     */
    void setAutoCheckUpdates(bool enabled);

    /**
     * @brief Returns the update manifest channel, default "stable".
     */
    QString updateChannel() const;

    /**
     * @brief Stores the update manifest channel.
     */
    void setUpdateChannel(const QString &channel);

    /**
     * @brief Returns the NoteServer base URL used for update checks.
     */
    QString updateServerUrl() const;

    /**
     * @brief Stores the NoteServer base URL used for update checks.
     */
    void setUpdateServerUrl(const QString &url);

    /**
     * @brief Returns the version the user asked to skip during automatic checks.
     */
    QString skippedUpdateVersion() const;

    /**
     * @brief Stores the skipped update version; empty clears the key.
     */
    void setSkippedUpdateVersion(const QString &version);

    /**
     * @brief Returns the last successful update check time.
     */
    QDateTime lastUpdateCheck() const;

    /**
     * @brief Stores the last successful update check time.
     */
    void setLastUpdateCheck(const QDateTime &time);

    /**
     * @brief Flushes pending settings changes.
     */
    void sync();

private:
    /**
     * @brief Reads one shortcut with a fallback.
     */
    QKeySequence readShortcut(const QString &key, const QKeySequence &fallback) const;

    /**
     * @brief Writes one shortcut and syncs the file.
     */
    void writeShortcut(const QString &key, const QKeySequence &sequence);

    QString m_filePath;
    mutable QSettings m_settings;
};
