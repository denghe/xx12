cmake_minimum_required(VERSION 3.25)
project(mdbviewer LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "mdbviewer requires Windows and WebView2.")
endif()

include(../WebView2.cmake)
include(../../src/xx_lmdb.cmake)

add_executable(mdbviewer WIN32 src/main.cpp src/database.cpp src/viewer.rc)
add_executable(mdbviewer_tests EXCLUDE_FROM_ALL src/database_tests.cpp src/database.cpp)
foreach(target IN ITEMS mdbviewer mdbviewer_tests)
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
        WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/EHsc;/permissive-;/Zc:preprocessor>")
    target_link_libraries(${target} PRIVATE xx12::lmdb)
endforeach()
target_include_directories(mdbviewer PRIVATE "${WEBVIEW2_INCLUDE_DIR}" src)
target_link_libraries(mdbviewer PRIVATE "${WEBVIEW2_LOADER_LIBRARY}"
    dwmapi ole32 oleaut32 shell32 shlwapi comdlg32 user32 version advapi32)
set_target_properties(mdbviewer PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:mdbviewer>")
