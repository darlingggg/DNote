#include "NoteWindow.h"

#include "AiResultPopup.h"
#include "NoteEditor.h"
#include "NoteTopBar.h"
#include "EditorToolBar.h"
#include "ReminderPopup.h"
#include "Theme.h"
#include "controller/AiController.h"
#include "platform/X11Window.h"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QColorDialog>
#include <QCursor>
#include <QDateTime>
#include <QEnterEvent>
#include <QFileDialog>
#include <QFontDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QActionGroup>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QShortcut>
#include <QSlider>
#include <QTextList>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QWindow>

#include <cstdlib>
#include <utility>

namespace {

QString normalizedSelectionText(const QTextCursor &cursor)
{
    QString text = cursor.selectedText();
    text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    text.replace(QChar::LineSeparator, QLatin1Char('\n'));
    return text;
}

} // namespace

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

    buildUi();
    m_editor->installEventFilter(this);
    m_editor->viewport()->installEventFilter(this);
    setChromeVisible(true);
    m_editor->setLegacyLayout(m_note.layoutVersion < 2);
    // The legacy migration compares quote colors against the note palette, so
    // apply the real palette before loading the HTML.
    m_editor->setNoteColor(m_note.color, m_note.customColor);
    m_editor->loadHtml(m_note.contentHtml);
    m_note.layoutVersion = 2;
    m_editor->applyCollapsedTodos(m_note.collapsedTodos);
    applyColor();
    applyOpacity();
    applyFontSize();
    setEditing(false);
    m_topBar->setPinned(m_note.pinned);
    updateReminderLabel();
    updateFormatState();
    m_note.contentHtml = m_editor->noteHtml();
    m_note.plainText = m_editor->toPlainText();
    m_note.collapsedTodos = m_editor->collapsedTodoIndexes();

    winId();
    X11Window::setWindowTypeNormal(winId());
    X11Window::setAllDesktops(winId(), true);

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &NoteWindow::saveNow);

    m_geometryTimer.setSingleShot(true);
    m_geometryTimer.setInterval(400);
    connect(&m_geometryTimer, &QTimer::timeout, this, &NoteWindow::saveNow);

    connectSignals();

    connect(qApp, &QGuiApplication::screenAdded, this,
            [this](QScreen *) { ensureOnScreen(); });
    connect(qApp, &QGuiApplication::screenRemoved, this,
            [this](QScreen *) { ensureOnScreen(); });
}

void NoteWindow::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(Theme::ShadowMargin, Theme::ShadowMargin,
                              Theme::ShadowMargin, Theme::ShadowMargin);
    outer->setSpacing(0);

    m_card = new QWidget(this);
    m_card->setAttribute(Qt::WA_TranslucentBackground);
    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    m_topBar = new NoteTopBar(m_card);
    cardLayout->addWidget(m_topBar);

    auto *editorWrap = new QWidget(m_card);
    editorWrap->setAttribute(Qt::WA_TranslucentBackground);
    auto *editorLayout = new QVBoxLayout(editorWrap);
    editorLayout->setContentsMargins(50, 18, 50, 6);
    editorLayout->setSpacing(0);

    m_editor = new NoteEditor(editorWrap);
    editorLayout->addWidget(m_editor, 1);

    m_reminderLabel = new QLabel(editorWrap);
    m_reminderLabel->setStyleSheet(QStringLiteral("color: #8A8A8A; font-size: 10px;"));
    m_reminderLabel->setContentsMargins(2, 4, 0, 0);
    m_reminderLabel->hide();
    editorLayout->addWidget(m_reminderLabel);

    cardLayout->addWidget(editorWrap, 1);

    m_toolBar = new EditorToolBar(m_card);
    cardLayout->addWidget(m_toolBar);

    outer->addWidget(m_card);

    m_reminderPopup = new ReminderPopup(this);
}

