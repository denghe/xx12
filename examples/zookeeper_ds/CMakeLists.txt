add_executable(zookeeper_ds WIN32
    main.cpp
    game.cpp
    zoo_assets.cpp
    zoo_scene.cpp
    zoo_draw.cpp
    zoo_text.cpp
)

target_link_libraries(zookeeper_ds PRIVATE
    xx12::xx12
)

target_compile_definitions(zookeeper_ds PRIVATE
    ZK_SOURCE_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)

target_precompile_headers(zookeeper_ds REUSE_FROM xx12)
