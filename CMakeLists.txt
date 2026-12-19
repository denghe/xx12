cmake_minimum_required(VERSION 3.25)
project(xx12 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(XX12_BUILD_EXAMPLES "Build example projects" ON)

# --- Third-party dependencies ---

# DirectXMath (header-only INTERFACE target)
add_subdirectory(DirectXMath EXCLUDE_FROM_ALL)

# zstd (static library only)
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_STATIC ON CACHE BOOL "" FORCE)
add_subdirectory(zstd/build/cmake EXCLUDE_FROM_ALL)

# lmdb
add_subdirectory(lmdb EXCLUDE_FROM_ALL)

# ogg + opus
set(INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(INSTALL_CMAKE_PACKAGE_MODULE OFF CACHE BOOL "" FORCE)
add_subdirectory(ogg EXCLUDE_FROM_ALL)

set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
add_subdirectory(opus EXCLUDE_FROM_ALL)

# opusfile (built directly against in-tree ogg/opus targets)
add_library(opusfile STATIC
    opusfile/src/info.c
    opusfile/src/internal.c
    opusfile/src/opusfile.c
    opusfile/src/stream.c
)
add_library(OpusFile::opusfile ALIAS opusfile)
target_include_directories(opusfile PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/opusfile/include
    ${CMAKE_CURRENT_SOURCE_DIR}/opus/include
    ${CMAKE_CURRENT_SOURCE_DIR}/ogg/include
    ${CMAKE_CURRENT_BINARY_DIR}/ogg/include
)
target_link_libraries(opusfile PUBLIC Ogg::ogg Opus::opus)
if(MSVC)
    target_compile_options(opusfile PRIVATE /wd4267 /wd4244 /wd4090)
endif()

# box2d
set(BOX2D_SAMPLES OFF CACHE BOOL "" FORCE)
set(BOX2D_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BOX2D_DOCS OFF CACHE BOOL "" FORCE)
set(BOX2D_UNIT_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(box2d EXCLUDE_FROM_ALL)

# enkiTS
set(ENKITS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ENKITS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ENKITS_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(enkiTS EXCLUDE_FROM_ALL)

# spine-runtimes-cpp-38
add_subdirectory(spine-runtimes-cpp-38 EXCLUDE_FROM_ALL)

# --- xx12 base library ---

file(GLOB XX12_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)

# xx_dx12.cpp is unity-included by xx_dx.cpp.
# xx_ime_mac.cpp is macOS-only.
list(FILTER XX12_SOURCES EXCLUDE REGEX "src/(xx_dx12|xx_ime_mac)\\.cpp$")

add_library(xx12 STATIC ${XX12_SOURCES})
add_library(xx12::xx12 ALIAS xx12)

target_include_directories(xx12 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/stb
    ${CMAKE_CURRENT_SOURCE_DIR}/enkiTS/src
    ${CMAKE_CURRENT_SOURCE_DIR}/lmdb
    ${CMAKE_CURRENT_SOURCE_DIR}/zstd/lib
    ${CMAKE_CURRENT_SOURCE_DIR}/opusfile/include
)

target_compile_definitions(xx12 PUBLIC
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(xx12 PUBLIC /utf-8 /W3 /EHsc /permissive- /Zc:preprocessor)
endif()

target_precompile_headers(xx12 PRIVATE
    src/pch.h
)

target_link_libraries(xx12 PUBLIC
    DirectXMath
    libzstd_static
    lmdb
    OpusFile::opusfile
    box2d::box2d
    enkiTS
    spine
    d3d12
    dxgi
    d3dcompiler
    dinput8
    dxguid
    xinput
    imm32
    winmm
    xaudio2
    ole32
    user32
    gdi32
    shell32
)

if(XX12_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
