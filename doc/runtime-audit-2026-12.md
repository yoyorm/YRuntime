# YRuntime 深度工程审查、M11 换血任务账本与面试自检清单（2026-12）

> **定位**：M11 正式重定位后的唯一细粒度执行账本（对应 `doc/06-decisions.md` **ADR D36**）。本文档只记录真实问题证据、单卡边界、验收标准与面试追问，**不预设核心代码/头文件模板**。
> **目标标尺**：双非本科计算机大二 → **大二下后半面试/投递准备 & 2028 大三暑期大厂实习（游戏引擎运行时 / 引擎工具链与资产管线 / C++ 客户端底层架构）**。
> **投入预算与节奏**：**寒假 2–3 周中等投入（约 45–60h）+ 新学期前 2 个月（约 70–100h）**，总计 ~110–160h 完成全套并正式封版 **`YRuntime v1.0`**。
> **协作铁律（对齐 `AGENTS.md` §3 & D36）**：核心热路径你亲手写，AI 负责红灯复现/边界测试、独立新对话毒舌 Review（只指反例不代写）与外围胶水。单卡固定走五步——**① 先红灯/先量化 → ② 你出方案、`/grill-me` 拷打拍板 → ③ 纯手写核心 → ④ 新对话 Review 与压测全绿 → ⑤ 写“为什么”的 Commit + 3 分钟脱稿面试收口**。

---

## 0. 核查边界与未核查声明

- **已全量阅读**：`engine/**`（全部 14 个子模块源码与 Vulkan GLSL 着色器）、`apps/**`、`benchmarks/**`、`tools/**`、`tests/**`（59 个 `.cpp`）、28 份 `CMakeLists.txt`、`CMakePresets.json`、`.github/workflows/ci.yml`、4 份性能报告（`doc/m9-*.md`）。
- **未核查范围**：
  1. 外部资产 `/home/yoyorm/Storage/Models/main1_sponza` 磁盘原文件（未逐张核对 PNG 位深与压缩参数）；
  2. `third_party/tinygltf/tinygltf_json_c.h` 与 `third_party/stb/stb_image.h` 中非 PNG/线程安全外的上游代码；
  3. 未在本次审查中现场执行构建、`ctest` 或 `yr_render_demo` 实跑（结论均来自源码静态核验与仓库已有报告交叉比对）。

---

## 1. 模块现状总览：扎实资产 vs 面试高危雷区

| 模块 | 当前评级 | 扎实资产（保留） | 面试高危雷区（必须清理） |
|---|---|---|---|
| `engine/core` & `math` | 良（有硬伤） | Vulkan `[0,1]` 深度数学公式；`SlotMap` 10 万次模型测试 | `SlotMap` 5 个 `vector` 造成 3 次 cache miss；`ObjectID` 在 `core` 前向声明 `ObjectDB`；`assert.cpp:6-7` `g_handling` 非原子 Data Race；`StringInterner` 无锁且 2–3 次散乱堆分配 |
| `engine/job`（手写核心） | 中 | 手写 `MtQueue` + `JobSystem` + DAG + work-helping 基本通路 | `finishTask_` 在通知完成后才析构 `job.task`（栈 UAF / 跨线程析构）；双重全局锁 + `waitAll()` 缺 `continue`；`cv_.notify_all()` 惊群；异常路径死锁/`terminate`；`parallelFor` 每批多次堆分配 |
| `engine/object` / `event` / `serialize` | 中偏低 | `EventBus::publish` 重入保护；`VariantCodec` `to_chars/from_chars` 精确往返 | `RefCounted` 原子计数 + 无锁 `ObjectDB` 假线程安全陷阱；`Ref::operator=(Ref&&)` 移动赋值 UAF；`Variant` 拷贝赋值异常双释放 UB + 虚假 `noexcept` + 忘 `std::move`；`EventBus::unsubscribe` 永久泄漏回调 + `post()` 逐事件 `make_unique` |
| `engine/scene` & `gameplay` | 隐患密集 | `PropagationGuard` 重入保护；`tests/scene` 154 个生命周期/格式测试 | `TransformStore` 空心假 DOD；4 处 UAF/失效（`setTree(nullptr)` 悬垂 `transformOwner_`、僵尸 `queueFree` 跨树偷删、`emitSignal` 自毁、`BoxCollider` 迭代失效）；`BoxCollider`/`MoveMotor` 每帧 `O(T·N)` 全树 `dynamic_cast`；`[ext_resource]` 全链路死代码 |
| `engine/engine` & `render/iface` | 骨架好、实现粗 | `yr_render_iface` 编译期零图形 API 污染；POD 快照与 replay 机制 | `snapshot_io.cpp:361` `kMeshVertexBytes + 8` 导致多顶点网格解码必败；`RenderExtractSystem` 每帧建 3 个 `unordered_set` + 2× `dynamic_cast`/节点 + 全量深拷贝 + 可见性与 GPU 驻留强耦合；`MainLoop` 先 `refreshTransforms` 后 `flushDeletions`；`Engine` 被 `render_demo` 绕过 |
| `engine/asset` | 中偏低 | 纹理解码跑在 worker 且不在 I/O 持锁 | `JobLoadBackend::execute` 完成不调 `drainPending()`（worker 空等下一帧）；无取消/无 generation token；异常致析构死锁；`deferMeshes` 仍在主线程串行建；`loadGltfScene` 失败回滚失效；`yr_asset_thirdparty` 绕开 sanitizer 与 Debug `-O2` |
| `engine/render/vulkan` | **最高危雷区** | `vk::raii` 基础管线 + Dynamic Rendering + Sync2 跑通 374 万面 Sponza | 每资源单调 `vkAllocateMemory`（无 VMA/子分配器）；Mesh 全放 `HOST_VISIBLE` 而非 VRAM；每批纹理上传 `graphicsQueue().waitIdle()`；**材质 `erase` 直接释放 GPU 在飞 `DescriptorSet`（真实 UAF）**；255 材质硬上限；上传前多做一次整图拷贝；GLFW 窗口/输入焊死在 `VulkanBackend`；无 mipmap/剔除/排序；Shader `discard` 在 `dFdx` 之前 |
| CMake / 门禁 / 测试 / 报告 | 表面严、实多漏 | `CMakePresets` + GCC/Clang 矩阵 + 147 条克制提交 | `check_deps.py` 抹掉所有 83 条 `#include "..."` 且 `yr/render/vk` 误归 `render_iface`；`test_ref_counted.cpp` 全套 7 条测试用 `[.]` 藏掉；CI 不跑 TSan 不编 Vulkan；Vulkan 测试 0%；Sponza `pump p95 = 6.3 µs` 与 `E10` 存在严重的统计学稀释漏洞 |

