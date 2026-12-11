cmake_minimum_required(VERSION 3.20)
project(lpy_example LANGUAGES CXX)

find_package(LPy CONFIG REQUIRED)

add_executable(lpy_example main.cpp)
target_link_libraries(lpy_example PRIVATE LPy::cpp)

enable_testing()
if (WIN32)
    add_test(NAME lpy_example COMMAND "${CMAKE_COMMAND}" -E env
        "PATH=$<TARGET_FILE_DIR:LPy::cpp>;$ENV{PATH}" "$<TARGET_FILE:lpy_example>")
else()
    add_test(NAME lpy_example COMMAND lpy_example)
endif()
