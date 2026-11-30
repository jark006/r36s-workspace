r36s_program(r36s-lunar-relay TITLE "月面中继站" MODE gles PORTS
  SOURCES src/main.cpp src/game.cpp src/scene.cpp src/hud.cpp
  LIBRARIES r36s-vulkan r36s-font
  ASSETS assets/relay-font.bin assets/relay.vert.spv assets/relay.frag.spv)

r36s_vulkan_test_environment(r36s-lunar-relay)
