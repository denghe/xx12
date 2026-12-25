cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_terra_star_ship LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
    get_directory_property(XX12_DXC_EXECUTABLE DIRECTORY ../.. DEFINITION XX12_DXC_EXECUTABLE)
endif()

# The two games use the same mineral IDs and BC6H tiles. A standalone build
# needs only the baker's sources, never an installed copy of Terra.
if(NOT TARGET terra_atlas)
    add_executable(terra_atlas ../terra/atlas.cpp ../terra/bc6h.h ../terra/materials.h)
    target_compile_features(terra_atlas PRIVATE cxx_std_23)
    target_compile_options(terra_atlas PRIVATE /utf-8)
endif()

set(star_output "${CMAKE_CURRENT_BINARY_DIR}")
if(CMAKE_CONFIGURATION_TYPES)
    set(star_output "${star_output}/$<CONFIG>")
endif()
set(star_assets "${star_output}/terra_star_ship.bc6h")
add_custom_command(OUTPUT "${star_assets}"
    COMMAND terra_atlas "${star_assets}"
    DEPENDS terra_atlas
    COMMENT "Baking Terra Star Ship mineral tiles" VERBATIM)
add_executable(terra_star_ship WIN32 main.cpp progress.h universe.h universe.cpp storage.h storage.cpp view.h view.cpp ship.h ship.cpp "${star_assets}")
set_target_properties(terra_star_ship PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${star_output}")
target_link_libraries(terra_star_ship PRIVATE xx12::xx12)
target_compile_features(terra_star_ship PRIVATE cxx_std_23)
target_compile_options(terra_star_ship PRIVATE /utf-8)

# Keep the background shader local to this example and embed it in the executable.
set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${shader_dir}")
target_include_directories(terra_star_ship PRIVATE "${shader_dir}")
foreach(stage IN ITEMS vs ps)
    set(header "${shader_dir}/boundary.${stage}.h")
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/boundary.hlsl")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${stage}_6_0 -E ${stage} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "boundary_${stage}" "${input}"
        DEPENDS "${input}" VERBATIM)
    target_sources(terra_star_ship PRIVATE "${header}")
endforeach()
