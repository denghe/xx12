cmake_minimum_required(VERSION 3.25)
if(NOT TARGET xx12::xx12)
    project(xx12_cake3d LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(../.. xx12)
    get_directory_property(XX12_DXC_EXECUTABLE DIRECTORY ../.. DEFINITION XX12_DXC_EXECUTABLE)
endif()

set(cake3d_core_sources
    geometry.cpp geometry.h tables.h volume.cpp volume.h
    simulation.cpp simulation.h simulation_spoon.cpp volume_worker.h
    hud_model.cpp hud_model.h
)
add_executable(cake3d WIN32
    main.cpp game.h game.cpp game_input.cpp
    renderer.cpp renderer.h hud.cpp hud.h
    ${cake3d_core_sources}
)
target_link_libraries(cake3d PRIVATE xx12::xx12 d2d1)
target_compile_features(cake3d PRIVATE cxx_std_23)

# Embed each entry point in the executable. No runtime compiler or asset directory.
set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${shader_dir}")
target_include_directories(cake3d PRIVATE "${shader_dir}")

function(cake_shader source entry profile)
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/${source}.hlsl")
    set(header "${shader_dir}/${entry}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${profile}_6_0 -E ${entry} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "shader${entry}" "${input}"
        DEPENDS "${input}" VERBATIM
    )
    target_sources(cake3d PRIVATE "${header}")
endfunction()

foreach(entry MeshVS PuddingVS GarnishVS GlowVS)
    cake_shader(scene ${entry} vs)
endforeach()
foreach(entry ShadowPS PuddingPS PorcelainPS CaramelPS SilverPS GarnishPS
              WoodPS LinenPS SkyPS NeedlesPS BranchPS HollyPS BulbPS GlowPS)
    cake_shader(scene ${entry} ps)
endforeach()
cake_shader(screen ScreenVS vs)
cake_shader(screen PostPS ps)
cake_shader(screen OverlayPS ps)

add_executable(cake3d_tests EXCLUDE_FROM_ALL
    tests.cpp tests.h simulation_tests.cpp input_tests.cpp
    ${cake3d_core_sources}
)
target_link_libraries(cake3d_tests PRIVATE xx12::xx12)
target_compile_features(cake3d_tests PRIVATE cxx_std_23)
