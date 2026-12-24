#pragma once

#include <QRect>
#include <QWidget>

class QLabel;
class QPushButton;
class QTimer;

/**
 * @brief Bottom-center undo toast.
 */
class Toast : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Creates a hidden toast.
     */
    explicit Toast(QWidget *parent = nullptr);

    /**
     * @brief Shows a message with an optional undo action.
     * @param message Text to display.
     * @param undoText Undo button text; empty hides the button.
     * @param anchorRect Optional note card rectangle to anchor the toast near;
     *        empty uses the primary screen bottom center.
     */
    void showMessage(const QString &message, const QString &undoText = QStringLiteral("撤销"),
                     const QRect &anchorRect = QRect());

signals:
    /**
     * @brief Emitted when the undo action is clicked.
     */
    void undoClicked();

protected:
    /**
     * @brief Paints the dark rounded background.
     */
    void paintEvent(QPaintEvent *event) override;

private:
    QLabel *m_label = nullptr;
    QPushButton *m_undo = nullptr;
    QTimer *m_timer = nullptr;
};
