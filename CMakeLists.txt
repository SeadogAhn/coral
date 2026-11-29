cmake_minimum_required(VERSION 3.16)

project(coral
    VERSION 2.0.0
    DESCRIPTION "Coral - Cross-Platform C++17 Common Core Library"
    LANGUAGES CXX
)

# ------------------------------------------------------------------------------
# Standard & Output Directories
# ------------------------------------------------------------------------------
if(NOT DEFINED CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# ------------------------------------------------------------------------------
# Build Options
# ------------------------------------------------------------------------------
option(BUILD_SHARED_LIBS "Build coral as a shared library (.so/.dylib/.dll)" ON)
option(CORAL_ENABLE_LTO "Enable Link-Time Optimization (IPO/LTO) in Release builds" ON)
option(CORAL_ENABLE_NATIVE_OPT "Enable host-CPU native instruction optimizations (-march=native / AVX2)" OFF)
option(CORAL_BUILD_TESTS "Build unit and integration test suite" ON)
option(CORAL_BUILD_EXAMPLES "Build example programs" ON)
option(CORAL_BUILD_DOCS "Configure Doxygen API documentation target if available" OFF)

set(CORAL_WITH_CURL "AUTO" CACHE STRING "Enable libcurl support for FTP/HTTP transfer (AUTO, ON, OFF)")
set_property(CACHE CORAL_WITH_CURL PROPERTY STRINGS AUTO ON OFF)

set(CORAL_WITH_ZLIB "AUTO" CACHE STRING "Enable zlib compression support (AUTO, ON, OFF)")
set_property(CACHE CORAL_WITH_ZLIB PROPERTY STRINGS AUTO ON OFF)

set(CORAL_WITH_BZIP2 "AUTO" CACHE STRING "Enable bzip2 compression support (AUTO, ON, OFF)")
set_property(CACHE CORAL_WITH_BZIP2 PROPERTY STRINGS AUTO ON OFF)

set(CORAL_WITH_ORACLE "AUTO" CACHE STRING "Enable Oracle OCCI database module (AUTO, ON, OFF)")
set_property(CACHE CORAL_WITH_ORACLE PROPERTY STRINGS AUTO ON OFF)

set(CORAL_WITH_VECTORDB "AUTO" CACHE STRING "Enable Actian Vector IIAPI database module (AUTO, ON, OFF)")
set_property(CACHE CORAL_WITH_VECTORDB PROPERTY STRINGS AUTO ON OFF)

# ------------------------------------------------------------------------------
# Dependency Resolution Helper
# ------------------------------------------------------------------------------
macro(coral_detect_optional opt_var pkg_name found_var out_flag)
    string(TOUPPER "${${opt_var}}" _opt_val)
    if(_opt_val STREQUAL "OFF")
        set(${out_flag} 0)
    elseif(_opt_val STREQUAL "ON")
        find_package(${pkg_name} REQUIRED)
        set(${out_flag} 1)
    else()
        find_package(${pkg_name} QUIET)
        if(${found_var})
            set(${out_flag} 1)
        else()
            set(${out_flag} 0)
        endif()
    endif()
endmacro()

find_package(Threads REQUIRED)

coral_detect_optional(CORAL_WITH_CURL CURL CURL_FOUND CORAL_HAS_CURL)
coral_detect_optional(CORAL_WITH_ZLIB ZLIB ZLIB_FOUND CORAL_HAS_ZLIB)
coral_detect_optional(CORAL_WITH_BZIP2 BZip2 BZIP2_FOUND CORAL_HAS_BZIP2)
coral_detect_optional(CORAL_WITH_ORACLE OracleOCCI OracleOCCI_FOUND CORAL_HAS_ORACLE)
coral_detect_optional(CORAL_WITH_VECTORDB VectorIIAPI VectorIIAPI_FOUND CORAL_HAS_VECTORDB)

if(BUILD_SHARED_LIBS)
    set(CORAL_SHARED_BUILD 1)
else()
    set(CORAL_SHARED_BUILD 0)
endif()

# ------------------------------------------------------------------------------
# Generated Config Header & Build-Tree Forwarding Headers
# ------------------------------------------------------------------------------
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CompilerOptions)

set(CORAL_GEN_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated_include")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/coral_config.h.in"
    "${CORAL_GEN_INCLUDE_DIR}/coral/coral_config.h"
    @ONLY
)

set(CORAL_DOMAIN_DIRS
    core
    types
    utility
    data
    io
    concurrency
    system
    net
    db
)

