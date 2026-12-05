# P0-00 · 彻底剥离冗余玩法与 `SceneTree` 跨层后门

> **状态**：进行中
> **阶段**：Phase 1 · 架构瘦身（ADR D36）
> **最近更新**：2026-12-04
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-00`、`doc/06-decisions.md` D36

---

## 1. 推进方向与要解决的问题

原 M11（旧 D35）为了做“AI 写 `pacman.scn`”引入了 1605 行 `engine/gameplay/` 节点与一套跨层后门。这批代码既不符合目标求职方向（引擎运行时 / 资产管线 / C++ 客户端底层），又在核心层埋下了架构异味与低质量热路径：

1. **依赖边界破洞**：`tools/check_deps.py:44` 与 `engine/scene/CMakeLists.txt` 均禁止 `scene` 依赖 `input`，但 `engine/scene/include/yr/scene/scene_tree.h:12-14,57-58,83` 通过前向声明 `yr::input::InputState` 持有裸指针 `inputState_`，由 `MainLoop::setInputSystem`（`engine/engine/src/main_loop.cpp:21-28`）暗中灌入，纯粹只为服务 `gameplay` 节点；
2. **高危劣质代码污染评审面**：`BoxCollider::onUpdate`（`engine/gameplay/src/box_collider.cpp:76-118`）存在遍历失效 UAF 与每帧 `O(T·N)` 全树 `dynamic_cast` 扫描；`MoveMotor` 存在非连续步长帧率相关与旋转父节点碰撞错位；
3. **Sponza 演示依赖绑定**：当前 `assets/scenes/sponza_lighting.scn` 借用了 `InputAxis` / `FlyMotor` / `MouseLook` / `SunSweep` 来驱动 Sponza 自由漫游和太阳扫动，且 `yr::render::Key` 与 `GlfwInputSource::keyCode`（`apps/render_demo/src/glfw_input_source.cpp:14-43`）本身漏映了 `Q` / `E` 键（日志却提示 `Q/E 升降`）。

**本卡明确不做**：
- 不在本卡里重做 `PlatformWindow` 窗口解耦（留给 `P0-06`）；
- 不修改 `engine/input/` 与 `engine/event/` 内部架构（分配优化留给 `P1-B1`）；
- 不新增任何新渲染特性或太阳扫动动画特效。

---

## 2. 涉及的真实代码清点

### 待移除项
- `engine/gameplay/` 整个目录与 `CMakeLists.txt:40` 的 `add_subdirectory(engine/gameplay)`
- `tests/gameplay/` 整个目录与 `tests/CMakeLists.txt:32` 的 `add_subdirectory(gameplay)`
- `assets/scenes/pacman.scn`
- `tools/check_deps.py:41,59,77` 中 `gameplay` 的层定义与映射
- `engine/scene/include/yr/scene/scene_tree.h:12-14,55-58,82-83`（`yr::input::InputState` 前向声明、`setInputState`/`inputState`/`inputState_`）
- `engine/engine/src/main_loop.cpp:21-28` 中对 `sceneTree_.setInputState(...)` 的绑定与清空
- `tests/engine/test_main_loop.cpp:241-264` 中针对 `tree.inputState()` 的旧断言
- `apps/runtime_headless/CMakeLists.txt:8` 与 `apps/runtime_headless/main.cpp:21,109` 中对 `yr::gameplay` 的依赖与注册
- `apps/render_demo/CMakeLists.txt:11` 与 `apps/render_demo/src/main.cpp:30,738` 中对 `yr::gameplay` 的依赖与注册

### 待迁移/适配项
- `assets/scenes/sponza_lighting.scn`：剥离 `InputAxis`/`FlyMotor`/`MouseLook`/`SunSweep` 及 `[connection]`，只保留纯 `CameraNode` 与 `LightNode` 声明；
- `apps/render_demo/src/main.cpp`：在 demo 侧承接 Sponza 自由相机漫游控制（右键锁定鼠标 / Esc 释放 / WASD + Q/E 移动 / 鼠标视角）；
- `engine/render/vulkan/include/yr/render/vk/vulkan_backend.h`、`engine/render/vulkan/src/vulkan_backend.cpp`、`apps/render_demo/src/glfw_input_source.cpp`：补齐 `Q`/`E` 键映射（修复现存控制说明与实现不一致的问题）。

---

## 3. 架构讨论问题清单（开工前由你拍板）

1. **Sponza 漫游相机放哪一层、怎么消费输入？**
   - 是直接做成 `apps/render_demo` 内部的一个轻量 `FreeCameraController`（每帧在 demo 循环里读 `InputSystem::state()` 更新 `CameraNode` 的位置与 yaw/pitch），还是改成改 `CameraPod` 而不碰 `SceneTree` 里的 `CameraNode`？两者对 `DemoLoop::extractRender()` 和 `--camera` 覆盖行为有什么影响？
2. **太阳方向光还要不要动态扫动？**
   - `sponza_lighting.scn` 里原先靠 `SunSweep` 让太阳绕圈移动；剥离 `gameplay` 后，是直接改成固定太阳方向（性能评测更确定、可复现，且还能省掉 `DemoLoop::extractRender` 每帧 `findDirectionalLight` 全树 `dynamic_cast` 扫描），还是留一个可选开关？
3. **`MainLoop` 是否还需要保留 `setInputSystem()`？**
   - 去掉 `SceneTree::inputState_` 之后，`MainLoop::pollInput()` 仍然需要调用 `inputSystem_->beginFrame()` 来驱动阶段 1 输入泵。确认 `MainLoop` 保持对 `InputSystem*` 的非拥有引用，而 `SceneTree` 彻底不知晓输入的存在。

---

## 4. 人机分工与执行步序

- **你负责**：拍板 §3 的 3 个问题；亲手编写 `apps/render_demo` 的轻量自由相机控制逻辑并检查 `SceneTree` / `MainLoop` 依赖清理后的头文件边界。
- **AI 负责**：批量清理 CMake / `check_deps.py` / `tests/engine/test_main_loop.cpp` / `runtime_headless` 残留引用；补齐 `Q`/`E` 键枚举映射与 `sponza_lighting.scn` 精简；核验全量构建与门禁。

---

## 5. 验收标准

- [ ] `git grep -n "gameplay\|inputState"` 在 `engine/`、`apps/`、`tests/`、`tools/`、`CMakeLists.txt` 中无残留（`apps/render_demo` 局部读取 `input.state()` 除外）；
- [ ] `engine/scene` 彻底零 `yr::input` 前向声明与引用；
- [ ] `cmake --build --preset debug && ctest --preset debug` 全绿；
- [ ] `cmake --build --preset asan && ctest --preset asan` 全绿；
- [ ] `cmake --build --preset debug-vk && ctest --test-dir build/debug-vk` 全绿；
- [ ] `./tools/check_format.sh && python3 tools/check_deps.py -v && git diff --check` 全绿；
- [ ] 用 `yr_render_demo` 加载 ToyCar 及 `sponza_lighting.scn`（若本地有 Sponza 资产）验证自由相机 WASD + Q/E + 鼠标视角正常、无 validation error。

---

## 6. 已确定的架构结论（讨论后填入）

1. **相机分层与控制**：Host（`apps/render_demo`）统一维护值语义相机状态（`FreeCamera`），`CameraNode` 仅作 `.scn` 可序列化的初始场景配置数据，运行期不再被 `DemoLoop` 持裸指针或回写；统一仅在鼠标捕获（`cursorCaptured() == true`）后启用视角旋转与 WASD + Q/E 移动，并在切换捕获当帧丢弃残留鼠标增量防止镜头跳变；移动速度先保留为可调字段与固定默认值（留待 `P1-A4` ImGui 诊断浮层接滑块调节）；`CameraPod` 构建接收外部 `aspect` 参数（对齐 `P0-06` 动态窗口尺寸），并在构造期缓存按键 `StringId`（对齐 `P1-B` 稳态 0 堆分配）。
2. **太阳方向光与阴影**：移除 `DemoLoop::followSun_` 每帧全树 `dynamic_cast` 重算；启动时一次性查找场景中的方向光 `LightNode`，仅当场景中存在方向光 `LightNode` 时启用并计算固定方向光阴影（无方向光的 `.scn` 不硬开阴影），确保 `P0-07` 与 `P1-A4` 性能评测确定可复现。
3. **`MainLoop::setInputSystem()` 边界**：保留 `MainLoop::setInputSystem()` 仅用于帧阶段 1 `pollInput()` 驱动 `InputSystem::beginFrame()`；`SceneTree` 彻底不知晓输入的存在。
