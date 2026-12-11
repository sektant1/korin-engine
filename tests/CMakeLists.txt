# Unit tests: one executable, self-registering tests (tests/test.h).
korin_add_executable(korin_tests
    SOURCES
        test_main.cpp
        core/build_config_test.cpp
    LINKS korin_engine)

target_include_directories(korin_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_test(NAME korin_tests COMMAND korin_tests)
