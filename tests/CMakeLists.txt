# Tests will be added as they are created

add_executable(test_log common/test_log.cpp)
target_link_libraries(test_log PRIVATE aethernx_common GTest::gtest GTest::gtest_main)
add_test(NAME test_log COMMAND test_log)
