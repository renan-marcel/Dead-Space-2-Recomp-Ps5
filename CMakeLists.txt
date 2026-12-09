# Dead Space 2 (Xbox 360) - ReXGlue static recompilation, PC build, from checked-in source.
#
# src/ holds the recompiled C++ (named tree, real PDB identifiers) and is the source of
# truth: this project does not run rexglue codegen or the organizer. The SDK is the pinned
# upstream commit + sdk/rexglue_ds2.patch, built by tools/fetch_sdk.py; point
# CMAKE_PREFIX_PATH at its install prefix. See docs/BUILDING.md.
#
# The target name must stay ds2_rex_diagnostic: it is the manifest's [project] name that
# REX_DEFINE_APP and the generated init/register files were emitted against.

cmake_minimum_required(VERSION 3.25)
project(ds2_rex_diagnostic LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The working PC build recipe: -O2 instead of the SDK's Release -O3, plus the SDK's global
# flags, which an installed SDK package does not carry to consumers.
set(DS2_OPT "-O2" CACHE STRING "Release optimisation level (-O2 is the tested default)")
set(CMAKE_CXX_FLAGS_RELEASE "${DS2_OPT} -DNDEBUG")
add_compile_options(-fno-strict-aliasing -ffp-model=strict -fno-char8_t)

set(DS2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(DS2_SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")
# TU2 is the sole supported build. Reject stale base-build caches explicitly.
set(DS2_TARGET "tu2" CACHE STRING "Title Update 2")
set_property(CACHE DS2_TARGET PROPERTY STRINGS tu2)
if(NOT DS2_TARGET STREQUAL "tu2")
    message(FATAL_ERROR "Only TU2 is supported; configure a fresh build with DS2_TARGET=tu2")
endif()
# The generated ReXGlue project the title compiles. The default is the TU2 tree in src_tu2; a
# codegen output folder (for example the PAL DVD1 build) is passed with -DDS2_GEN_DIR=<folder>.
set(DS2_GEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src_tu2" CACHE PATH "Generated ReXGlue project folder")
set(DS2_GEN "${DS2_GEN_DIR}")
message(STATUS "ds2: target ${DS2_TARGET} (${DS2_GEN})")
include(cmake/ds2_recomp.cmake)

add_executable(ds2_rex_diagnostic WIN32 "${DS2_SRC}/app/main.cpp")
set_target_properties(ds2_rex_diagnostic PROPERTIES OUTPUT_NAME ds2)

# GPU_PLUGINS stages rexgpu-xenos.dll (built from the patched SDK, so it carries the C4
# compute-write barrier fix) next to ds2.exe; ds2_app.h defaults gpu_plugin=xenos.
ds2_setup_target(ds2_rex_diagnostic)
include(cmake/ds2_provenance.cmake)
if(DS2_TARGET STREQUAL "tu2")
    target_compile_definitions(ds2_rex_diagnostic PRIVATE DS2_TARGET_TU2=1)
    # ds2_disc_swap.cpp (multi-disc swap) is not ported to ReXGlue 0.14 yet; see the port notes.
endif()

# PS5: the link makes the title folder (eboot.bin) instead of an executable (docs/PS5.md)
if(CMAKE_CXX_COMPILER_TARGET STREQUAL "x86_64-sie-ps5")
    include(ps5/title.cmake)
    ds2_ps5_title(ds2_rex_diagnostic)
    # In-game settings menu (docs/PS5-SETTINGS.md)
    target_sources(ds2_rex_diagnostic PRIVATE
        "${DS2_SRC}/app/ds2_settings_cvars.cpp"
        "${DS2_SRC}/app/ds2_settings_menu.cpp"
        "${DS2_SRC}/app/ds2_perf_hud.cpp"
        "${DS2_SRC}/app/ds2_menu_theme.cpp")
    # The 60 FPS option (ds2_frame_rate.cpp) patches two TU2 guest functions by address and still
    # uses the 0.10 cvar API, so it is not built yet: the PAL build has no such symbols. The menu
    # row stays and has no effect until the option is ported.
    include(cmake/ds2_embed_font.cmake)
    ds2_embed_font(ds2_rex_diagnostic "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Roboto-Medium.ttf")
endif()

# Mod API (docs/MODDING.md). OFF: nothing below is compiled and the app is the plain build.
option(DS2_MODS "Build with the mod API, the mods in mods/ and the mod loader" OFF)
if(DS2_MODS)
    set(DS2_NAMED_TREE ON)
    include(src/modapi/modapi.cmake)
endif()

option(DS2_CRASHDUMP "Local debug: minidump + host stack on access violation" OFF)
if(DS2_CRASHDUMP)
    if(NOT WIN32)
        message(FATAL_ERROR "DS2_CRASHDUMP requires Windows")
    endif()
    target_sources(ds2_rex_diagnostic PRIVATE "${DS2_SRC}/app/ds2_crashdump.cpp")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    target_link_options(ds2_rex_diagnostic PRIVATE "LINKER:/MAP:${CMAKE_BINARY_DIR}/bin/ds2.map")
endif()
