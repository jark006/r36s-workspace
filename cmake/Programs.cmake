function(r36s_compile target)
  target_compile_definitions(${target} PRIVATE _POSIX_C_SOURCE=200809L)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  if(R36S_WARNINGS_AS_ERRORS)
    target_compile_options(${target} PRIVATE -Werror)
  endif()
  if(CMAKE_CROSSCOMPILING)
    target_compile_definitions(${target} PRIVATE R36S_TARGET=1)
  endif()
  if(R36S_SANITIZE)
    target_compile_options(${target} PRIVATE -fsanitize=address,undefined
      -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie)
    target_link_options(${target} PRIVATE -fsanitize=address,undefined -no-pie)
  endif()
endfunction()

function(r36s_program name)
  cmake_parse_arguments(APP "PORTS" "TITLE;MODE" "SOURCES;LIBRARIES;ASSETS" ${ARGN})
  if(NOT APP_MODE MATCHES "^(gles|software|audio)$" OR NOT APP_TITLE OR APP_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "${name} requires TITLE, MODE and SOURCES")
  endif()
  add_executable(${name} ${APP_SOURCES})
  r36s_compile(${name})
  target_link_options(${name} PRIVATE "$<$<CONFIG:Release>:-s>")
  target_link_libraries(${name} PRIVATE SDL2::SDL2 m ${APP_LIBRARIES})
  set(output "${CMAKE_BINARY_DIR}/bin/${name}")
  set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${output}")
  foreach(asset IN LISTS APP_ASSETS)
    get_filename_component(filename "${asset}" NAME)
    configure_file("${asset}" "${output}/${filename}" COPYONLY)
  endforeach()
  set(R36S_PROGRAM "${name}")
  configure_file("${PROJECT_SOURCE_DIR}/platform/r36s/run.sh.in" "${output}/run.sh" @ONLY)
  if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME ${name} COMMAND ${name} --self-test)
    set_tests_properties(${name} PROPERTIES TIMEOUT 15 WORKING_DIRECTORY "${output}")
  endif()
  install(TARGETS ${name} RUNTIME DESTINATION "${name}" COMPONENT "${name}")
  install(FILES ${APP_ASSETS} DESTINATION "${name}" COMPONENT "${name}")
  install(PROGRAMS "${output}/run.sh" DESTINATION "${name}" COMPONENT "${name}")
  file(APPEND "${CMAKE_BINARY_DIR}/CMakeFiles/r36s-programs.tsv"
    "${name}\t${APP_MODE}\t${APP_TITLE}\t${APP_PORTS}\n")
endfunction()

function(r36s_vulkan_test_environment name)
  if(R36S_SANITIZE AND TEST ${name})
    # Desktop Vulkan drivers keep command-pool allocations alive after vkDestroyInstance;
    # they are not owned by the program, so leak checking only reports driver noise.
    set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
    find_file(R36S_VULKAN_LAVAPIPE_MANIFEST
      NAMES lvp_icd.json "lvp_icd.${CMAKE_SYSTEM_PROCESSOR}.json"
      PATHS /etc/vulkan/icd.d /usr/local/share/vulkan/icd.d /usr/share/vulkan/icd.d)
    if(R36S_VULKAN_LAVAPIPE_MANIFEST)
      # Keep Lavapipe's process-lifetime globals reachable during LeakSanitizer's exit check.
      set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT
        "VK_DRIVER_FILES=${R36S_VULKAN_LAVAPIPE_MANIFEST}"
        "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1")
    endif()
  endif()
endfunction()

file(WRITE "${CMAKE_BINARY_DIR}/CMakeFiles/r36s-programs.tsv" "")