---

## 2. 明确「不做清单」（D36 硬护栏，严防跑偏）

1. **不做任何新渲染特效**：IBL、SSAO、SSR、Bloom、TAA、Deferred、CSM、粒子、后处理一律冻结。
2. **彻底剥离 `engine/gameplay` 与 Pacman 玩法**（见 `P0-00`）：不再维护或扩展任何玩法节点，清理 `SceneTree::inputState_` 偷渡指针，换取最干净的运行时分层。
3. **不做传统 GUI 场景编辑器**：不做 Hierarchy / Inspector 节点编辑 / Gizmo / Undo-Redo；可选 ImGui **仅限只读诊断浮层 + 少量受控调控**（隔离在 Vulkan/demo 可选 target 内，核心层与 headless 零依赖）。
4. **不做脚本 VM、物理引擎、网络同步、`.scn` 文本语法重写**；独立 Transfer Queue 与自研 Vulkan 显存子分配器移入 `02-roadmap.md` Stretch（S15/S16），不进 `v1.0`。
5. **不为了炫技造偏门轮子、严禁产出虚荣/稀释指标**：禁止拿 Debug `-O0` 当基线、禁止拿 70 字节假图 `sleep` 当异步加载基准、禁止在 900 帧里稀释 18 帧加载的 `p95`。

---

## 3. M11 分阶段改造与能力训练清单（按推进顺序）

> **两阶段排期（总计 ~110–160h）**：
> - **Phase 1（寒假 2–3 周，约 45–60h）**：`P0-00` 瘦身 → `P0-01`~`P0-07` 止血与观测底座 → `P1-B` 底层组件回填与稳态 0 堆分配（若寒假时间略紧，可将 `P1-B3` 顺延至开学第 1 周）；
> - **Phase 2（新学期前 2 个月，约 70–100h）**：`P1-A1`~`P1-A4` 离线 Cook、池化流式、VMA + Staging Ring、ImGui 诊断浮层、轻量热重载（可降级项）与 Godot 4.x 终局对标 → 打 tag **`v1.0`** 正式封版。
> - **推进纪律**：一卡一对话；若某张卡超期 3 天，按 D36 降级阀门及时裁剪非底线项（优先降级热重载），绝不拖延封版。

### Phase 1 · 架构瘦身与 P0 止血（清零“一问就穿帮”的硬伤）

#### [x] P0-00 · 彻底剥离冗余玩法与 `SceneTree` 跨层后门 ✅ `9bda184`
- **代码证据**：
  - `engine/gameplay/`（1605 LOC，`BoxCollider`/`MoveMotor` 存在 `O(T·N)` 全树 `dynamic_cast` 与迭代失效）、`tests/gameplay/`、`assets/scenes/pacman.scn`
  - `engine/scene/include/yr/scene/scene_tree.h:12-14,57-58,83`（为 gameplay 开的未声明 `scene -> input` 前向声明后门 `inputState_`）
  - `CMakeLists.txt:40`、`tests/CMakeLists.txt`、`apps/render_demo/CMakeLists.txt`、`apps/runtime_headless/CMakeLists.txt`、`tools/check_deps.py:41,59,77`
  - `assets/scenes/sponza_lighting.scn`（目前依赖 `FlyMotor`/`MouseLook`/`SunSweep` 做 Sponza 漫游与太阳扫动）
- **能力培养点**：架构断舍离与依赖图收紧（确保“没有真实运行时价值的模块必须删干净”）。
- **动手前先想清**：
  1. 移除 `engine/gameplay` 后，Sponza 的自由漫游相机（WASD + QE + 鼠标视角）直接做在 `apps/render_demo` 层的极简相机控制器里，怎么把 `sponza_lighting.scn` 精简为纯相机+灯光声明而不依赖任何 gameplay 节点？
  2. 去掉 `SceneTree::inputState_` 后，`engine/scene`、`engine/input`、`engine/engine` 的依赖边界是否彻底对齐 `check_deps.py`？
- **验收标准**：`engine/gameplay`、`tests/gameplay`、`pacman.scn` 与 `SceneTree::inputState_` 彻底移除；`yr_render_demo` 支持 Sponza 自由漫游（含 Q/E 升降，修复原键位缺失）；`debug` / `asan` / `check_deps` 全绿。

