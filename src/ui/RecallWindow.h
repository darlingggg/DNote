#pragma once

#include "memory/MemoryRecall.h"

#include <QList>
#include <QString>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QTextBrowser;
class QVBoxLayout;

/**
 * @brief Standalone single-turn memory recall window.
 */
class RecallWindow : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief Builds the empty recall window.
     */
    explicit RecallWindow(QWidget *parent = nullptr);

    /**
     * @brief Shows, raises and focuses the question input.
     */
    void showWithFocus();

    /**
     * @brief Shows a loading state and hides the previous answer/sources.
     */
    void showLoading();

    /**
     * @brief Shows the Markdown answer and its source note cards.
     */
    void showAnswer(const QString &markdown, const QList<RecallSource> &sources);

    /**
     * @brief Shows a request error without closing the window.
     */
    void showError(const QString &message);

    /**
     * @brief Returns whether a request is currently displayed as loading.
     */
    bool isLoading() const { return m_loading; }

    /**
     * @brief Returns the current input text (used by tests).
     */
    QString questionText() const;

    /**
     * @brief Replaces the input text (used by tests).
     */
    void setQuestionText(const QString &text);

signals:
    /**
     * @brief Emitted when the user submits a non-empty question.
     */
    void questionSubmitted(const QString &question);

    /**
     * @brief Emitted when the user cancels a loading request with Esc/close.
     */
    void cancelRequested();

    /**
     * @brief Emitted when the user clicks a source card's open button.
     */
    void openNoteRequested(const QString &noteId);

protected:
    /**
     * @brief Paints the rounded card and shadow.
     */
    void paintEvent(QPaintEvent *event) override;

    /**
     * @brief Esc cancels loading or hides the window.
     */
    void keyPressEvent(QKeyEvent *event) override;

    /**
     * @brief Cancels any in-flight request and hides on window close.
     */
    void closeEvent(QCloseEvent *event) override;

private:
    void submit();
    void clearSources();
    void addSourceCard(const RecallSource &source, int index);
    void setLoading(bool loading);
    void setStatus(const QString &message);

    QLineEdit *m_questionEdit = nullptr;
    QPushButton *m_askButton = nullptr;
    QLabel *m_statusLabel = nullptr;
    QTextBrowser *m_answerView = nullptr;
    QLabel *m_sourcesTitle = nullptr;
    QScrollArea *m_sourcesScroll = nullptr;
    QWidget *m_sourcesContainer = nullptr;
    QVBoxLayout *m_sourcesLayout = nullptr;
    bool m_loading = false;
};
