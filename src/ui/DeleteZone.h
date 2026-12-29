#pragma once

#include <QVariantAnimation>
#include <QWidget>

// A non-activating overlay owned by the note being dragged. All geometry is
// in logical screen coordinates, excluding the note's transparent margins.
class DeleteZone : public QWidget
{
    Q_OBJECT
public:
    struct Placement {
        QRect zone;
        QPoint position;
        bool hovered = false;
    };

    explicit DeleteZone(QWidget *parent);
    static Placement placement(const QRect &paper, const QRect &available);
    void present(const Placement &drop);
    bool accepts(const Placement &drop) const;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QVariantAnimation m_highlight;
    bool m_hovered = false;
};
