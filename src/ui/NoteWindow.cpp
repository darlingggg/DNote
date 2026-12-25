#include "NoteWindow.h"

#include "Theme.h"
#include "bridge/NoteBridge.h"
#include "platform/WindowIntegration.h"
#include "shell/WebEngineRuntime.h"

#include <QCloseEvent>
#include <QCursor>
#include <QDateTime>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QWindow>

#include <cstdlib>

NoteWindow::NoteWindow(const Note &note, QWidget *parent)
    : QWidget(parent)
    , m_note(note)
{
    setWindowTitle(QStringLiteral("DNote"));
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);

    Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint;
    if (m_note.pinned)
        flags |= Qt::WindowStaysOnTopHint;
    setWindowFlags(flags);

    const QSize defaultSize(Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
    const QSize minimumSize(Theme::NoteMinWidth + Theme::ShadowMargin * 2,
                            Theme::NoteMinHeight + Theme::ShadowMargin * 2);
    setMinimumSize(minimumSize);
    if (m_note.geometry.isValid() && m_note.geometry.width() >= minimumSize.width()
        && m_note.geometry.height() >= minimumSize.height()) {
        setGeometry(m_note.geometry);
    } else {
        resize(defaultSize);
        if (QScreen *screen = QGuiApplication::primaryScreen())
            move(screen->availableGeometry().center() - rect().center());
    }
    ensureOnScreen();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                               Theme::ShadowMargin, Theme::ShadowMargin);
    layout->setSpacing(0);

    m_bridge = new NoteBridge(this, this);
    m_view = WebEngineRuntime::instance()->createView(this, QStringLiteral("index.html"), m_bridge);
    if (QWebEnginePage *page = m_view->page())
        page->setBackgroundColor(Qt::transparent);
    layout->addWidget(m_view);

    Platform::Window::prepare(this, Platform::Window::Role::Note);

    m_geometryTimer.setSingleShot(true);
    m_geometryTimer.setInterval(400);
    connect(&m_geometryTimer, &QTimer::timeout, this, &NoteWindow::saveNow);

    connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
        m_pageLoaded = ok;
        if (!ok || !m_view->page())
            return;
        m_view->page()->setLifecycleState(isVisible() ? QWebEnginePage::LifecycleState::Active
                                                      : QWebEnginePage::LifecycleState::Frozen);
        publishChrome();
    });
    connect(qGuiApp, &QGuiApplication::screenAdded, this,
            [this](QScreen *) { ensureOnScreen(); });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this,
            [this](QScreen *) { ensureOnScreen(); });
}

void NoteWindow::setDefaultFontFamily(const QString &family)
{
    m_defaultFontFamily = family;
    m_bridge->notifyDefaultFont(family);
}

void NoteWindow::setSaveState(const QString &state)
{
    m_bridge->notifySaveState(state);
}

void NoteWindow::setAttachmentFileSaver(std::function<QString(const QString &)> saver)
{
    m_fileSaver = std::move(saver);
}

void NoteWindow::setImageSaver(std::function<QString(const QImage &)> saver)
{
    m_imageSaver = std::move(saver);
}

void NoteWindow::setAiController(AiController *controller)
{
    m_bridge->setAiController(controller);
}

void NoteWindow::setAiShortcuts(const QKeySequence &translateShortcut,
                                const QKeySequence &explainShortcut)
{
    m_bridge->setAiShortcuts(translateShortcut, explainShortcut);
}

void NoteWindow::setAllowClose(bool allow)
{
    m_allowClose = allow;
}

Note NoteWindow::snapshot() const
{
    Note note = m_note;
    note.geometry = geometry();
    note.updatedAt = QDateTime::currentDateTime();
    if (!note.contentJson.isEmpty())
        note.layoutVersion = 3;
    return note;
}

void NoteWindow::suspendSaving()
{
    m_geometryTimer.stop();
    m_saveSuspended = true;
}

void NoteWindow::flushSave()
{
    saveNow();
}

void NoteWindow::setReminder(const QDateTime &dateTime, bool fired)
{
    m_note.reminderAt = dateTime;
    m_note.reminderFired = fired;
    m_bridge->notifyReminder(dateTime, fired);
}

