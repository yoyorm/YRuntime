# M11 任务卡说明与索引（轻量化节奏）

> **定位**：任务卡记录当前阶段的边界与验收标准，对应总账本 [`doc/runtime-audit-2026-12.md`](../runtime-audit-2026-12.md) 与 `AGENTS.md` §2–§4。
> **推进原则（2026-12-05）**：P0 工程卫生项由 AI 直接分批清完（用户验收测试与 5 行摘要）；3 个核心专题（异步流式/`yr_cook`、VMA + Staging Ring、稳态 0 分配 + 诊断浮层与 Godot 对标）拆小阶段精学、亲手跑剖析并用 2–3 个面试短问收口。
> 历史归档卡片存放在 [`finished/`](finished/)。

## 当前 P0 止血批（可委托 AI 依次清完）

| 卡片 | 主题 | 状态 | 对应面试点 |
|---|---|---|---|
| [`p0-00-strip-gameplay.md`](p0-00-strip-gameplay.md) | 彻底剥离冗余玩法与 `SceneTree` 跨层后门 | 已完成（`9bda184`） | 分层隔离 |
| [`p0-01-gates-sanitizers-tests.md`](p0-01-gates-sanitizers-tests.md) | 修实架构门禁、第三方 Sanitizer 与静默失效测试 | 已完成（`96ffa94`） | `Q9` |
| [`p0-02-object-memory-safety.md`](p0-02-object-memory-safety.md) | 修复对象、内存与事件基础层 UAF / 异常安全 / 假线程安全 | 待执行（建议按下面审查裁剪） | `Q4` |
| [`p0-03-job-system-hardening.md`](p0-03-job-system-hardening.md) | 修复 `JobSystem` 析构竞态、双重锁与异常死锁 | 待执行（建议最小止血，防与 `P1-B3` 返工） | `Q3` |
| `P0-04`（见[总账本](../runtime-audit-2026-12.md#p0-04--修复-assetdatabase--jobloadbackend-空转气泡取消与状态一致性)） | 修复 `AssetDatabase` / `JobLoadBackend` 空转气泡、取消与状态一致性 | 待建卡 / 待执行 | `Q2` `Q8` |
| `P0-05`（见[总账本](../runtime-audit-2026-12.md#p0-05--修复-scenetree--mainloop-生命周期顺序与-uaf)） | 修复 `SceneTree` / `MainLoop` 生命周期顺序、UAF 与 `TransformStore` 去留 | 待建卡 / 待执行 | `Q7` |
| `P0-06`（见[总账本](../runtime-audit-2026-12.md#p0-06--止血-vulkanbackend-的-gpu-uaf窗口解耦与最小正确性)） | 止血 `VulkanBackend` GPU UAF、255 材质硬上限与 GLFW 窗口解耦 | 待建卡 / 待执行 | `Q1` |
| `P0-07`（[`p0-07-tracy-integration.md`](p0-07-tracy-integration.md) / [总账本](../runtime-audit-2026-12.md#p0-07--建立可信的观测底座tracy--离屏-vulkan--严谨基线)） | 接入 Tracy 与离屏 Vulkan 基线模式，固化改造前实测基线 | Tracy 底座已完成（待用户 Review；离屏与基线待续） | `Q2` `Q10` |

---

## P0 各阶段需求依据与过度防御 / 过度设计审查

> **核心原则**：P0 的唯一目的是在改造主线（稳态 0 堆分配、`yr_cook` + 异步流式、VMA + Staging Ring、Tracy/Godot 对标）开工前，把**真会炸、会造成错误测量、或阻塞架构演进**的地雷清掉；绝不在将被重写的旧模块或理论极端场景上耗费工时。

| 阶段 | 基于什么需求（为什么非做不可） | 是否存在过度防御 / 过度设计 / 返工风险 | 务实收敛建议 |
|---|---|---|---|
| **`P0-00`**<br>剥离玩法 | 对齐 D36 引擎运行时/资产管线定位；清理 1605 行低 ROI 的 `engine/gameplay` 与 `SceneTree::inputState_` 跨层偷渡后门。 | **无**。纯粹架构减法，让依赖图与代码规模更轻量。 | 已完成（`9bda184`）。 |
| **`P0-01`**<br>门禁与测试 | 没有真实门禁和开启 `-O2`/Sanitizer 的第三方编译基线，后续性能数据不可信（98s 含 `-O0` 假象），并发竞态也测不出来（实测确实抓出 24 例 `JobLoadBackend` TSan 竞态与 `snapshot_io.cpp:361` 真 bug）。 | **局部偏细，整体值得**。`test_check_deps.py` 数字分隔符边界测试、`NullBackend` 调用方补 `initialize` 略偏工程细节，但已在当前完成态下带来高门禁可信度。 | 已完成（`96ffa94`），无需返工。 |
| **`P0-02`**<br>对象/内存/事件 | ① `Ref::operator=(Ref&&)` 先 `release()` 再读 `other.ptr_` 会导致父持子链式移动赋值直接堆 UAF；<br>② `RefCounted` 用 `std::atomic` 却调无锁 `ObjectDB`，制造“可跨线程释放 `Ref<Texture>`”的假线程安全陷阱（与 Phase 2 异步流式释放语义直接冲突）；<br>③ `EventBus::unsubscribe()` 永不释放已退订回调、`Subscription` 晚于 `EventBus` 析构 UAF；<br>④ `Variant` `assign()` 缺 `std::move` 与 `copyFrom` 异异常先改 `type_`。 | **存在明显过度防御**：按 D14 本项目**不使用异常做控制流**，且不会触发内存受限 OOM 回滚；为理论 `bad_alloc` 专门做 `ObjectDB` `freelist_` 预留或异常注入测试、以及为 `Assert` 的多线程并发 `reportAssert` 写复杂原子重入压测，属于典型的**防御与真实场景脱节**。 | **保留核心 4 项真 bug**：① `Ref` 用先取指针/后释放语义修 UAF；② `RefCounted` 去掉 `atomic` 并给 `ObjectDB`/`StringInterner`/`EventBus` 统一加 `YR_ASSERT_MAIN_THREAD()` 承认主线程所有权；③ `EventBus` 退订释放回调与析构解绑；④ `Variant` 补 `std::move`、去虚假 `noexcept`、极简先构后毁。**砍掉** OOM/异常注入类单测与过度封装。 |
| **`P0-03`**<br>`JobSystem` 止血 | Phase 2 网格/纹理解码全部上 `JobSystem`；当前 `finishTask_` 先设置 `completed=true` 并唤醒等待方、返回时才析构 `job.task`，若任务捕获调用方栈上守卫或 `Ref`，`waitAll()` 返回后会触发真实栈 UAF / 跨线程析构；`waitAll()` 缺 `continue` 还会每帮一个任务多加两次互斥锁并误睡 `cv_`。 | **返工与过度防御最重**：`P1-B3` 很快要用定长内联 Callable + `FixedPool` + Work-Stealing 重写 `engine/job`；若按原卡片在 `P0-03` 对旧 `JobSystem` 大拆 `MtQueue`、做 `jthread`/任务异常全回滚状态机、兜底 `hardware_concurrency()==0`，属于明显重复劳动与过度设计。 | **收敛为最小 10–20 行止血**：① `finishTask_` 在设 `completed=true` 前用局部作用域销毁 `job.task`；② `waitAll()` 补回 `continue;` 消除冗余锁；③ 对 worker 内部调 `wait`/`waitAll` 与跨池 `deps` 加 `YR_ASSERT` 防呆（1 行断言）。**不做**异常回滚状态机与内部结构大改，重头改造统一进 `P1-B3`。 |
| **`P0-04`**<br>资产异步与预算 | Phase 2 池化流式的直接前哨：`JobLoadBackend::execute` 不调 `drainPending()` 实测导致 worker 空等主线程下一帧（Sponza demo 比 probe 慢 0.91s）；切场景 `clear()`/`evict()` 缺取消与代际 token 会导致旧结果污染；`pump(0, maxMesh)` 提前 `return` 跳过网格与同帧 GC 误杀独立 `requestLoad()` 都是真逻辑错误。 | **存在中等返工风险**：`P1-A2` 会引入固定数量 + 固定尺寸的 Scratch Buffer Pool 来天然控制并发解码内存上限；如果在 `P0-04` 提前设计一套复杂的“在飞+已完成动态精确字节预算账本”，很快会被 `P1-A2` 架构替换。 | **聚焦真链路问题**：补上 `execute()` 后安全续杯（`JobSystem(0)` 内联模式注意非递归循环）、请求 generation token、修正 `pump(0, N)` 与同帧 GC 标记、`disk_file_access` 补 2 行 `is_regular_file` 检查。不做复杂动态字节预测器。 |
| **`P0-05`**<br>场景与主循环 | `MainLoop` 先 `refreshTransforms()` 再 `flushDeletions()` 导致帧内删除/调整树后的世界变换错后一帧；`Engine::run()` 缺 `clock_.reset()` 会把场景加载几秒钟一次性灌入首帧物理步；`Node` 脱离树后的悬垂 `transformOwner_` 与 `emitSignal` 自毁是真 UAF 漏洞。 | **存在一个关键过度设计陷阱**：原设计中 `TransformStore` 把 `Mat4` 单独塞进 `SlotMap`，既没有紧凑遍历也没有真 SoA，反而带来悬垂指针与每次 `getGlobalTransform()` 的两次间接寻址。若为补漏洞而在 `P0-05` 把 `TransformStore` 改造成重型拓扑序 SoA，对仅 ~405 个渲染节点大炮打蚊子，纯属过早/过度设计。 | **直接做减法（删掉空壳）**：建议直接移除 `TransformStore`、`Mat4` 内联回 `Node`（一次消除悬垂 `transformOwner_` UAF 与无谓间接寻址）；保留 `MainLoop` 既有阶段编号，仅修正 `flushDeletions`→`refreshTransforms` 顺序、`clock_.reset()` 与 `emitSignal` 存活守卫。 |
| **`P0-06`**<br>Vulkan 与解耦 | 既是真实崩溃止血，也是 `P0-07` 离屏基线 + Phase 2 VMA/Staging Ring/ImGui 的前提：`materials.erase()` 立刻释放 GPU 正在使用的 `DescriptorSet` 是全库最高危真实 UAF；255 材质硬上限会限制大场景；GLFW 与输入硬焊进 `VulkanBackend` 既造成 `GlfwInputSource` 析构序风险，又直接阻塞无窗口离屏性能评测与 ImGui 剥离。 | **边界需严格锁死**：拆分平台窗口极易顺手过度设计成通用跨平台 Windowing 抽象层（项目 D12 明确 Linux-first），或演进成自定义 Descriptor Allocator；Shader 顺手修明显错误即可，严禁扩出新渲染特效。 | 拆出薄的 RAII `PlatformWindow`（仅封装 `GLFWwindow*` 创建/销毁/resize 与 Surface）；`DescriptorPool` 用 `vector` 满即追加，不做通用内存池；GPU 删除走已有的 2-slot 延迟释放队列；Shader 只修 `discard` 顺序与非均匀缩放法线。 |
| **`P0-07`**<br>基线观测 | **简历可信度的生命线**。没有同一软硬件口径下“改造前”的 Sponza 加载拆解、`VmHWM`、严格流式窗口 P50/P95/P99/Max 与单帧 `malloc` 次数基线，Phase 2 的离线 Cook、Scratch Pool 与 Staging Ring 就失去客观对比参照，容易被面试官质疑数据造假。 | **存在发散风险**：`benchmarks/` 里零散微基准（`bench_slot_map` 空洞遍历、`bench_jobs` False Sharing 等）若与基线耦合，容易把 `P0-07` 拉长成全面基准改造工程。 | 只做高价值主链路：接入 Tracy CPU/GPU 关键 Zone + 为 `yr_render_demo` 加离屏 Vulkan 模式 + 导出改造前 5 次中位数 Sponza 基线与单帧 `malloc` 基线数据。其余旧微基准按需顺手改或放着不动。 |