void NoteWindow::connectSignals()
{
    connect(m_topBar, &NoteTopBar::colorSelected, this, [this](NoteColor color) {
        m_note.color = color;
        m_note.customColor.clear();
        applyColor();
        saveNow();
    });
    connect(m_topBar, &NoteTopBar::newNoteRequested, this, &NoteWindow::newNoteRequested);
    connect(m_topBar, &NoteTopBar::pinToggled, this, [this](bool pinned) {
        m_note.pinned = pinned;
        applyPinned();
        saveNow();
    });
    connect(m_topBar, &NoteTopBar::reminderRequested, this, &NoteWindow::showReminderPopup);
    connect(m_topBar, &NoteTopBar::hideRequested, this, [this] {
        m_note.hidden = true;
        hide();
        saveNow();
        emit hideRequested(m_note.id);
    });
    connect(m_topBar, &NoteTopBar::archiveRequested, this, [this] {
        emit archiveRequested(m_note.id);
    });
    connect(m_topBar, &NoteTopBar::collapseRequested, this, [this] {
        emit collapseRequested(m_note.id);
    });
    connect(m_topBar, &NoteTopBar::appearanceRequested, this, &NoteWindow::showMoreMenu);
    connect(m_topBar, &NoteTopBar::copyMarkdownRequested, this, [this] {
        QApplication::clipboard()->setText(m_editor->noteMarkdown());
        emit markdownCopied();
    });
    connect(m_topBar, &NoteTopBar::dragStarted, this, [this](const QPoint &globalPosition) {
        m_dragging = true;
        m_dragMoved = false;
        m_dragOffset = globalPosition - frameGeometry().topLeft();
    });
    connect(m_topBar, &NoteTopBar::dragMoved, this, [this](const QPoint &globalPosition) {
        if (m_dragging) {
            m_dragMoved = true;
            move(globalPosition - m_dragOffset);
        }
    });
    connect(m_topBar, &NoteTopBar::dragFinished, this, [this] {
        m_dragging = false;
        snapToEdges();
        m_note.geometry.moveTopLeft(geometry().topLeft());
        m_geometryTimer.start();
        if (m_dragMoved)
            emit dragFinished(m_note.id, QCursor::pos());
        m_dragMoved = false;
    });

    connect(m_editor, &NoteEditor::contentChanged, this, &NoteWindow::scheduleSave);
    connect(m_editor, &NoteEditor::editRequested, this, [this] { setEditing(true); });
    connect(m_editor, &NoteEditor::editFinished, this, [this] {
        // Escape leaves edit mode and then bubbles to NoteWindow::keyPressEvent
        // to collapse the note; collapse snapshots memory without saving.
        updateEditing(false, false);
    });
    connect(m_editor, &NoteEditor::formatStateChanged, this, &NoteWindow::updateFormatState);
    connect(m_editor, &NoteEditor::imageFileRequested, this, [this](const QString &path) {
        if (!m_fileSaver)
            return;
        const QString saved = m_fileSaver(path);
        if (!saved.isEmpty()) {
            m_editor->insertImagePath(saved);
            scheduleSave();
        }
    });
    connect(m_editor, &NoteEditor::imageReplaceRequested, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("替换图片"), QString(),
            QStringLiteral("图片 (*.png *.jpg *.jpeg *.webp *.gif)"));
        if (path.isEmpty() || !m_fileSaver)
            return;
        const QString saved = m_fileSaver(path);
        if (!saved.isEmpty()) {
            m_editor->replaceImagePath(saved);
            scheduleSave();
        }
    });
    connect(m_editor, &NoteEditor::imagePasted, this, [this](const QImage &image) {
        if (!m_imageSaver)
            return;
        const QString saved = m_imageSaver(image);
        if (!saved.isEmpty()) {
            m_editor->insertImagePath(saved);
            scheduleSave();
        }
    });
    connect(m_editor, &NoteEditor::imageInsertRequested, this, &NoteWindow::insertImageFromDialog);

    connect(m_toolBar, &EditorToolBar::insertMenuRequested, m_editor, &NoteEditor::openInsertMenu);
    connect(m_toolBar, &EditorToolBar::alignmentRequested, this, [this](Qt::Alignment alignment) {
        m_editor->setTextAlignment(alignment);
        updateFormatState();
        scheduleSave();
    });
    connect(m_toolBar, &EditorToolBar::tableActionRequested, this,
            [this](EditorToolBar::TableAction action) {
                switch (action) {
                case EditorToolBar::TableAction::Insert: m_editor->insertTable(3, 3); break;
                case EditorToolBar::TableAction::AddRowAfter: m_editor->addTableRowAfter(); break;
                case EditorToolBar::TableAction::AddColumnAfter: m_editor->addTableColumnAfter(); break;
                case EditorToolBar::TableAction::ToggleHeader: m_editor->toggleTableHeaderRow(); break;
                case EditorToolBar::TableAction::DeleteRow: m_editor->deleteTableRow(); break;
                case EditorToolBar::TableAction::DeleteColumn: m_editor->deleteTableColumn(); break;
                case EditorToolBar::TableAction::DeleteTable: m_editor->deleteTable(); break;
                }
                updateFormatState();
                scheduleSave();
            });
    connect(m_toolBar, &EditorToolBar::highlightRequested, m_editor, &NoteEditor::setHighlight);
    connect(m_toolBar, &EditorToolBar::textColorRequested, this, [this](const QColor &color) {
        m_editor->setTextColor(color);
        scheduleSave();
    });
    connect(m_toolBar, &EditorToolBar::actionTriggered, this, [this](EditorToolBar::Action action) {
        switch (action) {
        case EditorToolBar::Action::InsertMenu: m_editor->openInsertMenu(); break;
        case EditorToolBar::Action::Bold: m_editor->toggleBold(); break;
        case EditorToolBar::Action::Italic: m_editor->toggleItalic(); break;
        case EditorToolBar::Action::Underline: m_editor->toggleUnderline(); break;
        case EditorToolBar::Action::Strike: m_editor->toggleStrike(); break;
        case EditorToolBar::Action::BulletList: m_editor->toggleBulletList(); break;
        case EditorToolBar::Action::NumberList: m_editor->toggleNumberList(); break;
        case EditorToolBar::Action::Todo: m_editor->toggleTodo(); break;
        case EditorToolBar::Action::InlineCode: m_editor->toggleInlineCode(); break;
        case EditorToolBar::Action::CodeBlock: m_editor->toggleCodeBlock(); break;
        case EditorToolBar::Action::Link: m_editor->insertLink(); break;
        case EditorToolBar::Action::Image:
            insertImageFromDialog();
            break;
        case EditorToolBar::Action::Undo: m_editor->undo(); break;
        case EditorToolBar::Action::Redo: m_editor->redo(); break;
        case EditorToolBar::Action::HorizontalRule: m_editor->insertHorizontalRule(); break;
        case EditorToolBar::Action::ClearFormat: m_editor->clearFormatting(); break;
        }
        updateFormatState();
        scheduleSave();
    });

    connect(m_reminderPopup, &ReminderPopup::reminderSet, this, [this](const QDateTime &dateTime) {
        m_note.reminderAt = dateTime;
        m_note.reminderFired = false;
        updateReminderLabel();
        m_topBar->setReminderActive(true);
        emit reminderChanged(m_note.id, dateTime);
        saveNow();
    });
    connect(m_reminderPopup, &ReminderPopup::reminderCleared, this, [this] {
        m_note.reminderAt = QDateTime();
        m_note.reminderFired = false;
        updateReminderLabel();
        m_topBar->setReminderActive(false);
        emit reminderChanged(m_note.id, QDateTime());
        saveNow();
    });
    connect(m_reminderPopup, &ReminderPopup::dismissed, this, [this] {
        m_topBar->setReminderActive(m_note.reminderAt.isValid());
    });

    m_aiTranslateShortcut = new QShortcut(QKeySequence(QStringLiteral("Alt+4")), this);
    m_aiTranslateShortcut->setContext(Qt::WindowShortcut);
    connect(m_aiTranslateShortcut, &QShortcut::activated, this,
            [this] { triggerAiAction(AiAction::Translate); });
    m_aiExplainShortcut = new QShortcut(QKeySequence(QStringLiteral("Alt+5")), this);
    m_aiExplainShortcut->setContext(Qt::WindowShortcut);
    connect(m_aiExplainShortcut, &QShortcut::activated, this,
            [this] { triggerAiAction(AiAction::TranslateExplain); });
    m_saveShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+S")), this);
    m_saveShortcut->setContext(Qt::WindowShortcut);
    connect(m_saveShortcut, &QShortcut::activated, this,
            [this] { emit manualSaveRequested(m_note.id); });

    m_aiPopup = new AiResultPopup(this);
    connect(m_aiPopup, &AiResultPopup::copyRequested, this, [this] {
        if (m_aiResultMarkdown.trimmed().isEmpty())
            return;
        QApplication::clipboard()->setText(m_aiResultMarkdown);
        closeAiPopup();
        restoreNoteFocus();
    });
    connect(m_aiPopup, &AiResultPopup::replaceRequested, this, &NoteWindow::applyAiResult);
    connect(m_aiPopup, &AiResultPopup::cancelRequested, this, [this] {
        if (m_aiRequestId != 0 || (m_aiPopup && m_aiPopup->isLoading()))
            cancelAiRequest();
        else
            closeAiPopup();
        restoreNoteFocus();
    });
}

