set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES DS2_PS5_SDK_ROOT)

set(DS2_PS5_SDK_ROOT "" CACHE PATH "Installed PS5_PayloadSDK root")
if(NOT EXISTS "${DS2_PS5_SDK_ROOT}/target/include/ps5platform/kernel.h" OR
   NOT EXISTS "${DS2_PS5_SDK_ROOT}/target/include/c++/v1/type_traits")
    message(FATAL_ERROR "Set DS2_PS5_SDK_ROOT to a PS5_PayloadSDK installation with ps5platform and libc++ headers")
endif()

if(NOT CMAKE_C_COMPILER AND EXISTS "${DS2_PS5_SDK_ROOT}/bin/prospero-clang")
    set(CMAKE_C_COMPILER "${DS2_PS5_SDK_ROOT}/bin/prospero-clang" CACHE FILEPATH
        "PS5_PayloadSDK C compiler wrapper")
endif()
if(NOT CMAKE_CXX_COMPILER AND EXISTS "${DS2_PS5_SDK_ROOT}/bin/prospero-clang++")
    set(CMAKE_CXX_COMPILER "${DS2_PS5_SDK_ROOT}/bin/prospero-clang++" CACHE FILEPATH
        "PS5_PayloadSDK C++ compiler wrapper")
endif()

set(CMAKE_C_COMPILER_TARGET x86_64-sie-ps5)
set(CMAKE_CXX_COMPILER_TARGET x86_64-sie-ps5)
set(CMAKE_SYSROOT "${DS2_PS5_SDK_ROOT}")
set(_ds2_ps5_common_flags
    "-march=znver2 -fvisibility-nodllstorageclass=default -fno-stack-protector -fno-plt -femulated-tls -fdenormal-fp-math=ieee")
set(CMAKE_C_FLAGS_INIT
    "${_ds2_ps5_common_flags} -isystem ${DS2_PS5_SDK_ROOT}/target/include")
set(CMAKE_CXX_FLAGS_INIT
    "${_ds2_ps5_common_flags} -fexceptions -frtti -fexperimental-library -isystem ${DS2_PS5_SDK_ROOT}/target/include/c++/v1 -isystem ${DS2_PS5_SDK_ROOT}/target/include")
