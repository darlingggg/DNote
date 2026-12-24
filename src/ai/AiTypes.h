#pragma once

#include <QMetaType>

/**
 * @brief User-triggered AI text actions.
 */
enum class AiAction {
    Translate,        ///< Translate between Chinese and English.
    TranslateExplain, ///< Explain English patterns/senses or Chinese English expressions.
};

/**
 * @brief Categories of AI request failures.
 */
enum class AiError {
    None,          ///< No error.
    Configuration, ///< Missing OpenCode configuration or selection.
    Input,         ///< Empty or oversized input.
    Network,       ///< Transport-level failure.
    Timeout,       ///< Request exceeded its deadline.
    Cancelled,     ///< User cancelled the request.
    Auth,          ///< HTTP 401 or 403.
    NotFound,      ///< HTTP 404.
    RateLimit,     ///< HTTP 429.
    Redirect,      ///< The endpoint attempted a redirect.
    Protocol,      ///< Malformed or unsupported response.
    Server,        ///< Other HTTP or server failure.
};

Q_DECLARE_METATYPE(AiAction)
Q_DECLARE_METATYPE(AiError)
