cmake_minimum_required(VERSION 3.20)

if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(lpy_minimal_backend LANGUAGES CXX)
    find_package(LPy CONFIG REQUIRED)
    enable_testing()
else()
    set(lpy_minimal_backend_in_tree TRUE)
endif()

add_executable(lpy_minimal_backend main.cpp)
target_link_libraries(lpy_minimal_backend PRIVATE LPy::core)
if (lpy_minimal_backend_in_tree)
    target_compile_definitions(lpy_minimal_backend PRIVATE LPY_MINIMAL_BACKEND_IN_TREE)
endif()

if (WIN32)
    add_test(NAME lpy_minimal_backend COMMAND "${CMAKE_COMMAND}" -E env
        "PATH=$<TARGET_FILE_DIR:LPy::core>;$ENV{PATH}" "$<TARGET_FILE:lpy_minimal_backend>" "${CMAKE_CURRENT_SOURCE_DIR}")
else()
    add_test(NAME lpy_minimal_backend COMMAND lpy_minimal_backend "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
