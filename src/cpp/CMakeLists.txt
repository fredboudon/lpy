set(lpy_components core cpp)
if (LPY_BUILD_PYTHON)
    list(APPEND lpy_components python)
endif()

foreach(component IN LISTS lpy_components)
    file(GLOB_RECURSE lpy_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${component}/*.cpp")
    add_library(lpy-${component} SHARED ${lpy_sources})
    target_include_directories(lpy-${component} PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>")

    if (WIN32)
        string(TOUPPER "${component}" component_upper)
        target_compile_definitions(lpy-${component} PRIVATE LPY_${component_upper}_MAKEDLL)
        set_target_properties(lpy-${component} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    endif()

    install_pgllib(lpy-${component})
endforeach()

target_include_directories(lpy-core SYSTEM PUBLIC "${PLANTGL_INCLUDE_DIRS}")
target_link_libraries(lpy-core PUBLIC ${PLANTGL_LIBRARIES})
target_link_libraries(lpy-cpp PUBLIC lpy-core Boost::headers PRIVATE Qt${QT_VERSION_MAJOR}::Core ${CMAKE_DL_LIBS})

# Preserve the original target for consumers.
add_library(lpy INTERFACE)
target_link_libraries(lpy INTERFACE lpy-cpp)

if (LPY_BUILD_PYTHON)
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
install(DIRECTORY model/ DESTINATION "${CONDA_ENV}include/lpy/model" COMPONENT Runtime
    FILES_MATCHING PATTERN "*.h" PATTERN "*.inc")

# --- Install Headers

install(DIRECTORY "." DESTINATION "${CONDA_ENV}include/lpy"
        COMPONENT Development FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.inc" PATTERN "model" EXCLUDE)
install(DIRECTORY "../deprecated/lpy" DESTINATION "${CONDA_ENV}include/deprecated"
        COMPONENT Development FILES_MATCHING PATTERN "*.h")
