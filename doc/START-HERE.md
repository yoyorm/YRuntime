# START HERE · 现在做什么

> **每次开工只看这篇**。详细渲染底层调查见 [`render-audit.md`](render-audit.md)，架构取舍见 [`06-decisions.md`](06-decisions.md)（ADR D37）。

---

## 1. 当前状态

| 里程碑 | 状态 |
|---|---|
| **M0–M10** | ✅ 全部完成（Core / Math / Object / Event / Scene / MainLoop / Snapshot / Vulkan PBR / Serialize / Asset Streaming / JobSystem + TSan） |
| **M11 工程清理与观测** | ✅ 已完成：`P0-00` 剥离 gameplay、`P0-01` 修实 `check_deps.py` 与第三方 Sanitizer/TSan CI、`P0-07` 子步 1 接入 Tracy CPU/GPU 剖析、精简测试提速（全量 `ctest` 1.1s–5.3s） |
| **M11 渲染底层收口（下一步）** | 🔨 **ADR D37**：Tracy/RenderDoc 实测基线 → 修复材质 `DescriptorSet` GPU UAF → 消除 `vkQueueWaitIdle`（Fence + 持久 Staging Ring 异步分帧上传）→ 实证对比封板 |

---

## 2. 下一步聚焦（ADR D37，严控复杂度）

放弃原 D36 的 160h 全库大重写（不再做离线 `yr_cook`/BCn、ImGui 浮层或全库手写替换），也放弃无物理动态闭环的 AI-Native 控制面外壳。只切 **1 刀最硬、100% 真实的渲染系统底层瓶颈**：

1. **先观测**：用已接好的 `profile-vk` + Tracy 与 RenderDoc 抓出 Sponza 真实上传卡顿与渲染帧分布；
2. **修真崩溃**：把 `VulkanBackend` 材质 `DescriptorSet` 释放纳入帧延迟销毁队列（消除 GPU UAF），解除 255 材质硬上限；
3. **消同步停顿**：干掉 `createGpuTextures()` 中的 `graphicsQueue().waitIdle()`，改为 Graphics Queue 上基于 **Fence 的持久映射 Staging Ring 分帧异步上传**（并按需将 Mesh 迁入 `DEVICE_LOCAL` VRAM、合并批内 Barrier）；
4. **实证封板**：对比改造前后 Tracy 火焰图与 RenderDoc 帧数据，收尾封板。

**明确不做**：GUI 编辑器 / ImGui 浮层、新渲染特效（IBL/SSAO/Bloom/Deferred/RT）、离线 BCn 烘焙、脚本 VM、物理引擎、网络同步、独立 Transfer Queue。

---

## 3. 决策协议（命中就停）

| # | 规则 |
|---|---|
| **R1** | 已有 ADR（`06-decisions.md`）直接照做，不反复重议 |
| **R2** | 两个方案都行 → 选**代码更少、概念更少、能尽快跑出实测数据**的那个 |
| **R3** | 不确定要不要做 → 放进 `02-roadmap.md` Stretch，不塞进当前改动 |
| **R4** | 个人学习项目不做过度防御（如 OOM 极端回滚、无消费者的抽象层） |

---

## 4. 协作与记录规则

- **协作方式**：AI 负责编写与维护代码、测试与文档；用户负责关键架构拍板、代码 Review 与亲手跑剖析验证（未经用户同意不开启大块改造）。子代理统一使用 **Helium** 模型。
- **提交规范**：Commit message **仅写简洁单行 subject**（`<type>(<scope>): <一句话做什么>`），改动说明、取舍与实测数据写入 `doc/tasks/` 或 `doc/06-decisions.md`。
- **进度维护**：只在根 `README.md` 里程碑表与 `doc/02-roadmap.md` 两处同步。
