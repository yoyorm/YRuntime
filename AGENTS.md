# YRuntime — Agent Context

> 这个文件是**跨会话的上下文锚点**。新会话先读它，再读 `doc/START-HERE.md` 与 `doc/runtime-audit-2026-12.md`；聊天记录不是权威。
> 最近更新：2026-12-04

## 1. 项目一句话

YRuntime 是一个 C++20 游戏运行时：Object/SceneTree/EventBus/MainLoop + 异步资产管线 + 任务系统 + Snapshot 驱动的 Vulkan 渲染后端。
当前已完成 M0–M10 基础链路并跑通 374 万面 Sponza，但历史代码约 80% 由 AI 辅助生成，存在多处底层隐患与性能黑盒。
**当前核心目标（ADR D36）**：剥离冗余玩法，用 **寒假 2–3 周 + 新学期前 2 个月（约 110–160 小时）** 完成**大场景流式运行时、离线增量资产管线、零堆分配帧循环、Vulkan 零停顿上传与数据驱动诊断浮层**的核心换血，拿到 Tracy/`perf`/Godot 4.x 同场景硬核对标数据后正式封版 **`YRuntime v1.0`**。

## 2. 当前阶段与任务（M11 · v1.0 封版主线）

任务全量账本与勾选进度见 [`doc/runtime-audit-2026-12.md`](doc/runtime-audit-2026-12.md)（架构决策见 `doc/06-decisions.md` D36）：

```text
Phase 1（寒假 2–3 周，约 45–60h）：架构瘦身 + P0 止血 + 观测底座 + P1-B 核心回填
  - P0-00 彻底剥离冗余玩法：移除 engine/gameplay、tests/gameplay、pacman.scn 与 SceneTree::inputState_ 后门，
          Sponza 自由相机下沉为 apps/render_demo 轻量控制
  - P0-01~07 全量止血：修实 check_deps.py/CI TSan/第三方 sanitizer；清零 UAF/竞态/假线程安全；
          解耦平台窗口与 VulkanBackend；建立 Tracy + 离屏 Vulkan + 严谨流式窗口基线
  - P1-B 零 AI 手写组件回填：SlotMap / FrameArena / FixedPool / 新并发调度与 DAG 回填进 YRuntime，
          实现稳态单帧 0 堆分配与可压测新 JobSystem

Phase 2（新学期前 2 个月，约 70–100h）：P1-A 资产管线 + Vulkan 零停顿流式 + 诊断浮层 + 封版
  - P1-A1 离线增量 yr_cook：glTF → 对齐二进制 .yrmesh + 预生成 mipmap 与 BCn 块压缩纹理 + Content Hash 缓存
  - P1-A2 池化异步流式：Mesh/纹理全上 JobSystem worker + LPT 调度 + Scratch Pool 消 64 MiB mmap 缺页 + 释放 CPU 像素
  - P1-A3 Vulkan 内存与异步上传：接入 VMA + 亲手实现 Graphics Queue 持久 Staging Ring Buffer + Fence 异步分帧上传
          （零 graphicsQueue().waitIdle()、Mesh 进 DEVICE_LOCAL VRAM、合并 Barrier、可见性与 GPU 驻留解耦）
  - P1-A4 诊断浮层与终局对标：可选 ImGui 运行时诊断浮层（只消费 POD 诊断快照 + 少量受控调控）+
          轻量热重载（可降级项）+ 冷/热加载、流式窗口 P99 与 Godot 4.x 同场景对标报告 → 封版 v1.0

明确不做（硬护栏）：
  - 传统 GUI 场景编辑器（Hierarchy/Inspector/Gizmo/Undo-Redo）
  - 任何新渲染特效（IBL/SSAO/SSR/Bloom/TAA/Deferred/RT）
  - 脚本 VM、物理引擎、网络同步、任何 Pacman/玩法节点扩展
  - 独立 Transfer Queue 与自研显存子分配器（列入 Stretch，不进 v1.0）
```

## 3. 核心工作方式（D36：核心热路径手写 + AI 当红队与外围苦力）

**严禁“AI 预先写好核心头文件模板/完整算法实现，或代替用户做架构拍板”**。人机分工固定为：

