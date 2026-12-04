# YRuntime

一个以理解游戏引擎运行时为目的的 C++20 学习型项目：先跑通可 tick 的 headless
Runtime，再以 renderer-neutral 的渲染契约把游戏状态接到渲染后端，形成
`游戏状态 → Runtime → RenderSnapshot → Renderer → GPU` 的链路。

![status](https://img.shields.io/badge/status-M10%20complete%20%7C%20M11%20overhaul-blue)
![CI](https://github.com/yoyorm/YRuntime/actions/workflows/ci.yml/badge.svg)
![cxx](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=c%2B%2B&logoColor=white)
![platform](https://img.shields.io/badge/platform-Linux-lightgrey)
![license](https://img.shields.io/badge/license-MIT-blue)

## 目标与原则

- **headless-first**：先在无窗口、无 GPU 的环境里把运行时核心跑通、测透，再接入渲染。
- **依赖只向下**：分层 CMake target 与 CI 检查物理约束 include 方向。
- **可测试优先**：核心逻辑不依赖 GPU / 窗口即可单测，`ctest` 全绿是每步的底线。
- **Godot 4.x 为参照系**：对照其源码验证设计判断，而不是复刻。

## 架构

| target | 职责 |
|---|---|
| `yr_core` · `yr_math` | 句柄、容器、时间、日志、断言、字符串与右手法则 Vulkan 数学库 |
| `yr_job` | 线程池、TaskHandle、DAG 依赖与 `parallel_for`（M11 升级重写中） |
| `yr_object` · `yr_serialize` | Object / ObjectDB / Variant / ClassDB 与文本编解码 |
| `yr_asset` | AssetUID / AssetDatabase / glTF 加载 / 异步流式管线（M11 接入 `yr_cook`） |
| `yr_event` · `yr_input` | 单线程 EventBus 与输入抽象 |
| `yr_scene` | Node / SceneTree / `.scn` 序列化 |
| `yr_engine` | Engine / MainLoop / FrameStats / `RenderExtractSystem` |
| `yr_render_iface` · `yr_render_null` · `yr_render_vulkan` | 纯 POD RenderSnapshot 契约、NullBackend、Vulkan 后端（M11 解耦平台窗口并接入 VMA / Staging Ring / 可选 ImGui 诊断浮层） |
| `apps/runtime_headless` · `apps/render_demo` | Headless 确定性 host、Vulkan 演示与评测入口（M11 增设离屏模式与 `yr_cook`） |

依赖方向由构建系统强制，完整分层见 [`doc/01-architecture.md`](doc/01-architecture.md)。

## 里程碑

| 里程碑 | 状态 | 一句话 |
|---|---|---|
| M0 工程地基 | 完成 | CMake / CI / Catch2 / assert / log |
| M1 句柄、容器、时间、字符串 | 完成 | Handle / SlotMap / Timer / StringId / ObjectID |
| M2 反射与对象模型 | 完成 | Object / ObjectDB / Variant / ClassInfo / ClassDB |
| M3 单线程 EventBus | 完成 | subscribe / publish / post+flush、重入与确定性重放 |
| M4 场景树与主循环 | 完成 | Node / SceneTree / Transform / MainLoop / Clock / FrameStats + Engine + `yr_runtime_headless --frames N` 与 10000 帧集成测试 |
| M5 渲染契约与 NullBackend | 完成 | RenderSnapshot + RendererBackend 及 dump/replay |
| M6 最小 Vulkan Bootstrap | 完成 | 窗口 + 清屏 + 硬编码三角形；N 帧在飞 |
| M7 Snapshot 驱动画面 | 完成 | MainLoop 接线 + DrawItem/Camera + WASD + dump/replay + 帧统计；双/三缓冲按 D22 推迟 |
| M8 序列化 | 完成 | M8a `.scn` 文本；M8b 引用/连接；M8c headless `--scene` 加载 + 1000 节点 benchmark |
| M9 资源系统 | 完成（主体） | M9.2b streaming + M9.5 PBR/多光源/阴影 + M9.5d-0 异步纹理解码基准 |
| M10 任务系统 | 完成 | 线程池 / TaskHandle / 主线程帮忙 / 依赖图 / `parallel_for` / JobStats |
| M11 流式运行时、资产管线与 v1.0 封版 | 进行中 | ADR D36：剥离冗余玩法 → P0 止血与观测 → 零分配帧管线与新 JobSystem → `yr_cook` + VMA/Staging Ring + 诊断浮层 + Godot 4.x 对标 |

进度同时维护在根 README 与 [`doc/02-roadmap.md`](doc/02-roadmap.md)。

## M9.5 Demo（当前）

![M9.5 ToyCar](doc/media/m9.5-toycar.png)

![M9.5 Sponza](doc/media/m9.5-sponza.png)

```bash
cmake --preset debug-vk
cmake --build --preset debug-vk

# ToyCar：四贴图 PBR + 1 方向光 + 2 点光 + 方向光阴影
./build/debug-vk/bin/yr_render_demo --frames 600
./build/debug-vk/bin/yr_render_demo --frames 60 --no-shadow
./build/debug-vk/bin/yr_render_demo --frames 60 --stream-assets
./build/debug-vk/bin/yr_render_demo --frames 60 --stream-assets --trace /tmp/yr-trace.csv

# Sponza：外部路径，室内相机；4K 纹理暂用 --skip-textures
ASSET_ROOT=/path/to/main1_sponza
./build/debug-vk/bin/yr_render_demo \
  --asset-root "$ASSET_ROOT" \
  --gltf res://NewSponza_Main_glTF_003.gltf \
  --skip-textures --no-shadow \
  --camera -8.807,1.592,-0.858 --target -3.004,2.762,0.237 \
  --frames 60

# Sponza 光照基准：gltf 先加载，.scn 作为子节点叠加相机、灯光与行为节点
./build/debug-vk/bin/yr_render_demo \
  --asset-root "$ASSET_ROOT" \
  --gltf res://NewSponza_Main_glTF_003.gltf \
  --scene assets/scenes/sponza_lighting.scn \
  --skip-textures --frames 600
```

当前渲染使用 Cook-Torrance PBR：BaseColor / Normal / MetallicRoughness / Emissive 四贴图，
Directional + Point（≤8）光源，单张方向光 2048² shadow map（3×3 PCF），alpha mask。
ToyCar 为最终视觉基准；Sponza 用于几何/流式压力测试。

Sponza（405 primitives / 3,747,018 triangles）历史基准注：早先记录的 98.4 s 实为 `debug-vk`（`-O0` 编译 `stb_image`）同步解码耗时，Release 同步为 34.7 s，8 路异步为 6.5 s（Xephyr 软合成环境，详见 [`doc/m9-5d-0-sponza-benchmark.md`](doc/m9-5d-0-sponza-benchmark.md)）。当前 M11 正在按 [`doc/runtime-audit-2026-12.md`](doc/runtime-audit-2026-12.md) 彻底重做离线 Cook、池化流式、VMA/Staging Ring 与离屏 Tracy/Godot 4.x 严谨评测，完成后将用可信基线替换历史数据。

## M7 Demo（历史）

![M7 键盘移动](doc/media/m7-render-demo.gif)

![M7 截图](doc/media/m7-snapshot.png)

```bash
cmake --preset debug-vk
cmake --build --preset debug-vk
./build/debug-vk/bin/yr_render_demo          # WASD 平移当前场景根（M7 时代为中间节点）

# 快照 dump / replay：两边应显示同一帧
./build/debug-vk/bin/yr_render_demo --frames 600 --dump-snapshot /tmp/m7.yrsnap
./build/debug-vk/bin/yr_render_demo --replay-snapshot /tmp/m7.yrsnap --frames 600
```

## 构建与测试

```bash
cmake --preset debug          # 配置
cmake --build --preset debug  # 构建
ctest --preset debug          # 测试
```

另有 `release` / `asan` preset（提交前跑 asan）。产物在 `build/<preset>/bin/`；
给 clangd 用：`ln -sf build/debug/compile_commands.json .`。

环境：GCC 13+ 或 Clang 18+（C++20）、CMake 3.25+ / Ninja、Catch2 3
（`sudo apt install libcatch2-dev`）、Linux。Vulkan SDK 与 GLFW3 仅在
`YR_BUILD_VULKAN_BACKEND=ON`（M6 起）时需要。

## 文档

| 文档 | 内容 |
|---|---|
| [`doc/START-HERE.md`](doc/START-HERE.md) | 现在在哪、下一步做什么 |
| [`doc/runtime-audit-2026-12.md`](doc/runtime-audit-2026-12.md) | M11 换血任务卡、性能埋点与 Godot 对标方案、10 道面试追问 |
| [`doc/00-vision.md`](doc/00-vision.md) | 定位、目标 / 非目标、成功判据 |
| [`doc/01-architecture.md`](doc/01-architecture.md) | 分层、模块职责、帧循环、线程模型 |
| [`doc/layers/`](doc/layers/) | 分层代码契约（core / math / object / event / scene / engine） |
| [`doc/02-roadmap.md`](doc/02-roadmap.md) | 任务清单与验收标准 |
| [`doc/README.md`](doc/README.md) | 全部文档索引 |

## 相关项目

- [Yo_Renderer](https://github.com/yoyorm/Yo_Renderer)：一个 Vulkan PBR 渲染器。本项目把它作为
  Vulkan 底层机制的参考和选择性吸收来源（`VulkanContext`、`Swapchain`、`SyncObjects`、
  `CommandRecorder` 等），最小 Vulkan 后端以重写为主；不整体引入其 `rhi/` + `render/`，
  也不作为 subdirectory。
- Godot Engine 4.x：学习参照系。

## 许可

[MIT](LICENSE)
