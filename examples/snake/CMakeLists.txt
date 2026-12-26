cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_snake LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

file(GLOB snake_assets CONFIGURE_DEPENDS res/*.png res/*.opus res/*.ico res/spines/*)
set_source_files_properties(resources.rc PROPERTIES OBJECT_DEPENDS "${snake_assets}")
add_executable(snake WIN32 main.cpp game.h game.cpp scene_play.h scene_play.cpp
    view.h view.cpp grass.h grass.cpp menu.h simulation.h simulation.cpp progress.h progress.cpp resources.rc)
target_link_libraries(snake PRIVATE xx12::xx12)
target_compile_features(snake PRIVATE cxx_std_23)
target_compile_options(snake PRIVATE /utf-8)
target_include_directories(snake PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(snake_tests EXCLUDE_FROM_ALL simulation_tests.cpp simulation.h simulation.cpp progress.h progress.cpp)
target_link_libraries(snake_tests PRIVATE lmdb)
target_compile_features(snake_tests PRIVATE cxx_std_23)
target_compile_options(snake_tests PRIVATE /utf-8)
