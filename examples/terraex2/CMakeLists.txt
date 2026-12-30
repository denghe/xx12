cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_terraex2 LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
    get_directory_property(XX12_DXC_EXECUTABLE DIRECTORY ../.. DEFINITION XX12_DXC_EXECUTABLE)
endif()

add_library(terraex2_core STATIC
    terrain.h terrain.cpp
    ship.h ship.cpp
    camera_shake.h
    fracture_plans.h fracture_plans.cpp
    settings.h settings.cpp)
target_link_libraries(terraex2_core PUBLIC xx12::xx12)
target_compile_features(terraex2_core PUBLIC cxx_std_23)
target_compile_options(terraex2_core PUBLIC /utf-8)
target_include_directories(terraex2_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(terraex2_tests EXCLUDE_FROM_ALL drill_tests.cpp)
target_link_libraries(terraex2_tests PRIVATE terraex2_core)

add_executable(terraex2 WIN32
    main.cpp game.h game.cpp
    view.h view.cpp
    gpu_particles.h gpu_particles.cpp)
target_link_libraries(terraex2 PRIVATE terraex2_core)
target_include_directories(terraex2 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

# Keep TerraEx2 GPU particle & fog compute/composite shaders local to examples/terraex2/.
set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${shader_dir}")
target_include_directories(terraex2 PRIVATE "${shader_dir}")

function(terraex2_shader out_name entry profile define_name)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/gpu_particles.hlsl")
    set(header "${shader_dir}/gpu_particles_${out_name}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${profile}_6_0 -E ${entry} -D ${define_name}=1 -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "gpu_particles_${out_name}" "${input}"
        DEPENDS "${input}" VERBATIM)
    target_sources(terraex2 PRIVATE "${header}")
endfunction()

terraex2_shader(spawn_cs          SpawnParticlesCS  cs CS_SPAWN)
terraex2_shader(clear_pool_cs     ClearPoolCS       cs CS_CLEAR_POOL)
terraex2_shader(clear_counters_cs ClearCountersCS   cs CS_CLEAR_COUNTERS)
terraex2_shader(step_fog_cs       StepFogCS         cs CS_STEP_FOG)
terraex2_shader(step_solid_cs     StepSolidCS       cs CS_STEP_SOLID)
terraex2_shader(finalize_args_cs  FinalizeArgsCS    cs CS_FINALIZE_ARGS)
terraex2_shader(solid_vs          SolidParticleVS   vs GFX_SOLID)
terraex2_shader(solid_ps          SolidParticlePS   ps GFX_SOLID)
terraex2_shader(fog_quad_vs       FogQuadVS         vs GFX_FOG_QUAD)
terraex2_shader(fog_quad_ps       FogQuadPS         ps GFX_FOG_QUAD)
terraex2_shader(comp_tex_vs       FullscreenVS      vs GFX_COMPOSITE_TEX)
terraex2_shader(comp_tex_ps       CompositeTexPS    ps GFX_COMPOSITE_TEX)

function(terraex2_rock_shader out_name entry profile)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/rock_detail.hlsl")
    set(header "${shader_dir}/rock_detail_${out_name}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${profile}_6_0 -E ${entry} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "rock_detail_${out_name}" "${input}"
        DEPENDS "${input}" VERBATIM)
    target_sources(terraex2 PRIVATE "${header}")
endfunction()

terraex2_rock_shader(vs RockDetailVS vs)
terraex2_rock_shader(ps RockDetailPS ps)

function(terraex2_shard_shader out_name entry profile)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/tile_shard.hlsl")
    set(header "${shader_dir}/tile_shard_${out_name}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${profile}_6_0 -E ${entry} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "tile_shard_${out_name}" "${input}"
        DEPENDS "${input}" VERBATIM)
    target_sources(terraex2 PRIVATE "${header}")
endfunction()

terraex2_shard_shader(vs TileShardVS vs)
terraex2_shard_shader(ps TileShardPS ps)

function(terraex2_star_shader out_name entry profile)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/starfield.hlsl")
    set(header "${shader_dir}/starfield_${out_name}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${profile}_6_0 -E ${entry} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "starfield_${out_name}" "${input}"
        DEPENDS "${input}" VERBATIM)
    target_sources(terraex2 PRIVATE "${header}")
endfunction()

terraex2_star_shader(vs StarfieldVS vs)
terraex2_star_shader(ps StarfieldPS ps)
