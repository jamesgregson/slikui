# tests/dist - builds dist/slikui.hpp the way a user would: two translation
# units including it, linked against a real GLFW so the GLFW backend and its
# system file chooser are compiled and linked, not just syntax-checked.
#
#   dist_native     the default: the native chooser is in
#   dist_no_native  SLIKUI_NO_NATIVE_FILE_DIALOGS: it (and <windows.h>) must
#                   stay out - dist_a.cpp fails to compile otherwise
#
# A separate project (CI's dist job), not part of the main build:
#   cmake -S tests/dist -B build-dist && cmake --build build-dist
#   ctest --test-dir build-dist
cmake_minimum_required(VERSION 3.20)
project(slikui_dist_check LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(glfw3 CONFIG REQUIRED)
enable_testing()

foreach(variant native no_native)
  add_executable(dist_${variant} dist_a.cpp dist_b.cpp)
  target_include_directories(dist_${variant} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../dist")
  # GLFW only: nothing else is linked, so the chooser's "nothing extra to
  # link" (COM, the Objective-C runtime) is checked too.
  target_link_libraries(dist_${variant} PRIVATE glfw)
  if(variant STREQUAL "no_native")
    target_compile_definitions(dist_${variant} PRIVATE SLIKUI_NO_NATIVE_FILE_DIALOGS)
  endif()
  add_test(NAME dist_${variant} COMMAND dist_${variant})
endforeach()
