find_package(doctest REQUIRED CONFIG)

add_executable(mm6r_tests
    unit/main.cpp
    unit/core/test_log.cpp
    unit/core/test_random.cpp
    unit/core/test_result.cpp
    unit/core/test_vfs.cpp
    unit/data/test_binary_reader.cpp
)
target_link_libraries(mm6r_tests PRIVATE mm6r::options mm6r::core mm6r::data doctest::doctest)

add_test(NAME unit COMMAND mm6r_tests)
