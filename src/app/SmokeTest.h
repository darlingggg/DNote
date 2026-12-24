#pragma once

/**
 * @brief Headless self-check used by CMake/CTest and packaging smoke tests.
 */
namespace SmokeTest {

/**
 * @brief Exercises storage, attachments, editor formatting and removal.
 * @return 0 on success, non-zero on the first failed check.
 */
int run();

} // namespace SmokeTest
