# FindVectorIIAPI.cmake
# Detects Actian Vector / Ingres OpenAPI (IIAPI) headers and libraries.
# Defines:
#   VectorIIAPI_FOUND
#   Vector::IIAPI (IMPORTED INTERFACE target)

set(_IIAPI_HINTS
    $ENV{II_API_INC}
    $ENV{II_API_LIB}
    $ENV{II_SYSTEM}
    ${II_SYSTEM}
    /opt/Actian/VectorVW
    /opt/Ingres/IngresII
)

find_path(VectorIIAPI_INCLUDE_DIR
    NAMES iiapi.h
    HINTS ${_IIAPI_HINTS}
    PATH_SUFFIXES
        ingres/files
        include
)

find_library(VectorIIAPI_LIBRARY
    NAMES iiapi.1 iiapi ingres iilibapi
    HINTS ${_IIAPI_HINTS}
    PATH_SUFFIXES
        ingres/lib
        lib
        lib64
)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(VectorIIAPI
    REQUIRED_VARS
        VectorIIAPI_INCLUDE_DIR
        VectorIIAPI_LIBRARY
)

if(VectorIIAPI_FOUND AND NOT TARGET Vector::IIAPI)
    add_library(Vector::IIAPI INTERFACE IMPORTED)
    set_target_properties(Vector::IIAPI PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${VectorIIAPI_INCLUDE_DIR}"
        INTERFACE_LINK_LIBRARIES "${VectorIIAPI_LIBRARY}"
    )
endif()

mark_as_advanced(
    VectorIIAPI_INCLUDE_DIR
    VectorIIAPI_LIBRARY
)