#### [x] P0-01 · 修实架构门禁、Sanitizer 覆盖与静默失效测试 ✅ 2026-12-13
- **代码证据**：
  - `tools/check_deps.py:82,127-140,165,231-235`（先擦引号再匹配 include，83/83 双引号包含全漏；`yr/render/vk` 误判 `render_iface`；C++14 `'` 数字分隔符截断扫描；`tests/render/` 漏检；自检未扫磁盘目录）
  - `engine/asset/CMakeLists.txt:1-8`（`yr_asset_thirdparty` 不链接 `yr_build_flags`，Debug `-O0` 且 ASan/UBSan/TSan 全无插桩）
  - `.github/workflows/ci.yml:35`（CI 缺 `tsan` 与 Vulkan 编译检查）
  - `tests/object/test_ref_counted.cpp:12`（`[.]` 标签隐藏全部 7 条测试）
  - `engine/render/iface/src/snapshot_io.cpp:361`（`kMeshVertexBytes + 8` 导致多顶点合法网格 `decodeSnapshot()` 必败；`tests/render/test_snapshot_io.cpp:204` 仅测 1 顶点漏检）
  - `tests/render/test_null_backend.cpp:110-116`、`tests/engine/test_engine.cpp:119-127`、`tests/engine/test_frame_stats.cpp:87`
- **能力培养点**：工程门禁可信度（“如何验证你的检查工具本身不会漏报”）、CMake target 属性传递、Sanitizer 插桩边界。
- **动手前先想清**：
  1. 怎么在不引入第三方 parser 的前提下，让 `check_deps.py` 既不错过 `#include "..."`，又不误报注释/字符串里的 `new`/`delete`，还不被 `10'000` 和 `R"(...)"` 干扰？（顺便写一条针对 `check_deps.py` 的反例自测！）
  2. 如何把 `yr_build_flags` 拆成“警告集”与“sanitizer/基础编译选项”，让 `yr_asset_thirdparty` 既免受 `-Werror` 干扰、又在 Debug 开 `-O2` 且完整参与 ASan/TSan？
- **验收标准**：
  - 故意在 `engine/core` 写 `#include "vulkan/vulkan.h"`、在 `engine/engine` 写 `#include <yr/render/vk/vulkan_backend.h>` 时 `check_deps.py` 必报非 0；
  - `compile_commands.json` 核实 `stb_image_impl.cpp` 在 `debug-vk` 含 `-O2`、在 `asan`/`tsan` 含对应 `-fsanitize`；
  - `test_ref_counted.cpp` 全部 7 条进入默认 `ctest` 全绿；补多顶点网格 snapshot 往返测试并全绿；CI 接入 `tsan`。

#### [ ] P0-02 · 修复对象/内存基础层的 UAF、异常安全与假线程安全
- **代码证据**：
  - `engine/object/include/yr/object/ref.h:43-62`（`operator=(Ref&&)` 先 `release()` 再读 `other.ptr_` 致自包含树移动 UAF）
  - `engine/object/include/yr/object/ref_counted.h:28` + `engine/object/src/object.cpp:8-13` + `engine/object/src/object_db.cpp:30-41`（原子引用计数配无锁 `ObjectDB` + 缺 `YR_ASSERT_MAIN_THREAD()` + `unregisterObject` `noexcept` 里 `push_back`）
  - `engine/object/include/yr/object/variant.h:49-131` + `engine/object/src/variant.cpp:21-29`（拷贝赋值异常双释放 UB；虚假 `noexcept`；`assign(value)` 漏 `std::move`；`as<T>()` 无零拷贝引用访问）
  - `engine/core/src/assert.cpp:6-7`（全局非原子 `bool g_handling` 并发 Data Race）
  - `engine/event/src/event_bus.cpp:7-29,44-52` + `engine/event/include/yr/event/subscription.h:32`（`unsubscribe` 永久泄漏回调；`flush()` 异常遗留乱序事件；`Subscription` 晚于 `EventBus` 析构 UAF）
- **能力培养点**：C++ 强异常安全保证（copy-and-swap / 先构后毁）、侵入式引用计数所有权边界、线程亲和性契约设计。
- **动手前先想清**：
  1. 在 `YRuntime` 当前单线程 `ObjectDB` 架构下，`RefCounted` 应该**承认单线程**（去掉误导的原子 RMW + 强制 `YR_ASSERT_MAIN_THREAD()`），还是明确把 `Resource` 的线程模型与 `Object` 脱钩？两种取舍各自代价是什么？
  2. 先在 ASan 下写出最小复现用例触发 `node = std::move(node->child)` 的堆 UAF，再亲手修复它。
- **验收标准**：上述每类 bug 均有对应的最小回归单测（ASan + UBSan + TSan 全绿），且无虚假 `noexcept`。

#### [ ] P0-03 · 修复 `JobSystem` 析构竞态、双重锁与异常死锁（为 P1-B 重写热身）
- **代码证据**：
  - `engine/job/src/job_system.cpp:201-221`（`finishTask_` 通知完成后才析构 `job.task`，导致栈捕获 UAF 与跨线程析构）
  - `engine/job/src/job_system.cpp:126-147`（`waitAll()` 缺 `continue`，每帮一个任务多加两次锁）
  - `engine/job/src/job_system.cpp:54-68,99-123,172-199`（构造/提交/执行抛异常时 `pendings_` 泄漏或 `jthread` 永久死锁；跨 `JobSystem` `deps` Data Race；worker 内调 `waitAll`/`wait` 无防呆；`TaskHandle` 默认构造 `wait()` 后 `ready() == false`）
- **能力培养点**：并发任务生命周期（任务体析构必须在“完成可见”之前发生）、异常安全的并发状态机、停机与取消协议。
- **动手前先想清**：
  1. 用文字画出 `finishTask_` 中：`执行 task()` → `销毁 task 捕获` → `写 completed` → `唤醒 waiter` → `waiter 返回销毁栈变量` 的 happens-before 偏序关系。
  2. 先在 TSan/ASan 下写一个复现“lambda 捕获栈指针 RAII 对象在 `waitAll()` 返回后被 worker 析构”的测试，亲眼看到它炸掉。
