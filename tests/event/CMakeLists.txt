add_executable(YrTests_event
    test_event_bus.cpp)

target_link_libraries(YrTests_event PRIVATE
    yr::event
    Catch2::Catch2WithMain)

add_test(NAME YrTests_event COMMAND YrTests_event)