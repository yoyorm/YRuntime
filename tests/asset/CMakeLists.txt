add_executable(YrTests_asset
    test_asset_uid.cpp
    test_resource.cpp
    test_asset_database.cpp
    test_asset_database_async.cpp
    test_gltf_loader.cpp
    test_texture_loader.cpp
    test_file_access.cpp
    test_async_loader.cpp
    test_job_load_backend.cpp
    test_async_decode.cpp)

target_include_directories(YrTests_asset PRIVATE
    ${PROJECT_SOURCE_DIR}/engine/asset/src)

target_link_libraries(YrTests_asset PRIVATE
    yr::asset
    yr_test_support
    Catch2::Catch2WithMain)

target_compile_definitions(YrTests_asset PRIVATE
    YR_TEST_ASSET_ROOT="${PROJECT_SOURCE_DIR}/assets"
    YR_TEST_FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_test(NAME YrTests_asset COMMAND YrTests_asset)
