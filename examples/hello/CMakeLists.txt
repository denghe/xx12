add_executable(hello WIN32
    main.cpp
    game.cpp
    scene_menu.cpp
    scene_bench.cpp
    scene_bmtext_bench.cpp
    scene_ui_basic.cpp
    scene_ui_views.cpp
    scene_ui_window.cpp
    scene_shaders.cpp
)

target_link_libraries(hello PRIVATE
    xx12::xx12
)

target_precompile_headers(hello REUSE_FROM xx12)

add_executable(xx12_render_checks WIN32 EXCLUDE_FROM_ALL render_checks.cpp)
target_link_libraries(xx12_render_checks PRIVATE xx12::xx12)
target_precompile_headers(xx12_render_checks REUSE_FROM xx12)
