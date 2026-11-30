add_library(r36s-font STATIC src/font.cpp)
target_include_directories(r36s-font PUBLIC src)
r36s_compile(r36s-font)

add_library(r36s-runtime STATIC
  src/audio.cpp
  src/clock.cpp
  src/display.cpp
  src/env.cpp
  src/gfx.cpp
  src/input.cpp
  src/math3d.cpp
  src/menu.cpp
  src/render3d.cpp
  src/run.cpp
  src/save.cpp
)
r36s_compile(r36s-runtime)
target_include_directories(r36s-runtime PUBLIC include)
target_link_libraries(r36s-runtime PUBLIC SDL2::SDL2 m PRIVATE r36s-font)
set(R36S_FONT "${CMAKE_CURRENT_SOURCE_DIR}/assets/font.bin" PARENT_SCOPE)
set(R36S_MENU_FONT "${CMAKE_CURRENT_SOURCE_DIR}/assets/menus/font.bin" PARENT_SCOPE)
set(R36S_UI_FONT "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/font.bin" PARENT_SCOPE)
set(R36S_UI_FONT_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/GoNotoKurrent-Regular.ttf" PARENT_SCOPE)
set(R36S_UI_FONT_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/GoNotoKurrent-OFL.txt" PARENT_SCOPE)
set(R36S_UI_FONT_NOTICE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/GoNotoKurrent-NOTICE.txt" PARENT_SCOPE)

if(R36S_VULKAN_PROBE OR R36S_VULKAN_DEMO)
  find_path(R36S_VULKAN_INCLUDE_DIR vulkan/vulkan.h REQUIRED NO_CMAKE_FIND_ROOT_PATH)
  add_library(r36s-vulkan STATIC src/vulkan.cpp src/vulkan_display.cpp)
  r36s_compile(r36s-vulkan)
  target_include_directories(r36s-vulkan SYSTEM PRIVATE "${R36S_VULKAN_INCLUDE_DIR}")
  target_link_libraries(r36s-vulkan PUBLIC r36s-runtime PRIVATE ${CMAKE_DL_LIBS})
endif()

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
  add_executable(r36s-runtime-selftest tests/selftest.cpp)
  r36s_compile(r36s-runtime-selftest)
  target_link_libraries(r36s-runtime-selftest PRIVATE r36s-runtime r36s-font)
  target_compile_definitions(r36s-runtime-selftest PRIVATE
    R36S_RUNTIME_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
  add_test(NAME r36s-runtime COMMAND r36s-runtime-selftest)
  set_tests_properties(r36s-runtime PROPERTIES TIMEOUT 15)
endif()
