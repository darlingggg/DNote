#pragma once

#include <QString>

/**
 * @brief Per-user process identity helpers.
 */
namespace Platform {

/**
 * @brief Returns a stable token identifying the current user.
 *
 * Used to scope single-instance sockets so different OS users do not collide.
 */
QString currentUserToken();

} // namespace Platform
