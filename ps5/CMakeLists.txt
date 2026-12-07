cmake_minimum_required(VERSION 3.25)
project(ds2_ps5_probe LANGUAGES CXX)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR
   NOT CMAKE_CXX_COMPILER_TARGET STREQUAL "x86_64-sie-ps5")
    message(FATAL_ERROR "Configure with ps5/toolchain.cmake and a Clang compiler with the PS5 target")
endif()

set(DS2_PS5_VULKAN_INCLUDE "" CACHE PATH "Vulkan-Headers include directory")
if(NOT EXISTS "${DS2_PS5_VULKAN_INCLUDE}/vulkan/vulkan_core.h")
    message(FATAL_ERROR "Set DS2_PS5_VULKAN_INCLUDE to the Vulkan-Headers include directory")
endif()

add_library(ds2_ps5_probe OBJECT sdk_probe.cpp)
target_compile_features(ds2_ps5_probe PRIVATE cxx_std_23)
set_target_properties(ds2_ps5_probe PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(ds2_ps5_probe SYSTEM PRIVATE
    "${DS2_PS5_SDK_ROOT}/target/include/c++/v1"
    "${DS2_PS5_SDK_ROOT}/target/include"
    "${DS2_PS5_VULKAN_INCLUDE}")
target_compile_definitions(ds2_ps5_probe PRIVATE VK_NO_PROTOTYPES)

# Verify that the official SDK wrapper can link the target's startup objects,
# libc++, and kernel imports before attempting the much larger ReXGlue title.
add_executable(ds2_ps5_link_probe link_probe_main.cpp $<TARGET_OBJECTS:ds2_ps5_probe>)
target_compile_features(ds2_ps5_link_probe PRIVATE cxx_std_23)
set_target_properties(ds2_ps5_link_probe PROPERTIES CXX_EXTENSIONS OFF)