void NoteWindow::setEditing(bool editing)
{
    updateEditing(editing, true);
}

void NoteWindow::updateEditing(bool editing, bool persist)
{
    m_editing = editing;
    m_bridge->notifyEditing(editing);
    if (!editing && persist)
        saveNow();
}

void NoteWindow::applyPinned()
{
    Platform::Window::setPinned(this, m_note.pinned);
    if (m_note.pinned)
        raise();
}

void NoteWindow::beginMove()
{
    m_dragging = true;
    m_dragMoved = false;
    m_dragOffset = QCursor::pos() - frameGeometry().topLeft();
    grabMouse();
}

void NoteWindow::beginResize(Qt::Edges edges)
{
    if (!edges)
        return;
    if (windowHandle() && windowHandle()->startSystemResize(edges))
        return;
    startManualResize(edges, QCursor::pos());
}

void NoteWindow::startManualResize(Qt::Edges edges, const QPoint &globalPosition)
{
    m_resizing = true;
    m_resizeEdges = edges;
    m_resizeStart = globalPosition;
    m_resizeGeometry = geometry();
    grabMouse();
}

void NoteWindow::hideNote()
{
    m_note.hidden = true;
    hide();
    saveNow();
    emit hideRequested(m_note.id);
}

void NoteWindow::saveNow()
{
    if (m_saveSuspended || m_note.id.isEmpty())
        return;
    const Note current = snapshot();
    m_note = current;
    setSaveState(QStringLiteral("保存中"));
    emit saveRequested(current);
}

void NoteWindow::publishChrome()
{
    m_bridge->notifyChrome(m_chromeVisible, m_active);
}

void NoteWindow::ensureOnScreen()
{
    const QRect currentGeometry = frameGeometry();
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->availableGeometry().intersects(currentGeometry))
            return;
    }
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());
}

Qt::Edges NoteWindow::edgesAt(const QPoint &position) const
{
    Qt::Edges edges;
    // The outer ShadowMargin pixels are transparent, so the grab zone reaches
    // past them to cover the visible card border.
    const int margin = Theme::ShadowMargin + 6;
    if (position.x() <= margin)
        edges |= Qt::LeftEdge;
    if (position.x() >= width() - margin)
        edges |= Qt::RightEdge;
    if (position.y() <= margin)
        edges |= Qt::TopEdge;
    if (position.y() >= height() - margin)
        edges |= Qt::BottomEdge;
    return edges;
}

void NoteWindow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF card = rect().adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                        -Theme::ShadowMargin, -Theme::ShadowMargin);
    for (int i = 10; i >= 1; --i) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, m_active ? 5 : 3));
        painter.drawRoundedRect(card.adjusted(-i, -i + 3, i, i + 3),
                                Theme::CornerRadius + i, Theme::CornerRadius + i);
    }
    QColor background = Theme::notePalette(m_note.color, m_note.customColor).paper;
    background.setAlphaF(m_note.opacity);
    painter.setBrush(background);
    painter.setPen(QPen(QColor(0, 0, 0, m_active ? 72 : 26), m_active ? 1.4 : 1.0));
    painter.drawRoundedRect(card, Theme::CornerRadius, Theme::CornerRadius);
}

void NoteWindow::closeEvent(QCloseEvent *event)
{
    m_bridge->cancelPendingAiRequests();
    if (!m_allowClose) {
        hideNote();
        event->ignore();
        return;
    }
    flushSave();
    event->accept();
}

void NoteWindow::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    m_bridge->cancelPendingAiRequests();
    // QWebEnginePage can only freeze once its view is hidden.
    m_view->hide();
    if (m_pageLoaded && m_view->page())
        m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Frozen);
}

void NoteWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        emit collapseRequested(m_note.id);
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void NoteWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_active = isActiveWindow();
    m_chromeVisible = true;
    publishChrome();
    m_view->show();
    if (m_pageLoaded && m_view->page())
        m_view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Active);
    Platform::Window::scheduleRefresh(this, Platform::Window::Role::Note, m_note.pinned);
    m_bridge->notifyShown();
    update();
}

void NoteWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const Qt::Edges edges = edgesAt(event->pos());
        if (edges) {
            if (windowHandle() && windowHandle()->startSystemResize(edges)) {
                event->accept();
                return;
            }
            startManualResize(edges, event->globalPosition().toPoint());
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void NoteWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        m_dragMoved = true;
        move(event->globalPosition().toPoint() - m_dragOffset);
        event->accept();
        return;
    }
    if (m_resizing) {
        const QPoint delta = event->globalPosition().toPoint() - m_resizeStart;
        QRect geometry = m_resizeGeometry;
        if (m_resizeEdges.testFlag(Qt::LeftEdge))
            geometry.setLeft(geometry.left() + delta.x());
        if (m_resizeEdges.testFlag(Qt::RightEdge))
            geometry.setRight(geometry.right() + delta.x());
        if (m_resizeEdges.testFlag(Qt::TopEdge))
            geometry.setTop(geometry.top() + delta.y());
        if (m_resizeEdges.testFlag(Qt::BottomEdge))
            geometry.setBottom(geometry.bottom() + delta.y());
        setGeometry(geometry);
        event->accept();
        return;
    }
    const Qt::Edges edges = edgesAt(event->pos());
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge))
        setCursor(Qt::SizeFDiagCursor);
    else if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge))
        setCursor(Qt::SizeBDiagCursor);
    else if (edges.testFlag(Qt::LeftEdge) || edges.testFlag(Qt::RightEdge))
        setCursor(Qt::SizeHorCursor);
    else if (edges.testFlag(Qt::TopEdge) || edges.testFlag(Qt::BottomEdge))
        setCursor(Qt::SizeVerCursor);
    else
        unsetCursor();
    QWidget::mouseMoveEvent(event);
}

void NoteWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging) {
        m_dragging = false;
        releaseMouse();
        snapToEdges();
        m_note.geometry.moveTopLeft(geometry().topLeft());
        m_geometryTimer.start();
        if (m_dragMoved)
            emit dragFinished(m_note.id, QCursor::pos());
        m_dragMoved = false;
        event->accept();
        return;
    }
    if (m_resizing) {
        m_resizing = false;
        releaseMouse();
        m_note.geometry.moveTopLeft(geometry().topLeft());
        m_geometryTimer.start();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void NoteWindow::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    m_note.geometry.moveTopLeft(geometry().topLeft());
    if (isVisible())
        m_geometryTimer.start();
}

void NoteWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_note.geometry = geometry();
    if (isVisible())
        m_geometryTimer.start();
}

void NoteWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::ActivationChange)
        return;
    m_active = isActiveWindow();
    if (m_active) {
        raise();
        m_chromeVisible = true;
        emit windowActivated(m_note.id);
    } else {
        if (m_editing) {
            // Deactivation leaves edit mode and persists like the old editor.
            updateEditing(false, false);
            saveNow();
        }
        if (!underMouse())
            m_chromeVisible = false;
    }
    update();
    publishChrome();
}

void NoteWindow::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    m_chromeVisible = true;
    update();
    publishChrome();
}

void NoteWindow::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (!isActiveWindow())
        m_chromeVisible = false;
    update();
    publishChrome();
}

void NoteWindow::snapToEdges()
{
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::screenAt(frameGeometry().center());
    if (!screen)
        return;
    const QRect available = screen->availableGeometry();
    QRect visual = frameGeometry().adjusted(Theme::ShadowMargin, Theme::ShadowMargin,
                                             -Theme::ShadowMargin, -Theme::ShadowMargin);
    const int threshold = 20;
    int dx = 0;
    int dy = 0;
    if (std::abs(visual.left() - available.left()) < threshold)
        dx = available.left() - visual.left();
    else if (std::abs(visual.right() - available.right()) < threshold)
        dx = available.right() - visual.right();
    if (std::abs(visual.top() - available.top()) < threshold)
        dy = available.top() - visual.top();
    else if (std::abs(visual.bottom() - available.bottom()) < threshold)
        dy = available.bottom() - visual.bottom();
    if (dx != 0 || dy != 0) {
        move(frameGeometry().topLeft() + QPoint(dx, dy));
        m_note.geometry.moveTopLeft(geometry().topLeft());
    }
}
