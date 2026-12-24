cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_stickmantd3 LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

add_executable(stickmantd3 WIN32
    main.cpp
    src/game.cpp
    src/game.h
    src/data_assets.h
)

target_include_directories(stickmantd3 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(stickmantd3 PRIVATE xx12::xx12)
target_compile_features(stickmantd3 PRIVATE cxx_std_23)

add_custom_command(TARGET stickmantd3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:stickmantd3>/assets"
    COMMENT "Copying Storm the House 3 assets"
)
