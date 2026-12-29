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
target_link_libraries(dnote_desktop PUBLIC Qt6::WebChannel Qt6::WebEngineWidgets)
qt_add_resources(dnote_desktop "frontend" PREFIX "/ui" BASE "${web_out}" FILES ${web_files})
