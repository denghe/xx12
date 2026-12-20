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
