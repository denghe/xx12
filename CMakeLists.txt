cmake_minimum_required(VERSION 3.25)
project(xx12 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(XX12_BUILD_EXAMPLES "Build example projects" ON)

add_library(xx12 STATIC
    src/pch.cpp
    src/audio.cpp
)
add_library(xx12::xx12 ALIAS xx12)

target_include_directories(xx12 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(xx12 PUBLIC
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(xx12 PUBLIC /utf-8 /W3 /EHsc /permissive-)
endif()

target_precompile_headers(xx12 PRIVATE
    src/pch.h
)

target_link_libraries(xx12 PUBLIC
    xaudio2
    ole32
)

if(XX12_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
