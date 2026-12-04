# START HERE · 现在做什么

> **不知道接下来干什么时只看这篇。** 它只回答三件事：现在在哪、下一步做什么、碰到决策怎么办。
> 详细问题账本、单卡验收标准与面试追问清单见 [`runtime-audit-2026-12.md`](runtime-audit-2026-12.md)。

---

## 1. 当前状态

| 里程碑 | 状态 |
|---|---|
| **M0 工程地基** | ✅ 已完成（`v0.M0`：CMake / CI / Catch2 / assert / log） |
| **M1 句柄、容器、时间、字符串** | ✅ 已完成（Handle/SlotMap/Timer/StringId/ObjectID；M11 将用零 AI 手写版升级回填） |
| **M2 反射与对象模型** | ✅ 已完成（Object/ObjectDB/Variant/PropertyInfo/ClassInfo/ClassDB） |
| **M3 单线程 EventBus** | ✅ 已完成（subscribe / publish / post+flush） |
| **M4 场景树与主循环** | ✅ 已完成（Node/SceneTree/Transform/MainLoop/Clock/FrameStats + Engine + `runtime_headless`） |
| **M5 渲染契约与 NullBackend** | ✅ 已完成（`yr_render_iface` + `yr_render_null` + `render_extract`） |
| **M6 最小 Vulkan Bootstrap** | ✅ 已完成（窗口 / Device / Swapchain / N 帧在飞） |
| **M7 Snapshot 驱动画面** | ✅ 已完成（MainLoop 接线、DrawItem/Camera、dump/replay、soak） |
| **M8 序列化** | ✅ 已完成（`.scn` 文本、引用/连接、round-trip、headless 加载） |
| **M9 资源系统** | ✅ 已完成（AssetDatabase / streaming / PBR / Sponza 接入；M11 将彻底换血） |
| **M10 任务系统** | ✅ 已完成（MtQueue / JobSystem / DAG / `parallel_for` / 资产 worker；M11 将重写升级） |
| **M11 流式运行时、资产管线与 v1.0 封版** | 🔨 **当前主线（ADR D36）**：剥离冗余玩法 → P0 止血与观测 → 零分配与新 JobSystem → 离线 Cook + Vulkan Staging Ring + 诊断浮层 + Godot 4.x 对标 → 封版 `v1.0` |

**远期方向一句话**：M0–M10 基础闭环已完成 ✅ → **当前 M11（总预算 ~110–160h：寒假 2–3 周 + 新学期前 2 个月）完成核心换血并封版 `YRuntime v1.0`** → 大二下后半聚焦投递、刷题、面试与 UE5 商业引擎源码对照。

进度**只在两处维护**：根 `README.md` 的里程碑表（对外）+ `02-roadmap.md` 的 checkbox（对内）；具体每张换血卡的细颗粒度进度在 [`runtime-audit-2026-12.md`](runtime-audit-2026-12.md) 勾选。

---

## 2. 下一步：M11 · 大场景流式运行时、资产管线与 v1.0 封版

**战略重定位背景（2026-12-04，ADR D36 取代 D27 与 D35）**：
- 全库深度审查暴露：旧 D27（AI 默认写核心）留下了多处面试必穿帮的底层隐患（Vulkan 材质 GPU UAF、`waitIdle()` 停顿、`HOST_VISIBLE` 网格、每资源 `vkAllocateMemory`、`JobSystem` 析构竞态、5 次纹理深拷贝、`check_deps.py` 漏检双引号 include、Sponza `p95` 稀释漏洞）；
- 旧 D35 的 Pacman 玩法偏应用层且污染分层（引入 `engine/gameplay` 与 `SceneTree::inputState_` 后门），不符合**引擎运行时 / 资产管线 / C++ 客户端底层**求职目标；
- 确立新主线：**彻底剥离冗余玩法，把 `YRuntime` 打磨成具备离线增量 Cook、零停顿 Vulkan 流式上传、稳态 0 堆分配、极简数据驱动诊断浮层和 Godot 4.x 严谨对标数据的硬核运行时作品，按期封版 `v1.0`**。

