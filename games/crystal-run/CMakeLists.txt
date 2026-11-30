r36s_program(r36s-crystal-run TITLE "水晶猎手" MODE gles PORTS
  SOURCES src/main.cpp src/game.cpp src/scene.cpp
  LIBRARIES r36s-runtime
  ASSETS "${R36S_MENU_FONT}" assets/music.wav)
