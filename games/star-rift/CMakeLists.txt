r36s_program(r36s-star-rift TITLE "星舰突击" MODE gles PORTS
  SOURCES src/main.cpp src/game.cpp src/scene.cpp
  LIBRARIES r36s-runtime
  ASSETS "${R36S_MENU_FONT}" assets/music.wav)
