cmake_minimum_required(VERSION 3.21)

# Vendored TinyLogLibrary (https://github.com/xyhez/TinyLogLibrary)
# Source snapshot: b2191269ef25ae2eb3f8d61864e6bd9328f995bf
# Local patch: Registry's default logger no longer opens the hard-coded
# project-root log file; DNote configures its log destination in Logging.cpp.

add_library(tiny_log STATIC
    src/Logger.cpp
    src/ThreadPool.cpp
    src/AsyncLogger.cpp
    include/tiny_log/src/Registry.cpp
)

target_include_directories(tiny_log PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(tiny_log PUBLIC cxx_std_20)
if(MSVC)
    # Upstream sources contain UTF-8 comments; keep MSVC source charset explicit.
    target_compile_options(tiny_log PRIVATE /utf-8)
endif()
