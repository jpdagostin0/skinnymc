# One doctest file per module; tests tagged [net] reach the real services.
add_executable(skinny_tests
    main_test.cpp
    core_test.cpp
)
target_link_libraries(skinny_tests PRIVATE skinny_cli skinny_tui doctest::doctest)
target_compile_definitions(skinny_tests PRIVATE SKINNY_TESTDATA="${CMAKE_CURRENT_SOURCE_DIR}/testdata")
add_test(NAME skinny_tests COMMAND skinny_tests)
