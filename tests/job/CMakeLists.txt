add_executable(YrTests_job
    test_mt_queue.cpp
    test_job_system.cpp
    test_task_handle.cpp
    test_wait_help.cpp
    test_job_deps.cpp
    test_parallel_for.cpp
    test_job_stats.cpp)

target_link_libraries(YrTests_job PRIVATE
    yr::job
    Catch2::Catch2WithMain)

# close() 丢唤醒在测试里表现为挂住而不是断言失败（见 test_mt_queue.cpp 的
# "close wakes every waiting consumer"）。超时会把挂住转成可读的失败。
add_test(NAME YrTests_job COMMAND YrTests_job)
set_tests_properties(YrTests_job PROPERTIES TIMEOUT 30)