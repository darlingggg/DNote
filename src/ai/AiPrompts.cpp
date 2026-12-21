#include "AiPrompts.h"

QString aiSystemPrompt(AiAction action)
{
    switch (action) {
    case AiAction::Translate:
        return QStringLiteral(
            "你是翻译助手。只翻译用户提供的文本，不解释、不补充、不省略。"
            "如果文本主要为中文，则翻译成英文；否则翻译成简体中文。"
            "保留原有段落换行和 Markdown 结构，只输出译文。");
    case AiAction::Summarize:
        return QStringLiteral(
            "你是总结助手。用简洁的中文总结用户提供的文本，保留关键信息、结论和待办。"
            "使用 Markdown 列表或短段落，只输出总结内容，不要解释你的过程。");
    }
    return QString();
}

QString aiActionTitle(AiAction action)
{
    switch (action) {
    case AiAction::Translate:
        return QStringLiteral("AI 翻译");
    case AiAction::Summarize:
        return QStringLiteral("AI 总结");
    }
    return QStringLiteral("AI 助手");
}
