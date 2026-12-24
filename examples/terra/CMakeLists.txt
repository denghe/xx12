cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_terra LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

add_executable(terra WIN32 main.cpp terrain.cpp terrain.h)
target_link_libraries(terra PRIVATE xx12::xx12)
target_compile_features(terra PRIVATE cxx_std_23)
