add_executable(YrTests_scene
    test_node.cpp
    test_scene_tree.cpp
    test_lifecycle.cpp
    test_propagation_guard.cpp
    test_queue_free.cpp
    test_process.cpp
    test_transform.cpp
    test_scene_format.cpp
    test_scene_nodes.cpp
    test_camera_node.cpp
    test_scene_reference.cpp
    test_signal.cpp)

target_link_libraries(YrTests_scene PRIVATE
    yr::scene
    yr_test_support
    Catch2::Catch2WithMain)

add_test(NAME YrTests_scene COMMAND YrTests_scene)
