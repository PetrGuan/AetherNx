# Tests will be added as they are created

add_executable(test_log common/test_log.cpp)
target_link_libraries(test_log PRIVATE aethernx_common GTest::gtest GTest::gtest_main)
add_test(NAME test_log COMMAND test_log)

add_executable(test_hardware_config core/hardware/test_hardware_config.cpp)
target_link_libraries(test_hardware_config PRIVATE aethernx_core GTest::gtest GTest::gtest_main)
add_test(NAME test_hardware_config COMMAND test_hardware_config)

add_executable(test_key_manager loader/test_key_manager.cpp)
target_link_libraries(test_key_manager PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_key_manager COMMAND test_key_manager)

add_executable(test_crypto loader/test_crypto.cpp)
target_link_libraries(test_crypto PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_crypto COMMAND test_crypto)

add_executable(test_pfs0 loader/test_pfs0.cpp)
target_link_libraries(test_pfs0 PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_pfs0 COMMAND test_pfs0)

add_executable(test_hfs0 loader/test_hfs0.cpp)
target_link_libraries(test_hfs0 PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_hfs0 COMMAND test_hfs0)

add_executable(test_nso loader/test_nso.cpp)
target_link_libraries(test_nso PRIVATE aethernx_loader GTest::gtest GTest::gtest_main)
add_test(NAME test_nso COMMAND test_nso)
