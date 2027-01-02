cmake_minimum_required(VERSION 3.25)

option(XX12_USE_COMPILER_CACHE "Use sccache or ccache as compiler launcher if available" ON)
if(XX12_USE_COMPILER_CACHE AND NOT CMAKE_C_COMPILER_LAUNCHER AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(_xx12_compiler_cache NAMES sccache ccache)
    if(_xx12_compiler_cache)
        message(STATUS "Using compiler cache: ${_xx12_compiler_cache}")
        set(CMAKE_C_COMPILER_LAUNCHER "${_xx12_compiler_cache}" CACHE STRING "" FORCE)
        set(CMAKE_CXX_COMPILER_LAUNCHER "${_xx12_compiler_cache}" CACHE STRING "" FORCE)
    endif()
endif()

project(xx12 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(XX12_MSVC_PARALLEL_COMPILE "Enable parallel MSVC compilation in Visual Studio" ON)
set(_xx12_parallel_compile_options "")
if(XX12_MSVC_PARALLEL_COMPILE AND CMAKE_GENERATOR MATCHES "^Visual Studio")
    # Visual Studio batches sources per project; /MP compiles that batch in parallel.
    set(_xx12_parallel_compile_options
        "$<$<COMPILE_LANG_AND_ID:C,MSVC>:/MP>"
        "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/MP>"
    )
    add_compile_options(${_xx12_parallel_compile_options})
endif()

# Keep Windows Release executables self-contained.  A clean Win10 VM often
# does not have the MSVC runtime installed, and the loader can terminate a GUI
# executable before wWinMain (and therefore before its diagnostic dialog) runs.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING
        "MSVC runtime library" FORCE)
endif()

option(XX12_BUILD_EXAMPLES "Build example projects" ON)
option(XX12_BUILD_TOOLS "Build utility tools" ON)

# --- Third-party dependencies ---

# DirectXMath (header-only INTERFACE target)
add_subdirectory(DirectXMath EXCLUDE_FROM_ALL)

# zstd (static library only)
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_STATIC ON CACHE BOOL "" FORCE)
add_subdirectory(zstd/build/cmake EXCLUDE_FROM_ALL)

# Shared with standalone database tools.
include(src/xx_lmdb.cmake)

