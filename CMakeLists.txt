cmake_minimum_required(VERSION 3.21)
project(DNote VERSION 0.6.51 LANGUAGES CXX)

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

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Gui Core DBus Network Sql Svg Test)
find_package(X11 REQUIRED)

set(DNOTE_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    ${CMAKE_CURRENT_SOURCE_DIR}/src/controller
    ${CMAKE_CURRENT_SOURCE_DIR}/src/model
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/util
)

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

add_executable(DNote
    resources/dnote.qrc
    src/main.cpp
    src/app/AppController.cpp
    src/app/DBusMenu.cpp
    src/app/Notification.cpp
    src/app/SingleInstance.cpp
    src/app/SmokeTest.cpp
    src/app/StatusNotifierItem.cpp
    src/app/TrayController.cpp
    src/controller/AiController.cpp
    src/controller/MarkdownTransfer.cpp
    src/controller/NoteManager.cpp
    src/platform/X11Window.cpp
    src/platform/X11Hotkey.cpp
    src/ui/AiResultPopup.cpp
    src/ui/LibraryWindow.cpp
    src/ui/ColorDot.cpp
    src/ui/DockRail.cpp
    src/ui/EditorToolBar.cpp
    src/ui/ExportSelectionDialog.cpp
    src/ui/IconButton.cpp
    src/ui/IconFactory.cpp
    src/ui/NewNoteLocationDialog.cpp
    src/ui/NoteEditor.cpp
    src/ui/NoteTopBar.cpp
    src/ui/NoteWindow.cpp
    src/ui/OverlayWindow.cpp
    src/ui/PreferencesWindow.cpp
    src/ui/RecallWindow.cpp
    src/ui/ReminderPopup.cpp
    src/ui/SlashMenu.cpp
    src/ui/Theme.cpp
    src/ui/Toast.cpp
    src/ui/TransferProgressDialog.cpp
)
target_link_libraries(DNote PRIVATE
    dnote_model
    dnote_ai
    dnote_memory
    Qt6::Widgets
    Qt6::Gui
    Qt6::Core
    Qt6::DBus
    Qt6::Network
    Qt6::Svg
    X11::X11
)
target_include_directories(DNote PRIVATE
    ${DNOTE_INCLUDE_DIRS}
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)

enable_testing()

add_executable(tst_notestore tests/tst_notestore.cpp)
target_link_libraries(tst_notestore PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_notestore PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_notestore COMMAND tst_notestore)

add_executable(tst_settings tests/tst_settings.cpp)
target_link_libraries(tst_settings PRIVATE dnote_model Qt6::Test)
target_include_directories(tst_settings PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_settings COMMAND tst_settings)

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

add_executable(tst_notemanager tests/tst_notemanager.cpp
    resources/dnote.qrc
    src/app/Notification.cpp
    src/controller/AiController.cpp
    src/controller/MarkdownTransfer.cpp
    src/controller/NoteManager.cpp
    src/platform/X11Window.cpp
    src/ui/AiResultPopup.cpp
    src/ui/LibraryWindow.cpp
    src/ui/ColorDot.cpp
    src/ui/DockRail.cpp
    src/ui/EditorToolBar.cpp
    src/ui/ExportSelectionDialog.cpp
    src/ui/IconButton.cpp
    src/ui/IconFactory.cpp
    src/ui/NewNoteLocationDialog.cpp
    src/ui/NoteEditor.cpp
    src/ui/NoteTopBar.cpp
    src/ui/NoteWindow.cpp
    src/ui/OverlayWindow.cpp
    src/ui/PreferencesWindow.cpp
    src/ui/RecallWindow.cpp
    src/ui/ReminderPopup.cpp
    src/ui/SlashMenu.cpp
    src/ui/Theme.cpp
    src/ui/Toast.cpp
    src/ui/TransferProgressDialog.cpp
)
target_link_libraries(tst_notemanager PRIVATE
    dnote_model
    dnote_ai
    dnote_memory
    Qt6::Widgets
    Qt6::DBus
    Qt6::Svg
    Qt6::Test
    X11::X11
)
target_include_directories(tst_notemanager PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_notemanager COMMAND tst_notemanager)
set_tests_properties(tst_notemanager PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The tray contract is verified offline: the test checks the wire signatures,
# the layout mapping and the icon byte order without needing a session bus.
add_executable(tst_tray tests/tst_tray.cpp
    src/app/DBusMenu.cpp
    src/app/StatusNotifierItem.cpp
)
target_link_libraries(tst_tray PRIVATE Qt6::Widgets Qt6::DBus Qt6::Test)
target_include_directories(tst_tray PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_tray COMMAND tst_tray)
set_tests_properties(tst_tray PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_dock tests/tst_dock.cpp
    resources/dnote.qrc
    src/ui/DockRail.cpp
    src/ui/OverlayWindow.cpp
    src/ui/Theme.cpp
    src/platform/X11Window.cpp
)
target_link_libraries(tst_dock PRIVATE
    dnote_model
    Qt6::Widgets
    Qt6::Test
    X11::X11
)
target_include_directories(tst_dock PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_dock COMMAND tst_dock)
set_tests_properties(tst_dock PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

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
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libqt6sql6-sqlite")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_GENERATOR "DEB")
include(CPack)
