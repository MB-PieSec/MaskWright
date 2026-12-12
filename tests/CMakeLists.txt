add_executable(test_config test_config.c)
target_link_libraries(test_config PRIVATE mw_common mw_hardening)
target_compile_definitions(test_config PRIVATE
    MW_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME config COMMAND test_config)

add_executable(test_mem test_mem.c)
target_link_libraries(test_mem PRIVATE mw_common mw_hardening)
add_test(NAME mem COMMAND test_mem)
