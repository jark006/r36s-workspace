r36s_program(r36s-media-test TITLE "R36S Media Test" MODE software
  SOURCES src/main.cpp
  LIBRARIES r36s-runtime r36s::opencv r36s::stb r36s::glm r36s::cgltf
            r36s::pl_mpeg r36s::eigen absl::btree absl::strings
  ASSETS assets/test-pattern.mpg assets/test-tone.ogg assets/triangle.gltf
         "${R36S_THIRD_PARTY_NOTICES}")
