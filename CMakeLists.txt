cmake_minimum_required(VERSION 3.21)
project(DNote VERSION 0.6.53 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# Keep the version in a generated header included only by the few translation
# units that display it, so version bumps do not recompile the whole target.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DNoteVersion.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/DNoteVersion.h"
    @ONLY
)

set(DNOTE_QT_COMPONENTS Widgets Gui Core Network Sql Svg Test WebEngineWidgets WebChannel)
if(UNIX AND NOT APPLE)
    list(APPEND DNOTE_QT_COMPONENTS DBus)
    find_package(X11 REQUIRED)
elseif(WIN32)
    # Windows has no X11/D-Bus; desktop integration uses Win32 and Qt APIs.
else()
    message(FATAL_ERROR "DNote currently supports Linux X11 and Windows only")
endif()
find_package(Qt6 6.5 REQUIRED COMPONENTS ${DNOTE_QT_COMPONENTS})

set(DNOTE_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    ${CMAKE_CURRENT_SOURCE_DIR}/src/bridge
    ${CMAKE_CURRENT_SOURCE_DIR}/src/controller
    ${CMAKE_CURRENT_SOURCE_DIR}/src/model
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shell
    ${CMAKE_CURRENT_SOURCE_DIR}/src/sync
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/util
)

if(UNIX AND NOT APPLE)
    set(DNOTE_PLATFORM_SOURCES
        src/platform/linux/DBusMenu.cpp
        src/platform/linux/StatusNotifierItem.cpp
        src/platform/linux/SniTrayBackend.cpp
        src/platform/linux/X11Window.cpp
        src/platform/linux/X11WindowIntegration.cpp
        src/platform/linux/X11GlobalHotkey.cpp
        src/platform/linux/FreedesktopNotification.cpp
        src/platform/linux/LinuxUserIdentity.cpp
        src/platform/linux/LinuxConsole.cpp
    )
elseif(WIN32)
    set(DNOTE_PLATFORM_SOURCES
        src/platform/windows/Win32WindowIntegration.cpp
        src/platform/windows/Win32GlobalHotkey.cpp
        src/platform/windows/WindowsTrayBackend.cpp
        src/platform/windows/WindowsNotification.cpp
        src/platform/windows/WindowsUserIdentity.cpp
        src/platform/windows/WindowsConsole.cpp
    )
endif()

add_library(dnote_platform STATIC
    ${DNOTE_PLATFORM_SOURCES}
    src/platform/Console.h
    src/platform/Notification.h
    src/platform/GlobalHotkey.h
    src/platform/TrayBackend.h
    src/platform/UserIdentity.h
    src/platform/WindowIntegration.h
)
target_include_directories(dnote_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_platform PUBLIC Qt6::Widgets Qt6::Gui Qt6::Core)
if(UNIX AND NOT APPLE)
    target_link_libraries(dnote_platform PUBLIC Qt6::DBus X11::X11)
