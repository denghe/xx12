add_executable(zookeeper WIN32
    main.cpp
    game.cpp
    scene_title.cpp
    scene_play.cpp
    zookeeper.rc
)

target_link_libraries(zookeeper PRIVATE
    xx12::xx12
)

target_precompile_headers(zookeeper REUSE_FROM xx12)

add_custom_command(TARGET zookeeper POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:zookeeper>/assets"
    COMMENT "Copying Zoo Keeper assets"
)