- **用户亲手编写**：
  - 轨道 1 零 AI 独立底层组件（`SlotMap`/`HandlePool`、`FrameArena`/`FixedPool`、并发队列与 DAG 调度）及其回填集成；
  - `P0` 关键并发/生命周期/所有权修复、Vulkan Staging Ring 状态机、`yr_cook` 核心二进制格式与流式控制流。
- **AI 负责**：
  - 先写能稳定暴露 Bug 的**红灯最小复现测试**与边界/并发压力测试；
  - 在新对话中扮演**毒舌 Code Reviewer**（只指行号、反例与隐患，**不直接代写核心修复代码**）；
  - 填充外围工程胶水：CMake、VMA/ImGui/Tracy 接入样板、CLI 解析、格式化、`check_deps.py` 与文档同步；
  - 扮演**大厂引擎面试官**，围绕 `doc/runtime-audit-2026-12.md` §5 做脱稿连环追问。

单张卡片固定走**五步微循环**：`① 先红灯复现或跑出量化基线 → ② 用户先出方案、AI 拷打拍板 → ③ 用户纯手写核心 → ④ 新对话毒舌 Review + 红队压测全绿 → ⑤ 写“为什么”的 Commit + 3 分钟脱稿面试收口`。

## 4. 四类专用短会话拓扑（一卡一会话，杜绝大杂烩）

- **架构拷打对话**：只读代码，禁写源码；配合 `/grill-me` / `/plan` 帮用户把所有权、同步点、内存上界与失败路径聊透。
- **红队测试与外围苦力对话**：只写测试、埋点、CMake、VMA/ImGui 胶水与文档；绝不越权改写用户的核心算法实现。
- **毒舌 Code Review 对话**：用户手写完核心 diff 后**必须新开干净对话**；按「生命周期/UAF → 并发内存序 → 隐式堆分配/局部性 → 架构不变量」四维只指反例不代写。
- **模拟面试官对话**：每完成 1–2 张卡开一次，锚定 `doc/runtime-audit-2026-12.md` §5 的 `Q1`–`Q10` 逐层深挖。

## 5. 架构不变量

- `Object` / `Resource` 的构造与注册只在主线程（`YR_ASSERT_MAIN_THREAD()` 强制）；worker 只处理 POD 字节与解码数据。
- 层依赖方向由 `tools/check_deps.py`（须先修实双引号 include 与 `yr/render/vk` 漏洞）与 CMake 共同强制；禁止任何反向 include 或前向声明偷渡。
- 平台窗口（GLFW）与 `VulkanBackend` 解耦；`engine/` 核心层（除渲染后端与薄平台窗口外）**零** Vulkan / GLFW / ImGui include。
- ImGui 仅允许存在于 Vulkan/demo 可选编译目标中，**只消费纯 POD 运行时诊断快照 + 发出少量受控调控命令**，绝不触碰场景树编辑；`YR_BUILD_VULKAN_BACKEND=OFF` 与 `runtime_headless` 必须始终全绿。
- `yr_render_iface` 只依赖 `core`/std；快照是纯值 POD + 缓冲视图/数据，不持有 scene/asset 指针。
- 第三方库（`stb_image`、`tinygltf`、VMA、BCn 编码器、Tracy、ImGui）必须严格隔离在 PRIVATE/可选 target 内，且不得绕开 sanitizer 插桩。
- 决策记录在 `doc/06-decisions.md`（D28–D34 与 M9/M9.5 相关；**D36** 为当前 M11 v1.0 封版主线，取代 D27、D35）。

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

Vulkan demo 在当前环境需要 Xephyr（原生 `:0` 会卡 GLFW；性能/帧抖动评测请用新增的离屏 Vulkan 模式或原生显示，不用 Xephyr 数据充当 GPU 绝对成绩）：

```bash
Xephyr :99 -screen 1280x720x24 -ac &
DISPLAY=:99 ./build/debug-vk/bin/yr_render_demo --frames 60
```

## 7. 提交风格

- subject 中文写清做什么，正文写清**为什么选这个方案、放弃了什么、量化变化是多少**，例如：
  - `fix(job): 调整 finishTask_ 任务体析构顺序以消除完成竞态`
  - `perf(vulkan): 以持久 Staging Ring 替换 waitIdle 纹理上传`
- 已提交的代码必须编译通过、相关 `asan`/`tsan` 测试全绿；不写空泛的 “update code”。