void NoteWindow::setAiController(AiController *controller)
{
    if (m_aiController)
        disconnect(m_aiController, nullptr, this, nullptr);
    m_aiController = controller;
    if (!m_aiController)
        return;
    connect(m_aiController, &AiController::finished, this, &NoteWindow::onAiFinished);
    connect(m_aiController, &AiController::failed, this, &NoteWindow::onAiFailed);
}

void NoteWindow::setAiShortcuts(const QKeySequence &translateShortcut,
                                const QKeySequence &explainShortcut)
{
    if (m_aiTranslateShortcut)
        m_aiTranslateShortcut->setKey(translateShortcut);
    if (m_aiExplainShortcut)
        m_aiExplainShortcut->setKey(explainShortcut);
}

void NoteWindow::showAiPopupAtSelection()
{
    if (!m_aiPopup || !m_editor)
        return;
    const QTextCursor anchorCursor =
        m_aiSelection.isNull() ? m_editor->textCursor() : m_aiSelection;
    const QRect cursorRect = m_editor->cursorRect(anchorCursor);
    const QPoint globalAnchor =
        m_editor->viewport()->mapToGlobal(cursorRect.bottomLeft());
    QScreen *screen = QGuiApplication::screenAt(globalAnchor);
    if (!screen && windowHandle())
        screen = windowHandle()->screen();
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect bounds = screen ? screen->availableGeometry() : QRect();
    m_aiPopup->placeNear(globalAnchor, bounds);
    m_aiPopup->show();
    m_aiPopup->raise();
}

