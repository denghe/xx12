cmake_minimum_required(VERSION 3.25)
if(NOT TARGET xx12::xx12)
    project(xx12_tank LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(../.. xx12)
endif()

add_library(tank_logic STATIC game.cpp combat.cpp)
target_compile_features(tank_logic PUBLIC cxx_std_23)
add_executable(tank_gpt63 WIN32 main.cpp)
target_link_libraries(tank_gpt63 PRIVATE tank_logic xx12::xx12)
add_custom_command(TARGET tank_gpt63 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:tank_gpt63>/assets")
add_executable(tank_tests EXCLUDE_FROM_ALL tests.cpp)
target_include_directories(tank_tests PRIVATE ../../src)
target_link_libraries(tank_tests PRIVATE tank_logic)
