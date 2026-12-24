add_executable(robokill_gpt63 WIN32
    main.cpp
    game.cpp
    frontend.cpp
    rooms.cpp
    motion.cpp
    tools/campaign.cpp
    combat.cpp
    attacks.cpp
    inventory.cpp
    missions.cpp
    hud.cpp
    profiles.cpp
    crashlog.cpp
)

target_link_libraries(robokill_gpt63 PRIVATE xx12::xx12 quill::quill)
target_precompile_headers(robokill_gpt63 REUSE_FROM xx12)
target_include_directories(robokill_gpt63 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

# Standalone console diagnostic. No engine, game assets, window or rendering.
add_executable(robokill_dx12_probe EXCLUDE_FROM_ALL tools/dx12_cache_probe.cpp)
target_link_libraries(robokill_dx12_probe PRIVATE d3d12 dxgi)

add_custom_command(TARGET robokill_gpt63 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:robokill_gpt63>/assets"
    COMMENT "Copying Robokill assets"
)
