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
  tests/test_follow.cpp
  tests/test_follow_bind.cpp
  tests/test_follow_original.cpp
  tests/test_follow_reach.cpp
  tests/test_navmesh.cpp
  tests/test_slot_assigner.cpp
  tests/test_compare_planner.cpp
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

add_executable(FollowPerfTests
  tests/test_follow_perf.cpp
)
target_include_directories(FollowPerfTests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
)
if(MSVC)
  target_compile_options(FollowPerfTests PRIVATE /W4)
else()
  target_compile_options(FollowPerfTests PRIVATE -Wall -Wextra)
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
