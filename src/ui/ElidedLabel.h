#pragma once

#include <QLabel>
#include <QResizeEvent>

/**
 * @brief Label that elides long text while preserving the full tooltip/value.
 */
class ElidedLabel : public QLabel
{
public:
    explicit ElidedLabel(const QString &text, QWidget *parent = nullptr)
        : QLabel(parent)
        , m_fullText(text)
    {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setMinimumWidth(0);
        setToolTip(text);
        setText(text);
    }

    /**
     * @brief Returns the full, non-elided text.
     */
    QString fullText() const { return m_fullText; }

protected:
    /**
     * @brief Recomputes the middle-elided text for the current width.
     */
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        const int available = contentsRect().width();
        if (available <= 0)
            return;
        const QString elided = fontMetrics().elidedText(m_fullText, Qt::ElideMiddle, available);
        if (text() != elided)
            setText(elided);
    }

private:
    QString m_fullText;
};
