set(lpy_components core cpp)
if (LPY_BUILD_PYTHON)
    list(APPEND lpy_components python)
endif()

# Keep the Conda Python package's existing install layout. A native install
# uses relative directories so cmake --install --prefix selects the SDK prefix.
set(lpy_install_base "")
if (LPY_BUILD_PYTHON AND USE_CONDA)
    set(lpy_install_base "${CONDA_ENV}")
endif()
set(lpy_install_include "${lpy_install_base}include")
set(lpy_install_lib "${lpy_install_base}lib")
set(lpy_install_bin "${lpy_install_base}bin")
set(lpy_install_cmake "${lpy_install_lib}/cmake/LPy")

foreach(component IN LISTS lpy_components)
    file(GLOB_RECURSE lpy_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${component}/*.cpp")
    add_library(lpy-${component} SHARED ${lpy_sources})
    target_include_directories(lpy-${component} PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>")

    if (WIN32)
        string(TOUPPER "${component}" component_upper)
        target_compile_definitions(lpy-${component} PRIVATE LPY_${component_upper}_MAKEDLL)
        set_target_properties(lpy-${component} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    endif()

endforeach()

target_compile_features(lpy-core PUBLIC cxx_std_17)
target_link_libraries(lpy-core PUBLIC PlantGL::PlantGL PRIVATE Threads::Threads)
target_link_libraries(lpy-cpp PUBLIC lpy-core Boost::headers PRIVATE Qt${QT_VERSION_MAJOR}::Core ${CMAKE_DL_LIBS})

foreach(component IN ITEMS core cpp)
    set_target_properties(lpy-${component} PROPERTIES EXPORT_NAME ${component})
    target_include_directories(lpy-${component} PUBLIC "$<INSTALL_INTERFACE:${lpy_install_include}>")
    add_library(LPy::${component} ALIAS lpy-${component})
endforeach()

# Installed native libraries find one another even if the SDK prefix moves.
if (APPLE)
    set_target_properties(lpy-core lpy-cpp PROPERTIES INSTALL_RPATH "@loader_path")
elseif (UNIX)
    set_target_properties(lpy-core lpy-cpp PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

install(TARGETS lpy-core lpy-cpp EXPORT LPyTargets
    RUNTIME DESTINATION "${lpy_install_bin}"
    LIBRARY DESTINATION "${lpy_install_lib}"
    ARCHIVE DESTINATION "${lpy_install_lib}")
install(EXPORT LPyTargets NAMESPACE LPy:: DESTINATION "${lpy_install_cmake}" COMPONENT Development)

include(CMakePackageConfigHelpers)
configure_package_config_file("${PROJECT_SOURCE_DIR}/cmake/LPyConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/LPyConfig.cmake"
    INSTALL_DESTINATION "${lpy_install_cmake}"
    NO_SET_AND_CHECK_MACRO)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/LPyConfig.cmake" "${PROJECT_SOURCE_DIR}/cmake/FindPlantGL.cmake"
    DESTINATION "${lpy_install_cmake}" COMPONENT Development)

# Preserve the original target for consumers.
add_library(lpy INTERFACE)
target_link_libraries(lpy INTERFACE lpy-cpp)

if (LPY_BUILD_PYTHON)
    install_pgllib(lpy-python)
    # Native matching reads Python values through each argument layout.
    target_link_libraries(lpy-python lpy-core lpy-cpp Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Concurrent)
    target_include_directories(lpy-python PUBLIC ${Python3_INCLUDE_DIRS})
    pgllib_link_python(lpy-python)
    pgllib_link_boost(lpy-python)
    target_link_libraries(lpy INTERFACE lpy-python)
endif()

# .lcpp compilation needs the model headers in both build and runtime installs.
file(GLOB_RECURSE model_headers CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/model"
    "${CMAKE_CURRENT_SOURCE_DIR}/model/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/model/*.inc")
foreach(header IN LISTS model_headers)
    configure_file("model/${header}" "include/lpy/model/${header}" COPYONLY)
endforeach()
target_compile_definitions(lpy-cpp PRIVATE LPY_MODEL_BUILD_INCLUDE_DIR="${CMAKE_CURRENT_BINARY_DIR}/include")
install(DIRECTORY model/ DESTINATION "${lpy_install_include}/lpy/model" COMPONENT Runtime
    FILES_MATCHING PATTERN "*.h" PATTERN "*.inc")

# --- Install Headers

install(DIRECTORY "." DESTINATION "${lpy_install_include}/lpy"
        COMPONENT Development FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.inc" PATTERN "model" EXCLUDE)
install(DIRECTORY "../deprecated/lpy" DESTINATION "${lpy_install_include}/deprecated"
        COMPONENT Development FILES_MATCHING PATTERN "*.h")
