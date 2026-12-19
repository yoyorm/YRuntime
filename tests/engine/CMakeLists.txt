add_executable(YrTests_engine
    test_engine.cpp
    test_main_loop.cpp
    test_render_extract.cpp
    test_frame_stats.cpp)

target_link_libraries(YrTests_engine PRIVATE
    yr::engine
    yr_test_support
    yr::asset
    yr::render_null
    Catch2::Catch2WithMain)

target_compile_definitions(YrTests_engine PRIVATE
    YR_TEST_ASSET_ROOT="${PROJECT_SOURCE_DIR}/assets"
    YR_TEST_FIXTURE_ROOT="${PROJECT_SOURCE_DIR}/tests/asset/fixtures")

add_test(NAME YrTests_engine COMMAND YrTests_engine)