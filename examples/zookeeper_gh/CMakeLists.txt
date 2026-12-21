add_executable(zookeeper_gh WIN32
    main.cpp
    game.cpp
    scene_title.cpp
    scene_play.cpp
    zookeeper_gh.rc
)

target_link_libraries(zookeeper_gh PRIVATE
    xx12::xx12
)

target_precompile_headers(zookeeper_gh REUSE_FROM xx12)

add_custom_command(TARGET zookeeper_gh POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:zookeeper_gh>/assets"
    COMMENT "Copying Zoo Keeper GH assets"
)
