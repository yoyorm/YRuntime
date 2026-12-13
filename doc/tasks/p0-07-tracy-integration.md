# P0-07（子步 1）· Tracy CPU + Vulkan GPU 剖析底座接入

> **状态**：Tracy 底座已完成（待用户 Review；离屏 Vulkan 模式与改造前基线跑分待续）
> **阶段**：Phase 1 · 工程卫生与观测底座（ADR D36，2026-12-05 轻量化修订）
> **最近更新**：2026-12-13
> **关联文档**：[`doc/runtime-audit-2026-12.md`](../runtime-audit-2026-12.md) §3 `P0-07`、§4.2、`AGENTS.md` §4–§5

---

## 1. 目标与架构设计

在不破坏分层依赖隔离与现有 `YR_ENABLE_TRACY=OFF` 零依赖前提下，为运行时主循环、资产流式管线、`JobSystem` 以及 Vulkan 渲染后端接入可开关的 Tracy `v0.11.1` CPU/GPU 剖析底座：

- **四级 CMake 查找（[`cmake/YrTracy.cmake`](../../cmake/YrTracy.cmake)）**：
  1. `YR_TRACY_SOURCE_DIR` 指定的本地源码树（`add_subdirectory(..., EXCLUDE_FROM_ALL)`，供 `profile-vk` 复用避免重复拉取）；
  2. 仓库内 `third_party/tracy`（若存在）；
  3. `find_package(Tracy QUIET)`（系统预装包）；
  4. `FetchContent` 拉取 `https://github.com/wolfpld/tracy.git`（默认 tag `v0.11.1`，`GIT_SHALLOW TRUE`，`SYSTEM`）。
  - 统一强制 `TRACY_ENABLE=ON`、`TRACY_ON_DEMAND=${YR_TRACY_ON_DEMAND}`（默认 `ON`，未连 Profiler 时零采样回传开销）、`TRACY_STATIC=ON`。
  - **属性透传替代直接链接 `yr_base_flags`**：将 `yr_base_flags` 的 `INTERFACE_COMPILE_FEATURES`、`INTERFACE_COMPILE_OPTIONS` 与 `INTERFACE_LINK_OPTIONS` 透传到 `TracyClient`（`PRIVATE`），既保证不绕开 C++20 与 ASan/UBSan/TSan 插桩，又避免 Tracy 上游 `install(EXPORT "TracyConfig")` / `export()` 因 `yr_base_flags` 不在 export set 而配置失败；同时同步 `INTERFACE_SYSTEM_INCLUDE_DIRECTORIES`，防止第三方头文件触发 `-Wold-style-cast -Werror`。
- **开启态 / 关闭态隔离（[`engine/core/include/yr/core/profile.h`](../../engine/core/include/yr/core/profile.h) + [`engine/core/CMakeLists.txt`](../../engine/core/CMakeLists.txt)）**：
  - `yr_core` 通过生成器表达式显式向 `PUBLIC` 下发 `YR_ENABLE_TRACY=1` / `YR_ENABLE_TRACY=0`；仅 `YR_ENABLE_TRACY=ON` 时链接 `Tracy::TracyClient`。
  - 当 `YR_ENABLE_TRACY=0` 时，**绝不 `#include <tracy/...>`**，宏全部展开为空语句或 `do { if (false) { static_cast<void>(...); } } while (false)`，无 C 风格 `(void)` 强转（不触发 `-Wold-style-cast`）、不触发 `-Wunused-*`，且确保传入的参数表达式在关闭态无运行期求值副作用。
- **架构门禁强制图形与第三方隔离（[`tools/check_deps.py`](../../tools/check_deps.py)）**：
  - 新增 `TRACY_INCLUDE_RE` 检查，仅允许 [`engine/core/include/yr/core/profile.h`](../../engine/core/include/yr/core/profile.h) 与 `engine/render/vulkan/` 目录包含 `<tracy/...>`，其余层与测试文件一律拦截（配合 [`tools/test_check_deps.py`](../../tools/test_check_deps.py) 正反例自测）。
