set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

get_filename_component(workspace "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(R36S_TOOLCHAIN_ROOT
    "${workspace}/toolchains/arm-gnu-toolchain-14.3.rel1-x86_64-aarch64-none-linux-gnu"
    CACHE PATH "Arm GNU Toolchain installation")
set(R36S_SDL2_ROOT "${CMAKE_CURRENT_LIST_DIR}/sdl2"
    CACHE PATH "SDL2 headers and link library for the target")
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES R36S_TOOLCHAIN_ROOT R36S_SDL2_ROOT)

set(CMAKE_CXX_COMPILER "${R36S_TOOLCHAIN_ROOT}/bin/aarch64-none-linux-gnu-g++")
if(NOT EXISTS "${CMAKE_CXX_COMPILER}")
  message(FATAL_ERROR "Arm C++ compiler missing. Run tools/r36s bootstrap or set R36S_TOOLCHAIN_ROOT.")
endif()

set(CMAKE_FIND_ROOT_PATH "${R36S_SDL2_ROOT}" "${R36S_TOOLCHAIN_ROOT}/aarch64-none-linux-gnu/libc")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
