# doctest; one <module>_test.cpp per module (picked up automatically). Tests named "... [net]" reach real
# services; run without them: skinny_tests -tce="*[net]*"
file(GLOB SKINNY_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
add_executable(skinny_tests ${SKINNY_TEST_SOURCES})
target_link_libraries(skinny_tests PRIVATE skinny_cli skinny_tui doctest::doctest)
target_compile_definitions(skinny_tests PRIVATE SKINNY_TESTDATA="${CMAKE_CURRENT_SOURCE_DIR}/testdata")
add_test(NAME skinny_tests COMMAND skinny_tests)