void NoteWindow::closeAiPopup()
{
    if (m_aiPopup)
        m_aiPopup->hide();
    m_aiResultMarkdown.clear();
    m_aiSelectedText.clear();
    m_aiSelection = QTextCursor();
}

void NoteWindow::cancelAiRequest()
{
    if (m_aiRequestId != 0 && m_aiController) {
        const quint64 requestId = m_aiRequestId;
        m_aiRequestId = 0;
        m_aiController->cancel(requestId);
    }
    closeAiPopup();
}

void NoteWindow::restoreNoteFocus()
{
    if (!isVisible() || isMinimized())
        return;
    if (!isActiveWindow())
        activateWindow();
    raise();
    if (m_editor)
        m_editor->setFocus();
}

void NoteWindow::triggerAiAction(AiAction action)
{
    if (!m_editor || !m_aiPopup)
        return;
    if (m_aiRequestId != 0 || (m_aiPopup->isVisible() && m_aiPopup->isLoading()))
        cancelAiRequest();
    else if (m_aiPopup->isVisible())
        closeAiPopup();

    auto showHint = [this, action](const QString &message) {
        m_aiAction = action;
        m_aiSelection = QTextCursor();
        m_aiSelectedText.clear();
        m_aiResultMarkdown.clear();
        m_aiPopup->showHint(message);
        showAiPopupAtSelection();
    };

    const QTextCursor selection = m_editor->textCursor();
    if (!selection.hasSelection()) {
        showHint(action == AiAction::Translate
                     ? QStringLiteral("请先选中要翻译的文本")
                     : QStringLiteral("请先选中要翻译或讲解的文本"));
        return;
    }
    const QString selectedText = normalizedSelectionText(selection);
    if (selectedText.trimmed().isEmpty()) {
        showHint(QStringLiteral("请先选中非空文本"));
        return;
    }
    if (!m_aiController) {
        showHint(QStringLiteral("AI 助手未初始化"));
        return;
    }

    m_aiAction = action;
    m_aiSelection = selection;
    m_aiSelectedText = selectedText;
    m_aiResultMarkdown.clear();
    m_aiPopup->showLoading(action);
    showAiPopupAtSelection();
    m_aiRequestId = m_aiController->request(action, selectedText);
}

void NoteWindow::onAiFinished(quint64 requestId, AiAction action, const QString &markdown)
{
    if (requestId == 0 || requestId != m_aiRequestId)
        return;
    m_aiRequestId = 0;
    m_aiResultMarkdown = markdown;
    if (!m_aiPopup)
        return;
    m_aiPopup->showResult(action, markdown);
}

