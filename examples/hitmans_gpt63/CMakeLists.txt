cmake_minimum_required(VERSION 3.25)
if(NOT TARGET xx12::xx12)
    project(xx12_hitmans LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(../.. xx12)
endif()

add_library(hitmans_game STATIC movie.cpp movie.h actions.cpp raster.cpp)
target_link_libraries(hitmans_game PUBLIC xx12::xx12)
target_compile_features(hitmans_game PUBLIC cxx_std_23)
add_executable(hitmans_gpt63 WIN32 main.cpp)
target_link_libraries(hitmans_gpt63 PRIVATE hitmans_game)
add_custom_command(TARGET hitmans_gpt63 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:hitmans_gpt63>/assets")
add_executable(hitmans_tests EXCLUDE_FROM_ALL tests.cpp)
target_link_libraries(hitmans_tests PRIVATE hitmans_game)
