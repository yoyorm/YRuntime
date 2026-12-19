add_executable(YrTests_input
    test_input_router.cpp
    test_input_state.cpp
    test_input_system.cpp)

target_link_libraries(YrTests_input PRIVATE
    yr::input
    yr_test_support
    Catch2::Catch2WithMain)

add_test(NAME YrTests_input COMMAND YrTests_input)
