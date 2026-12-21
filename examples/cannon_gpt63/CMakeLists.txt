add_executable(cannon_gpt63 WIN32
    main.cpp
    game.cpp
    cannon_gpt63.rc
)

target_link_libraries(cannon_gpt63 PRIVATE xx12::xx12)
target_precompile_headers(cannon_gpt63 REUSE_FROM xx12)

add_custom_command(TARGET cannon_gpt63 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:cannon_gpt63>/assets"
    COMMENT "Copying Cannon GPT-63 assets"
)