void NoteWindow::onAiFailed(quint64 requestId, AiAction action, AiError error,
                            const QString &message)
{
    if (requestId == 0 || requestId != m_aiRequestId)
        return;
    m_aiRequestId = 0;
    if (error == AiError::Cancelled)
        return;
    m_aiResultMarkdown.clear();
    if (!m_aiPopup)
        return;
    m_aiPopup->showError(action, message);
}

void NoteWindow::applyAiResult()
{
    if (!m_editor || !m_aiPopup)
        return;
    if (m_aiAction == AiAction::TranslateExplain)
        return;
    if (m_aiResultMarkdown.trimmed().isEmpty())
        return;
    if (m_aiSelection.isNull() || m_aiSelectedText.isEmpty()) {
        m_aiPopup->showError(m_aiAction, QStringLiteral("选区已不可用，请重新选择"));
        return;
    }
    if (normalizedSelectionText(m_aiSelection) != m_aiSelectedText) {
        m_aiPopup->showError(m_aiAction, QStringLiteral("选区内容已变化，请重新选择后再试"));
        return;
    }
    if (!m_editing)
        setEditing(true);
    m_editor->setTextCursor(m_aiSelection);
    m_editor->replaceSelectionWithMarkdown(m_aiResultMarkdown);
    closeAiPopup();
    scheduleSave();
    restoreNoteFocus();
}

void NoteWindow::setNote(const Note &note)
{
    m_note = note;
    m_editor->setLegacyLayout(note.layoutVersion < 2);
    m_editor->setNoteColor(note.color, note.customColor);
    m_editor->loadHtml(note.contentHtml);
    m_note.layoutVersion = 2;
    m_editor->applyCollapsedTodos(note.collapsedTodos);
    m_topBar->setPinned(note.pinned);
    m_topBar->setReminderActive(note.reminderAt.isValid());
    applyColor();
    applyFontSize();
    applyPinned();
    updateReminderLabel();
    updateFormatState();
    m_note.contentHtml = m_editor->noteHtml();
    m_note.plainText = m_editor->toPlainText();
    m_note.collapsedTodos = m_editor->collapsedTodoIndexes();
}

void NoteWindow::setDefaultFontFamily(const QString &family)
{
    if (m_defaultFontFamily == family)
        return;
    m_defaultFontFamily = family;
    if (m_editor)
        m_editor->setDefaultFontFamily(family);
}

void NoteWindow::setSaveState(const QString &state)
{
    m_toolBar->setSaveState(state);
}

void NoteWindow::setAttachmentFileSaver(std::function<QString(const QString &)> saver)
{
    m_fileSaver = std::move(saver);
}

void NoteWindow::setImageSaver(std::function<QString(const QImage &)> saver)
{
    m_imageSaver = std::move(saver);
}

void NoteWindow::setAllowClose(bool allow)
{
    m_allowClose = allow;
}

Note NoteWindow::snapshot() const
{
    Note note = m_note;
    note.geometry = geometry();
    note.contentHtml = m_editor->noteHtml();
    note.plainText = m_editor->toPlainText();
    note.collapsedTodos = m_editor->collapsedTodoIndexes();
    note.updatedAt = QDateTime::currentDateTime();
    return note;
}

void NoteWindow::suspendSaving()
{
    m_saveTimer.stop();
    m_geometryTimer.stop();
    m_saveSuspended = true;
}

void NoteWindow::flushSave()
{
    if (m_saveTimer.isActive())
        m_saveTimer.stop();
    saveNow();
}

void NoteWindow::showReminderPopup()
{
    m_reminderPopup->setReminder(m_note.reminderAt);
    m_reminderPopup->showFor(this);
}

void NoteWindow::setReminder(const QDateTime &dateTime, bool fired)
{
    m_note.reminderAt = dateTime;
    m_note.reminderFired = fired;
    updateReminderLabel();
    m_topBar->setReminderActive(dateTime.isValid());
}

void NoteWindow::applyColor()
{
    m_topBar->setNoteColor(m_note.color, m_note.customColor);
    m_toolBar->setNoteColor(m_note.color, m_note.customColor);
    m_editor->setNoteColor(m_note.color, m_note.customColor);
    if (m_reminderLabel) {
        const Theme::NotePalette palette = Theme::notePalette(m_note.color, m_note.customColor);
        m_reminderLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 10px;")
                                           .arg(palette.muted.name(QColor::HexRgb)));
    }
    update();
}