- **`YrVkTracyContext` 后端隔离（[`engine/render/vulkan/src/vk_tracy.h`](../../engine/render/vulkan/src/vk_tracy.h)）**：
  - 严格位于 `engine/render/vulkan/src/` 内部私有头中，且在 `vk_hpp.h` 之后包含 `<tracy/TracyVulkan.hpp>`，上层与 `yr_render_iface` 完全不可见。

---

## 2. 6 个公共宏契约 + Vulkan GPU Timestamp 封装

### 2.1 CPU 公共宏（[`engine/core/include/yr/core/profile.h`](../../engine/core/include/yr/core/profile.h)）

| 宏 | `YR_ENABLE_TRACY=1` 展开 | `YR_ENABLE_TRACY=0` 展开 | 使用约束 |
|---|---|---|---|
| `YR_PROFILE_FRAME()` | `do { FrameMark; } while (false)` | `do {} while (false)` | 主循环帧尾调用，可安全用于无花括号 `if-else` |
| `YR_PROFILE_ZONE()` | `ZoneScoped` | `do {} while (false)` | **开启态为 RAII 局部变量声明**，须在块作用域 `{ ... }` 内且同作用域最多出现 1 个 |
| `YR_PROFILE_ZONE_N(name)` | `ZoneScopedN(name)` | `do { if (false) { static_cast<void>(name); } } while (false)` | 同上；`name` 须为**编译期常量字符串 / `constexpr const char*`** |
| `YR_PROFILE_PLOT_INT(name, value)` | `TracyPlot(name, static_cast<std::int64_t>(value))` | `if (false)` 吞掉参数（不求值） | 关闭态零副作用 |
| `YR_PROFILE_PLOT_FLOAT(name, value)` | `TracyPlot(name, static_cast<double>(value))` | `if (false)` 吞掉参数（不求值） | 关闭态零副作用 |
| `YR_PROFILE_THREAD(name)` | `tracy::SetThreadName(name)` | `if (false)` 吞掉参数（不求值） | 在线程入口调用一次 |

### 2.2 Vulkan GPU Timestamp 封装（[`engine/render/vulkan/src/vk_tracy.h`](../../engine/render/vulkan/src/vk_tracy.h)）

- **生命周期约束**：
  - `YrVkTracyContext::init(physicalDevice, device, initCmd)` 在 `Device` 与 `uploadCommandPool` 就绪后、首次渲染录制前调用；
  - `YrVkTracyContext::destroy()` 在 `device->raiiDevice().waitIdle()` 之后、`uploadCommandPool` 与 `device` 销毁之前显式调用（RAII 析构兜底）。
- **空上下文安全退化**：
  - `init()` 检查 `limits.timestampPeriod > 0.0F` 与 graphics 队列族 `timestampValidBits > 0`；若硬件/驱动不支持 timestamp 或 `TracyVkContext(...)` 返回 `nullptr`，仅打 `YR_LOG_WARN` 并保持 `ctx_ == nullptr`。
  - `YR_VK_PROFILE_ZONE(ctx, cmd, name)` 展开为 `TracyVkNamedZone((ctx).raw(), ..., (ctx).valid())`，`ctx` 无效时 `active=false` 安全跳过；`YR_VK_PROFILE_COLLECT(ctx, cmd)` 先判断 `if ((ctx).valid())` 再执行 `TracyVkCollect`。

---

## 3. 逐文件 Code Review 导读

### 3.1 基础设施与门禁

