cmake_minimum_required(VERSION 3.20)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(lpy_embedding_example LANGUAGES CXX)
    enable_testing()
    find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Embed)
    get_filename_component(LPY_SOURCE_DIR "../.." ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    set(BUILD_TESTING OFF)
    add_subdirectory("${LPY_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/lpy" EXCLUDE_FROM_ALL)
else()
    set(LPY_SOURCE_DIR "${PROJECT_SOURCE_DIR}")
endif()

add_executable(embeddedlpy main.cpp)
target_include_directories(embeddedlpy PRIVATE "${LPY_SOURCE_DIR}/src/deprecated")
target_link_libraries(embeddedlpy PRIVATE lpy Python3::Python)
add_dependencies(embeddedlpy __lpy_kernel__)

add_test(NAME embeddedlpy
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_cembedding.py"
            "$<TARGET_FILE:embeddedlpy>" "$<TARGET_FILE:__lpy_kernel__>" "$<TARGET_FILE_DIR:lpy-python>")

add_executable(lpy_ruleindex ../core/ruleindex.cpp)
target_link_libraries(lpy_ruleindex PRIVATE lpy Python3::Python)
add_dependencies(lpy_ruleindex __lpy_kernel__)
if (MSVC)
    target_compile_options(lpy_ruleindex PRIVATE /UNDEBUG)
else()
    target_compile_options(lpy_ruleindex PRIVATE -UNDEBUG)
endif()
add_test(NAME lpy_ruleindex
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_cembedding.py"
            "$<TARGET_FILE:lpy_ruleindex>" "$<TARGET_FILE:__lpy_kernel__>" "$<TARGET_FILE_DIR:lpy-python>"
            --ruleindex)
