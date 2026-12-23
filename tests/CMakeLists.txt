add_library(rb_test_main STATIC test_main.cpp)
target_include_directories(rb_test_main PUBLIC "${doctest_SOURCE_DIR}")
target_link_libraries(rb_test_main PUBLIC rb_formats)
target_compile_definitions(rb_test_main PUBLIC "RB_GAME_DIR=\"${RB_GAME_DIR}\"")

# Ohne Spieldaten lauffaehig
add_executable(tests_synthetic test_formats.cpp)
target_link_libraries(tests_synthetic PRIVATE rb_test_main rb_audio)
add_test(NAME synthetisch COMMAND tests_synthetic)

# Pruefwerte an den Originaldaten; ohne Spieldaten "Skipped" statt gruen
add_executable(tests_gamedata test_gamedata.cpp)
target_link_libraries(tests_gamedata PRIVATE rb_test_main rb_render rb_audio)
add_test(NAME originaldaten COMMAND tests_gamedata)
set_tests_properties(originaldaten PROPERTIES SKIP_RETURN_CODE 77)

add_executable(tests_ui test_ui.cpp)
# SDL nur zum Lesen der Referenz-Screenshots (SDL_LoadPNG behaelt die Farbindizes)
target_link_libraries(tests_ui PRIVATE rb_test_main rb_ui SDL3::SDL3-static)
target_compile_definitions(tests_ui PRIVATE "RB_REFERENCE_DIR=\"${CMAKE_SOURCE_DIR}/referenz\""
  "RB_MODEL_DIR=\"${CMAKE_SOURCE_DIR}/modelle\"")
add_test(NAME oberflaeche COMMAND tests_ui)
set_tests_properties(oberflaeche PROPERTIES SKIP_RETURN_CODE 77)
