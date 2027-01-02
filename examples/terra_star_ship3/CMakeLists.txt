cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_terra_star_ship3 LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
    get_directory_property(XX12_DXC_EXECUTABLE DIRECTORY ../.. DEFINITION XX12_DXC_EXECUTABLE)
endif()

# Keep the shared save IDs, but bake overhead terrain and removable ore separately.
add_executable(terra_star_ship3_atlas mineral_atlas.cpp minerals.h ../terra/materials.h)
target_compile_features(terra_star_ship3_atlas PRIVATE cxx_std_23)
target_compile_options(terra_star_ship3_atlas PRIVATE /utf-8)
target_include_directories(terra_star_ship3_atlas PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../zstd/lib")
target_link_libraries(terra_star_ship3_atlas PRIVATE libzstd_static)


set(star_output "${CMAKE_CURRENT_BINARY_DIR}")
if(CMAKE_CONFIGURATION_TYPES)
    set(star_output "${star_output}/$<CONFIG>")
endif()
set(star_assets "${star_output}/terra_star_ship3.bc7")
set(star_compressed "${star_output}/terra_star_ship3.bc7.zst")
set(XX12_TEXCONV_EXECUTABLE "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/texconv.exe")
if(NOT EXISTS "${XX12_TEXCONV_EXECUTABLE}")
    message(FATAL_ERROR "DirectXTex texconv.exe is required at ${XX12_TEXCONV_EXECUTABLE}")
endif()
set(mineral_sheets
    tools/treasures/01-ores.png tools/treasures/02-metals.png tools/treasures/03-gems.png
    tools/treasures/04-stones.png tools/treasures/05-crystals.png tools/treasures/06-geodes.png
    tools/ground/01-soil.png tools/ground/02-stone.png tools/ground/03-volcanic.png tools/ground/04-bedrock.png)
list(TRANSFORM mineral_sheets PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
add_custom_command(OUTPUT "${star_assets}" "${star_compressed}"
    COMMAND terra_star_ship3_atlas "${star_assets}" ${mineral_sheets} "${XX12_TEXCONV_EXECUTABLE}"
    DEPENDS terra_star_ship3_atlas ${mineral_sheets} "${XX12_TEXCONV_EXECUTABLE}"
    COMMENT "Baking BC7 top-down terrain, treasure and overview colors" VERBATIM)
add_custom_target(terra_star_ship3_package DEPENDS "${star_assets}" "${star_compressed}")
set_source_files_properties(resources.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/renders/miner07-blender.png;${CMAKE_CURRENT_SOURCE_DIR}/tools/renders/terra_star_ship3.ico")
add_executable(terra_star_ship3 WIN32
    main.cpp game.h game.cpp simulation_clock.h
    scene_menu.h scene_menu.cpp scene_ship_lab.h scene_ship_lab.cpp scene_mining.h scene_mining.cpp scene_test_room.cpp
    planet.h planet.cpp scene_planet_editor.h scene_planet_editor.cpp
    scene_planet_repository.h scene_planet_repository.cpp
    map_repository.h map_repository.cpp map_thumbnail.h map_thumbnail.cpp data_paths.h
    scene_map_manager.h scene_map_manager.cpp scene_map_editor.h scene_map_editor.cpp
    mining_shake.h mining_pointer.h mining_camera.h tile_debris.h tile_debris.cpp
    tile_fracture.h tile_fracture.cpp
    ui_theme.h ui_theme.cpp ui_slider_row.h ui_dialog.h ui_dialog.cpp settings.h settings.cpp
    world_session.h world_session.cpp progress.h universe.h universe.cpp storage.h storage.cpp
    view.h view.cpp minimap.h minimap.cpp ship.h ship.cpp resources.rc "${star_assets}")
set_target_properties(terra_star_ship3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${star_output}")
target_link_libraries(terra_star_ship3 PRIVATE xx12::xx12)
add_dependencies(terra_star_ship3 terra_star_ship3_package)
target_compile_features(terra_star_ship3 PRIVATE cxx_std_23)
target_compile_options(terra_star_ship3 PRIVATE /utf-8)

add_executable(terra_star_ship3_tests EXCLUDE_FROM_ALL ship_tests.cpp ship.cpp minimap.cpp universe.cpp planet.cpp settings.cpp tile_debris.cpp tile_fracture.cpp storage.cpp map_repository.cpp map_thumbnail.cpp legacy_migration.cpp)
target_link_libraries(terra_star_ship3_tests PRIVATE xx12::xx12)
target_compile_features(terra_star_ship3_tests PRIVATE cxx_std_23)
target_compile_options(terra_star_ship3_tests PRIVATE /utf-8)

add_executable(terra_star_ship3_migrate migrate_main.cpp legacy_migration.h legacy_migration.cpp data_paths.h map_repository.h map_repository.cpp settings.h settings.cpp)
target_link_libraries(terra_star_ship3_migrate PRIVATE xx12::xx12)
target_compile_features(terra_star_ship3_migrate PRIVATE cxx_std_23)
target_compile_options(terra_star_ship3_migrate PRIVATE /utf-8)
target_include_directories(terra_star_ship3_migrate PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

# Embed the local vertex and pixel shaders in the executable.
set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${shader_dir}")
target_include_directories(terra_star_ship3 PRIVATE "${shader_dir}" "${CMAKE_CURRENT_SOURCE_DIR}")
foreach(shader IN ITEMS boundary exhaust ship_detail terrain)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/${shader}.hlsl")
    foreach(stage IN ITEMS vs ps)
        set(header "${shader_dir}/${shader}.${stage}.h")
        add_custom_command(OUTPUT "${header}"
            COMMAND "${XX12_DXC_EXECUTABLE}" -T ${stage}_6_0 -E ${stage} -O3 -Qstrip_reflect
                    -Fh "${header}" -Vn "${shader}_${stage}" "${input}"
            DEPENDS "${input}" VERBATIM)
        target_sources(terra_star_ship3 PRIVATE "${header}")
    endforeach()
endforeach()
