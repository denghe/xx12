cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_terraex2 LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

add_library(terraex2_core STATIC
    terrain.h terrain.cpp
    ship.h ship.cpp)
target_link_libraries(terraex2_core PUBLIC xx12::xx12)
target_compile_features(terraex2_core PUBLIC cxx_std_23)
target_compile_options(terraex2_core PUBLIC /utf-8)

add_executable(terraex2 WIN32 main.cpp game.h game.cpp view.h view.cpp)
target_link_libraries(terraex2 PRIVATE terraex2_core)
