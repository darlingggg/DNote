#include "NoteBridge.h"

#include "BridgeDto.h"
#include "ai/AiTypes.h"
#include "controller/AiController.h"
#include "ui/NoteWindow.h"

#include <QByteArray>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace {

QString compactJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QString compactJson(const QJsonArray &array)
{
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

bool validCustomColor(const QString &color)
{
    static const QRegularExpression pattern(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return pattern.match(color).hasMatch();
}

Qt::Edges edgesFromKey(const QString &key)
{
    if (key == QLatin1String("left"))
        return Qt::LeftEdge;
    if (key == QLatin1String("right"))
        return Qt::RightEdge;
    if (key == QLatin1String("top"))
        return Qt::TopEdge;
    if (key == QLatin1String("bottom"))
        return Qt::BottomEdge;
    if (key == QLatin1String("topLeft"))
        return Qt::LeftEdge | Qt::TopEdge;
    if (key == QLatin1String("topRight"))
        return Qt::RightEdge | Qt::TopEdge;
    if (key == QLatin1String("bottomLeft"))
        return Qt::LeftEdge | Qt::BottomEdge;
    if (key == QLatin1String("bottomRight"))
        return Qt::RightEdge | Qt::BottomEdge;
    return Qt::Edges();
}

bool parseAiAction(const QString &key, AiAction *action)
{
    if (key == QLatin1String("translate")) {
        *action = AiAction::Translate;
        return true;
    }
    if (key == QLatin1String("translateExplain")) {
        *action = AiAction::TranslateExplain;
        return true;
    }
    return false;
}

QString aiActionKey(AiAction action)
{
    switch (action) {
    case AiAction::TranslateExplain:
        return QStringLiteral("translateExplain");
    case AiAction::Translate:
    default:
        return QStringLiteral("translate");
    }
}

QString aiErrorKey(AiError error)
{
    switch (error) {
    case AiError::None: return QStringLiteral("none");
    case AiError::Configuration: return QStringLiteral("configuration");
    case AiError::Input: return QStringLiteral("input");
    case AiError::Network: return QStringLiteral("network");
    case AiError::Timeout: return QStringLiteral("timeout");
    case AiError::Cancelled: return QStringLiteral("cancelled");
    case AiError::Auth: return QStringLiteral("auth");
    case AiError::NotFound: return QStringLiteral("notFound");
    case AiError::RateLimit: return QStringLiteral("rateLimit");
    case AiError::Redirect: return QStringLiteral("redirect");
    case AiError::Protocol: return QStringLiteral("protocol");
    case AiError::Server: return QStringLiteral("server");
    }
    return QStringLiteral("unknown");
}

QString imageFileFilter()
{
    return QStringLiteral("图片 (*.png *.jpg *.jpeg *.webp *.gif)");
}

} // namespace

NoteBridge::NoteBridge(NoteWindow *host, QObject *parent)
    : WebBridge(parent)
    , m_host(host)
{
}

void NoteBridge::setAiController(AiController *controller)
{
    if (m_aiController == controller)
        return;
    if (m_aiController)
        disconnect(m_aiController, nullptr, this, nullptr);
    m_aiController = controller;
    m_aiRequests.clear();
    if (!m_aiController)
        return;
    connect(m_aiController, &AiController::finished, this, &NoteBridge::onAiFinished);
    connect(m_aiController, &AiController::failed, this, &NoteBridge::onAiFailed);
}

void NoteBridge::setAiShortcuts(const QKeySequence &translateShortcut,
                                const QKeySequence &explainShortcut)
{
    m_aiTranslateShortcut = translateShortcut;
    m_aiExplainShortcut = explainShortcut;
    QJsonObject payload;
    payload.insert(QStringLiteral("translate"),
                   translateShortcut.toString(QKeySequence::PortableText));
    payload.insert(QStringLiteral("explain"),
                   explainShortcut.toString(QKeySequence::PortableText));
    sendEvent(QStringLiteral("aiShortcuts"), payload);
}

void NoteBridge::cancelPendingAiRequests()
{
    if (!m_aiController || m_aiRequests.isEmpty())
        return;
    const QSet<quint64> pending = m_aiRequests;
    m_aiRequests.clear();
    for (const quint64 requestId : pending)
        m_aiController->cancel(requestId);
}

void NoteBridge::notifySaveState(const QString &state)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("state"), state);
    sendEvent(QStringLiteral("saveState"), payload);
}