void NoteWindow::applyPinned()
{
    m_topBar->setPinned(m_note.pinned);
    if (X11Window::isAvailable())
        X11Window::setAbove(winId(), m_note.pinned);
    if (m_note.pinned)
        raise();
}

void NoteWindow::updateReminderLabel()
{
    if (!m_note.reminderAt.isValid()) {
        m_reminderLabel->hide();
        m_topBar->setReminderActive(false);
        return;
    }
    const QDateTime now = QDateTime::currentDateTime();
    QString text;
    if (m_note.reminderFired) {
        text = QStringLiteral("提醒 已到");
    } else if (m_note.reminderAt.date() == now.date()) {
        text = QStringLiteral("提醒 今天 %1").arg(m_note.reminderAt.toString(QStringLiteral("HH:mm")));
    } else if (m_note.reminderAt.date() == now.date().addDays(1)) {
        text = QStringLiteral("提醒 明天 %1").arg(m_note.reminderAt.toString(QStringLiteral("HH:mm")));
    } else {
        text = QStringLiteral("提醒 %1").arg(m_note.reminderAt.toString(QStringLiteral("yyyy/MM/dd HH:mm")));
    }
    m_reminderLabel->setText(text);
    m_reminderLabel->setVisible(m_chromeVisible);
    m_topBar->setReminderActive(true);
}

void NoteWindow::updateFormatState()
{
    const int style = m_editor->listStyle();
    const bool bullet = style == QTextListFormat::ListDisc || style == QTextListFormat::ListCircle
        || style == QTextListFormat::ListSquare;
    const bool number = style == QTextListFormat::ListDecimal
        || style == QTextListFormat::ListLowerAlpha || style == QTextListFormat::ListUpperAlpha;
    m_toolBar->setFormatState(m_editor->bold(), m_editor->italic(), m_editor->underline(),
                              m_editor->strike(), bullet, number, m_editor->inTodo(),
                              m_editor->inCodeBlock());
    m_toolBar->setTableState(m_editor->inTable());
    m_toolBar->setTextAlignment(m_editor->textAlignment());
}

void NoteWindow::scheduleSave()
{
    m_toolBar->setSaveState(QStringLiteral("保存中"));
    m_saveTimer.start();
}

void NoteWindow::saveNow()
{
    if (m_saveSuspended || m_note.id.isEmpty())
        return;
    m_note = snapshot();
    m_toolBar->setSaveState(QStringLiteral("保存中"));
    emit saveRequested(m_note);
}

void NoteWindow::ensureOnScreen()
{
    const QRect geometry = frameGeometry();
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->availableGeometry().intersects(geometry))
            return;
    }
    if (QScreen *screen = QGuiApplication::primaryScreen())
        move(screen->availableGeometry().center() - rect().center());
}

Qt::Edges NoteWindow::edgesAt(const QPoint &position) const
{
    Qt::Edges edges;
    // The outer ShadowMargin pixels are transparent, so the grab zone has to
    // reach past them to cover the visible card border.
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
    if (m_aiRequestId != 0 || (m_aiPopup && m_aiPopup->isVisible()))
        cancelAiRequest();
    if (!m_allowClose) {
        m_note.hidden = true;
        hide();
        saveNow();
        emit hideRequested(m_note.id);
        event->ignore();
        return;
    }
    flushSave();
    event->accept();
}

void NoteWindow::hideEvent(QHideEvent *event)
{
    cancelAiRequest();
    QWidget::hideEvent(event);
}

