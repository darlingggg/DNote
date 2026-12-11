#pragma once

#include <QDateTime>
#include <QWidget>

class QDateTimeEdit;

/**
 * @brief Popup for setting or clearing a note reminder.
 */
class ReminderPopup : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds the preset/date-time reminder UI.
     */
    explicit ReminderPopup(QWidget *parent = nullptr);

    /**
     * @brief Initializes the date editor with an existing reminder.
     */
    void setReminder(const QDateTime &dateTime);

    /**
     * @brief Shows the popup below the note top bar.
     * @param anchor Note window used for positioning.
     */
    void showFor(QWidget *anchor);

signals:
    /**
     * @brief Emitted when the user confirms a reminder time.
     */
    void reminderSet(const QDateTime &dateTime);

    /**
     * @brief Emitted when the user clears the reminder.
     */
    void reminderCleared();

    /**
     * @brief Emitted when the popup closes without applying.
     */
    void dismissed();

protected:
    /**
     * @brief Paints the rounded popup card.
     */
    void paintEvent(QPaintEvent *event) override;

private:
    /**
     * @brief Writes a preset into the date editor.
     */
    void setPreset(const QDateTime &dateTime);

    QDateTimeEdit *m_dateTimeEdit = nullptr;
};