**两阶段推进计划（详细卡片与代码证据见 [`runtime-audit-2026-12.md`](runtime-audit-2026-12.md)）**：
1. **Phase 1（寒假 2–3 周，约 45–60h）：瘦身 + P0 止血 + 观测底座 + P1-B 核心回填**
   - **`P0-00` 架构瘦身**：彻底移除 `engine/gameplay`、`tests/gameplay`、`pacman.scn` 与 `SceneTree::inputState_` 后门；Sponza 自由漫游相机改为 `apps/render_demo` 轻量控制；
   - **`P0-01`~`P0-07` 止血与观测**：修实 `check_deps.py` / CI TSan / 第三方 sanitizer；清零 UAF、竞态与假线程安全；解耦平台窗口与 `VulkanBackend`；接入 Tracy + 离屏 Vulkan 模式拿到可信改造前基线；
   - **`P1-B` 底层组件回填与零分配**：把零 AI 手写的 `SlotMap`、`FrameArena`、`FixedPool`、并发队列/DAG 回填进 `YRuntime`，打通稳态单帧 **0 堆分配**与可压测新 `JobSystem`。
2. **Phase 2（新学期前 2 个月，约 70–100h）：P1-A 资产管线 + Vulkan 零停顿流式 + 诊断浮层 + 封版**
   - **`P1-A1` 离线增量 `yr_cook`**：glTF → 对齐二进制 `.yrmesh` + 预生成 mipmap 与 **BCn 块压缩纹理**（复用成熟轻量编码库）+ Content Hash 增量缓存；
   - **`P1-A2` 池化异步流式**：Mesh/纹理全上 `JobSystem` worker + LPT 调度 + Scratch Pool 消除 64 MiB `mmap` 缺页风暴 + 上传后释放 CPU 像素/顶点；
   - **`P1-A3` Vulkan 内存与零停顿上传**：接入 **VMA** + 亲手实现 **Graphics Queue 持久映射 Staging Ring Buffer + Fence 异步分帧上传**（零 `waitIdle()`，Mesh 进 `DEVICE_LOCAL` VRAM，合并 Barrier，可见性与 GPU 驻留解耦）；
   - **`P1-A4` 诊断浮层、轻量热重载（可降级项）与终局对标**：在 Vulkan/demo 可选目标中接入极简 ImGui 诊断浮层（消费 POD 快照 + 少量受控调控，绝不做场景编辑）；完成 5 次中位数冷/热缓存、流式窗口 P99 与 **Godot 4.x** 同场景量化对标报告，封版 **`v1.0`**。

**明确不做（硬护栏）**：传统 GUI 场景编辑器（Hierarchy/Inspector/Gizmo/Undo-Redo）、任何新渲染特效（IBL/SSAO/SSR/Bloom/TAA/Deferred/RT）、脚本 VM、物理引擎、网络同步、独立 Transfer Queue 与自研显存子分配器（后两者入 Stretch）。

---

## 3. 决策协议（碰到再决定，不用凭经验）

按顺序套用，命中就停：

| # | 规则 |
|---|---|
| **R1** | 文档里已有倾向的（`01-architecture.md`、`06-decisions.md` 的 ADR）**直接照做，不重新讨论** |
| **R2** | 两个方案都行 → **选代码更少、概念更少、更能保按期封版的那个** |
| **R3** | 不确定要不要做 → 现在不做，进 `02-roadmap.md` Stretch，不塞进当前卡片 |
| **R4** | 只有“影响 ≥1 天工作量”或“改起来很贵”的选择，才值得停下来讨论 |
| **R5** | 理论极值 / 可预测边界（如 generation 回绕）→ 用纯 helper 静态测试覆盖边界算术即可 |
| **R6** | 与求职/核心理解无关的外围完备性不做；**单张卡超期 3 天立刻按 D36 降级，保底线与封版节点** |

**讨论完怎么落地**：绝大多数问题**在对话里解决掉就完了，不产生新文档**。只有满足下面任一条才写进 `06-decisions.md`：
1. 改变了**模块边界或依赖方向**；
2. **改起来很贵**（如内存/同步模型、资源格式契约、人机分工边界）。

