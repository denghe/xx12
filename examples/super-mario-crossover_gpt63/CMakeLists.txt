set(smc_sources game.cpp game.h scene.cpp scene.h controls.cpp controls.h swf_geometry.h)
file(GLOB smc_assets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
set_source_files_properties(resources.rc PROPERTIES OBJECT_DEPENDS "${smc_assets}")
add_executable(super-mario-crossover_gpt63 WIN32 main.cpp ${smc_sources} resources.rc ${smc_assets})
target_link_libraries(super-mario-crossover_gpt63 PRIVATE xx12::xx12)
target_precompile_headers(super-mario-crossover_gpt63 REUSE_FROM xx12)
target_include_directories(super-mario-crossover_gpt63 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(smc_tests EXCLUDE_FROM_ALL tests.cpp ${smc_sources})
target_link_libraries(smc_tests PRIVATE xx12::xx12)
target_precompile_headers(smc_tests REUSE_FROM xx12)
target_include_directories(smc_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(smc_tests PRIVATE SMC_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets/")


