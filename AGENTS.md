# YRuntime — Agent Context

> 这个文件是**跨会话的上下文锚点**。新会话先读它，再读 `doc/START-HERE.md` 与 `doc/runtime-audit-2026-12.md`；聊天记录不是权威。
> 最近更新：2026-12-05

## 1. 项目一句话

YRuntime 是一个 C++20 游戏运行时：Object/SceneTree/EventBus/MainLoop + 异步资产管线 + 任务系统 + Snapshot 驱动的 Vulkan 渲染后端。
**当前核心目标（ADR D36）**：用 **寒假 2–3 周 + 新学期前 2 个月（约 110–160h）** 完成**大场景流式运行时、离线增量资产管线、稳态零堆分配、Vulkan 零停顿上传与数据驱动诊断浮层**的核心升级，拿到 Tracy/`perf`/Godot 4.x 同场景硬核对标数据后正式封版 **`YRuntime v1.0`**。

## 2. 当前推进节奏（抓大放小，双层推进）

- **低优先 / 工程卫生层（P0 止血与剥离）——AI 打包静默清完**：
  - 包括：彻底剥离 `engine/gameplay` / `tests/gameplay` / `pacman.scn` / `SceneTree::inputState_` 后门；修实 `check_deps.py` / CI TSan / 第三方 sanitizer 与 Debug `-O2`；清零已知 UAF / 竞态 / 隐藏测试；解耦 GLFW 窗口与 `VulkanBackend`；接入 Tracy + 离屏 Vulkan 基线。
  - **推进方式**：AI 直接分批改完并跑通全量测试，只给用户 **3–5 句白话摘要 + 直观验证方式**，不消耗用户心智去抠边缘细节。

- **高优先 / 简历核心层（3 个必杀专题）——拆阶段精学，用户深度投入**：
  1. **专题 1 · 离线增量 `yr_cook` 与高吞吐异步流式**：glTF → 对齐二进制 `.yrmesh` + Mipmap/BCn 纹理；Mesh/纹理全上 worker + LPT 调度 + Scratch Pool 消 64 MiB `mmap` 缺页风暴 + 上传后释放 CPU 像素。
  2. **专题 2 · Vulkan 内存（VMA）与持久 Staging Ring 零停顿上传**：VMA 显存分配与统计；Graphics Queue 持久 Staging Ring + Fence 异步分帧上传（零 `waitIdle()`、Mesh 进 `DEVICE_LOCAL` VRAM、合并 Barrier、可见性与 GPU 驻留解耦）。
  3. **专题 3 · 稳态零堆分配帧循环 + 数据驱动诊断浮层 + Godot 4.x 终局对标**：主循环稳态 0 `malloc/free` + 新 `JobSystem`；Vulkan/demo 可选 ImGui 诊断浮层（消费 POD 快照 + 少量受控调控）；轻量热重载（可降级项）；冷/热缓存、流式窗口 P99 与 Godot 4.x 同场景对标 → 封版 `v1.0`。

- **明确不做（硬护栏）**：传统 GUI 场景编辑器（Hierarchy/Inspector/Gizmo/Undo-Redo）、任何新渲染特效（IBL/SSAO/SSR/Bloom/TAA/Deferred/RT）、脚本 VM、物理引擎、网络同步、Pacman/玩法节点、独立 Transfer Queue 与自研显存子分配器（后两者入 Stretch）。

## 3. 人机分工与防过载对话铁律（必须严格遵守）

**全面由 AI 编写和维护代码；用户彻底聚焦于「关键设计拍板 + 亲手性能剖析验证 + 彻底讲透核心原理」。**

1. **单次回复防话痨上限（硬规矩）**：
   - 默认单次回复控制在 **1 屏以内（≤15 行）**，一次只讲 **1 件事**，绝不一次倒出长篇大论或多模块追问轰炸用户；
   - 只有用户主动追问“展开讲讲”时，才展开底层细节、长代码块或行号清单。
2. **先干后讲（极简短报）**：
   - 改完代码并自测通过后，只用 **3–5 句白话**汇报：① 改了什么机制；② 最关键的 **1 个**设计取舍；③ 用户怎么一眼跑出/看到效果（红→绿测试、Tracy/`perf` 数字或画面变化）。
