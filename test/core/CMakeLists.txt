add_executable(lpy_native_lsystem lsystem.cpp)
target_link_libraries(lpy_native_lsystem PRIVATE lpy-cpp)
# The native test checks the results with assert, including in Release builds.
if (MSVC)
    target_compile_options(lpy_native_lsystem PRIVATE /UNDEBUG)
else()
    target_compile_options(lpy_native_lsystem PRIVATE -UNDEBUG)
endif()
if (WIN32)
    add_test(NAME lpy_native_lsystem COMMAND "${CMAKE_COMMAND}" -E env
        "PATH=$<TARGET_FILE_DIR:lpy-cpp>;$ENV{PATH}" "$<TARGET_FILE:lpy_native_lsystem>")
else()
    add_test(NAME lpy_native_lsystem COMMAND lpy_native_lsystem)
endif()

add_subdirectory(minimal_backend)
