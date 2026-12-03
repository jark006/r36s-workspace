r36s_program(r36s-lunar-relay TITLE "月面中继站" MODE gles PORTS
  SOURCES src/main.cpp src/game.cpp src/site.cpp src/scene.cpp src/hud.cpp src/audio.cpp src/selftest.cpp
  LIBRARIES r36s-vulkan r36s-font
  ASSETS assets/relay.vert.spv assets/relay.frag.spv assets/music.wav)

r36s_vulkan_test_environment(r36s-lunar-relay)

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
  set_tests_properties(r36s-lunar-relay PROPERTIES TIMEOUT 180)
endif()
