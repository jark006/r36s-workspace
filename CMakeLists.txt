cmake_minimum_required(VERSION 3.21)

project(r36s LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_SKIP_RPATH ON)

if(CMAKE_BINARY_DIR STREQUAL "${PROJECT_SOURCE_DIR}/build/host"
   AND NOT EXISTS "${PROJECT_SOURCE_DIR}/compile_commands.json")
  file(CREATE_LINK "build/host/compile_commands.json"
    "${PROJECT_SOURCE_DIR}/compile_commands.json" SYMBOLIC)
endif()

option(R36S_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(R36S_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(R36S_THIRD_PARTY "Enable third-party libraries and the media diagnostic" OFF)
option(R36S_VULKAN_PROBE "Build the experimental Vulkan diagnostic" OFF)
option(R36S_VULKAN_DEMO "Build the Lunar Relay Vulkan game" OFF)

include(CTest)
include(cmake/SDL2.cmake)
include(cmake/Programs.cmake)

if(R36S_THIRD_PARTY)
  add_subdirectory(third_party)
endif()

add_subdirectory(runtime)
if(R36S_VULKAN_DEMO)
  add_subdirectory(games/lunar-relay)
endif()
add_subdirectory(games/crystal-run)
add_subdirectory(games/star-rift)
add_subdirectory(games/deep-salvage)
add_subdirectory(games/scrap-storm)
add_subdirectory(games/mountain-post)
add_subdirectory(games/coast-workshop)
add_subdirectory(apps/button-check)
add_subdirectory(diagnostics/gles)
add_subdirectory(diagnostics/audio)
if(R36S_VULKAN_PROBE)
  add_subdirectory(diagnostics/vulkan)
endif()
if(R36S_THIRD_PARTY)
  add_subdirectory(diagnostics/media)
endif()
