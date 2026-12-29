if(WIN32)
    find_program(DNOTE_NPM NAMES npm.cmd REQUIRED)
else()
    find_program(DNOTE_NPM NAMES npm REQUIRED)
endif()
# esbuild and Rollup install native binaries. Keep each build tree independent
# even when Windows and Linux build from the same checkout.
set(web_source "${CMAKE_CURRENT_SOURCE_DIR}/web")
set(web_dir "${CMAKE_CURRENT_BINARY_DIR}/dnote-frontend")
set(web_out "${CMAKE_CURRENT_BINARY_DIR}/ui")
file(MAKE_DIRECTORY "${web_dir}")
file(GLOB_RECURSE web_sources CONFIGURE_DEPENDS "${web_source}/src/*")
set(web_files "${web_out}/index.html" "${web_out}/app.js" "${web_out}/app.css")
add_custom_command(
    OUTPUT "${web_dir}/node_modules/.dnote-installed"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${web_source}/package.json" "${web_source}/package-lock.json" "${web_dir}"
    COMMAND "${DNOTE_NPM}" ci --no-audit --no-fund --prefer-offline
    COMMAND "${CMAKE_COMMAND}" -E touch "${web_dir}/node_modules/.dnote-installed"
    DEPENDS web/package.json web/package-lock.json
    WORKING_DIRECTORY "${web_dir}"
    VERBATIM
)
add_custom_command(
    OUTPUT ${web_files}
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${web_source}/index.html"
            "${web_source}/tsconfig.json" "${web_source}/vite.config.ts" "${web_dir}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${web_dir}/src"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${web_source}/src" "${web_dir}/src"
    COMMAND "${DNOTE_NPM}" run build -- --outDir "${web_out}" --emptyOutDir
    DEPENDS ${web_sources} web/index.html web/tsconfig.json web/vite.config.ts
            "${web_dir}/node_modules/.dnote-installed"
    WORKING_DIRECTORY "${web_dir}"
    VERBATIM
)
target_sources(dnote_desktop PRIVATE src/ui/WebSurface.cpp src/ui/NoteWindowWeb.cpp)
target_compile_definitions(dnote_desktop PUBLIC DNOTE_WEB_UI)
target_sources(dnote_desktop PRIVATE src/platform/WebView.cpp)
if(WIN32)
    # The SDK is a build dependency only. Link the tiny loader statically.
    set(DNOTE_WEBVIEW2_SDK "" CACHE PATH "Extracted Microsoft.Web.WebView2 NuGet package")
    if(NOT DNOTE_WEBVIEW2_SDK)
        set(DNOTE_WEBVIEW2_SDK "${CMAKE_CURRENT_BINARY_DIR}/webview2-1.0.2903.40")
        if(NOT EXISTS "${DNOTE_WEBVIEW2_SDK}/build/native/include/WebView2.h")
            set(archive "${DNOTE_WEBVIEW2_SDK}.zip")
            file(DOWNLOAD
                "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.2903.40/microsoft.web.webview2.1.0.2903.40.nupkg"
                "${archive}" TLS_VERIFY ON
                EXPECTED_HASH SHA256=ef128016dd1e51c59178c827ed5b8aa3322c57afa8675d930f8109505542ad74)
            file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${DNOTE_WEBVIEW2_SDK}")
        endif()
    endif()
    get_filename_component(DNOTE_WEBVIEW2_SDK "${DNOTE_WEBVIEW2_SDK}" ABSOLUTE)
    target_sources(dnote_desktop PRIVATE src/platform/windows/WebView2.cpp)
    target_include_directories(dnote_desktop SYSTEM PRIVATE "${DNOTE_WEBVIEW2_SDK}/build/native/include")
    target_compile_definitions(dnote_desktop PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(dnote_desktop PUBLIC
        "${DNOTE_WEBVIEW2_SDK}/build/native/x64/WebView2LoaderStatic.lib" ole32 shlwapi version)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WEBKIT REQUIRED IMPORTED_TARGET webkit2gtk-4.1>=2.40)
    target_sources(dnote_desktop PRIVATE src/platform/linux/WebKitView.cpp)
    target_link_libraries(dnote_desktop PUBLIC PkgConfig::WEBKIT)
endif()
qt_add_resources(dnote_desktop "frontend" PREFIX "/ui" BASE "${web_out}" FILES ${web_files})
