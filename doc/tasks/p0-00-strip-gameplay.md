# P0-00 · 彻底剥离冗余玩法与 `SceneTree` 跨层后门

> **状态**：已完成（`9bda184`）
> **阶段**：Phase 1 · 工程卫生层（ADR D36，2026-12-05 轻量化修订）
> **最近更新**：2026-12-13
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-00`、`AGENTS.md` §2–§4

---

## 1. 目标与改动清单

彻底移除与运行时/资产管线主线无关的玩法遗产与跨层后门，让依赖图对齐架构声明：

- **移除玩法模块与场景**：删除 `engine/gameplay/`、`tests/gameplay/`、`assets/scenes/pacman.scn`，清理 `CMakeLists.txt:40`、`tests/CMakeLists.txt:32`、`apps/render_demo/CMakeLists.txt:11`、`apps/runtime_headless/CMakeLists.txt:8` 及对应入口中的 `#include` / `register_gameplay_classes()`；
- **清理架构检查配置**：删除 `tools/check_deps.py:41,59,77` 中的 `gameplay` 层定义；
- **关闭 `SceneTree` → `input` 偷渡后门**：删除 `engine/scene/include/yr/scene/scene_tree.h:12-14,55-58,82-83` 的 `yr::input::InputState` 前向声明与 `inputState_`，删除 `engine/engine/src/main_loop.cpp:21-28` 的 `setInputState(...)` 接线与 `tests/engine/test_main_loop.cpp:241-264` 的旧断言；
- **精简 Sponza 演示与补全键位**：清理 `assets/scenes/sponza_lighting.scn` 对 `FlyMotor`/`MouseLook`/`SunSweep` 的依赖，把 Sponza 自由漫游下沉到 `apps/render_demo`，顺手补齐 `yr::render::Key` 与 `apps/render_demo/src/glfw_input_source.cpp:14-43` 漏映射的 `Q`/`E` 键。

---

## 2. 默认执行方案（AI 直接落地）

1. **`sponza_lighting.scn`**：仅保留纯 `CameraNode` 与固定 `LightNode`（去掉 `SunSweep`、`InputAxis`、`FlyMotor`、`MouseLook` 及 `[connection]`，太阳光方向固定以确保性能评测可复现）；
2. **Sponza 自由漫游**：在 `apps/render_demo` 内写一个极简局部相机控制器，每帧读 `InputSystem::state()` 更新 `CameraNode` 的位置与 yaw/pitch（WASD + Q/E 升降 + 右键锁定视角/Esc 释放），无视 `SceneTree::inputState_`；
3. **`MainLoop::setInputSystem()`**：仅保留用于 Stage 1 `pollInput()` 驱动 `inputSystem_->beginFrame()`，不再向 `SceneTree` 泄露任何输入状态；
4. **明确不做**：不在本卡拆分独立 `PlatformWindow`（留 `P0-06`），不新增任何新玩法节点或动画特效。

---

## 3. 验收与交付格式

- [x] `git grep -n "gameplay\|inputState"` 在 `engine/`、`apps/`、`tests/`、`tools/`、`CMakeLists.txt` 中无残留； ✅ `9bda184`
- [x] `engine/scene` 彻底零 `yr::input` 前向声明与引用； ✅ `9bda184`
- [x] `debug`、`./tools/check_format.sh`、`python3 tools/check_deps.py -v` 全绿； ✅ `2026-12-13`（603/603）
- [ ] **交付给用户（严格 ≤ 15 行）**：只用 3–5 句白话说明删了什么、Sponza 漫游怎么接的、以及一句验证命令让用户看到 `yr_render_demo` 与全量 `ctest` 绿灯。