bool NoteWindow::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_editor || watched == (m_editor ? m_editor->viewport() : nullptr))
        && event->type() == QEvent::KeyPress && m_aiPopup && m_aiPopup->isVisible()) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            cancelAiRequest();
            restoreNoteFocus();
            keyEvent->accept();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void NoteWindow::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers findModifiers =
        event->modifiers() & (Qt::AltModifier | Qt::MetaModifier);
    if (event->key() == Qt::Key_F && event->modifiers().testFlag(Qt::ControlModifier)
        && findModifiers == Qt::NoModifier) {
        if (m_editor)
            m_editor->showFindBar();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape
        && m_aiPopup && m_aiPopup->isVisible()) {
        cancelAiRequest();
        restoreNoteFocus();
        event->accept();
        return;
    }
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
    setChromeVisible(true);
    X11Window::setWindowTypeNormal(winId());
    X11Window::setAllDesktops(winId(), true);
    X11Window::setSkipTaskbar(winId(), true);
    X11Window::setAbove(winId(), m_note.pinned);
    QTimer::singleShot(0, this, [this] {
        X11Window::setWindowTypeNormal(winId());
        X11Window::setSkipTaskbar(winId(), true);
        X11Window::setAbove(winId(), m_note.pinned);
    });
    QTimer::singleShot(200, this, [this] {
        X11Window::setWindowTypeNormal(winId());
    });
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
            m_resizing = true;
            m_resizeEdges = edges;
            m_resizeStart = event->globalPosition().toPoint();
            m_resizeGeometry = geometry();
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void NoteWindow::mouseMoveEvent(QMouseEvent *event)
{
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
    if (m_resizing) {
        m_resizing = false;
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
    if (event->type() == QEvent::ActivationChange) {
        const QWidget *activeWindow = QApplication::activeWindow();
        // Some platforms/WMs ignore WindowDoesNotAcceptFocus and assign
        // activation to the transient popup (even while it is being hidden).
        // Keep the owning note logically active so editing/chrome survive.
        if (m_aiPopup && activeWindow == m_aiPopup) {
            m_active = true;
            update();
            return;
        }
        m_active = isActiveWindow();
        if (m_active) {
            raise();
            setChromeVisible(true);
            emit windowActivated(m_note.id);
        } else {
            if (m_aiPopup && m_aiPopup->isVisible())
                cancelAiRequest();
            if (m_editing)
                setEditing(false);
            if (!underMouse())
                setChromeVisible(false);
        }
        update();
    }
}

void NoteWindow::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    setChromeVisible(true);
    update();
}

void NoteWindow::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (!isActiveWindow())
        setChromeVisible(false);
    update();
}

void NoteWindow::setChromeVisible(bool visible)
{
    m_chromeVisible = visible;
    // The top bar doubles as the drag handle and must stay reachable even
    // when the note loses focus; only the editing chrome hides.
    if (m_topBar)
        m_topBar->setVisible(true);
    if (m_toolBar)
        m_toolBar->setVisible(visible && m_editing);
    if (m_editor)
        m_editor->setChromeVisible(visible && m_editing);
    if (m_reminderLabel)
        m_reminderLabel->setVisible(visible && m_note.reminderAt.isValid());
}

void NoteWindow::setEditing(bool editing)
{
    updateEditing(editing, true);
}

void NoteWindow::updateEditing(bool editing, bool persist)
{
    m_editing = editing;
    if (m_editor) {
        m_editor->setEditing(editing);
        if (editing)
            m_editor->setFocus();
    }
    setChromeVisible(m_chromeVisible || editing);
    if (!editing && persist)
        saveNow();
    update();
}

void NoteWindow::applyOpacity()
{
    if (m_topBar)
        m_topBar->setNoteOpacity(m_note.opacity);
    update();
}

void NoteWindow::applyFontSize()
{
    if (m_editor) {
        m_editor->setDefaultFontFamily(m_defaultFontFamily);
        m_editor->setBaseFontPointSize(m_note.fontPointSize);
        m_editor->setNoteFontFamily(m_note.fontFamily);
    }
    updateFormatState();
}

