cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_terra LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

add_executable(terra_atlas atlas.cpp bc6h.h materials.h)
target_compile_features(terra_atlas PRIVATE cxx_std_23)
target_compile_options(terra_atlas PRIVATE /utf-8)

set(terra_output "${CMAKE_CURRENT_BINARY_DIR}")
if(CMAKE_CONFIGURATION_TYPES)
    string(APPEND terra_output "/$<CONFIG>")
endif()
set(terra_assets "${terra_output}/terra.bc6h")
add_custom_command(OUTPUT "${terra_assets}"
    COMMAND terra_atlas "${terra_assets}"
    DEPENDS terra_atlas
    COMMENT "Baking Terra terrain and sky into BC6H" VERBATIM)
add_executable(terra WIN32 main.cpp terrain.cpp terrain.h storage.cpp storage.h materials.h "${terra_assets}")
set_target_properties(terra terra_atlas PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${terra_output}")
target_link_libraries(terra PRIVATE xx12::xx12)
target_compile_features(terra PRIVATE cxx_std_23)
