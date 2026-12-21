add_executable(xxtp2code
    src/main.cpp
)

target_link_libraries(xxtp2code PRIVATE
    xx12::xx12
)

target_precompile_headers(xxtp2code REUSE_FROM xx12)

target_include_directories(xxtp2code PRIVATE
    "${CMAKE_SOURCE_DIR}/deps"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