- **验收标准**：补齐析构时机、异常传播/吞并契约、worker 递归检测、跨系统依赖检测测试，TSan 压测全绿。

#### [ ] P0-04 · 修复 `AssetDatabase` / `JobLoadBackend` 空转气泡、取消与状态一致性
- **代码证据**：
  - `engine/asset/src/job_load_backend.cpp:116-124`（`execute()` 完活不调 `drainPending()`，worker 空等主线程下一帧）
  - `engine/asset/src/job_load_backend.cpp:73-77,118-123`（`submit` / `completed_.push_back` 抛异常致 `inFlight_` 永不归零、析构死锁）
  - `engine/asset/src/asset_database.cpp:114-126,210-212,358-431` & `engine/asset/src/async_loader.cpp:56-73`（无取消/无 generation token 导致旧完成污染新请求；`pump(0, maxMesh)` 提前返回跳过 mesh；`loadGltfScene` 失败回滚因 `result.scene` 仍存活且纹理早于材质释放而失效；阶段 4 安装的独立 `requestLoad` 同帧阶段 12 被 GC 立刻回收）
  - `engine/asset/src/disk_file_access.cpp:25-37`（目录路径 `tellg()` 异常分配）
- **能力培养点**：生产-消费流控（backpressure）与反压预算设计、异步请求代际取消（cancellation token / generation）、状态机回滚一致性。
- **动手前先想清**：
  1. 如果 `execute()` 里直接续杯 `drainPending()`，要怎么避免 `JobSystem(0)` 内联模式下的递归爆栈和锁重入死锁？
  2. `byteBudget_` 现在只算 `completed_` 不算 `inFlight_`，怎么设计一个同时约束“在飞 + 已完成”内存上界的预算账本？
- **验收标准**：写一个带 `ThrottledFileAccess` 阻塞中的 `~JobLoadBackend()` 析构测试、一个 `evict + 同路径重请求` 抗污染测试、一个 `pump(0, N)` 测试，TSan 全绿。

#### [ ] P0-05 · 修复 `SceneTree` / `MainLoop` 生命周期顺序与 UAF
- **代码证据**：
  - `engine/scene/src/node.cpp:14-18,125,138-168,285-307` & `engine/scene/src/scene_tree.cpp:70-92`（脱离树节点悬垂 `transformOwner_`；僵尸 `queueFree` 跨树偷删；`emitSignal` 自毁 UAF）
  - `engine/engine/src/main_loop.cpp:130-140`（先 `refreshTransforms()` 再 `flushDeletions()`，顺序反了；暂停时 `sceneTree_.process(0.0f)` 仍驱动无视 `dt` 的节点）
  - `engine/engine/src/engine.cpp:15-22`（`Engine::run()` 前未 `clock_.reset()` 导致场景加载时间灌入首帧物理步）
- **能力培养点**：引擎主循环阶段依赖（结构变更 → 变换刷新 → 渲染提取）、对象销毁安全点（deferred deletion）语义边界。
- **动手前先想清**：
  1. `TransformStore` 到底是应该**彻底改成按拓扑序连续存储的真 SoA**，还是**干脆删掉回退到 `Node` 内联存储**？（不要留“既慢又会悬垂”的中间态！）
  2. `MainLoop` 14 个阶段里哪些是真正有消费方的，哪些空壳应该精简或明确契约？
- **验收标准**：补齐脱离树后 `SceneTree` 先析构、跨树移动 `queueFree` 子树、`emitSignal` 自毁、`flushDeletions` 触发节点移动后本帧变换正确等回归测试（ASan 全绿）。

#### [ ] P0-06 · 止血 `VulkanBackend` 的 GPU UAF、窗口解耦与最小正确性
- **代码证据**：
  - `engine/render/vulkan/src/vulkan_backend.cpp:257,341-345,693,725-738`（`materials.erase()` 立刻释放 GPU 在飞 `DescriptorSet`；255 材质硬上限且 `present()` 无异常边界）
  - `engine/render/vulkan/src/vulkan_backend.cpp:749-751,821-822,1111-1114`（部分初始化失败泄漏 GLFW 窗口；`tryRecreate()` 非原子清空 `depthBuffers` 留 OOB 窗口；`present()` 每帧无谓调 `vkGetPhysicalDeviceSurfaceCapabilitiesKHR`）
  - `engine/render/vulkan/include/yr/render/vk/vulkan_backend.h:11-70` + `apps/render_demo/src/main.cpp:617,967`（GLFW 窗口/输入焊死在 `VulkanBackend`；`GlfwInputSource` 晚于 `backend.shutdown()` 析构；硬编码 `1280/720`）
  - `engine/render/vulkan/shaders/mesh.vert:42` & `mesh.frag:97-116`（非均匀缩放法线错误；`discard` 写在 `dFdx`/`dFdy` 前；TBN 忽略 UV 镜像符号）
- **能力培养点**：Vulkan CPU-GPU 异步生命周期（in-flight frame fence 栅栏与延迟释放队列）、平台层与渲染后端的职责边界。
- **动手前先想清**：
  1. `PlatformWindow`（持有 GLFW 窗口与输入回调、对外提供 Vulkan surface 创建能力与当前 framebuffer extent）应该放到哪一层，才能保证 `engine` 依然 0 图形 API 依赖、且 `VulkanBackend` 彻底摆脱输入代码？
  2. 当一个材质或纹理被释放时，除了把 GPU 对象推入延迟销毁队列，如何确保当前所有存活的 `GpuMaterial` 不会采样已销毁的 `VkImageView`？
- **验收标准**：在 `yr_render_demo` 中动态删除并重建带材质的 `MeshInstanceNode` 连续跑 100 帧，`validation_errors == 0`；窗口 resize 后画面宽高比正常；`shutdown()` 顺序无任何逆序访问。

