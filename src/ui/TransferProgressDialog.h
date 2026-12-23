#pragma once

#include <QList>
#include <QStringList>
#include <QWidget>

class QLabel;
class QPushButton;
class QScrollArea;
class QToolButton;
class TransferStatusIndicator;

/**
 * @brief Dark modal progress window for batch Markdown import/export.
 */
class TransferProgressDialog : public QWidget
{
    Q_OBJECT
public:
    enum class Kind {
        Import,
        Export,
    };
    enum class Status {
        Pending,
        Processing,
        Success,
        Failed,
    };

    /**
     * @brief Creates a progress window with one pending row per file.
     */
    explicit TransferProgressDialog(Kind kind, const QStringList &fileNames,
                                    QWidget *parent = nullptr);

    /**
     * @brief Returns the operation kind.
     */
    Kind kind() const { return m_kind; }

    /**
     * @brief Returns the number of file rows.
     */
    int count() const { return m_rows.size(); }

    /**
     * @brief Returns the current status of one row.
     */
    Status statusAt(int index) const;

    /**
     * @brief Returns the visible status text of one row.
     */
    QString statusTextAt(int index) const;

    /**
     * @brief Returns the failure detail stored for one row.
     */
    QString detailAt(int index) const;

    /**
     * @brief Returns the header title.
     */
    QString titleText() const;

    /**
     * @brief Returns the bottom summary text.
     */
    QString footerText() const;

    /**
     * @brief Updates one row's state and failure detail.
     */
    void setStatus(int index, Status status, const QString &detail = QString());

    /**
     * @brief Marks all rows as finished and refreshes the footer/action button.
     */
    void finish();

    /**
     * @brief Returns whether finish() has been called.
     */
    bool isFinished() const { return m_finished; }

    /**
     * @brief Returns whether the green view button is visible.
     */
    bool isViewButtonVisible() const;

    /**
     * @brief Returns the number of successful rows.
     */
    int successCount() const;

    /**
     * @brief Returns the number of failed rows.
     */
    int failureCount() const;

signals:
    /**
     * @brief Emitted when the green view button is clicked.
     */
    void viewRequested();

    /**
     * @brief Emitted when the close button or Escape is used.
     */
    void closeRequested();

protected:
    /**
     * @brief Paints the dark rounded window card.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Closes the dialog when Escape is pressed.
     */
    void keyPressEvent(QKeyEvent *event) override;

    /**
     * @brief Routes window-manager close requests through closeRequested.
     */
    void closeEvent(QCloseEvent *event) override;

private:
    struct Row
    {
        QWidget *widget = nullptr;
        QLabel *nameLabel = nullptr;
        QLabel *statusLabel = nullptr;
        TransferStatusIndicator *indicator = nullptr;
        Status status = Status::Pending;
        QString detail;
    };

    QString operationName() const;
    void updateFooter();

    Kind m_kind;
    QList<Row> m_rows;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_footerLabel = nullptr;
    TransferStatusIndicator *m_footerIndicator = nullptr;
    QPushButton *m_viewButton = nullptr;
    QToolButton *m_closeButton = nullptr;
    bool m_finished = false;
};