void NoteBridge::notifyReminder(const QDateTime &reminderAt, bool fired)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("reminderAt"),
                   reminderAt.isValid() ? reminderAt.toString(Qt::ISODateWithMs) : QString());
    payload.insert(QStringLiteral("reminderFired"), fired);
    sendEvent(QStringLiteral("reminder"), payload);
}

void NoteBridge::notifyEditing(bool editing)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("editing"), editing);
    sendEvent(QStringLiteral("editing"), payload);
}

void NoteBridge::notifyDefaultFont(const QString &family)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("fontFamily"), family);
    sendEvent(QStringLiteral("defaultFont"), payload);
}

void NoteBridge::notifyChrome(bool visible, bool active)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("visible"), visible);
    payload.insert(QStringLiteral("active"), active);
    sendEvent(QStringLiteral("chrome"), payload);
}

void NoteBridge::notifyShown()
{
    sendEvent(QStringLiteral("shown"));
}

QJsonObject NoteBridge::stateJson() const
{
    QJsonObject state;
    state.insert(QStringLiteral("note"), m_host->m_note.toJson());
    QJsonArray attachments;
    for (const QString &path : m_host->m_note.attachments)
        attachments.append(BridgeDto::attachment(m_host->m_note.id, path));
    state.insert(QStringLiteral("attachments"), attachments);
    state.insert(QStringLiteral("editing"), m_host->m_editing);
    state.insert(QStringLiteral("defaultFontFamily"), m_host->m_defaultFontFamily);
    QJsonObject shortcuts;
    shortcuts.insert(QStringLiteral("translate"),
                     m_aiTranslateShortcut.toString(QKeySequence::PortableText));
    shortcuts.insert(QStringLiteral("explain"),
                     m_aiExplainShortcut.toString(QKeySequence::PortableText));
    state.insert(QStringLiteral("aiShortcuts"), shortcuts);
    state.insert(QStringLiteral("aiAvailable"), m_aiController != nullptr);
    return state;
}

BridgeResult NoteBridge::savedAttachment(const QString &savedPath)
{
    if (!m_host->m_note.attachments.contains(savedPath))
        m_host->m_note.attachments.append(savedPath);
    return BridgeResult::success(BridgeDto::attachment(m_host->m_note.id, savedPath));
}

void NoteBridge::onAiFinished(quint64 requestId, AiAction action, const QString &markdown)
{
    if (!m_aiRequests.contains(requestId))
        return;
    m_aiRequests.remove(requestId);
    QJsonObject payload;
    payload.insert(QStringLiteral("requestId"), static_cast<double>(requestId));
    payload.insert(QStringLiteral("action"), aiActionKey(action));
    payload.insert(QStringLiteral("markdown"), markdown);
    sendEvent(QStringLiteral("aiResult"), payload);
}

void NoteBridge::onAiFailed(quint64 requestId, AiAction action, AiError error,
                            const QString &message)
{
    if (!m_aiRequests.contains(requestId))
        return;
    m_aiRequests.remove(requestId);
    QJsonObject payload;
    payload.insert(QStringLiteral("requestId"), static_cast<double>(requestId));
    payload.insert(QStringLiteral("action"), aiActionKey(action));
    payload.insert(QStringLiteral("code"), aiErrorKey(error));
    payload.insert(QStringLiteral("message"), message);
    sendEvent(QStringLiteral("aiError"), payload);
}

