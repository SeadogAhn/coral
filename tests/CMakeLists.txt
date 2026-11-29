add_executable(coral_tests
    test_main.cpp
    test_core_types.cpp
    test_utility_data.cpp
    test_concurrency.cpp
    test_system_io.cpp
    test_network_db.cpp
)

target_link_libraries(coral_tests PRIVATE coral::coral)
coral_apply_compiler_options(coral_tests)

add_test(NAME coral.core_and_types   COMMAND coral_tests core_types)
add_test(NAME coral.utility_and_data COMMAND coral_tests utility_data)
add_test(NAME coral.concurrency      COMMAND coral_tests concurrency)
add_test(NAME coral.system_and_io    COMMAND coral_tests system_io)
add_test(NAME coral.network_and_pool COMMAND coral_tests network_db)