---

## 4. 分工与带练工作流（D36 取代 D27）

为根治“看懂 AI 代码 ≠ 自己写得出、扛不住二面追问”的问题，按以下规则分工与开会话：

| 归你（人，核心手写） | 归 AI（红队 + 架构拷打 + 外围苦力） |
|---|---|
| 轨道 1 零 AI 独立组件（`SlotMap` / `FrameArena` / `FixedPool` / 并发队列与 DAG）及回填 | 开工前写**会稳定失败的红灯复现测试**与边界/并发压力测试 |
| `P0` 关键并发/生命周期修复、Staging Ring 状态机、`yr_cook` 核心格式与流式控制流 | 架构拷打（`/grill-me` / `/plan`）与**独立新对话毒舌 Code Review**（只指反例，不代写核心） |
| 拍板所有权、线程/GPU 同步点、内存预算与失败语义 | 外围工程胶水：CMake、VMA/ImGui/Tracy 接线、CLI、格式与文档同步 |
| 每完成 1–2 张卡，脱稿过关 `runtime-audit-2026-12.md` §5 对应面试追问 | 扮演大厂一面/二面面试官做 3 层连环深挖并指出盲区 |

**单卡五步微循环**（一卡一对话，做完 commit 就换新会话）：
1. **先红灯/先量化** → 2. **自己先写方案草稿、用 `/grill-me` 拷打拍板** → 3. **纯手写核心代码** → 4. **新开干净对话做毒舌 Review + 红队压测（Debug/ASan/TSan 全绿）** → 5. **写“为什么”的 Commit + 3 分钟脱稿面试收口**。

### 每步 Review 必查六条
1. 新增的所有者是谁？生命周期和析构顺序（含 GPU Fence/线程 join）对不对？
2. 异常或失败路径有没有半成品、泄漏或死锁？
3. 稳态热路径有没有引入新的每帧堆分配、深拷贝或锁争用？
4. 有没有提前引入空心抽象（如无收益的假 DOD）？
5. 公开头与核心层有没有被 Vulkan / GLFW / ImGui 污染？
6. `YR_BUILD_VULKAN_BACKEND=OFF`、ASan、TSan 是否仍全绿？

**卡住时的排障顺序**（不要第一步就让 AI 贴答案）：
① 把问题写成一句话 → ② 20 行最小复现 → ③ `gdb` / ASan / TSan / Tracy / `perf` 缩小范围 →
④ 读 Godot 对应源码（`04-godot-study.md`）或 Vulkan Spec → ⑤ 这时再问 AI，且要求“只讲原理和反例，不给完整代码”。

---

## 5. 其他文档什么时候看

| 文档 | 什么时候打开 |
|---|---|
| ⭐ [`runtime-audit-2026-12.md`](runtime-audit-2026-12.md) | **每次选卡开工前、埋点采集前、收口模拟面试前** |
| [`02-roadmap.md`](02-roadmap.md) 的 M11 节 | 核对里程碑总范围与 Stretch 边界时 |
| [`06-decisions.md`](06-decisions.md)（特别是 D28–D36） | 做架构取舍前，先查历史决定 |
| [`01-architecture.md`](01-architecture.md) & [`layers/`](layers/) | 修改某层接口/不变量前 |
| [`04-godot-study.md`](04-godot-study.md) | 对照 Godot 4.x 实现与做 Sponza 外部基线前 |
| [`05-engineering.md`](05-engineering.md) | 查构建/测试/CI/规范时 |
| [`07-portfolio.md`](07-portfolio.md) | v1.0 封版提炼简历与面试题库时 |

---

## 6. 记录方式

记录只有三种高频载体：
- **commit message**：第一行说“做了什么”，**正文说“为什么选它、放弃了什么、量化数据变化是多少”**；
- **`06-decisions.md` 的 ADR**：只记架构级取舍（满足 §3 的两条条件）；
- **`runtime-audit-2026-12.md` / `02-roadmap.md` 的 checkbox + 根 `README.md` 里程碑表**：记录进度。
