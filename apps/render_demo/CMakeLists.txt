add_executable(yr_render_demo
    src/main.cpp
    src/glfw_input_source.cpp
    src/free_camera.cpp)

# app 可以 include 任意 yr/ 层，但图形 API 头只留在 engine/render/vulkan/（tools/check_deps.py）。
target_link_libraries(yr_render_demo PRIVATE
    yr::render_vulkan
    yr::engine
    yr::asset
    yr::input
    yr::math
    yr::core)

target_compile_definitions(yr_render_demo PRIVATE "YR_ASSET_ROOT=\"${PROJECT_SOURCE_DIR}/assets\"")