| 文件 | 改动摘要 | Review 关注点 |
|---|---|---|
| [`CMakeLists.txt`](../../CMakeLists.txt) | 新增 `YR_ENABLE_TRACY` / `YR_TRACY_ON_DEMAND` / `YR_TRACY_SOURCE_DIR` / `YR_TRACY_GIT_TAG` 选项，并在 `yr_build_flags` 之后按开关 `include(cmake/YrTracy.cmake)` | 确认 `YR_ENABLE_TRACY=OFF` 时完全不引入 Tracy 依赖 |
| [`cmake/YrTracy.cmake`](../../cmake/YrTracy.cmake) | 四级查找 `TracyClient`、`yr_base_flags` 编译/链接属性透传、`SYSTEM` 头目录标记 | 重点核查 `export()` 兼容性与 sanitizer 标志是否覆盖 `TracyClient` |
| [`CMakePresets.json`](../../CMakePresets.json) | 新增 `profile`（`RelWithDebInfo` + `YR_ENABLE_TRACY=ON` + `YR_ENABLE_ASSERTS=OFF`）与 `profile-vk` preset | 核查现有 `debug`/`asan`/`tsan`/`release` 均保持 `YR_ENABLE_TRACY=OFF` |
| [`engine/core/CMakeLists.txt`](../../engine/core/CMakeLists.txt) | 向 `yr_core` `PUBLIC` 注入 `YR_ENABLE_TRACY=1/0`，开启态 `PUBLIC` 链接 `Tracy::TracyClient` | 保证所有上游 target 与测试看到一致宏值 |
| [`engine/core/include/yr/core/profile.h`](../../engine/core/include/yr/core/profile.h) | 6 个公开剖析宏的 ON/OFF 切换实现 | 核查 OFF 态零 `<tracy/...>`、无 C 风格强转、无运行期求值 |
| [`tests/core/CMakeLists.txt`](../../tests/core/CMakeLists.txt)<br>[`tests/core/test_profile.cpp`](../../tests/core/test_profile.cpp) | 3 组核心单测覆盖嵌套/循环、`if-else` 安全、整数/浮点类型与求值语义 | 检查 `YR_ENABLE_TRACY=0` 不求值（`g_evalCalls == 0`）、`=1` 正常求值（`== 3`）及独立块作用域写法 |
| [`tools/check_deps.py`](../../tools/check_deps.py)<br>[`tools/test_check_deps.py`](../../tools/test_check_deps.py) | 新增 `TRACY_INCLUDE_RE` 白名单检查及正反例测试 | 验证 `profile.h` 与 `engine/render/vulkan/` 外禁止直接 `#include <tracy/...>` |

### 3.2 运行时 CPU 埋点

| 文件 | 埋点位置与名称 | Review 关注点 |
|---|---|---|
| [`engine/engine/src/main_loop.cpp`](../../engine/engine/src/main_loop.cpp) | `MainLoop::tick`、各阶段（`pollInput` / `flushEvents` / `pumpAssets` / `physicsSteps` / `processPhase` / `postProcess` / `applyStructure` / `extractRender` / `present` / `collectGarbage`）及帧尾 `YR_PROFILE_FRAME()` | 确认覆盖完整帧生命周期且 `FrameMark` 在 `endFrame` 统计后触发 |
| [`engine/engine/src/render_extract.cpp`](../../engine/engine/src/render_extract.cpp) | `RenderExtract::extract` / `collectTree` / `copyTexture` / `diffReleases` | 关注树遍历与资源拷贝/释放 diff 耗时拆解 |
| [`engine/job/src/job_system.cpp`](../../engine/job/src/job_system.cpp) | Worker 线程 `YR_PROFILE_THREAD("yr.worker.<i>")`、`JobSystem::waitFor` / `waitAll` | Worker 线程名在进入 `wait_pop` 循环前设置 |
| [`engine/asset/src/job_load_backend.cpp`](../../engine/asset/src/job_load_backend.cpp) | `JobLoad::execute` / `readFile` / `decodeTexture`；在锁外打点 `Asset.InFlight` 与 `Asset.QueuedMiB` | 确认 `YR_PROFILE_PLOT_*` 使用锁内快照，不持锁调 Plot |
| [`engine/asset/src/asset_database.cpp`](../../engine/asset/src/asset_database.cpp) | `AssetDB::pump` / `pumpMeshes` / `collectGarbage` | 主线程资产安装与 GC 开销 |
| [`engine/asset/src/gltf_loader.cpp`](../../engine/asset/src/gltf_loader.cpp) | `Gltf::parseFile` / `Gltf::buildSceneTree` / `Gltf::buildMesh` | 拆开 JSON/bin 解析与节点树构建、延迟网格构建 |
| [`engine/asset/src/texture_loader.cpp`](../../engine/asset/src/texture_loader.cpp) | `Texture::stbiLoad` / `Texture::downscaleRgba8` | 将来用于定位 `stb_image` 与 64 位缩放除法热点 |
| [`apps/render_demo/src/main.cpp`](../../apps/render_demo/src/main.cpp) | `YR_PROFILE_THREAD("yr.main")`、`RenderDemo::loadGltf`、`Process.VmRSS_MiB` | 每帧 `readRssKb()` 复用到 CSV trace 与 Tracy Plot，无重复读取 `/proc/self/status` |

