cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_kingdomrush LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

add_executable(kingdomrush WIN32
    main.cpp
    src/game.cpp
    src/game.h
    src/data_levels.h
    src/data_stats.h
    src/data_sprites.h
)

target_include_directories(kingdomrush PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(kingdomrush PRIVATE xx12::xx12)
target_compile_features(kingdomrush PRIVATE cxx_std_23)

# Copy extracted assets next to the executable.
add_custom_command(TARGET kingdomrush POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:kingdomrush>/assets"
    COMMENT "Copying Kingdom Rush assets"
)