#### [ ] P0-07 · 建立可信的观测底座（Tracy + 离屏 Vulkan + 严谨基线）
- **代码证据**：
  - `doc/m9-5d-0-sponza-benchmark.md:51-57`（900 帧稀释 18 帧加载的 `p95`）
  - `benchmarks/bench_asset_async.cpp:41-102`（70 字节假 PNG + 1 ms 空轮询稀释 `p95`）
  - `benchmarks/bench_jobs.cpp:72-99`（`results[index]` False Sharing + 取 min 而非 median）
  - `benchmarks/bench_slot_map.cpp:224-237`（未在 50% 删除空洞后测遍历）
  - `CMakePresets.json:107-110`（漏配 `YrBench_asset_async`）
- **能力培养点**：性能剖析方法论（区分冷/热缓存、区分吞吐与长尾抖动、不造假指标）、Tracy CPU+GPU 联调与 Linux `perf` / `heaptrack` 实战。
- **动手前先想清**：见下文 **§4 完整埋点与指标方案**。
- **验收标准**：拿到一份**改造前基线报告**（含 Tracy 截图、`perf stat` 缺页数据、严格流式窗口 P50/P95/P99/Max、稳态每帧 `malloc` 次数、冷/热缓存耗时与 `VmHWM`）。

---

### Phase 1 尾 / Phase 2 · P1 核心差异化纵深专题（双线打穿，封版 `v1.0`）

> 以下两条专题均已通过 D36 敲定清晰的技术取舍，**核心数据结构、同步状态机与流式控制流务必 100% 亲手编写**。

#### [ ] P1-B（Phase 1 尾 · 底座升级）· 零堆分配帧管线 + 可压测的新 `JobSystem` 与手写组件回填
- **要解决的真实工程问题**：
  1. `JobSystem` 全局双互斥锁 + 惊群 + 每次 `submit`/`parallelFor` 多次 `make_shared`/`std::function` 堆分配，无法承载引擎高频细粒度任务；
  2. 稳态帧循环中存在大量隐式每帧堆分配（`RenderExtractSystem` 3 个 `unordered_set`、`SceneTree::process` 临时 `vector`、`AssetDatabase::collectGarbage` 临时 `vector`、`EventBus::post` 逐事件 `make_unique`、`FrameStats::report` 12 次排序）；
  3. 渲染热路径每帧 1215 次 `unordered_map` 查找 + 零排序合批 + 每节点 2 次 `dynamic_cast`。
- **轨道 1 零 AI 手写组件精准回填清单（绝不为了用而用）**：
  - [ ] **P1-B1 · 回填手写 `FrameArena`**：作为每帧 reset（或双帧环）的线性分配器，承接 `RenderSnapshot::items`、`SceneTree::process` 活跃列表、`RenderExtractSystem` 帧内临时去重表、`EventBus::post` 连续字节事件队列。
  - [ ] **P1-B2 · 回填手写 `SlotMap / HandlePool`**：① 替换 `VulkanBackend` 中 3 张 `unordered_map<uint64_t, Gpu*>`（密集句柄 O(1) 直达，并支持按 Material/Mesh 排序减少重复 bind）；② 统一 `ObjectDB` 与 `core::SlotMap`（单数组打包 `{gen, dense}` 替代 5-vector 布局，消灭 `HandleBits`/`ObjectIDBits` 重复）。
  - [ ] **P1-B3 · 回填手写并发队列 / DAG 调度 + `FixedPool`**：用定长内联 Callable + `FixedPool` 管理的原子计数 DAG 节点 + 分片/Work-Stealing 队列重写 `engine/job`，并让资产加载（纹理+网格）与场景提取/视锥剔除成为真实消费者。
- **验收标准**：
  - 通过分配器钩子 / `heaptrack` / Tracy 实证：**静态或移动相机稳态下，单帧主线程堆分配 = 0 次**；
  - `JobSystem` 在 10 万细粒度任务、深层 DAG、高争用与 TSan 下吞吐与延迟数据显著优于旧双锁版，且零竞态/零死锁。

#### [ ] P1-A（Phase 2 主力 · 王牌纵深）· 离线增量 Cook + 池化流式 + VMA & Staging Ring + 诊断浮层 + Godot 对标
- **D36 已拍板的技术选型边界**：
  - 显存分配：**接入 VMA** 管理分配与 VRAM 统计（自研 Vulkan 子分配器归 Stretch S16）；
  - 异步上传：**亲手实现 Graphics Queue 上的持久映射 Staging Ring Buffer + Fence 异步分帧上传**（独立 Transfer Queue 归 Stretch S15）；
  - 资产格式：离线增量 **`yr_cook`**（二进制 `.yrmesh` + 预生成 mipmap + **BCn 块压缩纹理**，复用成熟轻量编码库，核心格式与 Content Hash 缓存手写）；
  - 可视化与工具链：**可选 ImGui 运行时诊断浮层**（隔离在 Vulkan/demo 可选 target，只消费纯 POD 诊断快照 + 少量受控调控，绝不做场景编辑）+ **轻量热重载作为收口可降级项**。
