# FindOracleOCCI.cmake
# Detects Oracle Instant Client / ORACLE_HOME OCCI headers and libraries.
# Defines:
#   OracleOCCI_FOUND
#   Oracle::OCCI (IMPORTED INTERFACE target)

set(_ORACLE_HINTS
    $ENV{ORACLE_INC}
    $ENV{ORACLE_LIB}
    $ENV{ORACLE_HOME}
    ${ORACLE_HOME}
    /usr/include/oracle
    /opt/oracle
)

find_path(OracleOCCI_INCLUDE_DIR
    NAMES occi.h
    HINTS ${_ORACLE_HINTS}
    PATH_SUFFIXES
        include
        rdbms/public
        sdk/include
)

find_library(OracleOCCI_OCCI_LIBRARY
    NAMES occi oraocci21 oraocci19 oraocci18 oraocci12
    HINTS ${_ORACLE_HINTS}
    PATH_SUFFIXES
        lib
        lib64
        sdk/lib/msvc
)

find_library(OracleOCCI_CLNTSH_LIBRARY
    NAMES clntsh oci
    HINTS ${_ORACLE_HINTS}
    PATH_SUFFIXES
        lib
        lib64
        sdk/lib/msvc
)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(OracleOCCI
    REQUIRED_VARS
        OracleOCCI_INCLUDE_DIR
        OracleOCCI_OCCI_LIBRARY
        OracleOCCI_CLNTSH_LIBRARY
)

if(OracleOCCI_FOUND AND NOT TARGET Oracle::OCCI)
    add_library(Oracle::OCCI INTERFACE IMPORTED)
    set_target_properties(Oracle::OCCI PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${OracleOCCI_INCLUDE_DIR}"
        INTERFACE_LINK_LIBRARIES "${OracleOCCI_OCCI_LIBRARY};${OracleOCCI_CLNTSH_LIBRARY}"
    )
endif()

mark_as_advanced(
    OracleOCCI_INCLUDE_DIR
    OracleOCCI_OCCI_LIBRARY
    OracleOCCI_CLNTSH_LIBRARY
)
