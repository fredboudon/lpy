find_path(PLANTGL_INCLUDE_DIR
    NAMES plantgl/plantgl.h
    HINTS ${PLANTGL_INCLUDEDIR} ENV PLANTGL_INCLUDEDIR
    PATHS ${PLANTGL_ROOT} ENV PLANTGL_ROOT ENV CONDA_PREFIX
    PATH_SUFFIXES include Library/include)

function(_plantgl_find_library variable name)
    find_library(${variable}
        NAMES ${name} lib${name}
        HINTS ${PLANTGL_LIBRARYDIR} ENV PLANTGL_LIBRARYDIR
        PATHS ${PLANTGL_ROOT} ENV PLANTGL_ROOT ENV CONDA_PREFIX
        PATH_SUFFIXES lib lib64 Library/lib)
endfunction()

_plantgl_find_library(PLANTGL_MATH_LIBRARY pglmath)
_plantgl_find_library(PLANTGL_TOOL_LIBRARY pgltool)
_plantgl_find_library(PLANTGL_SG_LIBRARY pglsg)
_plantgl_find_library(PLANTGL_ALGO_LIBRARY pglalgo)
_plantgl_find_library(PLANTGL_GUI_LIBRARY pglgui)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(PlantGL REQUIRED_VARS
    PLANTGL_INCLUDE_DIR PLANTGL_MATH_LIBRARY PLANTGL_TOOL_LIBRARY
    PLANTGL_SG_LIBRARY PLANTGL_ALGO_LIBRARY PLANTGL_GUI_LIBRARY)

set(PLANTGL_FOUND "${PlantGL_FOUND}")
set(PGL_FOUND "${PlantGL_FOUND}")
if(PlantGL_FOUND)
    set(PLANTGL_INCLUDE_DIRS "${PLANTGL_INCLUDE_DIR}")
    set(PLANTGL_LIBRARIES
        "${PLANTGL_MATH_LIBRARY}" "${PLANTGL_TOOL_LIBRARY}" "${PLANTGL_SG_LIBRARY}"
        "${PLANTGL_ALGO_LIBRARY}" "${PLANTGL_GUI_LIBRARY}")
    if(NOT TARGET PlantGL::PlantGL)
        add_library(PlantGL::PlantGL INTERFACE IMPORTED)
        set_target_properties(PlantGL::PlantGL PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${PLANTGL_INCLUDE_DIRS}"
            INTERFACE_LINK_LIBRARIES "${PLANTGL_LIBRARIES}")
    endif()
endif()
