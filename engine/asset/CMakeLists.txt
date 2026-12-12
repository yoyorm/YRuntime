add_library(yr_asset_thirdparty STATIC
    ${PROJECT_SOURCE_DIR}/third_party/tinygltf/tinygltf_impl.cpp
    ${PROJECT_SOURCE_DIR}/third_party/stb/stb_image_impl.cpp)
# 第三方代码链接 yr_base_flags（继承 C++20 与 Sanitizer 插桩），跳过 yr_build_flags 警告集，
# 并在 Debug 下开启 -O2 避免 PNG/glTF 解码退化成 -O0 慢路径。
target_link_libraries(yr_asset_thirdparty PRIVATE yr_base_flags)
target_compile_options(yr_asset_thirdparty PRIVATE $<$<CONFIG:Debug>:-O2>)
target_include_directories(yr_asset_thirdparty SYSTEM PRIVATE
    ${PROJECT_SOURCE_DIR}/third_party/tinygltf
    ${PROJECT_SOURCE_DIR}/third_party/stb)

add_library(yr_asset
    src/asset_uid.cpp
    src/resource.cpp
    src/asset_database.cpp
    src/gltf_loader.cpp
    src/disk_file_access.cpp
    src/memory_file_access.cpp
    src/throttled_file_access.cpp
    src/async_loader.cpp
    src/job_load_backend.cpp
    src/texture_loader.cpp)
add_library(yr::asset ALIAS yr_asset)

target_include_directories(yr_asset PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# 资源类型是数据载体：RefCounted 来自 object，MeshVertex 的 Vec3 来自 math。
# glTF/图像实现是 PRIVATE：公共头不暴露第三方库。
target_link_libraries(yr_asset PUBLIC yr::object yr::math yr::job PRIVATE yr_asset_thirdparty)
target_include_directories(yr_asset SYSTEM PRIVATE
    ${PROJECT_SOURCE_DIR}/third_party/tinygltf
    ${PROJECT_SOURCE_DIR}/third_party/stb)
