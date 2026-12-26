cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_terraex LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

add_library(terraex_core STATIC
    tiles.h tiles.cpp terrain.h terrain.cpp ship.h ship.cpp)
target_link_libraries(terraex_core PUBLIC xx12::xx12)
target_compile_features(terraex_core PUBLIC cxx_std_23)
target_compile_options(terraex_core PUBLIC /utf-8)

add_executable(terraex WIN32 main.cpp game.h game.cpp scene_mining.h scene_mining.cpp view.h view.cpp)
target_link_libraries(terraex PRIVATE terraex_core)

add_executable(terraex_tests EXCLUDE_FROM_ALL terrain_tests.cpp)
target_link_libraries(terraex_tests PRIVATE terraex_core)