- **分步里程碑（先讨论方案，再由你手写核心）**：
  - [ ] **P1-A1 · 离线增量资产工具 `yr_cook`**：输入 `.gltf/.glb`，并行生成对齐二进制 `.yrmesh`（直接拷贝零解析）与预生成 mipmap + BCn（BC7/BC5/BC4）块压缩纹理 + Content Hash 增量缓存失效机制。
  - [ ] **P1-A2 · 池化异步流式管线**：将 Mesh 加载迁入 `JobSystem` worker；按文件大小 LPT 降序调度削平长尾；用你手写的 **`FixedPool / Scratch Buffer Pool`** 消除 64 MiB `mmap` 缺页风暴与 +41% CPU 膨胀；消除 `RenderExtractSystem` → `VulkanBackend` 多次像素深拷贝；GPU 上传完成后释放 CPU 侧 `rgba8` / 顶点原始字节。
  - [ ] **P1-A3 · VMA 接入 + 亲手实现 Staging Ring 异步上传**：接入 VMA 合并 `vkAllocateMemory` 并导出 VRAM 统计；亲手实现固定容量持久映射 Staging Ring Buffer + Fence 追踪异步拷贝（流式窗口 `graphicsQueue().waitIdle()` = **0**，所有 Mesh/Texture 全部走 Staging 进 `DEVICE_LOCAL` VRAM，每帧硬限制上传字节预算、超预算顺延下帧）；合并批内 barrier（从 `2N` 降为 `2`）；解耦场景可见性与 GPU 驻留；消除 255 材质硬上限。
  - [ ] **P1-A4 · 数据驱动 ImGui 诊断浮层 + 轻量热重载（可降级） + Godot 4.x 终局对标 → `v1.0` 封版**：在 Vulkan/demo 可选编译目标接入极简 ImGui 诊断浮层（展示帧阶段、Streaming/Staging 水位、VMA 显存/RSS、单帧堆分配数、资产驻留表，并支持动态调节上传字节预算/阴影开关/触发 GC 或热重载；确保 `engine/*` 核心层与 `runtime_headless` 零 ImGui 依赖）；按 §4.3 协议产出 5 次中位数冷/热加载、`VmHWM`、VRAM、流式窗口 P99 与 **Godot 4.x** 同场景量化对标报告，打标签 **`v1.0`** 正式封版。
- **能力培养点**：离线/在线资产管线分工、GPU 内存模型（VMA、`DEVICE_LOCAL` vs `HOST_VISIBLE`）、Vulkan 持久环形 Staging 与 Fence/Barrier 同步、OS 虚拟内存缺页与 `mmap` 行为、数据驱动运行时诊断架构。

---

## 4. 性能黑盒拆解与有公信力的采集方案

### 4.1 Sponza 瓶颈因果链速查（基于源码事实）
1. **98.4 s → 34.7 s**：98.4 s 实为 `debug-vk` 下 `yr_asset_thirdparty` 未开 `-O2` 编译 `stb_image`；Release 同路径 34.7 s。
2. **34.7 s（1 核）**：72 张 4K PNG 走 `stb_image` 标量 C inflate/unfilter（`STBI_SSE2` 仅对 JPEG 生效，单张 ~485 ms）+ `downscaleRgba8` 每图 630 万次 64 位整数除法。
3. **5.62 s（probe 8 核）→ 6.53 s（demo 8 核）**：`JobLoadBackend::execute()` 结束后不调 `drainPending()`，worker 干等下一帧 65 ms（Xephyr）的 `pump()` 续杯。
4. **8 核 → 12 核总 CPU 时间暴涨 +41%（35.0 s → 49.3 s）**：64 MiB 解码缓冲超过 glibc `MMAP_THRESHOLD`，12 线程并发触发 `mmap` + 16,384 次 minor page fault + `munmap` TLB shootdown 与内核 `mmap_lock` 争用。
5. **7,303 MB 峰值 RSS（4K 输出）**：单张图在解码期瞬时 140–250+ MiB + 上传链 `AssetDatabase::rgba8`（永不释放）→ `RenderSnapshot` 深拷贝 → `VulkanBackend::validUploads` 深拷贝 → StagingBuffer `memcpy` → VRAM 共 5 次全量拷贝。
6. **主线程卡顿风险**：`VulkanBackend::createGpuTextures` 每批 `graphicsQueue().waitIdle()` + `uploadMesh` 全放 `HOST_VISIBLE` + `RenderExtractSystem` 材质 4 图齐备突刺。

### 4.2 Tracy / `perf` / `heaptrack` 埋点清单
- **Tracy CPU Zone**：
  - `MainLoop::tick`（`FrameMark` + 真实阶段 `ZoneScopedN`）
  - `RenderExtractSystem::extract`（细分 `CollectTree` / `CopyMesh` / `CopyTexture` / `DiffReleases`）
  - `AssetDatabase` / `GltfLoader`（`TinyGltfParseFile` / `BuildMesh` / `PumpTextures` / `PumpMeshes`）
  - `JobLoadBackend::execute`（`SetThreadName` + `FileRead` / `Decode` / `Downscale` / `QueuePush` + `TracyPlot` 记录 `InFlight` / `QueuedBytesMiB` / `VmRSS_MiB`）
  - `VulkanBackend`（`WaitForFences` / `UploadMesh` / `UploadTextures.AllocCopy` / `UploadTextures.WaitIdle` / `RecordShadow` / `RecordMain` / `Submit` / `PresentKHR`）
- **Tracy GPU Zone**：接入 Vulkan Timestamp Query（`TracyVkCtx`），剥离 Xephyr 软合成干扰，直接量出 Shadow Pass / Main Pass / Transfer 的真实 GPU 耗时。
- **离屏 Vulkan 模式**：为 `yr_render_demo` 增加离屏渲染选项（不走 Xephyr X11 复制），用于准确采集 GPU 渲染与流式上传帧抖动。
- **Linux 底层命令**：
  - 缺页/缓存：`perf stat -e cycles,instructions,cache-misses,minor-faults,major-faults,context-switches -- <cmd>`
  - CPU 热点火焰图：`perf record -F 999 -g --call-graph dwarf -- <cmd>`
  - 锁/休眠等待：`perf record -e sched:sched_switch -g -- <cmd>`
  - 堆分配审计：`heaptrack <cmd>` 或重载全局 `operator new/delete` 接 `TracyAlloc`/`TracyFree` 统计单帧分配次数。

