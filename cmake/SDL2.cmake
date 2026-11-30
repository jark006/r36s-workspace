if(CMAKE_CROSSCOMPILING)
  if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64" OR NOT R36S_SDL2_ROOT)
    message(FATAL_ERROR "Use the r36s preset for the supported target.")
  endif()
  set(sdl_include "${R36S_SDL2_ROOT}/include")
  set(sdl_library "${R36S_SDL2_ROOT}/lib/libSDL2.so")
  if(NOT EXISTS "${sdl_include}/SDL2/SDL.h" OR NOT EXISTS "${sdl_library}")
    message(FATAL_ERROR "Incomplete target SDL2 SDK: ${R36S_SDL2_ROOT}")
  endif()
  add_library(SDL2::SDL2 SHARED IMPORTED GLOBAL)
  set_target_properties(SDL2::SDL2 PROPERTIES
    IMPORTED_LOCATION "${sdl_library}"
    INTERFACE_INCLUDE_DIRECTORIES "${sdl_include};${sdl_include}/SDL2")
  # The firmware supplies SDL's transitive dependencies.
  target_link_options(SDL2::SDL2 INTERFACE -Wl,--allow-shlib-undefined)
else()
  find_package(SDL2 2.0.14 CONFIG REQUIRED)
endif()