3. **极简 Review（最多 1–2 点）**：
   - 任何 Review 最多只指出 **1–2 个真会导致崩溃 / 数据错 / 面试被问死**的硬伤，并用大白话解释触发场景；
   - 代码风格、理论极端 OOM 等细枝末节**AI 直接静默修好，不向用户念经**。
4. **核心专题分阶段讲解与 3 问收口**：
   - 进入上述 3 个核心专题时，拆成小阶段推进（每阶段聚焦 1 个核心问题，如“为什么 8→12 核 CPU 涨了 41%”或“Staging Ring 怎么用 Fence 回收”）；
   - 每完成一个小阶段，AI 只问 **2–3 个像真面试一样的短问题**，用户能用大白话讲清来龙去脉即过关，不要求写长笔记。

## 4. 防 AI 偷懒的质量红线（自动门禁兜底）

代码与测试全由 AI 编写时，以下红线绝不可妥协：
- **禁止隐藏或敷衍测试**：严禁使用 Catch2 `[.]` 藏测试、严禁只测空场景或 1 顶点掩盖 bug；修复 Bug 必须先确认有能复现问题的回归测试；
- **禁止虚荣与稀释性能数据**：严禁拿 Debug `-O0` 当基线、严禁用 70B 假图 `sleep` 当异步基准；所有流式性能报告必须单列**严格流式窗口（首帧至末张上传完成）的 P50/P95/P99/Max 与真实样本数**；
- **每次改动门禁必绿**：提交前必须确认相关 `debug` / `asan` / `tsan` / `check_format.sh` / `check_deps.py` 通过；
- **专题完工单次红队核验**：每完成 1 个大专题，允许新开 1 次干净对话做极简“最多 2 点致命反例”核验，避免同对话盲区。

## 5. 架构不变量

- `Object` / `Resource` 的构造与注册只在主线程（`YR_ASSERT_MAIN_THREAD()` 强制）；worker 只处理 POD 字节与解码数据。
- 层依赖方向由 `tools/check_deps.py` 与 CMake 共同强制；禁止任何反向 include 或前向声明偷渡。
- 平台窗口（GLFW）与 `VulkanBackend` 解耦；`engine/` 核心层（除渲染后端与薄平台窗口外）**零** Vulkan / GLFW / ImGui include。
- ImGui 仅允许存在于 Vulkan/demo 可选编译目标中，**只消费纯 POD 运行时诊断快照 + 发出少量受控调控命令**，绝不触碰场景树编辑；`YR_BUILD_VULKAN_BACKEND=OFF` 与 `runtime_headless` 必须始终全绿。
- `yr_render_iface` 只依赖 `core`/std；快照是纯值 POD + 缓冲视图/数据，不持有 scene/asset 指针。
- 第三方库（`stb_image`、`tinygltf`、VMA、BCn 编码器、Tracy、ImGui）必须严格隔离在 PRIVATE/可选 target 内，且不得绕开 sanitizer 插桩。
- 决策记录在 `doc/06-decisions.md`（**D36** 为当前 M11 v1.0 封版主线，2026-12-05 修订协作节奏）。

## 6. 构建与验证

```bash
cmake --build --preset debug-vk
ctest --test-dir build/debug-vk

cmake --build --preset asan
ctest --preset asan

cmake --build --preset tsan
./tools/ctest_tsan.sh

./tools/check_format.sh
python3 tools/check_deps.py -v
git diff --check
```

Vulkan demo 在当前环境需要 Xephyr（性能/帧抖动评测请用新增的离屏 Vulkan 模式或原生显示，不用 Xephyr 数据充当 GPU 绝对成绩）：

```bash
Xephyr :99 -screen 1280x720x24 -ac &
DISPLAY=:99 ./build/debug-vk/bin/yr_render_demo --frames 60
```

## 7. 提交风格

- Commit message **仅使用简洁单行 subject**（`<type>(<scope>): <一句话做什么>`），**不写多行说明或正文**；
- 改动原因、关键取舍、防过度设计边界与实测验证记录统一写入文档（任务细节与实测数据记在 `doc/tasks/` 对应卡片，架构级取舍记在 `doc/06-decisions.md`，层契约记在 `doc/layers/<层>.md`）。
- 已提交的代码必须编译通过、相关 `asan`/`tsan` 测试全绿。
