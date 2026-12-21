#pragma once

#include "ai/AiTypes.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QTextBrowser;

/**
 * @brief Small floating card showing AI loading, result, or error state.
 */
class AiResultPopup : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds the hidden floating result card.
     */
    explicit AiResultPopup(QWidget *parent = nullptr);

    /**
     * @brief Shows the loading state for one action.
     */
    void showLoading(AiAction action);

    /**
     * @brief Shows the Markdown result for one action.
     */
    void showResult(AiAction action, const QString &markdown);

    /**
     * @brief Shows an error/configuration message for one action.
     */
    void showError(AiAction action, const QString &message);

    /**
     * @brief Shows a general hint without applying any result.
     */
    void showHint(const QString &message);

    /**
     * @brief Places the popup near an anchor point inside the given bounds.
     */
    void placeNear(const QPoint &anchor, const QRect &bounds);

    /**
     * @brief Returns true while a request is in progress.
     */
    bool isLoading() const { return m_loading; }

    /**
     * @brief Returns the visible text currently shown in the card.
     */
    QString contentText() const;

signals:
    /**
     * @brief Emitted when the copy button is clicked.
     */
    void copyRequested();

    /**
     * @brief Emitted when the replace button is clicked.
     */
    void replaceRequested();

    /**
     * @brief Emitted when cancel/close/Esc is pressed.
     */
    void cancelRequested();

protected:
    /**
     * @brief Paints the rounded card background and border.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Closes the popup on Escape.
     */
    void keyPressEvent(QKeyEvent *event) override;

private:
    void adjustPopupSize();
    void setButtons(bool showApply, const QString &cancelText);

    QLabel *m_title = nullptr;
    QTextBrowser *m_body = nullptr;
    QPushButton *m_copy = nullptr;
    QPushButton *m_replace = nullptr;
    QPushButton *m_cancel = nullptr;
    QString m_markdown;
    bool m_loading = false;
};
