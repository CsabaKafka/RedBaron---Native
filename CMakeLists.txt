cmake_minimum_required(VERSION 3.25)
project(RedBaronNative VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Statische MSVC-Laufzeit: eine einzelne EXE ohne Zusatzinstallation.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(RB_GAME_DIR "F:/Red Baron - Neu" CACHE STRING "Ordner der Originaldateien (wird nur gelesen)")

add_library(rb_options INTERFACE)
target_include_directories(rb_options INTERFACE "${CMAKE_SOURCE_DIR}/src")
if(MSVC)
  target_compile_options(rb_options INTERFACE /W4 /permissive- /utf-8)
  target_compile_definitions(rb_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

add_library(rb_formats STATIC
  src/formats/archive.cpp
  src/formats/bytes.cpp
  src/formats/chunk.cpp
  src/formats/font.cpp
  src/formats/image.cpp
  src/formats/model.cpp
  src/formats/png.cpp)
target_link_libraries(rb_formats PUBLIC rb_options)

include(FetchContent)
set(FETCHCONTENT_QUIET ON)
FetchContent_Declare(doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG v2.5.3
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL)
set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(doctest)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
