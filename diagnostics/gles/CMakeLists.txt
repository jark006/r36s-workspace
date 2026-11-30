r36s_program(r36s-gles-test TITLE "R36S GLES Test" MODE gles
  SOURCES src/main.cpp src/scene.cpp src/probe.cpp src/pipeline.cpp
  LIBRARIES r36s-runtime r36s-font
  ASSETS assets/font.bin)
