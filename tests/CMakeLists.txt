add_library(rb_test_main STATIC test_main.cpp)
target_include_directories(rb_test_main PUBLIC "${doctest_SOURCE_DIR}")
target_link_libraries(rb_test_main PUBLIC rb_formats)
target_compile_definitions(rb_test_main PUBLIC "RB_GAME_DIR=\"${RB_GAME_DIR}\"")

# Runs without game data
add_executable(tests_synthetic test_formats.cpp)
target_link_libraries(tests_synthetic PRIVATE rb_test_main rb_audio)
add_test(NAME synthetic COMMAND tests_synthetic)

# Check values for the original data; without game data "Skipped" instead of green
add_executable(tests_gamedata test_gamedata.cpp)
target_link_libraries(tests_gamedata PRIVATE rb_test_main rb_render rb_audio)
add_test(NAME gamedata COMMAND tests_gamedata)
set_tests_properties(gamedata PROPERTIES SKIP_RETURN_CODE 77)

add_executable(tests_ui test_ui.cpp)
# SDL only for reading the reference screenshots (SDL_LoadPNG keeps the color indices)
target_link_libraries(tests_ui PRIVATE rb_test_main rb_ui SDL3::SDL3-static)
target_compile_definitions(tests_ui PRIVATE "RB_REFERENCE_DIR=\"${CMAKE_SOURCE_DIR}/referenz\""
  "RB_MODEL_DIR=\"${CMAKE_SOURCE_DIR}/models\"")
add_test(NAME ui COMMAND tests_ui)
set_tests_properties(ui PROPERTIES SKIP_RETURN_CODE 77)
