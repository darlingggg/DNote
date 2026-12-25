#pragma once

#include "memory/MemoryRecall.h"

#include "shell/FramelessWindow.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

class QCloseEvent;
class QHideEvent;
class QShowEvent;
class QWebEngineView;
class RecallBridge;

/**
 * @brief Native window host for the WebEngine memory recall page.
 */
class RecallWindow : public FramelessWindow
{
    Q_OBJECT
public:
    /**
     * @brief Creates the empty recall window.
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
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    friend class RecallBridge;

    QJsonObject stateJson() const;
    QJsonArray sourcesJson() const;

    bool m_loading = false;
    bool m_pageReady = false;
    bool m_pageLoaded = false;
    bool m_focusPending = false;
    QString m_question;
    QString m_answer;
    QList<RecallSource> m_sources;
    QString m_error;
    QWebEngineView *m_view = nullptr;
    RecallBridge *m_bridge = nullptr;
};
