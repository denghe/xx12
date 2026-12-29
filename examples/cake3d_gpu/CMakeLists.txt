cmake_minimum_required(VERSION 3.25)
if(NOT TARGET xx12::xx12)
    project(xx12_cake3d_gpu LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(../.. xx12)
    get_directory_property(XX12_DXC_EXECUTABLE DIRECTORY ../.. DEFINITION XX12_DXC_EXECUTABLE)
endif()

enable_language(RC)
set(reference "${CMAKE_CURRENT_SOURCE_DIR}/../cake3d")
set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${shader_dir}")

# Generate immutable props and noise at build time. The runtime never links the
# procedural scenery generator, CPU Volume, or modeling worker.
add_executable(cake3d_gpu_bake bake.cpp "${reference}/geometry.cpp")
target_link_libraries(cake3d_gpu_bake PRIVATE xx12::xx12)
target_compile_features(cake3d_gpu_bake PRIVATE cxx_std_23)
target_include_directories(cake3d_gpu_bake PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(cake3d_gpu_bake PRIVATE CAKE_GPU_RECIPE=1)
set(scene_path "${shader_dir}/$<CONFIG>/scene")
add_custom_command(OUTPUT "${scene_path}.rc" "${scene_path}.bin"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${shader_dir}/$<CONFIG>"
    COMMAND cake3d_gpu_bake "${scene_path}.bin" "${scene_path}.rc"
    DEPENDS cake3d_gpu_bake VERBATIM)

# Compile the shared HUD against this target's simulation.h, without changing
# quoted include resolution (or any files) in cake3d.
foreach(file hud.cpp hud_model.cpp)
    configure_file("${reference}/${file}" "${shader_dir}/${file}" COPYONLY)
endforeach()
add_executable(cake3d_gpu WIN32 main.cpp game.h game.cpp game_input.cpp renderer.h renderer.cpp
    simulation.h simulation.cpp simulation_spoon.cpp gpu_volume.h gpu_volume.cpp gpu_tests.cpp
    "${shader_dir}/hud.cpp" "${shader_dir}/hud_model.cpp" "${scene_path}.rc")
target_link_libraries(cake3d_gpu PRIVATE xx12::xx12 d2d1)
target_compile_features(cake3d_gpu PRIVATE cxx_std_23)
target_include_directories(cake3d_gpu PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${shader_dir}" "${reference}")

# Application icon, captured from the live cake3d_gpu scene.
set(CAKE_ICON "${CMAKE_CURRENT_SOURCE_DIR}/cake3d_gpu.ico")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cake3d_gpu.rc.in" "${shader_dir}/cake3d_gpu.rc" @ONLY)
target_sources(cake3d_gpu PRIVATE "${shader_dir}/cake3d_gpu.rc")

function(cake_gpu_shader source entry profile)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/${source}.hlsl")
    set(header "${shader_dir}/${entry}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -I "${shader_dir}" -T ${profile}_6_0 -E ${entry} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "shader${entry}" "${input}"
        DEPENDS "${input}" ${ARGN} VERBATIM)
    target_sources(cake3d_gpu PRIVATE "${header}")
endfunction()

foreach(entry MeshVS PuddingVS GarnishVS GlowVS)
    cake_gpu_shader(../cake3d/scene ${entry} vs)
endforeach()
foreach(entry ShadowPS PuddingPS PorcelainPS CaramelPS SilverPS GarnishPS
              WoodPS LinenPS SkyPS NeedlesPS BranchPS HollyPS BulbPS GlowPS)
    cake_gpu_shader(../cake3d/scene ${entry} ps)
endforeach()
cake_gpu_shader(../cake3d/screen ScreenVS vs)
cake_gpu_shader(../cake3d/screen PostPS ps)
cake_gpu_shader(../cake3d/screen OverlayPS ps)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(gpu_tables "${shader_dir}/gpu_tables.hlsli")
add_custom_command(OUTPUT "${gpu_tables}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/make_gpu_tables.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/../cake3d/tables.h" "${gpu_tables}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/make_gpu_tables.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/../cake3d/tables.h" VERBATIM)
target_sources(cake3d_gpu PRIVATE "${gpu_tables}")

foreach(entry PlateCS CaramelCS SpoonCS LinenCS LeavesCS SkyCS DeskCS BerriesCS CalyxCS
              SugarCS GoldCS HollyCS BulbsCS GlowsCS NeedlesCS BranchesCS)
    cake_gpu_shader(gpu_scene ${entry} cs "${gpu_tables}")
endforeach()

set(grid "${CMAKE_CURRENT_SOURCE_DIR}/grid.h")
cake_gpu_shader(gpu_volume GenerateVolume cs "${grid}")
cake_gpu_shader(gpu_cut Carve cs "${grid}")
cake_gpu_shader(gpu_cut ResetCut cs "${grid}")
foreach(entry InitLight Diffuse ExtendLight)
    cake_gpu_shader(gpu_light ${entry} cs "${grid}")
endforeach()
foreach(entry PickVolume PickSpoon PickBite)
    cake_gpu_shader(gpu_pick ${entry} cs "${grid}")
endforeach()
cake_gpu_shader(gpu_mesh BuildMesh cs "${grid}" "${gpu_tables}")
cake_gpu_shader(gpu_commands ResetMesh cs "${grid}")
cake_gpu_shader(gpu_commands FinalizeMesh cs "${grid}")
