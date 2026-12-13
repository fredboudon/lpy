cmake_minimum_required(VERSION 3.20)
project(lpy_example LANGUAGES CXX)

find_package(LPy CONFIG REQUIRED)

add_executable(lpy_example main.cpp)
target_link_libraries(lpy_example PRIVATE LPy::cpp)

enable_testing()
set(example_model "${CMAKE_CURRENT_SOURCE_DIR}/model.lpy")
if (WIN32)
    add_test(NAME lpy_example COMMAND "${CMAKE_COMMAND}" -E env
        "PATH=$<TARGET_FILE_DIR:LPy::cpp>;$ENV{PATH}" "$<TARGET_FILE:lpy_example>" "${example_model}")
else()
    add_test(NAME lpy_example COMMAND lpy_example "${example_model}")
endif()
