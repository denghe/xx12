add_executable(xenotactic_gh WIN32
    main.cpp
    game.cpp
    scene_title.cpp
    scene_play.cpp
    xenotactic_gh.rc
)

target_link_libraries(xenotactic_gh PRIVATE
    xx12::xx12
)

target_precompile_headers(xenotactic_gh REUSE_FROM xx12)

add_custom_command(TARGET xenotactic_gh POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:xenotactic_gh>/assets"
    COMMENT "Copying Xeno Tactic GH assets"
)