BridgeResult NoteBridge::handle(const QString &method, const QJsonObject &params)
{
    if (method == QLatin1String("getState"))
        return BridgeResult::success(stateJson());

    if (method == QLatin1String("draft")) {
        if (params.contains(QStringLiteral("contentJson"))) {
            const QJsonValue value = params.value(QStringLiteral("contentJson"));
            QString contentJson;
            if (value.isObject()) {
                contentJson = compactJson(value.toObject());
            } else if (value.isArray()) {
                contentJson = compactJson(value.toArray());
            } else if (value.isString()) {
                const QString raw = value.toString();
                if (!raw.trimmed().isEmpty()) {
                    QJsonParseError error;
                    const QJsonDocument document = QJsonDocument::fromJson(raw.toUtf8(), &error);
                    if (error.error != QJsonParseError::NoError
                        || (!document.isObject() && !document.isArray()))
                        return BridgeResult::failure(QStringLiteral("contentJson 格式错误"));
                    contentJson = QString::fromUtf8(document.toJson(QJsonDocument::Compact));
                }
            }
            if (value.isObject() || value.isArray() || value.isString())
                m_host->m_note.contentJson = contentJson;
        }
        if (params.contains(QStringLiteral("contentHtml")))
            m_host->m_note.contentHtml = params.value(QStringLiteral("contentHtml")).toString();
        if (params.contains(QStringLiteral("plainText")))
            m_host->m_note.plainText = params.value(QStringLiteral("plainText")).toString();
        if (params.value(QStringLiteral("collapsedTodos")).isArray()) {
            QStringList collapsed;
            const QJsonArray array = params.value(QStringLiteral("collapsedTodos")).toArray();
            for (const QJsonValue &value : array) {
                const QString index = value.toString();
                if (!index.isEmpty())
                    collapsed.append(index);
            }
            m_host->m_note.collapsedTodos = collapsed;
        }
        const QJsonValue fontPointSize = params.value(QStringLiteral("fontPointSize"));
        if (fontPointSize.isDouble())
            m_host->m_note.fontPointSize = std::clamp(fontPointSize.toInt(), 10, 22);
        return BridgeResult::success();
    }

    if (method == QLatin1String("saveNow")) {
        m_host->saveNow();
        return BridgeResult::success();
    }

    if (method == QLatin1String("manualSave")) {
        emit m_host->manualSaveRequested(m_host->m_note.id);
        return BridgeResult::success();
    }

    if (method == QLatin1String("setColor")) {
        if (params.contains(QStringLiteral("color")))
            m_host->m_note.color =
                noteColorFromInt(params.value(QStringLiteral("color")).toInt());
        const QString customColor = params.value(QStringLiteral("customColor")).toString();
        m_host->m_note.customColor =
            validCustomColor(customColor) ? customColor : QString();
        m_host->update();
        return BridgeResult::success();
    }

    if (method == QLatin1String("setOpacity")) {
        const qreal opacity = std::clamp(
            params.value(QStringLiteral("opacity")).toDouble(m_host->m_note.opacity),
            0.35, 1.0);
        m_host->m_note.opacity = opacity;
        m_host->update();
        return BridgeResult::success();
    }

    if (method == QLatin1String("setFontFamily")) {
        if (params.contains(QStringLiteral("fontFamily")))
            m_host->m_note.fontFamily = params.value(QStringLiteral("fontFamily")).toString();
        return BridgeResult::success();
    }

    if (method == QLatin1String("setPinned")) {
        m_host->m_note.pinned =
            params.value(QStringLiteral("pinned")).toBool(m_host->m_note.pinned);
        m_host->applyPinned();
        return BridgeResult::success();
    }

    if (method == QLatin1String("setReminder")) {
        const QDateTime dateTime = QDateTime::fromString(
            params.value(QStringLiteral("reminderAt")).toString().trimmed(), Qt::ISODateWithMs);
        m_host->m_note.reminderAt = dateTime;
        m_host->m_note.reminderFired = false;
        emit m_host->reminderChanged(m_host->m_note.id, dateTime);
        notifyReminder(dateTime, false);
        return BridgeResult::success();
    }

    if (method == QLatin1String("setEditing")) {
        m_host->updateEditing(
            params.value(QStringLiteral("editing")).toBool(m_host->m_editing), false);
        return BridgeResult::success();
    }

    if (method == QLatin1String("hide")) {
        m_host->hideNote();
        return BridgeResult::success();
    }

    if (method == QLatin1String("store")) {
        emit m_host->storeRequested(m_host->m_note.id);
        return BridgeResult::success();
    }

    if (method == QLatin1String("collapse")) {
        emit m_host->collapseRequested(m_host->m_note.id);
        return BridgeResult::success();
    }

    if (method == QLatin1String("newNote")) {
        emit m_host->newNoteRequested();
        return BridgeResult::success();
    }

    if (method == QLatin1String("copyMarkdown")) {
        QGuiApplication::clipboard()->setText(params.value(QStringLiteral("markdown")).toString());
        emit m_host->markdownCopied();
        return BridgeResult::success();
    }

    if (method == QLatin1String("openExternal")) {
        const QUrl url(params.value(QStringLiteral("url")).toString(), QUrl::StrictMode);
        const QString scheme = url.scheme().toLower();
        if (!url.isValid()
            || (scheme != QLatin1String("http") && scheme != QLatin1String("https")
                && scheme != QLatin1String("mailto")))
            return BridgeResult::failure(QStringLiteral("不支持的链接"));
        QDesktopServices::openUrl(url);
        return BridgeResult::success();
    }

    if (method == QLatin1String("pickImageFiles")) {
        const QStringList paths = QFileDialog::getOpenFileNames(
            m_host, QStringLiteral("插入图片"), QString(), imageFileFilter());
        QJsonArray array;
        for (const QString &path : paths)
            array.append(path);
        QJsonObject result;
        result.insert(QStringLiteral("paths"), array);
        return BridgeResult::success(result);
    }

    if (method == QLatin1String("pickReplaceImage")) {
        const QString path = QFileDialog::getOpenFileName(
            m_host, QStringLiteral("替换图片"), QString(), imageFileFilter());
        QJsonObject result;
        result.insert(QStringLiteral("path"), path);
        return BridgeResult::success(result);
    }

    if (method == QLatin1String("importAttachment")) {
        if (!m_host->m_fileSaver)
            return BridgeResult::failure(QStringLiteral("附件保存未初始化"));
        const QString path = params.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            return BridgeResult::failure(QStringLiteral("缺少附件路径"));
        const QString saved = m_host->m_fileSaver(path);
        if (saved.isEmpty())
            return BridgeResult::failure(QStringLiteral("附件保存失败"));
        return savedAttachment(saved);
    }

    if (method == QLatin1String("importImageData")) {
        if (!m_host->m_imageSaver)
            return BridgeResult::failure(QStringLiteral("图片保存未初始化"));
        QString encoded = params.value(QStringLiteral("base64")).toString();
        if (encoded.startsWith(QLatin1String("data:"))) {
            const int comma = encoded.indexOf(QLatin1Char(','));
            if (comma >= 0)
                encoded = encoded.mid(comma + 1);
        }
        const QByteArray bytes = QByteArray::fromBase64(encoded.toLatin1());
        QImage image;
        if (bytes.isEmpty() || !image.loadFromData(bytes))
            return BridgeResult::failure(QStringLiteral("图片数据无法解析"));
        const QString saved = m_host->m_imageSaver(image);
        if (saved.isEmpty())
            return BridgeResult::failure(QStringLiteral("图片保存失败"));
        return savedAttachment(saved);
    }

    if (method == QLatin1String("aiRequest")) {
        AiAction action = AiAction::Translate;
        const QString actionKey = params.value(QStringLiteral("action")).toString();
        if (!parseAiAction(actionKey, &action))
            return BridgeResult::failure(QStringLiteral("未知的 AI 操作"));
        if (!m_aiController)
            return BridgeResult::failure(QStringLiteral("AI 助手未初始化"));
        const QString text = params.value(QStringLiteral("text")).toString();
        const quint64 requestId = m_aiController->request(action, text);
        m_aiRequests.insert(requestId);
        QJsonObject result;
        result.insert(QStringLiteral("requestId"), static_cast<double>(requestId));
        return BridgeResult::success(result);
    }

    if (method == QLatin1String("aiCancel")) {
        if (m_aiController)
            m_aiController->cancel(
                static_cast<quint64>(params.value(QStringLiteral("requestId")).toInteger()));
        return BridgeResult::success();
    }

    if (method == QLatin1String("beginMove")) {
        m_host->beginMove();
        return BridgeResult::success();
    }

    if (method == QLatin1String("beginResize")) {
        const Qt::Edges edges = edgesFromKey(params.value(QStringLiteral("edges")).toString());
        if (!edges)
            return BridgeResult::failure(QStringLiteral("无效的缩放方向"));
        m_host->beginResize(edges);
        return BridgeResult::success();
    }

    return BridgeResult::failure(QStringLiteral("未知请求：%1").arg(method));
}
