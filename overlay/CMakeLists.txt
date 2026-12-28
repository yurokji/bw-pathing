if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.10)
  project(PathOverlay LANGUAGES CXX)
endif()

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(PathOverlayTests
  play_commands.cpp
  tests/test_play_commands.cpp
  tests/test_play_input.cpp
  tests/test_play_path.cpp
  tests/test_play_ttf.cpp
  tests/test_play_scenario.cpp
  tests/test_follow_mode.cpp
  tests/test_follow_reach.cpp
  tests/test_play_mirror.cpp
  tests/test_flow.cpp
)

target_include_directories(PathOverlayTests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../openbw/ui
)

if (WIN32)
  target_link_libraries(PathOverlayTests gdi32)
endif()

if(MSVC)
  target_compile_options(PathOverlayTests PRIVATE /W4)
else()
  target_compile_options(PathOverlayTests PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME PathOverlayTests COMMAND PathOverlayTests)

# Headless comparison of the two follow modes on scripted orders. Runs the
# engine without BWAPI or a window; needs the game's MPQ files and maps at
# run time (see overlay/README.md).
add_executable(flowbench
  bench/flowbench.cpp
)
set_target_properties(flowbench PROPERTIES CXX_STANDARD 17)
target_include_directories(flowbench PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../openbw
)
target_compile_definitions(flowbench PRIVATE BW_PATHING_PLAY_UI)
if (WIN32)
  target_link_libraries(flowbench ws2_32 mswsock)
endif()
if(NOT MSVC)
  target_compile_options(flowbench PRIVATE -O2)
endif()

# Scarabs fired at a worker, for overlay/video3. Not part of the normal build:
# ninja scarabbench
add_executable(scarabbench EXCLUDE_FROM_ALL bench/scarabbench.cpp)
set_target_properties(scarabbench PROPERTIES CXX_STANDARD 17)
target_include_directories(scarabbench PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../openbw
)
target_compile_definitions(scarabbench PRIVATE BW_PATHING_PLAY_UI)
if (WIN32)
  target_link_libraries(scarabbench ws2_32 mswsock)
endif()
if(NOT MSVC)
  target_compile_options(scarabbench PRIVATE -O2)
endif()

# flowbench that also writes the game's own pictures of a run (FLOWSHOT=<dir>),
# for overlay/video. Not part of the normal build: ninja flowshot
if (TARGET openbw_ui)
  add_executable(flowshot EXCLUDE_FROM_ALL bench/flowbench.cpp play_commands.cpp)
  set_target_properties(flowshot PROPERTIES CXX_STANDARD 17)
  target_include_directories(flowshot PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../openbw
    ${CMAKE_CURRENT_SOURCE_DIR}/../openbw/ui
  )
  target_compile_definitions(flowshot PRIVATE BW_PATHING_PLAY_UI FLOWSHOT)
  target_link_libraries(flowshot openbw_ui)
  if (WIN32)
    target_link_libraries(flowshot ws2_32 mswsock gdi32)
  endif()
  if(NOT MSVC)
    target_compile_options(flowshot PRIVATE -O2)
  endif()
endif()

if (TARGET BWAPILIB)
  set(CMAKE_SHARED_LIBRARY_PREFIX "")
  add_library(PathOverlay SHARED
    PathOverlay.cpp
    Dll.cpp
  )
  target_include_directories(PathOverlay PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../bwapi/bwapi/include
  )
  target_link_libraries(PathOverlay BWAPILIB)
  if(MSVC)
    target_compile_options(PathOverlay PRIVATE /W4)
  else()
    target_compile_options(PathOverlay PRIVATE -Wall -Wextra)
  endif()
  # Repo-root runtime. Relative so the project is not tied to C:\Users\yurok\dev.
  set(BWAPI_RUN_AI "${CMAKE_CURRENT_SOURCE_DIR}/../bwapi-run/bwapi-data/AI")
  if (EXISTS "${BWAPI_RUN_AI}")
    add_custom_command(TARGET PathOverlay POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:PathOverlay>
        "${BWAPI_RUN_AI}/$<TARGET_FILE_NAME:PathOverlay>"
    )
  endif()
endif()
