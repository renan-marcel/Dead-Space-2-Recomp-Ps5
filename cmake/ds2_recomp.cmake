# Build glue for the checked-in TU2 tree. ReXGlue v0.13.1 loads the address map
# from the image configuration without regenerating guest code at build time.

find_package(rexglue 0.13.1 REQUIRED CONFIG)
message(STATUS "ds2: ReXGlue SDK ${REXGLUE_VERSION_STRING} at ${rexglue_DIR}")

set(REXGLUE_RECOMP_DEBUG_INFO "line-tables-only" CACHE STRING
    "Debug info level for generated code: line-tables-only, full, or none")

# Guest SEH scopes emit __try/__except, which traps hardware faults only under
# asynchronous EH. clang++ spells that flag the GNU way.
set(REXGLUE_RECOMP_OPTIONS "")
if(WIN32)
    if(MSVC)
        list(APPEND REXGLUE_RECOMP_OPTIONS /EHa)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        list(APPEND REXGLUE_RECOMP_OPTIONS -fasync-exceptions)
    endif()
endif()
if(REXGLUE_RECOMP_DEBUG_INFO STREQUAL "none")
    list(APPEND REXGLUE_RECOMP_OPTIONS $<$<CXX_COMPILER_ID:Clang,AppleClang,GNU>:-g0>)
elseif(REXGLUE_RECOMP_DEBUG_INFO STREQUAL "line-tables-only")
    list(APPEND REXGLUE_RECOMP_OPTIONS $<$<CXX_COMPILER_ID:Clang,AppleClang>:-gline-tables-only>)
endif()

# src/sources.cmake: the 2 support TUs + 157 _units/ TUs. Each unit #includes the original
# source files (DeadSpace/..., EA/..., ...) that hold its functions.
include("${DS2_GEN}/sources.cmake")
set(DS2_GUEST_SOURCES ${GENERATED_SOURCES})
# The old registrar duplicates the address map in the init translation unit.
list(FILTER DS2_GUEST_SOURCES EXCLUDE REGEX "/ds2_rex_diagnostic_register[.]cpp$")
set_source_files_properties(${DS2_GUEST_SOURCES} PROPERTIES COMPILE_OPTIONS "${REXGLUE_RECOMP_OPTIONS}")
list(LENGTH DS2_GUEST_SOURCES _ds2_n)
message(STATUS "ds2: compiling the named tree (${_ds2_n} sources)")

# Usage: ds2_setup_target(<target>)
macro(ds2_setup_target target_name)
    add_library(${target_name}_recomp OBJECT ${DS2_GUEST_SOURCES})
    target_include_directories(${target_name}_recomp PRIVATE "${DS2_GEN}" "${DS2_SRC}/app")
    target_link_libraries(${target_name}_recomp PRIVATE rex::sdk)
    rexglue_apply_target_settings(${target_name}_recomp)
    # PCH carries the EH options too: clang rejects a PCH whose EH mode disagrees with the TU.
    target_precompile_headers(${target_name}_recomp PRIVATE "${DS2_GEN}/ds2_rex_diagnostic_pch.h")
    target_compile_options(${target_name}_recomp PRIVATE ${REXGLUE_RECOMP_OPTIONS})
    target_link_libraries(${target_name} PRIVATE ${target_name}_recomp)
    target_include_directories(${target_name} PRIVATE "${DS2_GEN}" "${DS2_SRC}/app")
    # Clang's Prospero target disables exceptions by default; the host app and
    # disc-mount support use C++ exceptions for recoverable startup errors.
    if(CMAKE_CXX_COMPILER_TARGET STREQUAL "x86_64-sie-ps5")
        target_compile_options(${target_name} PRIVATE -fexceptions)
    endif()
    target_link_libraries(${target_name} PRIVATE rex::sdk)
    rexglue_configure_target(${target_name} ${ARGN})
endmacro()