set(CORAL_PUBLIC_HEADERS
    src/coral.h
    # core
    src/core/platform.h
    src/core/version.h
    src/core/defines.h
    src/core/variables.h
    src/core/exception.h
    src/core/result.h
    src/core/scope_guard.h
    # types
    src/types/types.h
    src/types/byte_buffer.h
    # utility
    src/utility/utility.h
    src/utility/encoding.h
    src/utility/datetime.h
    src/utility/id_generator.h
    src/utility/cli_parser.h
    # data
    src/data/json.h
    src/data/csv.h
    src/data/xml.h
    src/data/lru_cache.h
    # io
    src/io/file_object.h
    src/io/file_watcher.h
    src/io/file_trans.h
    # concurrency
    src/concurrency/thread.h
    src/concurrency/thread_lock.h
    src/concurrency/blocking_queue.h
    src/concurrency/sync_primitives.h
    src/concurrency/thread_pool.h
    src/concurrency/timer_scheduler.h
    src/concurrency/event_bus.h
    src/concurrency/object_pool.h
    # system
    src/system/config.h
    src/system/log_manager.h
    src/system/alarm_controller.h
    src/system/process_runner.h
    src/system/sys_info.h
    src/system/signal_handler.h
    # net
    src/net/net_interface.h
    src/net/net_client.h
    src/net/net_server.h
    # db
    src/db/connection_pool.h
)

set(CORAL_SOURCES
    src/core/platform.cpp
    src/core/defines.cpp
    src/types/types.cpp
    src/types/byte_buffer.cpp
    src/utility/utility.cpp
    src/utility/encoding.cpp
    src/utility/datetime.cpp
    src/utility/cli_parser.cpp
    src/data/json.cpp
    src/data/csv.cpp
    src/data/xml.cpp
    src/io/file_object.cpp
    src/io/file_watcher.cpp
    src/io/file_trans.cpp
    src/concurrency/thread_lock.cpp
    src/system/config.cpp
    src/system/log_manager.cpp
    src/system/process_runner.cpp
    src/system/sys_info.cpp
    src/system/signal_handler.cpp
    src/net/net_client.cpp
    src/net/net_server.cpp
)

if(CORAL_HAS_ORACLE)
    list(APPEND CORAL_PUBLIC_HEADERS src/db/ora_dbm.h)
    list(APPEND CORAL_SOURCES src/db/ora_dbm.cpp)
endif()

if(CORAL_HAS_VECTORDB)
    list(APPEND CORAL_PUBLIC_HEADERS src/db/vec_dbm.h)
    list(APPEND CORAL_SOURCES src/db/vec_dbm.cpp)
endif()

# Generate lightweight build-tree forwarding headers so `#include <coral/...>`
# works seamlessly during in-tree / FetchContent builds while keeping all real
# headers inside `src/`.
foreach(_hdr IN LISTS CORAL_PUBLIC_HEADERS)
    string(REGEX REPLACE "^src/" "" _rel_hdr "${_hdr}")
    set(_fwd_path "${CORAL_GEN_INCLUDE_DIR}/coral/${_rel_hdr}")
    get_filename_component(_fwd_dir "${_fwd_path}" DIRECTORY)
    file(MAKE_DIRECTORY "${_fwd_dir}")
    file(WRITE "${_fwd_path}" "#pragma once\n#include \"${CMAKE_CURRENT_SOURCE_DIR}/${_hdr}\"\n")
endforeach()

# ------------------------------------------------------------------------------
# Library Target
# ------------------------------------------------------------------------------
add_library(coral ${CORAL_SOURCES} ${CORAL_PUBLIC_HEADERS})
add_library(coral::coral ALIAS coral)

set_target_properties(coral PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    POSITION_INDEPENDENT_CODE ON
    DEBUG_POSTFIX "_dbg"
)

if(BUILD_SHARED_LIBS)
    target_compile_definitions(coral PRIVATE CORAL_BUILDING_DLL=1)
endif()

coral_apply_compiler_options(coral)

target_compile_features(coral PUBLIC cxx_std_17)
if(MSVC)
    target_compile_options(coral INTERFACE /utf-8 /Zc:__cplusplus /wd4251 /wd4275)
endif()

target_include_directories(coral
    PUBLIC
        $<BUILD_INTERFACE:${CORAL_GEN_INCLUDE_DIR}>
        $<BUILD_INTERFACE:${CORAL_GEN_INCLUDE_DIR}/coral>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/coral>
)