### 3.3 Vulkan CPU / GPU 埋点

| 文件 | 埋点内容 | Review 关注点 |
|---|---|---|
| [`engine/render/vulkan/src/vk_tracy.h`](../../engine/render/vulkan/src/vk_tracy.h) | `YrVkTracyContext` RAII 封装 + `YR_VK_PROFILE_ZONE` / `YR_VK_PROFILE_COLLECT` | 核查 timestamp 支持探测、空上下文安全退化及宏作用域安全 |
| [`engine/render/vulkan/src/vulkan_backend.cpp`](../../engine/render/vulkan/src/vulkan_backend.cpp) | `init` 创建 `tracyVk`、`cleanup` 在 `waitIdle()` 后销毁 `tracyVk`；CPU Zone（`Vulkan::present` / `processResourceChanges` / `uploadMesh` / `uploadTextures` / `createGpuTextures.AllocCopy` / `createGpuTextures.WaitIdle` / `waitForFences` / `acquireNextImage` / `recordShadowPass` / `recordMainPass` / `submit` / `presentKHR`）；GPU Zone（`GPU::ShadowPass`、`GPU::MainPass`）与 `YR_VK_PROFILE_COLLECT` | 重点核查 `tracyVk.destroy()` 位于 `waitIdle()` 之后、资源清理之前；`YR_VK_PROFILE_COLLECT` 在 `cmd.end()` 之前 |

---

## 4. 构建与抓取 Sponza Trace 命令指南

### 4.1 配置与编译

```bash
# 1. 仅 CPU/Headless 剖析（首次配置会自动 FetchContent 拉取 Tracy v0.11.1 到 build/profile/_deps/tracy-src）
cmake --preset profile
cmake --build --preset profile

# 2. 含 Vulkan GPU 剖析（复用本地 tracy-src 避免二次下载）
cmake --preset profile-vk -DYR_TRACY_SOURCE_DIR="$PWD/build/profile/_deps/tracy-src"
cmake --build --preset profile-vk
```

### 4.2 启动 Tracy 采集与 Sponza Trace（当前 Xephyr 示例）

```bash
# 终端 A：启动 Tracy CLI 录盘（或打开 Tracy GUI Profiler 等待连接）
# tracy-capture 可由 Tracy 源码 profiler/capture 目录编译，或使用系统安装的 tracy-capture / tracy
tracy-capture -o /tmp/sponza_profile.tracy -f

# 终端 B：启动 Xephyr 并运行 profile-vk 版 yr_render_demo（示例使用 1K 缓存与 --async-textures）
Xephyr :99 -screen 1280x720x24 -ac &
DISPLAY=:99 ./build/profile-vk/bin/yr_render_demo \
  --gltf res://NewSponza_Main_glTF_003.gltf \
  --asset-root /home/yoyorm/Storage/Models/sponza_1k \
  --async-textures --texture-max-dim 1024 --frames 600 \
  --camera -8.807,1.592,-0.858 --target -3.004,2.762,0.237
```

