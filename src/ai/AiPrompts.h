#pragma once

#include "ai/AiTypes.h"

/**
 * @brief Returns the system prompt for one AI action.
 */
QString aiSystemPrompt(AiAction action);

/**
 * @brief Returns the user-facing title of one AI action.
 */
QString aiActionTitle(AiAction action);