elseif(WIN32)
    target_link_libraries(dnote_platform PUBLIC user32 shell32 advapi32)
    target_compile_definitions(dnote_platform PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

add_library(dnote_util STATIC
    src/util/Paths.cpp
)
target_include_directories(dnote_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_util PUBLIC Qt6::Core)

add_library(dnote_model STATIC
    src/model/Note.cpp
    src/model/NoteStore.cpp
    src/model/Settings.cpp
    src/model/SqliteConnection.cpp
    src/controller/ReminderScheduler.cpp
)
target_include_directories(dnote_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_model PUBLIC dnote_util Qt6::Core Qt6::Gui Qt6::Sql)

add_library(dnote_ai STATIC
    src/ai/AiPrompts.cpp
    src/ai/AiSelectionStore.cpp
    src/ai/AiClient.cpp
    src/ai/OpenCodeConfig.cpp
)
target_include_directories(dnote_ai PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_ai PUBLIC dnote_util Qt6::Core Qt6::Network)

add_library(dnote_memory STATIC
    src/memory/MemoryExtractor.cpp
    src/memory/MemoryPrompts.cpp
    src/memory/MemoryQuery.cpp
    src/memory/MemoryRecall.cpp
    src/memory/MemoryStore.cpp
)
target_include_directories(dnote_memory PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dnote_memory PUBLIC dnote_model dnote_ai Qt6::Core Qt6::Network Qt6::Sql)

add_library(dnote_sync STATIC
    src/sync/CloudSnapshotCodec.cpp
    src/sync/CloudSnapshotStore.cpp
    src/sync/CloudSyncState.cpp
    src/sync/CloudSyncService.cpp
)
target_include_directories(dnote_sync PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(dnote_sync PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(dnote_sync PUBLIC dnote_model dnote_memory Qt6::Core Qt6::Network Qt6::Sql)

add_executable(DNote
    resources/dnote.qrc
    ${CMAKE_CURRENT_BINARY_DIR}/frontend.qrc
    src/main.cpp
    src/app/AppController.cpp
    src/app/SingleInstance.cpp
    src/app/SmokeTest.cpp
    src/app/TrayController.cpp
    src/bridge/BridgeDto.cpp
    src/bridge/WebBridge.cpp
    src/bridge/NoteBridge.cpp
    src/bridge/LibraryBridge.cpp
    src/bridge/PreferencesBridge.cpp
    src/bridge/RecallBridge.cpp
    src/controller/AiController.cpp
    src/controller/MarkdownTransfer.cpp
    src/controller/NoteManager.cpp
    src/shell/DnoteUrlSchemeHandler.cpp
    src/shell/FramelessWindow.cpp
    src/shell/WebEngineRuntime.cpp
    src/ui/DockRail.cpp
    src/ui/ExportSelectionDialog.cpp
    src/ui/IconFactory.cpp
    src/ui/LibraryWindow.cpp
    src/ui/NewNoteLocationDialog.cpp
    src/ui/NoteEditor.cpp
    src/ui/NoteWindow.cpp
    src/ui/OverlayWindow.cpp
    src/ui/PreferencesWindow.cpp
    src/ui/RecallWindow.cpp
    src/ui/SlashMenu.cpp
    src/ui/Theme.cpp
    src/ui/Toast.cpp
    src/ui/TransferProgressDialog.cpp
)
target_link_libraries(DNote PRIVATE
    dnote_platform
    dnote_model
    dnote_ai
    dnote_memory
    dnote_sync
    Qt6::Widgets
    Qt6::Gui
    Qt6::Core
    Qt6::Network
    Qt6::Svg
    Qt6::WebEngineWidgets
    Qt6::WebChannel
)
target_include_directories(DNote PRIVATE
    ${DNOTE_INCLUDE_DIRS}
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
if(WIN32)
    # Ship a GUI-subsystem executable so double-clicking DNote does not open a
    # console window; main.cpp reattaches to a parent terminal for CLI usage.
    set_target_properties(DNote PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(DNote PRIVATE Qt6::EntryPointPrivate)
endif()

# The React frontend is built by scripts/build-frontend.sh before configure.
# Copy it into the build tree once so rcc can embed it as /web resources.
set(DNOTE_FRONTEND_DIST "${CMAKE_CURRENT_SOURCE_DIR}/frontend/dist")
if(NOT EXISTS "${DNOTE_FRONTEND_DIST}/index.html")
    message(FATAL_ERROR "frontend/dist is missing; run scripts/build-frontend.sh before configuring")
endif()
file(REMOVE_RECURSE "${CMAKE_CURRENT_BINARY_DIR}/web")
file(COPY "${DNOTE_FRONTEND_DIST}/" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/web")
file(GLOB_RECURSE DNOTE_WEB_FILES RELATIVE "${CMAKE_CURRENT_BINARY_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/web/*")
set(DNOTE_WEB_QRC "<RCC>\n<qresource prefix=\"/\">\n")
foreach(web_file IN LISTS DNOTE_WEB_FILES)
    string(APPEND DNOTE_WEB_QRC "<file>${web_file}</file>\n")
endforeach()
string(APPEND DNOTE_WEB_QRC "</qresource>\n</RCC>\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/frontend.qrc" "${DNOTE_WEB_QRC}")

enable_testing()

add_executable(tst_notestore tests/tst_notestore.cpp)
target_link_libraries(tst_notestore PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_notestore PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_notestore COMMAND tst_notestore)

add_executable(tst_settings tests/tst_settings.cpp)
target_link_libraries(tst_settings PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_settings PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_settings COMMAND tst_settings)

add_executable(tst_paths tests/tst_paths.cpp)
target_link_libraries(tst_paths PRIVATE dnote_util Qt6::Test)
target_include_directories(tst_paths PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_paths COMMAND tst_paths)

add_executable(tst_reminder tests/tst_reminder.cpp)
target_link_libraries(tst_reminder PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_reminder PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_reminder COMMAND tst_reminder)

add_executable(tst_ai tests/tst_ai.cpp
    src/controller/AiController.cpp
)
target_link_libraries(tst_ai PRIVATE dnote_ai Qt6::Test)
target_include_directories(tst_ai PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_ai COMMAND tst_ai)

add_executable(tst_memory tests/tst_memory.cpp)
target_link_libraries(tst_memory PRIVATE dnote_memory dnote_model dnote_ai Qt6::Test)
target_include_directories(tst_memory PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_memory COMMAND tst_memory)

add_executable(tst_memory_recall tests/tst_memory_recall.cpp)
target_link_libraries(tst_memory_recall PRIVATE dnote_memory dnote_model dnote_ai Qt6::Test)
target_include_directories(tst_memory_recall PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_memory_recall COMMAND tst_memory_recall)

add_executable(tst_cloud tests/tst_cloud.cpp)
target_link_libraries(tst_cloud PRIVATE dnote_sync dnote_memory dnote_model dnote_ai Qt6::Test)
target_include_directories(tst_cloud PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_cloud COMMAND tst_cloud)

add_executable(tst_transfer tests/tst_transfer.cpp
    resources/dnote.qrc
    src/controller/MarkdownTransfer.cpp
    src/ui/ExportSelectionDialog.cpp
    src/ui/IconFactory.cpp
    src/ui/NoteEditor.cpp
    src/ui/SlashMenu.cpp
    src/ui/Theme.cpp
    src/ui/TransferProgressDialog.cpp
)
target_link_libraries(tst_transfer PRIVATE dnote_model Qt6::Widgets Qt6::Svg Qt6::Test)
target_include_directories(tst_transfer PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_transfer COMMAND tst_transfer)
set_tests_properties(tst_transfer PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_editor tests/tst_editor.cpp
    resources/dnote.qrc
    src/ui/IconFactory.cpp
    src/ui/NoteEditor.cpp
    src/ui/SlashMenu.cpp
    src/ui/Theme.cpp
)
target_link_libraries(tst_editor PRIVATE dnote_model Qt6::Widgets Qt6::Svg Qt6::Test)
target_include_directories(tst_editor PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_editor COMMAND tst_editor)
set_tests_properties(tst_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_singleinstance tests/tst_singleinstance.cpp
    src/app/SingleInstance.cpp
)
target_link_libraries(tst_singleinstance PRIVATE Qt6::Core Qt6::Network Qt6::Test)
target_include_directories(tst_singleinstance PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_singleinstance COMMAND tst_singleinstance)

add_executable(tst_bridge tests/tst_bridge.cpp
    src/bridge/WebBridge.cpp
    src/bridge/BridgeDto.cpp
)
target_link_libraries(tst_bridge PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_bridge PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_bridge COMMAND tst_bridge)

add_executable(tst_web_scheme tests/tst_web_scheme.cpp
    src/shell/DnoteUrlSchemeHandler.cpp
)
target_link_libraries(tst_web_scheme PRIVATE dnote_util Qt6::WebEngineWidgets Qt6::Test)
target_include_directories(tst_web_scheme PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_web_scheme COMMAND tst_web_scheme)
set_tests_properties(tst_web_scheme PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_bridge_hosts tests/tst_bridge_hosts.cpp
    src/bridge/WebBridge.cpp
    src/bridge/BridgeDto.cpp
    src/bridge/NoteBridge.cpp
    src/bridge/LibraryBridge.cpp
    src/bridge/PreferencesBridge.cpp
    src/bridge/RecallBridge.cpp
    src/shell/WebEngineRuntime.cpp
    src/shell/DnoteUrlSchemeHandler.cpp
    src/shell/FramelessWindow.cpp
    src/ui/NoteWindow.cpp
    src/ui/LibraryWindow.cpp
    src/ui/PreferencesWindow.cpp
    src/ui/RecallWindow.cpp
    src/ui/Theme.cpp
    src/controller/AiController.cpp
)
target_link_libraries(tst_bridge_hosts PRIVATE
    dnote_platform
    dnote_model
    dnote_ai
    dnote_memory
    dnote_sync
    Qt6::Widgets
    Qt6::Gui
    Qt6::Core
    Qt6::Network
    Qt6::Svg
    Qt6::WebEngineWidgets
    Qt6::WebChannel
    Qt6::Test
)
target_include_directories(tst_bridge_hosts PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_bridge_hosts COMMAND tst_bridge_hosts)
set_tests_properties(tst_bridge_hosts PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_DISABLE_SANDBOX=1;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --disable-software-rasterizer")

if(UNIX AND NOT APPLE)
    # The tray contract is verified offline: the test checks the wire signatures,
    # the layout mapping and the icon byte order without needing a session bus.
    add_executable(tst_tray tests/tst_tray.cpp
        src/platform/linux/DBusMenu.cpp
        src/platform/linux/StatusNotifierItem.cpp
    )
    target_link_libraries(tst_tray PRIVATE Qt6::Widgets Qt6::DBus Qt6::Test)
    target_include_directories(tst_tray PRIVATE ${DNOTE_INCLUDE_DIRS})
    add_test(NAME tst_tray COMMAND tst_tray)
    set_tests_properties(tst_tray PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(tst_dock tests/tst_dock.cpp
    resources/dnote.qrc
    src/ui/DockRail.cpp
    src/ui/OverlayWindow.cpp
    src/ui/Theme.cpp
)
target_link_libraries(tst_dock PRIVATE
    dnote_platform
    dnote_model
    Qt6::Widgets
    Qt6::Test
)
target_include_directories(tst_dock PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_dock COMMAND tst_dock)
set_tests_properties(tst_dock PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)

    install(TARGETS DNote RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES data/dnote.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES data/dnote.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    # docs/README.md is the DNote user documentation; the repository root README
    # describes this branch only and is not installed.
    install(DIRECTORY docs/ DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/dnote)

    set(CPACK_PACKAGE_NAME "dnote")
    set(CPACK_PACKAGE_VENDOR "DNote")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "DNote desktop sticky notes")
    set(CPACK_PACKAGE_CONTACT "wangda <wangda@uniontech.com>")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "wangda <wangda@uniontech.com>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libqt6sql6-sqlite, libqt6webenginecore6-bin")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_GENERATOR "DEB")
    include(CPack)
endif()
