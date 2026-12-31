cmake_minimum_required(VERSION 3.25)
if(NOT TARGET xx12::xx12)
    project(water_fast LANGUAGES C CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    set(XX12_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "xx12 source directory")
    add_subdirectory("${XX12_ROOT}" xx12)
    get_directory_property(XX12_DXC_EXECUTABLE DIRECTORY "${XX12_ROOT}" DEFINITION XX12_DXC_EXECUTABLE)
endif()

enable_language(RC)
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${generated}")

add_executable(water_fast_surf surf.cpp random.h)
target_compile_features(water_fast_surf PRIVATE cxx_std_23)
target_link_libraries(water_fast_surf PRIVATE Ogg::ogg Opus::opus)
set(surf "${generated}/$<CONFIG>/surf")
add_custom_command(OUTPUT "${surf}.opus"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated}/$<CONFIG>"
    COMMAND water_fast_surf "${surf}.opus"
    DEPENDS water_fast_surf VERBATIM)
# Make the encoded stream part of the executable, including on incremental builds.
file(GENERATE OUTPUT "${surf}.rc.in" CONTENT "101 RCDATA \"${surf}.opus\"\n")
add_custom_command(OUTPUT "${surf}.rc"
    COMMAND "${CMAKE_COMMAND}" -E copy "${surf}.rc.in" "${surf}.rc"
    DEPENDS "${surf}.opus" "${surf}.rc.in" VERBATIM)

add_executable(water_fast WIN32 main.cpp demo.h toolbar.cpp coast.h coast.cpp random.h
    shore.cpp renderer.cpp tests.cpp "${surf}.rc")
target_compile_features(water_fast PRIVATE cxx_std_23)
target_link_libraries(water_fast PRIVATE xx12::xx12 d2d1)
target_include_directories(water_fast PRIVATE "${generated}")

function(water_shader file entry stage)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${file}.hlsl")
    set(header "${generated}/${entry}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${XX12_DXC_EXECUTABLE}" -T ${stage}_6_0 -E ${entry} -O3 -Qstrip_reflect
                -Fh "${header}" -Vn "shader${entry}" "${src}"
        DEPENDS "${src}" ${ARGN} VERBATIM)
    target_sources(water_fast PRIVATE "${header}")
endfunction()

set(scene shaders/scene.hlsli shaders/grit.hlsli)
water_shader(screen ScreenVS vs)
water_shader(screen FocusPS ps)
water_shader(swash SwashPS ps shaders/grit.hlsli shaders/shore_impact.hlsli)
water_shader(lagoon WaterVS vs ${scene})
water_shader(lagoon WaterPS ps ${scene})
water_shader(breaker_spray SprayVS vs ${scene})
water_shader(breaker_spray SprayPS ps ${scene})
foreach(entry LandVS ShadowVS)
    water_shader(land ${entry} vs ${scene} shaders/lighting.hlsli)
endforeach()
foreach(entry ShadowPS SandPS RockPS SolidPS)
    water_shader(land ${entry} ps ${scene} shaders/lighting.hlsli)
endforeach()

water_shader(fast_water FastWaterVS vs ${scene} shaders/lagoon.hlsl)
water_shader(fast_water FastWaterPS ps ${scene} shaders/lagoon.hlsl)
water_shader(fast_water MaterialPS ps ${scene} shaders/lagoon.hlsl)
foreach(entry FastSandPS FastRockPS FastSolidPS)
    water_shader(fast_land ${entry} ps ${scene} shaders/lighting.hlsli)
endforeach()