### 4.3 硬核指标口径与 Godot 4.x 对标协议
- **统计纪律**：每组条件 **≥ 5 次运行取中位数 + (min..max)**；明确标注硬件、驱动、构建 preset、是否清空 page cache。
- **必采 5 项硬指标**：
  1. **冷缓存耗时**（`sync && echo 3 | sudo tee /proc/sys/vm/drop_caches`）vs **热缓存耗时**：拆解 `parse_ms` / `first_playable_frame_ms` / `all_assets_gpu_resident_ms`（必须算到 GPU 驻留完成），换算绝对吞吐 `MiB/s` 与 `MPixels/s` 对比硬件带宽上限；
  2. **内存峰值与稳态**：`VmHWM`（峰值 RSS）、加载后稳态 `VmRSS`、GPU VRAM 分项占用；
  3. **严格流式窗口帧抖动**：仅统计 **`[第 1 帧, 最后一帧上传完成]`** 区间内的主线程 P50 / P95 / P99 / Max（**严禁混入几百帧空闲稳态帧稀释**）；
  4. **稳态每帧堆分配**：静态/移动相机稳态下每帧 `malloc`/`free` 次数与字节数（目标 = 0）；
  5. **Godot 4.x 同场景对标**：同机同份 Sponza glTF、同分辨率（1280×720）分两组对照——① 原始未 Cook glTF 运行时导入对比；② 预烘焙二进制资产（Godot `.godot/imported/*.ctex` vs YRuntime `yr_cook` BCn+mipmap+binary mesh）冷/热加载耗时、`VmHWM`、VRAM、流式窗口 P99。重点写清**差距归因**而非自嗨倍数。

---

## 5. 大厂引擎面试官「死亡追问清单」（自测通关表）

> 每完成对应模块改造，就在对应条目打勾，要求能**不看笔记、直接对着代码把来龙去脉与取舍讲透**。

- [ ] **Q1 · Vulkan 材质 GPU UAF 与延迟销毁边界**
  - **锚点**：`engine/render/vulkan/src/vulkan_backend.cpp:257,344,693,713-738`
  - **追问**：为什么 `meshes`/`textures` 走了 `pending*` 延迟销毁，而 `materials.erase()` 却直接 `vkFreeDescriptorSets`？窗口最小化跳过 `renderFrame` 或只释放纹理不释放引用材质时，两槽延迟销毁是否安全？
  - **检验点**：能讲清 Fence 同步点、`vk::raii::DescriptorSet` 析构行为、纹理-材质依赖解绑与安全销毁队列设计。

- [ ] **Q2 · Sponza 基准 `p95` 稀释与 8→12 核 +41% CPU 膨胀**
  - **锚点**：`doc/m9-5d-0-sponza-benchmark.md:52-57,96-100`、`benchmarks/bench_asset_async.cpp:41-102`、`engine/asset/src/job_load_backend.cpp:116-124`
  - **追问**：72/4 = 18 帧在 900 帧里只占 2%，`p95` 为什么失真？为什么 8→12 worker 总 CPU 时间暴涨 41%？如何用 `perf stat` 验证 glibc `MMAP_THRESHOLD` + minor page faults + TLB shootdown？为什么 demo 比 probe 慢 0.91 s？
  - **检验点**：能现场做心算拆穿稀释漏洞，说清内核态缺页与 `drainPending()` 气泡机制。

- [ ] **Q3 · 手写 `JobSystem` 任务析构 UAF、双重锁与异常死锁**
  - **锚点**：`engine/job/src/job_system.cpp:54-68,99-147,172-221`
  - **追问**：`finishTask_` 按值传 `Job`，若 `parallelFor` 捕获栈守卫或 `Ref<Resource>`，为什么会 UAF？`waitAll()` 为什么每帮一次任务多锁两次？任务抛异常时 `~JobSystem()` 会怎样？单全局 MPMC 队列在什么粒度下会撞锁争用墙？
  - **检验点**：能画出 `task 析构 < completed release < waiter acquire < 栈销毁` 偏序，并讲清 Work-Stealing / 零分配任务的改造取舍。

- [ ] **Q4 · `RefCounted` 原子计数与 `ObjectDB` 假线程安全 + `Ref` 移动 UAF**
  - **锚点**：`engine/object/include/yr/object/ref_counted.h:28`、`ref.h:55-62`、`object.cpp:8-13`、`object_db.cpp:30-41`
  - **追问**：为什么 `refcount_` 是 `std::atomic` 却不能在 worker 释放最后一个 `Ref<Texture>`？`node = std::move(node->child)` 在旧版 `Ref::operator=(Ref&&)` 下为何堆 UAF？`unregisterObject` 标 `noexcept` 调 `push_back` 有什么后果？
  - **检验点**：能区分“引用计数操作原子”与“析构副作用线程安全”，写出安全的 `std::exchange` 移动赋值语义。

- [ ] **Q5 · 4K 纹理 7 分配/5 拷贝链与 Vulkan 内存/传输架构**
  - **锚点**：`texture_loader.cpp:29,106-126`、`render_extract.cpp:49`、`vulkan_backend.cpp:430-571,648-655`
  - **追问**：从磁盘 PNG 到 VRAM 一共发生了几次分配与全量拷贝？为何 4.6 GiB 纹理打到 7.3 GB RSS？为什么 Mesh 不能放 `HOST_VISIBLE`、不能每资源 `vkAllocateMemory`、不能上传后 `waitIdle()`？如何设计持久 Staging Ring Buffer + 子分配器 + 上传后 CPU 像素释放？
  - **检验点**：能逐字节算清每一份内存副本的生命周期，讲清 PCIe 带宽、`maxMemoryAllocationCount`、Staging Ring 帧预算与 Fence 回收。

