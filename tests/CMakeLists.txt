add_executable(system_watch_tests test_main.cpp)
target_compile_definitions(system_watch_tests PRIVATE SYSTEM_WATCH_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(system_watch_tests
    PRIVATE
        system_watch_core
        system_watch_warnings
        GTest::gtest
        GTest::gtest_main
)
include(GoogleTest)
gtest_discover_tests(system_watch_tests)
