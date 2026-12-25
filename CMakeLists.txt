cmake_minimum_required(VERSION 3.20)
project(GrokUsage VERSION 0.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(WATCHER_ICON_PATH "${CMAKE_SOURCE_DIR}/resources/watcher.ico")
configure_file(
    "${CMAKE_SOURCE_DIR}/resources/watcher.rc.in"
    "${CMAKE_BINARY_DIR}/watcher.rc"
    @ONLY
)
set_source_files_properties("${CMAKE_BINARY_DIR}/watcher.rc" PROPERTIES
    OBJECT_DEPENDS "${WATCHER_ICON_PATH}"
)

add_executable(GrokUsage WIN32
    src/main.cpp
    src/http_client.cpp
    src/grok_billing.cpp
    src/settings.cpp
    src/widget_window.cpp
    src/web_session.cpp
    src/dashboard_usage.cpp
    src/dashboard_usage_parse.cpp
    "${CMAKE_BINARY_DIR}/watcher.rc"
)

target_include_directories(GrokUsage PRIVATE
    src
    third_party
    third_party/WebView2
)

target_compile_options(GrokUsage PRIVATE /utf-8 /W3 /EHsc /permissive-)
target_compile_definitions(GrokUsage PRIVATE UNICODE _UNICODE NOMINMAX)

target_link_libraries(GrokUsage PRIVATE
    "${CMAKE_SOURCE_DIR}/third_party/WebView2/lib/WebView2Loader.lib"
    gdiplus.lib
    dwmapi.lib
    winhttp.lib
    crypt32.lib
    shlwapi.lib
    shell32.lib
    ole32.lib
    user32.lib
    gdi32.lib
    advapi32.lib
)

set_target_properties(GrokUsage PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}"
)

add_custom_command(TARGET GrokUsage POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/third_party/WebView2/WebView2Loader.dll"
        "$<TARGET_FILE_DIR:GrokUsage>/WebView2Loader.dll"
)

enable_testing()
add_executable(GrokUsageTests
    tests/test_core.cpp
    src/dashboard_usage_parse.cpp
)
target_include_directories(GrokUsageTests PRIVATE src third_party)
target_compile_options(GrokUsageTests PRIVATE /utf-8 /W3 /EHsc /permissive-)
target_compile_definitions(GrokUsageTests PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(GrokUsageTests PRIVATE crypt32.lib)
add_test(NAME GrokUsageCoreTests
    COMMAND GrokUsageTests "${CMAKE_SOURCE_DIR}/tests/fixtures/daily_usage_cycle.json"
)