- [ ] **Q6 · `RenderExtractSystem` 可见性与 GPU 驻留耦合**
  - **锚点**：`engine/engine/src/render_extract.cpp:37-40,104-222`
  - **追问**：加了视锥剔除或节点隐藏 1 帧后为什么会引发 GPU 反复卸载/重传？动态改材质贴图为何会让 GPU 采样悬垂句柄？为何 1 张法线图失败就让整个网格消失？
  - **检验点**：能讲清“资源驻留生命周期（Asset/GPU Cache）”与“每帧绘制列表（Visible DrawList）”分离的架构方案。

- [ ] **Q7 · `TransformStore` 假 DOD 与主循环相位顺序**
  - **锚点**：`engine/scene/include/yr/scene/transform_store.h:12-33`、`node.cpp:14-18,138-208`、`scene_tree.cpp:146-193`、`main_loop.cpp:134-140`
  - **追问**：把 `TransformData` 放 `SlotMap` 为什么比放 `Node` 里更慢？真正的 SoA 变换层级怎么排布内存与父子拓扑序？`Node` 脱离树后 `SceneTree` 先析构为什么 UAF？`refreshTransforms()` 排在 `flushDeletions()` 前会导致什么错误？
  - **检验点**：能画出指针追踪 + 两次数组间接寻址的 cache miss 路径，并说明真 SoA 拓扑平铺的条件。

- [ ] **Q8 · 异步取消、代际防污染与同帧 GC 误杀**
  - **锚点**：`engine/asset/src/asset_database.cpp:114-126,358-431`、`async_loader.cpp:56-73`、`main_loop.cpp:97-102,154-159`
  - **追问**：切场景 `clear()` 时 64 个排队 + 8 个在飞任务如何取消？同路径换参数重请求怎么防旧结果覆盖？为何独立 `requestLoad()` 在阶段 4 安装、阶段 12 同帧就会被 `collectGarbage()` 删掉？
  - **检验点**：能讲清请求代际 token、合作式取消检查点（读文件前/解码前/入队前）与引用持有/延迟回收策略。

- [ ] **Q9 · 门禁实效与 Sanitizer 盲区**
  - **锚点**：`tools/check_deps.py:82,127-235`、`engine/asset/CMakeLists.txt:1-8`、`.github/workflows/ci.yml:35`、`tests/object/test_ref_counted.cpp:12`
  - **追问**：为什么 `#include "vulkan/vulkan.h"` 和 `#include <yr/render/vk/vulkan_backend.h>` 能绕过 `check_deps.py`？为什么 TSan 从未覆盖 `stb_image`/`tinygltf`？为什么 CI 没跑 TSan 且 `RefCounted` 测试从没运行？
  - **检验点**：能用工程化思维解释“门禁本身必须有反例测试，CI 必须把宣称的保证真正跑起来”。

- [ ] **Q10 · 稳态每帧隐藏堆分配清点与零分配改造**
  - **锚点**：`main_loop.cpp`、`render_extract.cpp:208-221`、`scene_tree.cpp:130`、`asset_database.cpp:379`、`event_bus.h:79`、`frame_stats.cpp:112-175`
  - **追问**：静态场景 + 1000 Hz 鼠标移动下，一帧里有多少次 `malloc`/`free`、分别来自哪几行代码？如何用 `FrameArena` 和状态缓存把稳态帧分配压到 0，并用工具证实？
  - **检验点**：能一口报出全部 6+ 个分配源头，并讲清线性 FrameArena 的对齐、reset 时机与跨帧生命周期禁令。

---

## 6. 跨会话带练工作流与四类短会话拓扑（D36）

### 6.1 四类专用短会话（一卡一对话，绝不开大杂烩）
1. **架构拷打对话**：只读代码，禁写源码；先由你口述方案，配合 `/grill-me` / `/plan` 敲定所有权、同步点、内存上界与失败路径。
2. **红队测试与外围苦力对话**：只写失败复现测试、边界/并发单测、Tracy 埋点、CMake、VMA/ImGui 胶水与文档；**绝不越权修改你的核心实现**。
3. **毒舌 Code Review 对话**：你手写完核心 diff 后**必须新开干净对话**；按「生命周期/UAF → 并发内存序 → 隐式堆分配/缓存局部性 → 架构不变量」四维只指位置和反例，不直接贴完整改好代码。
4. **模拟面试官对话**：每完成 1–2 张卡开一次（15 分钟），锚定 §5 的 `Q1`–`Q10` 脱稿口述，由 AI 连续深挖 3 层并指出盲区。

### 6.2 单卡黄金五步微循环
1. **先红灯 / 先量化**：指定卡片编号（如 `P0-00`、`P0-01`），先写出稳定失败的最小复现测试或抓出 Tracy/`perf` 基线数字；
2. **讨论方案拍板**：你先回答卡片里的「动手前先想清」，给出架构取舍，AI 挑刺补盲区；
3. **你手写核心，AI 补外围**：核心数据结构、同步原语、Staging Ring 与流式控制流由你纯手写；外围胶水与扩展测试交由 AI；
4. **新对话毒舌 Review + 压测绿灯**：独立新会话审查 diff 并跑通 `debug` / `asan` / `tsan` / `check_format` / `check_deps`；
5. **简洁单行 Commit + 说明落盘文档**：Commit 只保留单行 subject（`<type>(<scope>): <做什么>`），把为什么这样改、关键取舍与实测数据写入 `doc/tasks/` 对应卡片（或 `doc/06-decisions.md`），过关对应 `Q1`–`Q10` 后勾选本文档与 `02-roadmap.md` checkbox。
