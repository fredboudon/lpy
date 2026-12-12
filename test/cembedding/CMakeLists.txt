add_executable(embeddedlpy main.cpp)
target_include_directories(embeddedlpy PRIVATE "${PROJECT_SOURCE_DIR}/src/deprecated")
target_link_libraries(embeddedlpy PRIVATE lpy Python3::Python)
add_dependencies(embeddedlpy __lpy_kernel__)

add_test(NAME embeddedlpy
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_cembedding.py"
            "$<TARGET_FILE:embeddedlpy>" "$<TARGET_FILE:__lpy_kernel__>" "$<TARGET_FILE_DIR:lpy-python>")
