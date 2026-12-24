#pragma once

#include <QString>
#include <QStringList>

/**
 * @brief Non-sensitive OpenCode provider/model selection persisted by DNote.
 */
struct AiSelection {
    QString provider;
    QString model;

    /**
     * @brief Returns true when both provider and model are selected.
     */
    bool isValid() const { return !provider.isEmpty() && !model.isEmpty(); }

    /**
     * @brief Clears both selected identifiers.
     */
    void clear()
    {
        provider.clear();
        model.clear();
    }
};

/**
 * @brief Stores the selected OpenCode provider/model in ai.json.
 */
class AiSelectionStore
{
public:
    /**
     * @brief Creates a store at filePath, or the default DNote ai.json path.
     */
    explicit AiSelectionStore(const QString &filePath = QString());

    /**
     * @brief Returns the JSON file path.
     */
    QString filePath() const { return m_filePath; }

    /**
     * @brief Loads the selection; a missing file means no selection.
     */
    bool load(AiSelection *selection, QString *error = nullptr) const;

    /**
     * @brief Atomically writes the selection without any API key.
     */
    bool save(const AiSelection &selection, QString *error = nullptr) const;

    /**
     * @brief Removes ai.json, clearing the selection.
     */
    bool clear(QString *error = nullptr) const;

    /**
     * @brief Returns the default selection path beside DNote.conf.
     */
    static QString defaultPath();

private:
    QString m_filePath;
};
