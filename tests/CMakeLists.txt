add_library(rb_test_main STATIC test_main.cpp)
target_include_directories(rb_test_main PUBLIC "${doctest_SOURCE_DIR}")
target_link_libraries(rb_test_main PUBLIC rb_formats)
target_compile_definitions(rb_test_main PUBLIC "RB_GAME_DIR=\"${RB_GAME_DIR}\"")

# Ohne Spieldaten lauffaehig
add_executable(tests_synthetic test_formats.cpp)
target_link_libraries(tests_synthetic PRIVATE rb_test_main)
add_test(NAME synthetisch COMMAND tests_synthetic)

# Pruefwerte an den Originaldaten; ohne Spieldaten "Skipped" statt gruen
add_executable(tests_gamedata test_gamedata.cpp)
target_link_libraries(tests_gamedata PRIVATE rb_test_main)
add_test(NAME originaldaten COMMAND tests_gamedata)
set_tests_properties(originaldaten PROPERTIES SKIP_RETURN_CODE 77)
