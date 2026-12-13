function(lpy_native_test suite)
    set(target lpy_native_${suite})
    add_executable(${target} ${suite}.cpp)
    target_link_libraries(${target} PRIVATE lpy-cpp)
    # The suites check results with assert, including in Release builds.
    if (MSVC)
        target_compile_options(${target} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${target} PRIVATE -UNDEBUG)
    endif()
    if (WIN32)
        add_test(NAME ${target} COMMAND "${CMAKE_COMMAND}" -E env
            "PATH=$<TARGET_FILE_DIR:lpy-cpp>;$ENV{PATH}" "$<TARGET_FILE:${target}>")
    else()
        add_test(NAME ${target} COMMAND ${target})
    endif()
endfunction()

foreach(suite IN ITEMS lsystem lsyscontext lsysrule matching module moduleclass parsing patternmodule)
    lpy_native_test(${suite})
endforeach()
target_link_libraries(lpy_native_lsystem PRIVATE Threads::Threads)

add_subdirectory(minimal_backend)
