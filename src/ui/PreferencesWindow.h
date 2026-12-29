#pragma once

#include <QKeySequence>
#include <QJsonObject>
#include <QWidget>

class QCheckBox;
class QKeySequenceEdit;
class QLabel;
class QPushButton;
class QStackedWidget;

/**
 * @brief Preferences window for shortcuts and local data.
 */
class PreferencesWindow : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds the preferences UI.
     */
    explicit PreferencesWindow(QWidget *parent = nullptr);

    /**
     * @brief Populates the three shortcut editors.
     */
    void setShortcuts(const QKeySequence &newShortcut,
                      const QKeySequence &showAllShortcut,
                      const QKeySequence &hideAllShortcut);

    /**
     * @brief Updates the active/library counts on the data page.
     */
    void setDataCounts(int active, int library);

    /**
     * @brief Updates the edge-docking checkbox without emitting a change.
     */
    void setDockAtEdges(bool enabled);

    /**
     * @brief Updates the default body font shown on the general page.
     */
    void setDefaultFontFamily(const QString &family);

signals:
    /**
     * @brief Emitted when any shortcut editor changes.
     */
    void shortcutsChanged(const QKeySequence &newShortcut,
                          const QKeySequence &showAllShortcut,
                          const QKeySequence &hideAllShortcut);

    /**
     * @brief Emitted when the user asks to restore defaults.
     */
    void restoreDefaultsRequested();

    /**
     * @brief Emitted when the user asks to open the data directory.
     */
    void openDataDirRequested();

    /**
     * @brief Emitted when the edge-docking checkbox changes.
     */
    void dockAtEdgesChanged(bool enabled);

    /**
     * @brief Emitted when the default body font changes; empty restores the built-in default font.
     */
    void defaultFontFamilyChanged(const QString &family);

    /**
     * @brief Emitted when the preferences window is shown or hidden.
     */
    void visibilityChanged(bool visible);

protected:
    /**
     * @brief Paints the window shadow and white card.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Emits visibilityChanged(true) and repaints editors.
     */
    void showEvent(QShowEvent *event) override;

    /**
     * @brief Emits visibilityChanged(false).
     */
    void hideEvent(QHideEvent *event) override;

private:
    /**
     * @brief Builds the shortcuts page.
     */
    QWidget *buildShortcutsPage();

    /**
     * @brief Builds the data page.
     */
    QWidget *buildDataPage();

    /**
     * @brief Builds the general behavior page.
     */
    QWidget *buildGeneralPage();

    /**
     * @brief Emits the current shortcut values.
     */
    void emitShortcuts();
    void chooseDefaultFont();
#ifdef DNOTE_WEB_UI
    class WebSurface *m_web = nullptr;
    QJsonObject m_page{{"page", "settings"}};
#endif

    QStackedWidget *m_stack = nullptr;
    QPushButton *m_shortcutTab = nullptr;
    QPushButton *m_generalTab = nullptr;
    QPushButton *m_dataTab = nullptr;
    QKeySequenceEdit *m_newEdit = nullptr;
    QKeySequenceEdit *m_showAllEdit = nullptr;
    QKeySequenceEdit *m_hideAllEdit = nullptr;
    QCheckBox *m_dockCheckbox = nullptr;
    QLabel *m_countsLabel = nullptr;
    QPushButton *m_defaultFontButton = nullptr;
    QPushButton *m_resetFontButton = nullptr;
    QString m_defaultFontFamily;
    QKeySequence m_acceptedNew;
    QKeySequence m_acceptedShowAll;
    QKeySequence m_acceptedHideAll;
    bool m_updating = false;
};
