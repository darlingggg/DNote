cmake_minimum_required(VERSION 3.21)
project(DNote VERSION 0.6.52 LANGUAGES CXX)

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

option(DNOTE_WEB_UI "Embed the offline React UI in the system WebView" ON)
set(DNOTE_QT_COMPONENTS Widgets Gui Core Network Sql Svg Test)
if(UNIX AND NOT APPLE)
    list(APPEND DNOTE_QT_COMPONENTS DBus)
    find_package(X11 REQUIRED)
    set(DNOTE_QT_MIN 6.4.2)
elseif(WIN32)
    set(DNOTE_QT_MIN 6.5)
else()
    message(FATAL_ERROR "DNote currently supports Linux X11 and Windows only")
endif()
find_package(Qt6 ${DNOTE_QT_MIN} REQUIRED COMPONENTS ${DNOTE_QT_COMPONENTS})

set(DNOTE_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    ${CMAKE_CURRENT_SOURCE_DIR}/src/controller
    ${CMAKE_CURRENT_SOURCE_DIR}/src/model
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform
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

# Sharing this target also keeps Markdown import/export and the native editor
# tests on exactly the same rich-text implementation.
add_library(dnote_widgets STATIC
    src/controller/MarkdownTransfer.cpp
    src/ui/ColorDot.cpp
    src/ui/DeleteZone.cpp
    src/ui/DockRail.cpp
    src/ui/ExportSelectionDialog.cpp
    src/ui/IconButton.cpp
    src/ui/IconFactory.cpp
    src/ui/NewNoteLocationDialog.cpp
    src/ui/NoteEditor.cpp
    src/ui/OverlayWindow.cpp
    src/ui/ReminderPopup.cpp
    src/ui/SlashMenu.cpp
    src/ui/Theme.cpp
    src/ui/Toast.cpp
    src/ui/TransferProgressDialog.cpp
)
target_include_directories(dnote_widgets PUBLIC ${DNOTE_INCLUDE_DIRS})
target_link_libraries(dnote_widgets PUBLIC dnote_platform dnote_model Qt6::Svg)

set(DNOTE_WINDOW_SOURCES
    resources/dnote.qrc
    src/controller/NoteManager.cpp
    src/ui/LibraryWindow.cpp
    src/ui/NoteWindow.cpp
    src/ui/NoteTopBar.cpp
    src/ui/PreferencesWindow.cpp
)
add_library(dnote_desktop OBJECT ${DNOTE_WINDOW_SOURCES})
target_link_libraries(dnote_desktop PUBLIC dnote_widgets)
if(DNOTE_WEB_UI)
    include(cmake/WebUI.cmake)
else()
    target_sources(dnote_desktop PRIVATE src/ui/EditorToolBar.cpp)
endif()

add_executable(DNote
    src/main.cpp
    src/app/AppController.cpp
    src/app/SingleInstance.cpp
    src/app/SmokeTest.cpp
    src/app/TrayController.cpp
)
target_link_libraries(DNote PRIVATE dnote_desktop Qt6::Network)
target_include_directories(DNote PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
if(WIN32)
    # Ship a GUI-subsystem executable so double-clicking DNote does not open a
    # console window; main.cpp reattaches to a parent terminal for CLI usage.
    set_target_properties(DNote PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(DNote PRIVATE Qt6::EntryPointPrivate)
endif()

enable_testing()

if(DNOTE_WEB_UI)
    add_executable(tst_webui tests/tst_webui.cpp)
    target_link_libraries(tst_webui PRIVATE dnote_desktop Qt6::Test)
    if(WIN32)
        add_test(NAME tst_webui COMMAND tst_webui -platform windows)
    else()
        find_program(XVFB_RUN xvfb-run)
        if(XVFB_RUN)
            add_test(NAME tst_webui COMMAND "${XVFB_RUN}" -a $<TARGET_FILE:tst_webui> -platform xcb)
        else()
            add_test(NAME tst_webui COMMAND tst_webui -platform xcb)
        endif()
    endif()
    set_tests_properties(tst_webui PROPERTIES TIMEOUT 120)
endif()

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

add_executable(tst_transfer tests/tst_transfer.cpp resources/dnote.qrc)
target_link_libraries(tst_transfer PRIVATE dnote_widgets Qt6::Test)
add_test(NAME tst_transfer COMMAND tst_transfer)
set_tests_properties(tst_transfer PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_editor tests/tst_editor.cpp resources/dnote.qrc)
target_link_libraries(tst_editor PRIVATE dnote_widgets Qt6::Test)
add_test(NAME tst_editor COMMAND tst_editor)
set_tests_properties(tst_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_singleinstance tests/tst_singleinstance.cpp
    src/app/SingleInstance.cpp
)
target_link_libraries(tst_singleinstance PRIVATE Qt6::Core Qt6::Network Qt6::Test)
target_include_directories(tst_singleinstance PRIVATE ${DNOTE_INCLUDE_DIRS})
add_test(NAME tst_singleinstance COMMAND tst_singleinstance)

add_executable(tst_notemanager tests/tst_notemanager.cpp)
# These tests exercise the legacy QWidget controls directly. The React
# integration tests above link the production desktop including NoteManager.
if(DNOTE_WEB_UI)
    target_sources(tst_notemanager PRIVATE ${DNOTE_WINDOW_SOURCES} src/ui/EditorToolBar.cpp)
    target_link_libraries(tst_notemanager PRIVATE dnote_widgets Qt6::Test)
else()
    target_link_libraries(tst_notemanager PRIVATE dnote_desktop Qt6::Test)
endif()
add_test(NAME tst_notemanager COMMAND tst_notemanager)
set_tests_properties(tst_notemanager PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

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

add_executable(tst_dock tests/tst_dock.cpp resources/dnote.qrc)
target_link_libraries(tst_dock PRIVATE dnote_widgets Qt6::Test)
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
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libqt6sql6-sqlite, qt6-qpa-plugins, qt6-image-formats-plugins")
    if(DNOTE_WEB_UI)
        string(APPEND CPACK_DEBIAN_PACKAGE_DEPENDS ", libwebkit2gtk-4.1-0")
    endif()
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_GENERATOR "DEB")
    include(CPack)
endif()