# quill is used by selected examples for asynchronous interaction telemetry.
# Keep all optional example code out of the base engine target.
set(QUILL_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QUILL_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QUILL_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(QUILL_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(quill EXCLUDE_FROM_ALL)

# ogg + opus
set(INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(INSTALL_CMAKE_PACKAGE_MODULE OFF CACHE BOOL "" FORCE)
add_subdirectory(ogg EXCLUDE_FROM_ALL)

set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
if(MSVC)
    # Opus selects its CRT independently of the parent runtime setting.
    set(OPUS_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
endif()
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

# Speed up clean builds of stable third-party libraries via unity build.
option(XX12_THIRDPARTY_UNITY_BUILD "Enable unity build for stable third-party targets" ON)
if(XX12_THIRDPARTY_UNITY_BUILD)
    foreach(_tp_target spine box2d opusfile)
        if(TARGET ${_tp_target})
            set_target_properties(${_tp_target} PROPERTIES
                UNITY_BUILD ON
                UNITY_BUILD_BATCH_SIZE 16
            )
        endif()
    endforeach()
endif()

# --- xx12 base library ---

# Locate Windows SDK dxc.exe for build-time SM 6.0 (DXIL) shader compilation.
if(WIN32)
    if(DEFINED CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION)
        set(_xx12_sdk_ver "${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}")
    else()
        file(GLOB _xx12_sdk_dirs "C:/Program Files (x86)/Windows Kits/10/bin/10.*")
        if(_xx12_sdk_dirs)
            list(SORT _xx12_sdk_dirs)
            list(GET _xx12_sdk_dirs -1 _xx12_sdk_latest)
            get_filename_component(_xx12_sdk_ver "${_xx12_sdk_latest}" NAME)
        endif()
    endif()
    if(DEFINED _xx12_sdk_ver AND EXISTS "C:/Program Files (x86)/Windows Kits/10/bin/${_xx12_sdk_ver}/x64/dxc.exe")
        set(XX12_DXC_EXECUTABLE "C:/Program Files (x86)/Windows Kits/10/bin/${_xx12_sdk_ver}/x64/dxc.exe")
    else()
        find_program(XX12_DXC_EXECUTABLE dxc REQUIRED)
    endif()

    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    set(XX12_SHADER_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")
    file(MAKE_DIRECTORY "${XX12_SHADER_GEN_DIR}")
    file(GLOB XX12_SHADER_FILES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/*.vs.hlsl"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/*.ps.hlsl"
    )
    set(XX12_SHADER_CSOS "")
    set(XX12_SHADER_HEADERS "${XX12_SHADER_GEN_DIR}/pack.h")
    foreach(_hlsl IN LISTS XX12_SHADER_FILES)
        get_filename_component(_name "${_hlsl}" NAME_WE)
        if(_hlsl MATCHES "\\.vs\\.hlsl$")
            set(_stage "vs")
            set(_profile "vs_6_0")
        else()
            set(_stage "ps")
            set(_profile "ps_6_0")
        endif()
        set(_out_cso "${XX12_SHADER_GEN_DIR}/${_name}.${_stage}.cso")
        set(_out_h "${XX12_SHADER_GEN_DIR}/${_name}.${_stage}.h")
        add_custom_command(
            OUTPUT "${_out_cso}"
            COMMAND "${XX12_DXC_EXECUTABLE}" -T ${_profile} -E main -O3 -Qstrip_reflect -Fo "${_out_cso}" "${_hlsl}"
            DEPENDS "${_hlsl}"
            COMMENT "Compiling shader ${_name}.${_stage}.hlsl (${_profile})"
            VERBATIM
        )
        list(APPEND XX12_SHADER_CSOS "${_out_cso}")
        list(APPEND XX12_SHADER_HEADERS "${_out_h}")
    endforeach()
    add_custom_command(
        OUTPUT ${XX12_SHADER_HEADERS}
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_shaders.py" "${XX12_SHADER_GEN_DIR}" ${XX12_SHADER_CSOS}
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_shaders.py" ${XX12_SHADER_CSOS}
        COMMENT "Packing and compressing DXIL shaders with zstd"
        VERBATIM
    )
endif()

file(GLOB XX12_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)
list(REMOVE_ITEM XX12_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/xx_lmdb.cpp")

add_library(xx12 STATIC ${XX12_SOURCES} ${XX12_SHADER_HEADERS})
add_library(xx12::xx12 ALIAS xx12)

# Also cover consumers outside this directory, such as standalone ai_startkit.
target_compile_options(xx12 INTERFACE ${_xx12_parallel_compile_options})

option(XX12_UNITY_BUILD "Enable unity build for xx12 library" ON)
if(XX12_UNITY_BUILD)
    set_target_properties(xx12 PROPERTIES
        UNITY_BUILD ON
        UNITY_BUILD_BATCH_SIZE 8
    )
    set_source_files_properties(
        ${CMAKE_CURRENT_SOURCE_DIR}/src/xx_stbimage.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/xx_rectpacker.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/xx_zstd_compress.cpp
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
    )
endif()

target_include_directories(xx12 PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_include_directories(xx12 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/stb
    ${CMAKE_CURRENT_SOURCE_DIR}/enkiTS/src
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
    xx12::lmdb
    OpusFile::opusfile
    box2d::box2d
    enkiTS
    spine
    d3d12
    dxgi
    dinput8
    dxguid
    xinput
    imm32
    winmm
    xaudio2
    ole32
    user32
    gdi32
    dwrite
    windowscodecs
    shell32
)

# xx_quill_log.cpp is the only engine translation unit that includes Quill.
# Keep Quill's headers private so downstream targets do not inherit them.
target_link_libraries(xx12 PRIVATE quill::quill)

if(XX12_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(XX12_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
