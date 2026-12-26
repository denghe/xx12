cmake_minimum_required(VERSION 3.25)

project(mediasaver LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "mediasaver is a native Win32/WebView2 application and requires Windows.")
endif()

# Microsoft.Web.WebView2 is distributed through NuGet rather than the Windows SDK.
# Pass -DWEBVIEW2_SDK_DIR=... when it is outside the common NuGet locations.
set(WEBVIEW2_SDK_DIR "" CACHE PATH "Root of the Microsoft.Web.WebView2 SDK package")

set(_webview2_roots "")
if(WEBVIEW2_SDK_DIR)
    list(APPEND _webview2_roots "${WEBVIEW2_SDK_DIR}")
endif()
if(DEFINED ENV{WEBVIEW2_SDK_DIR})
    list(APPEND _webview2_roots "$ENV{WEBVIEW2_SDK_DIR}")
endif()
if(DEFINED ENV{USERPROFILE})
    file(GLOB _nuget_webview2_versions
        "$ENV{USERPROFILE}/.nuget/packages/microsoft.web.webview2/*")
    list(SORT _nuget_webview2_versions ORDER DESCENDING)
    list(APPEND _webview2_roots ${_nuget_webview2_versions})
endif()

find_path(WEBVIEW2_INCLUDE_DIR
    NAMES WebView2.h
    HINTS ${_webview2_roots}
    PATH_SUFFIXES build/native/include native/include include
)

find_library(WEBVIEW2_LOADER_LIBRARY
    NAMES WebView2LoaderStatic WebView2Loader
    HINTS ${_webview2_roots}
    PATH_SUFFIXES build/native/x64 build/native/arm64 build/native/x86 native/x64 native/arm64 native/x86 lib
)

if(NOT WEBVIEW2_INCLUDE_DIR OR NOT WEBVIEW2_LOADER_LIBRARY)
    message(FATAL_ERROR
        "WebView2 SDK was not found. Install Microsoft.Web.WebView2 and configure with "
        "-DWEBVIEW2_SDK_DIR=<NuGet package root>. Expected WebView2.h and a loader library.")
endif()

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