foreach(_dom IN LISTS CORAL_DOMAIN_DIRS)
    target_include_directories(coral
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/${_dom}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/coral/${_dom}>
    )
endforeach()

target_link_libraries(coral PUBLIC Threads::Threads)

if(WIN32)
    target_link_libraries(coral PUBLIC ws2_32 psapi)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
    target_link_libraries(coral PUBLIC stdc++fs)
endif()

if(CORAL_HAS_CURL)
    target_link_libraries(coral PRIVATE CURL::libcurl)
endif()

if(CORAL_HAS_ZLIB)
    target_link_libraries(coral PRIVATE ZLIB::ZLIB)
endif()

if(CORAL_HAS_BZIP2)
    target_link_libraries(coral PRIVATE BZip2::BZip2)
endif()

if(CORAL_HAS_ORACLE)
    target_link_libraries(coral PUBLIC Oracle::OCCI)
endif()

if(CORAL_HAS_VECTORDB)
    target_link_libraries(coral PUBLIC Vector::IIAPI)
endif()

# ------------------------------------------------------------------------------
# Installation, CMake Package Config, pkg-config & Uninstall
# ------------------------------------------------------------------------------
install(TARGETS coral
    EXPORT coralTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(FILES "${CORAL_GEN_INCLUDE_DIR}/coral/coral_config.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/coral"
)

foreach(_hdr IN LISTS CORAL_PUBLIC_HEADERS)
    string(REGEX REPLACE "^src/" "" _rel_hdr "${_hdr}")
    get_filename_component(_rel_dir "${_rel_hdr}" DIRECTORY)
    install(FILES "${_hdr}"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/coral/${_rel_dir}"
    )
endforeach()

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/config/config_coral.txt"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/coral/config"
)

install(EXPORT coralTargets
    FILE coralTargets.cmake
    NAMESPACE coral::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/coral"
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/coralConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/coralConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/coral"
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/coralConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/coralConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/coralConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/coral"
)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/coral.pc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/coral.pc"
    @ONLY
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/coral.pc"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig"
)

if(NOT TARGET uninstall)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cmake_uninstall.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        IMMEDIATE @ONLY
    )
    add_custom_target(uninstall
        COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
    )
endif()

# ------------------------------------------------------------------------------
# Optional Subdirectories (Tests, Examples, Docs)
# ------------------------------------------------------------------------------
if(CORAL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(CORAL_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(CORAL_BUILD_DOCS)
    find_package(Doxygen QUIET)
    if(DOXYGEN_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/docs/Doxyfile.in")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/docs/Doxyfile.in"
            "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
            @ONLY
        )
        add_custom_target(docs
            COMMAND ${DOXYGEN_EXECUTABLE} "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            COMMENT "Generating Coral API documentation with Doxygen"
            VERBATIM
        )
    endif()
endif()

# ------------------------------------------------------------------------------
# Build Configuration Summary Banner
# ------------------------------------------------------------------------------
message(STATUS "========================================================")
message(STATUS "  Coral Library v${PROJECT_VERSION} Configuration Summary")
message(STATUS "--------------------------------------------------------")
message(STATUS "  Host System        : ${CMAKE_SYSTEM_NAME} (${CMAKE_SYSTEM_PROCESSOR})")
message(STATUS "  C++ Compiler       : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  C++ Standard       : C++${CMAKE_CXX_STANDARD}")
message(STATUS "  Build Type         : ${CMAKE_BUILD_TYPE}")
message(STATUS "  Shared Library     : ${BUILD_SHARED_LIBS}")
message(STATUS "  LTO / IPO Enabled  : ${CORAL_ENABLE_LTO}")
message(STATUS "  Native CPU Opt     : ${CORAL_ENABLE_NATIVE_OPT}")
message(STATUS "  Install Prefix     : ${CMAKE_INSTALL_PREFIX}")
message(STATUS "  Optional Modules   :")
message(STATUS "    - libcurl        : ${CORAL_HAS_CURL}")
message(STATUS "    - zlib           : ${CORAL_HAS_ZLIB}")
message(STATUS "    - bzip2          : ${CORAL_HAS_BZIP2}")
message(STATUS "    - Oracle OCCI    : ${CORAL_HAS_ORACLE}")
message(STATUS "    - Vector IIAPI   : ${CORAL_HAS_VECTORDB}")
message(STATUS "========================================================")
