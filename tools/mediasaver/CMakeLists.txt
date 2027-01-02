cmake_minimum_required(VERSION 3.25)

project(mediasaver LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "mediasaver is a native Win32/WebView2 application and requires Windows.")
endif()

include(../WebView2.cmake)

add_executable(mediasaver WIN32
    src/main.cpp
)

target_compile_features(mediasaver PRIVATE cxx_std_23)
target_compile_definitions(mediasaver PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)
target_compile_options(mediasaver PRIVATE /utf-8 /W4 /EHsc /permissive- /Zc:preprocessor)
target_include_directories(mediasaver PRIVATE "${WEBVIEW2_INCLUDE_DIR}")
target_link_libraries(mediasaver PRIVATE
    "${WEBVIEW2_LOADER_LIBRARY}"
    d2d1
    dwrite
    dwmapi
    advapi32
    ole32
    oleaut32
    shell32
    shlwapi
    user32
    uxtheme
    version
)

set_target_properties(mediasaver PROPERTIES
    OUTPUT_NAME "mediasaver"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:mediasaver>"
)
