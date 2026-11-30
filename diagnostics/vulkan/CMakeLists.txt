r36s_program(r36s-vulkan-test TITLE "R36S Vulkan Test" MODE gles
  SOURCES src/main.cpp
  LIBRARIES r36s-vulkan
  ASSETS assets/triangle.vert.spv assets/triangle.frag.spv)

r36s_vulkan_test_environment(r36s-vulkan-test)
