cmake_minimum_required(VERSION 3.25)

if(NOT TARGET xx12::xx12)
    project(xx12_ai_startkit LANGUAGES CXX)
    set(XX12_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(XX12_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. xx12)
endif()

add_executable(ai_startkit WIN32
    main.cpp
    assets/startkit_orb.png
)
target_link_libraries(ai_startkit PRIVATE xx12::xx12)
target_compile_features(ai_startkit PRIVATE cxx_std_23)

set_source_files_properties(assets/startkit_orb.png PROPERTIES HEADER_FILE_ONLY TRUE)
add_custom_command(TARGET ai_startkit POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:ai_startkit>/assets"
    COMMENT "Copying AI startkit assets"
)
