add_executable(trackir_tests test_core.cpp)

target_link_libraries(trackir_tests PRIVATE trackir_core)

add_test(NAME trackir_tests COMMAND trackir_tests)
