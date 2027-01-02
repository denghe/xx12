# Microsoft.Web.WebView2 is distributed through NuGet rather than the Windows SDK.
set(WEBVIEW2_SDK_DIR "" CACHE PATH "Root of the Microsoft.Web.WebView2 SDK package")
set(_webview2_roots "${WEBVIEW2_SDK_DIR}" "$ENV{WEBVIEW2_SDK_DIR}")
if(DEFINED ENV{USERPROFILE})
    file(GLOB _nuget_webview2_versions
        "$ENV{USERPROFILE}/.nuget/packages/microsoft.web.webview2/*")
    list(SORT _nuget_webview2_versions COMPARE NATURAL ORDER DESCENDING)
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