> **提示**：由于 `YR_TRACY_ON_DEMAND=ON`（默认），未连接 Tracy Profiler/capture 时几乎不记录事件；请先启动 `tracy-capture` 或 Tracy GUI 再启动 `yr_render_demo`。

---

## 5. 本次真实实测验证数据

所有测试均在最终代码修改完成并格式化后实测跑通：

| 检查 / Preset | 关键配置 | 结果 | 耗时 | 备注 |
|---|---|---|---|---|
| `./tools/check_format.sh` | clang-format | **通过（exit 0）** | — | 全部源文件格式合规 |
| `python3 tools/test_check_deps.py -v` | 门禁自测 | **9/9 OK** | 0.001s | 含 Tracy 白名单正反例测试 |
| `python3 tools/check_deps.py -v` | 依赖与隔离扫描 | **通过（exit 0）** | — | 扫描 215 个源文件，1467 条 `#include` |
| `git diff --check` | 空白与冲突检查 | **通过（exit 0）** | — | 无多余尾空格 |
| `debug` | `TRACY=OFF`, `ASSERTS=ON` | **614/614 通过** | 6.61s | `test_profile` 验证关闭态零求值 |
| `asan` | `TRACY=OFF`, ASan+UBSan | **614/614 通过** | 20.86s | 无内存越界/未定义行为 |
| `tsan` | `TRACY=OFF`, TSan | **614/614 通过** | 46.43s | 无数据竞争 |
| `debug-vk` | `TRACY=OFF`, Vulkan=ON | **614/614 通过** | 7.26s | 含 `vulkan_backend` 全量构建 |
| `profile` | `TRACY=ON`, `ASSERTS=OFF`, `-DYR_WARNINGS_AS_ERRORS=ON` | **604/604 通过** | 117.27s | 零编译告警；`./build/profile/bin/YrTests_core "[profile]" -s` 9 assertions / 3 test cases 全部通过 |
| `profile-vk` | `TRACY=ON`, Vulkan=ON, `ASSERTS=OFF`, `-DYR_WARNINGS_AS_ERRORS=ON` | **604/604 通过** | 108.59s | 复用本地 `tracy-src`，`yr_render_vulkan` 与 `yr_render_demo` 零告警编译通过 |

- **实测观察补充**：
  1. `profile` / `profile-vk` 为 `604` 项而非 `614` 项，是因为两 preset 均设置 `YR_ENABLE_ASSERTS=OFF`，按设计跳过依赖开启断言的 10 个测试分支；
  2. `profile` 跑完 `ctest` 耗时 `117.27s`（单条测试 ~0.37–0.80s），原因是 `catch_discover_tests` 按每条用例启动独立进程，而 `TRACY_ENABLE=ON` 会在每个进程中初始化并 join Tracy 客户端后台线程（直接合并运行 `./build/profile/bin/YrTests_core "[profile]"` 仅耗时约 1s）。

---

## 6. 未包含范围（后续待办）

本卡片仅完成 **`P0-07` 子步 1（Tracy CPU/GPU 剖析底座与埋点）**，以下工作留待用户完成本次 Code Review 确认后继续：

- 为 `yr_render_demo` 增加**离屏 Vulkan 渲染模式**（剥离 Xephyr X11 拷贝瓶颈，获取可信 GPU/主线程帧时间分布）；
- 运行改造前 **Sponza 冷/热缓存 5 次中位数基线**，采集严格流式窗口 P50/P95/P99/Max、`VmHWM`、稳态每帧 `malloc` 次数与 Tracy/`perf stat` 缺页数据并落盘基线报告；
- 视需要补齐 `benchmarks/` 中其余微基准口径修正（见总账本 §3 `P0-07`）。
