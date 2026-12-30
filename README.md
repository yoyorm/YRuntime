# YRuntime

一个以理解游戏引擎运行时与渲染系统底层为目的的 C++20 个人学习项目：先跑通可 tick 的 headless Runtime，再以 renderer-neutral 的 POD 快照契约接入 Vulkan 渲染后端，形成 `游戏状态 → Runtime → RenderSnapshot → Renderer → GPU` 的完整链路。

![status](https://img.shields.io/badge/status-M0--M10%20done%20%7C%20M11%20rendering%20runtime-blue)
![CI](https://github.com/yoyorm/YRuntime/actions/workflows/ci.yml/badge.svg)
![cxx](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=c%2B%2B&logoColor=white)
![platform](https://img.shields.io/badge/platform-Linux-lightgrey)
![license](https://img.shields.io/badge/license-MIT-blue)

## 设计原则

- **headless-first**：无窗口、无 GPU 环境下跑通并测透核心运行时，CI 全量可跑。
- **依赖只向下**：分层 CMake target + `tools/check_deps.py` 物理强制单向依赖与图形 API 隔离。
- **可测试与可观测**：Catch2 + ASan/UBSan + TSan 全量 1–5 秒内跑完；可选 Tracy CPU/GPU 剖析。
- **Godot 4.x 为参照系**：对照源码验证设计取舍，而不是复刻。

## 模块分层

| target | 职责 |
|---|---|
| `yr_core` · `yr_math` | 句柄、SlotMap、时间、日志、断言、字符串驻留、可选 Tracy 剖析宏与右手 Vulkan 数学库 |
| `yr_job` | 线程池、TaskHandle、DAG 依赖与 `parallel_for` |
| `yr_object` · `yr_serialize` | Object / ObjectDB / RefCounted / Variant / ClassDB 与文本编解码 |
| `yr_asset` | AssetUID / AssetDatabase / glTF 加载 / Worker 异步纹理解码与流式安装 |
| `yr_event` · `yr_input` | 单线程 EventBus 与输入抽象 |
| `yr_scene` | Node / SceneTree / `.scn` 序列化 |
| `yr_engine` | Engine / MainLoop / FrameStats / `RenderExtractSystem` |
| `yr_render_iface` · `yr_render_null` · `yr_render_vulkan` | 纯 POD `RenderSnapshot` 契约、NullBackend、Vulkan 1.3（Dynamic Rendering + Sync2）后端 |
| `apps/runtime_headless` · `apps/render_demo` | Headless 确定性 host、Vulkan 演示与剖析入口 |

完整分层见 [`doc/01-architecture.md`](doc/01-architecture.md)。

## 里程碑

| 里程碑 | 状态 | 摘要 |
|---|---|---|
| M0 工程地基 | 完成 | CMake / CI / Catch2 / assert / log / `check_deps.py` |
| M1 句柄与基础库 | 完成 | Handle / SlotMap / Timer / StringId / ObjectID |
| M2 反射与对象模型 | 完成 | Object / ObjectDB / RefCounted / Variant / ClassInfo / ClassDB |
| M3 事件系统 | 完成 | 单线程 EventBus（subscribe / publish / post+flush / 重入保护） |
| M4 场景树与主循环 | 完成 | Node / SceneTree / Transform / MainLoop / Clock / FrameStats / `yr_runtime_headless` |
| M5 渲染契约与 NullBackend | 完成 | POD `RenderSnapshot` / `RendererBackend` / 二进制 dump & replay |
| M6–M7 Vulkan 接入 | 完成 | Vulkan 1.3 Bootstrap、Snapshot 驱动画面、2 帧在飞、resize / soak 验证 |
| M8 序列化 | 完成 | `.scn` 文本读写、引用/连接、round-trip 与 headless `--scene` 加载 |
| M9–M9.5 资源与基础 PBR | 完成 | AssetDatabase / GC / 异步流式 / Cook-Torrance 四贴图 PBR / 多光源 / 单方向光阴影 |
| M10 任务系统 | 完成 | 线程池 / TaskHandle / 主线程帮忙 / DAG / `parallel_for` / 资产 worker 迁移 / TSan |
| M11 渲染系统底层收口 | 进行中 | ADR D37：已完成玩法剥离、门禁/Sanitizer 修实、Tracy 底座与测试提速；下一步消除 `vkQueueWaitIdle` 改为 Fence + Staging Ring 异步上传并修复材质 GPU UAF |

进度维护在根 README 与 [`doc/02-roadmap.md`](doc/02-roadmap.md)。

## 当前渲染 Demo（ToyCar / Sponza）

![M9.5 ToyCar](doc/media/m9.5-toycar.png)

![M9.5 Sponza](doc/media/m9.5-sponza.png)

```bash
cmake --preset debug-vk
cmake --build --preset debug-vk

# ToyCar：四贴图 Cook-Torrance PBR + 1 方向光 + 2 点光 + 2048² 方向光阴影
./build/debug-vk/bin/yr_render_demo --frames 600
./build/debug-vk/bin/yr_render_demo --frames 60 --stream-assets

# Sponza（外部路径，405 primitives / 3,747,018 triangles）
ASSET_ROOT=/path/to/main1_sponza
./build/debug-vk/bin/yr_render_demo \
  --asset-root "$ASSET_ROOT" \
  --gltf res://NewSponza_Main_glTF_003.gltf \
  --scene assets/scenes/sponza_lighting.scn \
  --skip-textures --frames 600

# 快照 dump / replay
./build/debug-vk/bin/yr_render_demo --frames 600 --dump-snapshot /tmp/demo.yrsnap
./build/debug-vk/bin/yr_render_demo --replay-snapshot /tmp/demo.yrsnap --frames 600
```

## 构建、测试与剖析

```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
cmake --preset asan  && cmake --build --preset asan  && ctest --preset asan
cmake --preset tsan  && cmake --build --preset tsan  && ./tools/ctest_tsan.sh

# Tracy CPU/GPU 剖析预设（RelWithDebInfo + YR_ENABLE_TRACY=ON）
cmake --preset profile-vk && cmake --build --preset profile-vk
```

环境：Linux、GCC 13+ 或 Clang 18+（C++20）、CMake 3.25+ / Ninja、Catch2 3（缺失时自动 FetchContent）。Vulkan SDK 与 GLFW3 仅在 `YR_BUILD_VULKAN_BACKEND=ON` 时需要。

## 文档索引

| 文档 | 内容 |
|---|---|
| [`doc/START-HERE.md`](doc/START-HERE.md) | 当前进度与下一步聚焦方向 |
| [`doc/render-audit.md`](doc/render-audit.md) | 当前渲染链路（Extract + Vulkan）代码级调查与改造切口 |
| [`doc/01-architecture.md`](doc/01-architecture.md) | 分层、模块职责、帧循环、线程模型 |
| [`doc/layers/`](doc/layers/) | 各层代码级契约（core / math / object / event / scene / engine / job / render） |
| [`doc/06-decisions.md`](doc/06-decisions.md) | 架构决策记录（ADR D1–D37） |
| [`doc/02-roadmap.md`](doc/02-roadmap.md) | M0–M11 里程碑清单与 Stretch 边界 |
| [`doc/README.md`](doc/README.md) | 全部文档索引 |

## 致谢与参考

- **Godot Engine 4.x**：只读学习参照系（MIT 许可，非官方关联）。
- **Yo_Renderer**：早期自研 Vulkan 渲染器，M6 阶段选择性参考了底层设备/交换链/同步机制。

## 许可

[MIT](LICENSE)
