#include "NoteWindow.h"
#include <QColorDialog>

#include "Theme.h"
#include "WebSurface.h"
#include "model/NoteStore.h"

#include <QApplication>
#include <QBuffer>
#include <QTemporaryFile>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QWebEngineView>

QJsonObject NoteWindow::webState() const
{
    const auto palette = Theme::notePalette(m_note.color, m_note.customColor);
    const QString reminder = !m_note.reminderAt.isValid() ? QString()
        : m_note.reminderFired ? QStringLiteral("提醒已到")
        : m_note.reminderAt.toString(QStringLiteral("M/d HH:mm"));
    QJsonArray colors;
    for (int i = 0; i < 4; ++i)
        colors.append(Theme::noteBackground(static_cast<NoteColor>(i)).name());
    return {{"colors", colors}, {"opacity", qRound(m_note.opacity * 100)},
            {"ownFont", !m_note.fontFamily.isEmpty()}, {"paper", palette.paper.name()}, {"ink", palette.ink.name()},
            {"font", m_note.fontFamily.isEmpty() ? m_defaultFontFamily : m_note.fontFamily},
            {"size", m_note.fontPointSize}, {"editing", m_editing}, {"reminder", reminder}};
}

void NoteWindow::syncWebState()
{
    emit m_web->message(QStringLiteral("state"), webState());
}

QJsonObject NoteWindow::webRequest(const QString &command, const QJsonObject &args)
{
    if (m_saveSuspended)
        return {};
    const QString value = args.value("value").toString();
    if (command == "ready") {
        QJsonObject data = webState();
        data.insert("html", m_note.contentHtml);
        data.insert("folded", QJsonArray::fromStringList(m_note.collapsedTodos));
        // The renderer has no filesystem access. Only send known image attachments.
        QJsonArray images;
        for (const QString &path : NoteStore::referencedImages(m_note.contentHtml)) {
            const QFileInfo info(path);
            if (!m_note.attachments.contains(path) || info.isSymLink()
                || info.dir().dirName() != m_note.id)
                continue;
            QFile file(path);
            const QByteArray format = QImageReader::imageFormat(path);
            if ((format != "png" && format != "jpeg" && format != "gif" && format != "webp")
                || !file.open(QIODevice::ReadOnly))
                continue;
            const QString source = QStringLiteral("data:image/%1;base64,%2")
                .arg(QString::fromLatin1(format), QString::fromLatin1(file.readAll().toBase64()));
            images.append(QJsonObject{{"file", QUrl::fromLocalFile(path).toString()}, {"data", source}});
        }
        data.insert("images", images);
        return data;
    }
    if (command == "changed" && args.value("html").isString() && args.value("text").isString()) {
        // Keep the latest snapshot in memory, including during the save debounce.
        m_note.contentHtml = args.value("html").toString();
        m_note.plainText = args.value("text").toString();
        m_note.collapsedTodos = args.value("folded").toVariant().toStringList();
        m_note.layoutVersion = 2;
        scheduleSave();
    } else if (command == "edit") {
        setEditing(true);
    } else if (command == "finish") {
        setEditing(false);
    } else if (command == "hide") {
        hideNote();
    } else if (command == "paper") {
        bool ok = false;
        const int color = value.toInt(&ok);
        if (ok && color >= 0 && color < 4)
            selectPaper(static_cast<NoteColor>(color));
    } else if (command == "customPaper") {
        const QColor picked = QColorDialog::getColor(
            Theme::notePalette(m_note.color, m_note.customColor).paper, this, QStringLiteral("便签颜色"));
        if (picked.isValid()) {
            m_note.customColor = picked.name();
            applyColor();
            saveNow();
        }
    } else if (command == "opacity") {
        const int opacity = value.toInt();
        if (opacity >= 35 && opacity <= 100) {
            m_note.opacity = opacity / 100.0;
            applyOpacity();
            syncWebState();
            scheduleSave();
        }
    } else if (command == "size") {
        const int size = value.toInt();
        if (size >= 10 && size <= 22) {
            m_note.fontPointSize = size;
            applyFontSize();
            scheduleSave();
        }
    } else if (command == "resetFont") {
        m_note.fontFamily.clear();
        applyFontSize();
        saveNow();
    } else if (command == "save") {
        flushSave();
    } else if (command == "collapse") {
        emit collapseRequested(m_note.id);
    } else if (command == "font") {
        chooseFont();
    } else if (command == "reminder") {
        showReminderPopup();
    } else if (command == "markdown") {
        QApplication::clipboard()->setText(value);
        emit markdownCopied();
    } else if (command == "find" || command == "previous") {
        m_web->view->findText(value, command == "previous" ? QWebEnginePage::FindBackward
                                                           : QWebEnginePage::FindFlags());
    } else if (command == "link") {
        const QUrl url(value, QUrl::StrictMode);
        if (url.isValid() && (url.scheme() == "https" || url.scheme() == "http" || url.scheme() == "mailto"))
            QDesktopServices::openUrl(url);
    } else if (command == "image") {
        const QString data = args.value("data").toString();
        if (m_fileSaver && data.size() < 14 * 1024 * 1024) {
            QByteArray bytes = QByteArray::fromBase64(data.section(',', 1).toLatin1());
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::ReadOnly);
            const QByteArray format = QImageReader::imageFormat(&buffer);
            if ((format == "png" || format == "jpeg" || format == "webp" || format == "gif")
                && bytes.size() <= NoteStore::MaxAttachmentBytes) {
                QTemporaryFile file(QDir::tempPath() + "/dnote-XXXXXX." + QString::fromLatin1(format));
                if (file.open() && file.write(bytes) == bytes.size() && file.flush()) {
                    file.close();
                    const QString path = m_fileSaver(file.fileName());
                    if (!path.isEmpty()) {
                        m_note.attachments.append(path);
                        return {{"file", QUrl::fromLocalFile(path).toString()}};
                    }
                }
            }
        } else if (m_imageSaver && data.size() < 14 * 1024 * 1024) {
            const QImage image = QImage::fromData(QByteArray::fromBase64(data.section(',', 1).toLatin1()));
            if (!image.isNull()) {
                const QString path = m_imageSaver(image);
                if (!path.isEmpty()) {
                    m_note.attachments.append(path);
                    return {{"file", QUrl::fromLocalFile(path).toString()}};
                }
            }
        }
        return {{"error", QStringLiteral("无法保存图片，请检查图片格式和大小")}};
    }
    return {};
}
