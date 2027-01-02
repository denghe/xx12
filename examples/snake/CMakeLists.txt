cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_snake LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
    get_directory_property(XX12_DXC_EXECUTABLE DIRECTORY ../.. DEFINITION XX12_DXC_EXECUTABLE)
endif()

file(GLOB snake_assets CONFIGURE_DEPENDS res/*.png res/*.opus res/*.ico res/spines/*)
set_source_files_properties(resources.rc PROPERTIES OBJECT_DEPENDS "${snake_assets}")
add_executable(snake WIN32 main.cpp game.h game.cpp scene_play.h scene_play.cpp
    view.h view.cpp visuals.h board_view.h board_view.cpp grass.h grass.cpp menu.h simulation.h simulation.cpp progress.h progress.cpp resources.rc)
target_link_libraries(snake PRIVATE xx12::xx12)
target_compile_features(snake PRIVATE cxx_std_23)
target_compile_options(snake PRIVATE /utf-8)
target_include_directories(snake PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${shader_dir}")
target_include_directories(snake PRIVATE "${shader_dir}")
function(snake_shader name stage entry)
    set(header "${shader_dir}/${name}.${entry}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${stage}_6_0 -E ${entry} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "${name}_${entry}" "${CMAKE_CURRENT_SOURCE_DIR}/${name}.hlsl"
        DEPENDS ${name}.hlsl ${ARGN} VERBATIM)
    target_sources(snake PRIVATE "${header}")
endfunction()
foreach(stage IN ITEMS vs ps cs)
    snake_shader(board ${stage} ${stage} lighting.hlsli snake_paint.hlsli)
endforeach()
snake_shader(grass vs vs)
snake_shader(grass ps ps)
snake_shader(grass ps depth)

add_executable(snake_tests EXCLUDE_FROM_ALL simulation_tests.cpp simulation.h simulation.cpp progress.h progress.cpp)
target_link_libraries(snake_tests PRIVATE xx12::xx12)
target_compile_features(snake_tests PRIVATE cxx_std_23)
target_compile_options(snake_tests PRIVATE /utf-8)
