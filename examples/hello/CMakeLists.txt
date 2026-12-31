set(hello_ui_assets ooo.png ui/orbit.png ui/alpine.png ui/arcade.png
    ui/bloom.png ui/forge.png ui/tide.png
    ui/realm.png ui/vector.png ui/loot.png
    ui/icons.png ui/game-skins.png ui/game-canvas.png ui/pixel.png
    ui/inventory.png ui/adventurer.png)
list(TRANSFORM hello_ui_assets PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
set_source_files_properties(ui.rc PROPERTIES OBJECT_DEPENDS "${hello_ui_assets}")
add_executable(hello WIN32
    main.cpp
    game.cpp
    scene_menu.cpp
    scene_bench.cpp
    scene_bmtext_bench.cpp
    ui_gallery.cpp
    ui.rc
    ${hello_ui_assets}
    scene_ui_basic.cpp
    scene_ui_views.cpp
    scene_ui_window.cpp
    scene_ui_settings.cpp
    inventory.h
    scene_shaders.cpp
)
target_include_directories(hello PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(hello PRIVATE
    xx12::xx12
)

target_precompile_headers(hello REUSE_FROM xx12)

add_executable(xx12_render_checks WIN32 EXCLUDE_FROM_ALL render_checks.cpp)
target_link_libraries(xx12_render_checks PRIVATE xx12::xx12)
target_precompile_headers(xx12_render_checks REUSE_FROM xx12)