void NoteWindow::insertImageFromDialog()
{
    const QStringList paths = QFileDialog::getOpenFileNames(this, QStringLiteral("插入图片"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.webp *.gif)"));
    if (paths.isEmpty() || !m_fileSaver)
        return;
    bool inserted = false;
    for (const QString &path : paths) {
        const QString saved = m_fileSaver(path);
        if (saved.isEmpty())
            continue;
        m_editor->insertImagePath(saved);
        inserted = true;
    }
    if (inserted)
        scheduleSave();
}

void NoteWindow::showMoreMenu()
{
    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(
        "QMenu { background: #FFFDF7; border: 1px solid rgba(0,0,0,0.12); border-radius: 9px; padding: 6px; }"
        "QMenu::item { padding: 6px 22px 6px 12px; border-radius: 5px; color: #2B2B2B; }"
        "QMenu::item:selected { background: rgba(0,0,0,0.07); }"
        "QMenu::separator { height: 1px; background: rgba(0,0,0,0.08); margin: 5px 8px; }"));

    const Theme::NotePalette palette = Theme::notePalette(m_note.color, m_note.customColor);

    QAction *customColor = menu.addAction(QStringLiteral("自定义颜色…"));
    connect(customColor, &QAction::triggered, this, [this, palette] {
        const QColor chosen = QColorDialog::getColor(palette.paper, this, QStringLiteral("便签颜色"));
        if (!chosen.isValid())
            return;
        m_note.customColor = chosen.name(QColor::HexRgb).toUpper();
        applyColor();
        saveNow();
    });
    if (!m_note.customColor.isEmpty()) {
        QAction *resetColor = menu.addAction(QStringLiteral("恢复预设颜色"));
        connect(resetColor, &QAction::triggered, this, [this] {
            m_note.customColor.clear();
            applyColor();
            saveNow();
        });
    }

    QAction *fontFamily = menu.addAction(QStringLiteral("便签字体…"));
    connect(fontFamily, &QAction::triggered, this, [this] {
        bool accepted = false;
        const QFont picked = QFontDialog::getFont(&accepted, m_editor->font(), this,
                                                  QStringLiteral("便签字体"));
        if (!accepted)
            return;
        m_note.fontFamily = picked.family();
        applyFontSize();
        saveNow();
    });
    if (!m_note.fontFamily.isEmpty()) {
        QAction *resetFont = menu.addAction(QStringLiteral("恢复默认字体"));
        connect(resetFont, &QAction::triggered, this, [this] {
            m_note.fontFamily.clear();
            applyFontSize();
            saveNow();
        });
    }
    menu.addSeparator();

    QMenu *opacityMenu = menu.addMenu(QStringLiteral("透明度"));
    opacityMenu->setStyleSheet(menu.styleSheet());
    auto *opacityWidget = new QWidget(opacityMenu);
    auto *opacityLayout = new QHBoxLayout(opacityWidget);
    opacityLayout->setContentsMargins(10, 6, 10, 6);
    opacityLayout->setSpacing(8);
    auto *opacityValue = new QLabel(opacityWidget);
    opacityValue->setFixedWidth(38);
    opacityValue->setStyleSheet(QStringLiteral("color: #4A4A4A; font-size: 11px;"));
    auto *opacitySlider = new QSlider(Qt::Horizontal, opacityWidget);
    opacitySlider->setRange(35, 100);
    opacitySlider->setValue(qRound(m_note.opacity * 100));
    opacitySlider->setFixedWidth(170);
    opacityValue->setText(QStringLiteral("%1%").arg(opacitySlider->value()));
    opacityLayout->addWidget(opacityValue);
    opacityLayout->addWidget(opacitySlider);
    auto *opacityAction = new QWidgetAction(opacityMenu);
    opacityAction->setDefaultWidget(opacityWidget);
    opacityMenu->addAction(opacityAction);
    const qreal originalOpacity = m_note.opacity;
    connect(opacitySlider, &QSlider::valueChanged, this, [this, opacityValue](int value) {
        opacityValue->setText(QStringLiteral("%1%").arg(value));
        m_note.opacity = value / 100.0;
        applyOpacity();
    });
    connect(opacityMenu, &QMenu::aboutToHide, this, [this, originalOpacity] {
        if (!qFuzzyCompare(m_note.opacity, originalOpacity))
            saveNow();
    });

    QMenu *fontMenu = menu.addMenu(QStringLiteral("字号"));
    fontMenu->setStyleSheet(menu.styleSheet());
    QActionGroup *fontGroup = new QActionGroup(fontMenu);
    fontGroup->setExclusive(true);
    for (int size : {11, 12, 13, 14, 15, 16, 18}) {
        QAction *action = fontMenu->addAction(QStringLiteral("%1 pt").arg(size));
        action->setCheckable(true);
        action->setChecked(m_note.fontPointSize == size);
        fontGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, size] {
            m_note.fontPointSize = size;
            applyFontSize();
            saveNow();
        });
    }

    menu.addSeparator();
    QAction *editAction = menu.addAction(m_editing ? QStringLiteral("退出编辑") : QStringLiteral("进入编辑"));
    connect(editAction, &QAction::triggered, this, [this] { setEditing(!m_editing); });

    menu.exec(m_topBar->mapToGlobal(QPoint(m_topBar->width() - 28, m_topBar->height())));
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
