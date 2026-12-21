file(GLOB_RECURSE zoo_assets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
set_source_files_properties(resources.rc PROPERTIES OBJECT_DEPENDS "${zoo_assets}")
add_executable(zookeeper_gpt63 WIN32 main.cpp game.cpp game.h atlas.h resources.rc ${zoo_assets})
target_link_libraries(zookeeper_gpt63 PRIVATE xx12::xx12)
target_precompile_headers(zookeeper_gpt63 REUSE_FROM xx12)
target_include_directories(zookeeper_gpt63 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(zookeeper_tests EXCLUDE_FROM_ALL tests.cpp game.cpp)
