include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

# Only populate these archives. Their headers and libraries are exported below.
FetchContent_Declare(r36s_stb
  URL https://codeload.github.com/nothings/stb/tar.gz/6b5799bae8a1fe3792691ef4b72ae26434c3e799
  URL_HASH SHA256=87e9ecd2d2e0cb8fa35bf5a93ea6ca3999595ea4f0a4738ed1aac0a34cbd4da9
  SOURCE_SUBDIR unused)
FetchContent_Declare(r36s_cgltf
  URL https://codeload.github.com/jkuhlmann/cgltf/tar.gz/refs/tags/v1.15
  URL_HASH SHA256=84e352092e5cd6aab7f66de62ddb66beb5e6f18d412ca9d12950d7a55bfef25a
  SOURCE_SUBDIR unused)
FetchContent_Declare(r36s_pl_mpeg
  URL https://codeload.github.com/phoboslab/pl_mpeg/tar.gz/c871f2be022ece7ef4f64230b4fb8e1fb9eb6023
  URL_HASH SHA256=7caee5a96118afde256146556f3f207b41d85b8c4f55fa5fb6b4759b06470fd1
  SOURCE_SUBDIR unused)
FetchContent_Declare(r36s_glm
  URL https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/1.0.3
  URL_HASH SHA256=6775e47231a446fd086d660ecc18bcd076531cfedd912fbd66e576b118607001
  SOURCE_SUBDIR unused)
FetchContent_Declare(r36s_eigen
  URL https://gitlab.com/libeigen/eigen/-/archive/5.0.1/eigen-5.0.1.tar.gz
  URL_HASH SHA256=e9c326dc8c05cd1e044c71f30f1b2e34a6161a3b6ecf445d56b53ff1669e3dec
  SOURCE_SUBDIR unused)
FetchContent_Declare(abseil
  URL https://codeload.github.com/abseil/abseil-cpp/tar.gz/refs/tags/20260107.1
  URL_HASH SHA256=4314e2a7cbac89cac25a2f2322870f343d81579756ceff7f431803c2c9090195
  SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(r36s_stb r36s_cgltf r36s_pl_mpeg r36s_glm r36s_eigen abseil)

set(ABSL_BUILD_TESTING OFF)
set(ABSL_ENABLE_INSTALL OFF)
set(ABSL_PROPAGATE_CXX_STD ON)
set(ABSL_USE_SYSTEM_INCLUDES ON)
add_subdirectory("${abseil_SOURCE_DIR}" "${abseil_BINARY_DIR}" EXCLUDE_FROM_ALL)

foreach(library IN ITEMS stb cgltf pl_mpeg glm eigen)
  set(source_dir "${r36s_${library}_SOURCE_DIR}")
  if(library MATCHES "^(stb|cgltf|pl_mpeg)$")
    add_library(r36s-${library} STATIC "${library}.cpp")
    target_include_directories(r36s-${library} SYSTEM PUBLIC "${source_dir}")
  else()
    add_library(r36s-${library} INTERFACE)
    target_include_directories(r36s-${library} SYSTEM INTERFACE "${source_dir}")
  endif()
  add_library(r36s::${library} ALIAS r36s-${library})
endforeach()
target_link_libraries(r36s-pl_mpeg PUBLIC m)
target_link_libraries(r36s-stb PUBLIC m)

set(R36S_OPENCV_MOBILE_ROOT "" CACHE PATH "Unpacked OpenCV Mobile 5.1.0 SDK for the target architecture")
if(R36S_OPENCV_MOBILE_ROOT)
  set(opencv_root "${R36S_OPENCV_MOBILE_ROOT}")
else()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(opencv_platform debian-bookworm-aarch64)
    set(opencv_sha a6c64eb61b04b41f49c4ef42a4ec37ad70c8fcb1f594eeee33c4bf1e01061da1)
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$")
    set(opencv_platform ubuntu-2204)
    set(opencv_sha 6eb245167dc160943064dcfddd9faf858e64e092545e9d7728e863c603e2c1c7)
  else()
    message(FATAL_ERROR "Set R36S_OPENCV_MOBILE_ROOT to an SDK for ${CMAKE_SYSTEM_NAME}/${CMAKE_SYSTEM_PROCESSOR}")
  endif()
  FetchContent_Declare(r36s_opencv_mobile
    URL "https://github.com/nihui/opencv-mobile/releases/download/v38/opencv-mobile-5.1.0-${opencv_platform}.zip"
    URL_HASH "SHA256=${opencv_sha}"
    SOURCE_SUBDIR unused)
  FetchContent_MakeAvailable(r36s_opencv_mobile)
  set(opencv_root "${r36s_opencv_mobile_SOURCE_DIR}")
endif()

# OpenCV's config exports its static libraries and transitive dependencies.
set(OpenCV_DIR "${opencv_root}/lib/cmake/opencv5")
find_package(OpenCV 5.1.0 EXACT CONFIG REQUIRED COMPONENTS imgproc
  PATHS "${OpenCV_DIR}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(TARGET OpenMP::OpenMP_CXX)
  set_property(TARGET OpenMP::OpenMP_CXX PROPERTY IMPORTED_GLOBAL TRUE)
endif()
get_property(imported_targets DIRECTORY PROPERTY IMPORTED_TARGETS)
foreach(library IN LISTS imported_targets)
  set_property(TARGET "${library}" PROPERTY IMPORTED_GLOBAL TRUE)
endforeach()
add_library(r36s-opencv INTERFACE)
target_link_libraries(r36s-opencv INTERFACE opencv_imgproc)
add_library(r36s::opencv ALIAS r36s-opencv)

file(GLOB opencv_notices "${opencv_root}/share/licenses/opencv5/*")
set(notices "${CMAKE_CURRENT_BINARY_DIR}/THIRD_PARTY_NOTICES.txt")
file(WRITE "${notices}" "pl_mpeg — MIT, Dominic Szablewski
https://github.com/phoboslab/pl_mpeg
")
foreach(license IN ITEMS
    "${CMAKE_CURRENT_SOURCE_DIR}/OpenCV-LICENSE.txt"
    ${opencv_notices}
    "${r36s_stb_SOURCE_DIR}/LICENSE"
    "${r36s_glm_SOURCE_DIR}/copying.txt"
    "${r36s_cgltf_SOURCE_DIR}/LICENSE"
    "${r36s_eigen_SOURCE_DIR}/COPYING.MPL2"
    "${r36s_eigen_SOURCE_DIR}/COPYING.BSD"
    "${r36s_eigen_SOURCE_DIR}/COPYING.MINPACK"
    "${r36s_eigen_SOURCE_DIR}/COPYING.APACHE"
    "${abseil_SOURCE_DIR}/LICENSE")
  file(READ "${license}" license_text)
  get_filename_component(license_name "${license}" NAME)
  file(APPEND "${notices}" "\n${license_name}\n${license_text}\n")
endforeach()
set(R36S_THIRD_PARTY_NOTICES "${notices}" PARENT_SCOPE)
