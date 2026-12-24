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
  src/formats/aces.cpp
  src/formats/fighters.cpp
  src/formats/font.cpp
  src/formats/image.cpp
  src/formats/model.cpp
  src/formats/rbm.cpp
  src/formats/sound.cpp
  src/formats/world.cpp
  src/formats/png.cpp)
target_link_libraries(rb_formats PUBLIC rb_options)

add_library(rb_render STATIC
  src/render/framebuffer.cpp
  src/render/menustyle.cpp
  src/render/mesh.cpp
  src/render/raster.cpp
  src/render/textured.cpp)
target_link_libraries(rb_render PUBLIC rb_formats)

# Klangsynthese, ohne SDL
add_library(rb_audio STATIC
  src/audio/enginesound.cpp
  src/audio/opl2.cpp)
target_link_libraries(rb_audio PUBLIC rb_formats)

# Bildschirme und Befehle, noch ohne SDL
add_library(rb_ui STATIC
  src/app/aces.cpp
  src/app/airplanes.cpp
  src/app/cockpit.cpp
  src/app/commands.cpp
  src/app/config.cpp
  src/app/graphics.cpp
  src/app/imageviewer.cpp
  src/app/joystick.cpp
  src/app/menu.cpp
  src/app/modelviewer.cpp
  src/app/motion.cpp
  src/app/ui.cpp)
target_link_libraries(rb_ui PUBLIC rb_render rb_audio)
target_compile_definitions(rb_ui PRIVATE "RB_GAME_DIR=\"${RB_GAME_DIR}\"")

include(FetchContent)
set(FETCHCONTENT_QUIET ON)
FetchContent_Declare(doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG v2.5.3
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL)
FetchContent_Declare(SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.4.22
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_LIBC ON CACHE BOOL "" FORCE)
set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(doctest SDL3)

add_executable(redbaron WIN32 src/app/main.cpp)
target_link_libraries(redbaron PRIVATE rb_ui SDL3::SDL3-static)
# Vorlage der Einstellungen neben die EXE legen, vorhandene nicht ueberschreiben
add_custom_command(TARGET redbaron POST_BUILD
  COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}/config/redbaron.ini
          -DDST=$<TARGET_FILE_DIR:redbaron>/redbaron.ini -P ${CMAKE_SOURCE_DIR}/tools/copy_if_missing.cmake)

# Texturierte Flugzeugmodelle (eigene Dateien, keine Originaldaten) neben die EXE legen
file(GLOB RB_MODELS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/modelle/*.rbm")
add_custom_target(rb_modelle ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:redbaron>/modelle
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RB_MODELS} $<TARGET_FILE_DIR:redbaron>/modelle)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
