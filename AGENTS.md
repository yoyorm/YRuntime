# YRuntime — Agent Context

> 这个文件是**跨会话的上下文锚点**。新会话先读它，再读 `doc/START-HERE.md` 与 `doc/render-audit.md`；聊天记录不是权威。
> 最近更新：2026-12-30（ADR D37 收敛）

## 1. 项目一句话

YRuntime 是一个 C++20 游戏运行时学习项目：Object/SceneTree/EventBus/MainLoop + 异步资产管线 + 任务系统 + Snapshot 驱动的 Vulkan 渲染后端。
**当前定位（ADR D37）**：普通个人项目，严控复杂度、拒绝过度工程化与全库大重写。M0–M10、玩法剥离（`P0-00`）、门禁/Sanitizer 修实（`P0-01`）、Tracy CPU/GPU 剖析底座（`P0-07` 子步 1）与快速测试体系均已完成；下一步聚焦 **1 个高含金量渲染系统底层切口**（Tracy 实测 Sponza 瓶颈 → 干掉上传路径 `vkQueueWaitIdle`，改为 Fence + 持久 Staging Ring 异步分帧上传 + 修复材质 `DescriptorSet` GPU UAF → Tracy/RenderDoc 前后实证），完成后即收尾封板。

## 2. 当前推进边界（抓大放小，严防范围膨胀）

- **当前唯一主线（渲染系统底层切口）**：
  1. 用现有 `profile-vk` + Tracy/RenderDoc 拿到改造前真实 Sponza 上传与渲染基线；
  2. 修复 `VulkanBackend` 材质释放导致的 GPU `DescriptorSet` UAF，消除 255 材质硬上限；
  3. 干掉 `createGpuTextures` 中的 `graphicsQueue().waitIdle()` 同步停顿，改为 Graphics Queue 上的 **Fence + 持久映射 Staging Ring 异步分帧上传**（按需将 Mesh 同步迁入 `DEVICE_LOCAL` VRAM 并合并批内 Barrier）；
  4. 对比前后 Tracy 火焰图与 RenderDoc 抓帧结果，产出简洁可复现的实证总结。
- **明确不做（硬护栏）**：160h 全库大重写、离线 `yr_cook`/BCn 烘焙管线、ImGui 场景编辑器或诊断浮层、AI-Native 控制面/回滚外壳、任何新渲染特效（IBL/SSAO/SSR/Bloom/TAA/Deferred/RT）、脚本 VM、物理引擎、网络同步、玩法节点、独立 Transfer Queue 与自研显存子分配器。

## 3. 人机分工、子代理与防过载对话铁律（必须严格遵守）

**默认由 AI 编写与维护代码，用户主导关键设计拍板、代码 Review 确认与性能剖析验证（未经用户同意不擅自开启新的大块代码改造）。**

1. **子代理模型硬规定**：后续如需要启动子代理或 Swarm，**一律使用 `Helium` 模型，不使用 `Hydrogen` 模型**；任务完成后及时清理已结束的子代理。
2. **单次回复防话痨上限**：
   - 默认单次回复控制在 **1 屏以内（≤15 行）**，一次只讲 **1 件事**，不一次倒出长篇大论或多模块追问；
   - 仅在用户主动要求“展开讲讲”或“做一次完整调查总结”时，再展开底层细节或长清单。
3. **先干后讲（极简短报）**：
   - 改完代码并自测通过后，只用 **3–5 句白话**汇报：① 改了什么机制；② 最关键的 **1 个**设计取舍；③ 用户怎么一眼跑出/看到效果。
4. **极简 Review（最多 1–2 点）**：
   - Review 只指出 **1–2 个真会导致崩溃 / 数据错 / 面试被问死**的硬伤；风格或理论极端 OOM 等细枝末节直接静默处理，不做过度防御。

## 4. 质量红线

- **禁止隐藏或敷衍测试**：严禁使用 Catch2 `[.]` 藏测试；修 Bug 必须先确认有稳定复现的回归测试；并发测试用原子/条件变量门栓，禁用硬编码 `sleep_for` 赌时序。
- **禁止虚荣与稀释性能数据**：严禁拿 Debug `-O0` 当基线、严禁用大量空闲稳态帧稀释流式窗口 P95/P99；性能报告须标明硬件、构建 preset、样本区间与真实数字。
- **每次改动门禁必绿**：提交前确认 `debug` / `asan` / `tsan` / `check_format.sh` / `check_deps.py` / `git diff --check` 通过。

## 5. 架构不变量

- `Object` / `Resource` 的构造与注册只在主线程；worker 只处理 POD 字节与解码数据。
- 层依赖方向由 `tools/check_deps.py` 与 CMake 共同强制；禁止反向 include 或前向声明偷渡。
- `engine/` 核心层（除 `engine/render/vulkan/` 外）**零** Vulkan / GLFW include；`YR_BUILD_VULKAN_BACKEND=OFF` 与 `runtime_headless` 必须始终全绿。
- `yr_render_iface` 只依赖 `core`/std；快照是纯值 POD + 数据缓冲，不持有 scene/asset 指针。
- 第三方库（`stb_image`、`tinygltf`、Tracy）严格隔离在 PRIVATE/可选 target 内，且不绕开 sanitizer 插桩（`yr_base_flags`）。
- 决策记录在 `doc/06-decisions.md`（**D37** 为当前主线）。

## 6. 构建与验证

```bash
cmake --build --preset debug && ctest --preset debug
cmake --build --preset asan && ctest --preset asan
cmake --build --preset tsan && ./tools/ctest_tsan.sh

# Vulkan 与 Tracy 剖析预设
cmake --build --preset debug-vk && ctest --preset debug-vk
cmake --build --preset profile-vk

./tools/check_format.sh
python3 tools/test_check_deps.py -v && python3 tools/check_deps.py -v
git diff --check
```

Vulkan demo 在当前桌面环境如需嵌套显示，可用 Xephyr（注意不把 Xephyr 软合成帧率当 GPU 绝对成绩）：

```bash
Xephyr :99 -screen 1280x720x24 -ac &
DISPLAY=:99 ./build/debug-vk/bin/yr_render_demo --frames 60
```

## 7. 提交风格

- Commit message **仅使用简洁单行 subject**（`<type>(<scope>): <一句话做什么>`），**不写多行说明或正文**；
- 改动原因、关键取舍与实测验证记录统一写入文档（任务记录进 `doc/tasks/`，架构取舍进 `doc/06-decisions.md`，层契约进 `doc/layers/<层>.md`）。
- 已提交代码必须编译通过、相关 `asan`/`tsan` 测试全绿。
