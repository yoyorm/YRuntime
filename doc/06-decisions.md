# 06 · 架构决策记录（ADR）

> 生成于 2026-09-19。
> **规则**：① 重要取舍必须在此留一条；② 推翻旧决策时**追加新 ADR** 并把旧的标为 `已推翻（被 Dxx 取代）`，
> 不要删除或就地改写——被推翻的决策记录本身就是最有价值的学习材料；③ 每条都要写"什么情况下我会改回来"。

## 状态图例
`暂定` = 规划期基于假设做出，可被现实推翻 · `已确认` = 实践验证过 · `已推翻` = 被后续 ADR 取代

## 索引

| ID | 标题 | 状态 | 里程碑 |
|---|---|---|---|
| D1 | yo_lib 被吸收进 YRuntime 而非作为外部依赖 | 暂定 | M0~M1 |
| D2 | 主体用 Object 树 + 反射，数据密集处用 SoA（双范式并存） | 暂定 | 全程 |
| D3 | 句柄 = index + generation（SlotMap），与全局 ObjectID 并存 | 暂定 | M1~M2 |
| D4 | 自研最小数学库，GLM 只在 Vulkan 后端用 | 暂定 | M4（原定 M1，2026-09-26 推迟） |
| D5 | Variant 精简实现（9 种类型），Dict 保序 | 暂定 | M2 |
| D6 | 反射注册宏限制在 3 个以内，先手写后宏化 | 暂定 | M2 |
| D7 | 渲染解耦 = POD 快照契约 + 单向抽取 + 零回调 | 暂定 | M5/M7 |
| D8 | 线程模型：逻辑单线程，工作线程只碰 POD 与不可变数据 | 暂定 | M9~M10 |
| D9 | 序列化格式自研 `.scn`（文本）+ `.scnb`（二进制），JSON 仅调试 | 部分被 D25 取代 | M8 |
| D10 | 场景结构修改收敛到帧阶段 9，其余阶段只改数据 | 暂定 | M4 |
| D11 | 分层 = 分层 CMake target，依赖方向由构建系统与 CI 强制 | 暂定 | M0 |
| D12 | Linux-first，平台层保留薄抽象但不移植 | 暂定 | 全程 |
| D13 | 测试用 Catch2（系统包优先 + FetchContent 回退），benchmark 独立且不进 CI | 暂定（09-22 复盘修订） | M0 |
| D14 | 不使用异常做控制流；错误经返回值 + 日志上报 | 暂定 | 全程 |
| D15 | Vulkan 后端由 Yo_Renderer 搬入并改名空间，而非 submodule 引用 | **已推翻（被 D19 取代）** | M10（→ D19） |
| D16 | Sanitizer 与 Debug 构建分离，而不是合并 | 暂定 | M0 |
| D17 | 仓库内不产出笔记文件，记录只靠 commit message + ADR + checkbox | **已确认** | M0 |
| D18 | 检验标准是"能否讲清楚"，不是"能否自证"（删除全部证据链要求） | **已确认** | M0 |
| D19 | 删除文字冒险；M4 后 Contract/Null → Vulkan Bootstrap → Snapshot；Yo_Renderer 只选择性借鉴；快照数据式契约 | 暂定 | M4~M7 |
| D20 | AI 协作下的学习重心：契约与边界归人，API 机制归 AI | 暂定 | M6 起 |
| D21 | 复用 Yo_Renderer 的基础 PBR 内容（无 IBL/skybox/GUI），重构进 Runtime/Asset 链路 | 暂定 | M9.5 |
| D22 | Snapshot ring 推迟到出现真实异步消费者 | 暂定 | M7 收口 / 后续 |
| D24 | `.scn` 不做文本版本号与迁移链 | **已确认** | M8b |
| D25 | 场景源格式只做文本 `.scn`，二进制/JSON 不进当前计划 | **已确认** | M8 收口 |
| D26 | 垂直切片优先：每个 Runtime 子系统必须有 demo 消费者 | **已确认** | M9 起 |
| D27 | 默认执行模式：AI 实现，用户 review 契约与关键 diff | **已推翻（被 D36 取代）** | M9 起 |
| D28 | 资源生命周期：Node 持 Ref；上传/卸载走 snapshot；单快照不做 generation | **已确认** | M9.0 |
| D29 | glTF 同步加载：vendor tinyGLTF v3，loader 只产 CPU 资源 | **已确认** | M9.0b |
| D30 | M9.0c：运行时 TRS + MeshInstanceNode + snapshot 增量上传 + Blinn-Phong | **已确认** | M9.0c |
| D31 | AssetDatabase：强 Ref 缓存 + fixpoint GC + evict 仅限 refcount==1 | **已确认** | M9.1 |
| D32 | M9.2a：单 LoaderWorker + 主线程 pump + glTF 纹理 defer | **已确认** | M9.2a |
| D33 | M9.2b：显式 mesh job + 主线程预算安装 + Sponza 外部路径 | **已确认** | M9.2b |
| D34 | M9.5：四贴图 Cook-Torrance + 多光源 + 单方向光阴影 | **已确认** | M9.5 |
| D35 | M11：以「AI 搭建并验证一个可玩场景」为终点的 Agent-Native 运行时 | **已推翻（被 D36 取代）** | M11 |
| D36 | M11 重定位：大场景流式运行时、资产管线、诊断浮层与核心手写换血（110–160h） | **已推翻（被 D37 取代）** | M11 |
| D37 | M11 务实收敛：聚焦渲染系统底层（Tracy 剖析 + 消除 `vkQueueWaitIdle` 异步 Staging 上传） | **已确认** | M11 |

---

## D1 · yo_lib 被吸收进 YRuntime 而非作为外部依赖
**状态**：暂定（前置假设 A2）· **里程碑**：M0~M1

**背景**：已有 `/home/yoyorm/Code/yo_lib`，含 logger / assert / sparse_set / eventsys / mtqueue / timer / matrix。
三种处理方式：吸收演进 / submodule 引用 / 完全重写。

**决策**：**吸收**。把需要的部分搬进 `engine/core`、`engine/event`、`engine/job`，搬入时逐个重构（统一命名、补测试、删隐式全局状态），
之后 yo_lib 不再演进（保留归档）。

**备选与否决理由**：
- *submodule 引用*：接口冻结成本高，任何改动要跨仓库协调；且 yo_lib 目前无测试、命名不统一（`m_` 与 `trailing_` 混用、`#pragma once` 与 include guard 混用），直接依赖会把技术债带进新项目。
- *完全重写*：浪费已有成果，且 logger 的 `InlineBuffer` SBO 优化是真做过思考的。

**后果**：+ 可自由重构、边界清晰、成为作品的一部分；− M0/M1 工作量增加约 1 周；− yo_lib 与 YRuntime 出现功能重复（明确以 YRuntime 为准）。

**什么情况下改回来**：如果 yo_lib 被其他项目（如 Yo_Renderer 后续）实际复用且需要共享演进，则改回独立仓库 + submodule。

**搬入清单与改造要求**：
| yo_lib 文件 | 去向 | 必做改造 |
|---|---|---|
| `yo_assert.h` | `yr/core/assert.h` | 宏改名 `YR_*`；加 `__builtin_trap` 便于 gdb；release 行为可配置 |
| `logger/*` | `yr/core/log.h/.cpp` | 加 tag / 帧号 / 线程 ID / 运行期 level 过滤 / 宏化 `YR_LOG_*`；保留 `InlineBuffer` SBO |
| `yo_sparse_set.h` | `yr/core/sparse_set.h` | `int` 哨兵 → `uint32_t npos`；加 stable/unstable 两种 erase；加迭代器；补测试 |
| `yo_eventsys.h` | `yr/event/event_bus.h` | 删 `lastMsg_` 隐式缓存；`uint16_t token` → RAII `Subscription`；`type_index` → 静态 `kTypeId`；补重入语义与测试 |
| `yo_mtqueue.h` | `yr/job/queue.h` | 加 `try_pop`；`stop()` 幂等；去掉 `push` 的无界等待（改有超时/失败返回） |
| `yo_timer.h` | `yr/core/time.h` | 拆成 `Clock`（引擎时间源）与 `ScopeTimer`（性能测量）两个东西 |
| `yo_matrix.h` | **不搬** | `std::vector` 存储的矩阵无性能价值；见 D4 |
| `yo_export.h` | `yr/core/export.h` | 保留（为将来 shared lib 留路） |

---

## D2 · 主体用 Object 树 + 反射，数据密集处用 SoA
**状态**：暂定 · **里程碑**：全程

**背景**：Yo_Renderer 用了 ECS（SparseSet 组件池），Godot/Unity 传统是 Object 树 + 组件组合。两种范式必须选一个为主。

**决策**：**Object 树 + 反射为主体**（`Node` 继承 `Object`，属性经 `ClassDB` 暴露），
在三处使用 SoA/紧凑数组：① Transform 世界矩阵平行数组（M4）② `RenderSnapshot::items`（M5）③ 若做 stretch S3，渲染实例数据整体入 SparseSet。
**边界规则**：逻辑身份用 Object，批量数据用 SoA；**Object 持有 index 指向 SoA 行，SoA 不持有 Object 指针**。

**理由**：项目目标是理解 Runtime 与工具链，而序列化（M8）、检视器（M2）、事件（M3）、场景层级（M4）、未来脚本绑定（S1）**全部依赖反射**；
纯 ECS 会让这些功能都要额外造一套元数据。同时你的 Yo_Renderer 已经练过 ECS，重复投入价值低——但"两种范式的边界"恰恰是最有面试价值的认知（见 `03-learning-map.md` §5）。

**备选与否决理由**：*纯 ECS*（EnTT 风格）：并行化更容易、性能更好，但序列化/编辑器/层级表达成本极高，且与"对标 Godot 的学习目标"偏离。

**后果**：+ 工具链与序列化天然顺；− 大批量同质实体性能不如 ECS（本项目没有这种场景，headless simulation + 简单 render sandbox）；− 需要在文档里反复讲清边界，否则代码会长成两不像。

**什么情况下改回来**：如果 M4/M7 的场景需要上万同质实体（弹幕/群体 AI），则把该类实体整体迁到 SoA 层（S3）。

---

## D3 · 句柄 = index + generation（SlotMap），与全局 ObjectID 并存
**状态**：暂定 · **里程碑**：M1~M2

**决策**：两套 ID 并存，职责分明：
- `Handle<T>`：**表内**引用（`SlotMap<T>` / `SparseSet`），带类型，编译期防混用。位布局暂定 index 24 + generation 40（64-bit）。
- `ObjectID`：**全局**引用（`ObjectDB` 查 `Object*`），用于跨模块、事件目标、延迟调用、WeakRef。

**理由**：Godot 也是这样分（`RID` 走各 Server 的 `RID_Owner`，`ObjectID` 走全局 `ObjectDB`）。强行统一会牺牲一方的性能或类型安全。

**后果**：+ 各自的性能与安全都最优；− 概念数量 +1，新人（含 3 个月后的你）容易混 → 必须在 `01-architecture.md` §4.1 与两个类型的头文件注释里各放一张对照表。

**待定子问题**：generation 位宽（40 bit 是否浪费？32/32 是否够？）、`Handle<T>` 是否允许 `Handle<const T>`、哈希函数选择 → 待 benchmark E1 实测后决定；generation 回绕后的 ABA 见 START-HERE R5（接受，不做注入机制），但 generation 自增本身统一规范化到 40 位并在回绕时跳过 0（`HandleBits` / `ObjectIDBits::nextGeneration`，边界用静态测试覆盖）。

---

## D4 · 自研最小数学库，GLM 只在 Vulkan 后端用
**状态**：暂定（对应 `01-architecture.md` Q1）· **里程碑**：M4（原定 M1）

> **2026-09-26 修订**：里程碑从 M1 推迟到 M4。理由：M1 里没有数学库的消费者，
> 提前写 `Vec3/Mat4` 只能靠单元测试验证，属于造一个没人用的模块。M4 做 Transform 层级时它才有真实用途（R3）。
> 决策本身（自研而非 GLM）不变。
>
> **2026-10-16 修订**：实际落地为**独立层** `yr/math`（`engine/math/`、命名空间 `yr::math`，`Vec3` + `Mat4`），
> **不在 `yr/core`**；见 `02-roadmap.md` M4 清单与 `tools/check_deps.py` 的 `math` 层。下文 `yr/core/math.h` 的写法已过时。

**决策**：`yr/core/math.h` 提供 `Vec2/Vec3/Vec4/Mat4/Quaternion/Transform3D`（值语义、`constexpr` 友好、无动态分配）。
GLM 只出现在 `engine/render/vulkan/` 与 `apps/render_demo`，在快照边界处做一次显式转换。

**理由**：① 数学库是理解 Transform 层级、脏标记、快照布局的必要练习；② 序列化要精确控制字段与对齐，第三方类型会漏进格式里；③ GLM 的头文件体积与模板膨胀会拖慢整个 Runtime 的编译；
④ **不让 GLM 类型越过 `yr_render_iface` 边界**，正是"解耦"的具体体现（否则 Backend 换了数学库 Runtime 就得改）。

**备选**：*直接用 GLM*（省 1 周，但失去学习价值且引入编译期依赖）；*用 Eigen*（过重）。

**后果**：− M4 多花约 3~5 天；− M6/M7 需要 `Mat4 ↔ glm::mat4` 转换函数（写一次，加测试）；+ Runtime 编译更快、依赖更少。

**范围控制**：只做引擎必需的操作（加减乘、normalize、cross/dot、lookAt、perspective/ortho、TRS 合成、求逆）。
**不做**：SIMD 优化、双精度、几何算法库。这些是 stretch 都算不上的时间黑洞。

---

## D5 · Variant 精简实现（9 种类型），Dict 保序
**状态**：暂定 · **里程碑**：M2

**决策**：第一版只支持 `kNull/kBool/kInt/kFloat/kString/kStringId/kVec3/kArray/kDict/kObjectID`（含 kStringId/kObjectID 共 10 个 tag，9 种"值类型"）。
`Dict` 用**保序 `vector<pair<StringId, Variant>>`**，不用 `unordered_map`。先不做 COW，`Array/Dict` 直接深拷贝。

**理由**：保序是"序列化输出逐字节可复现"的前提（M8 的确定性 round-trip 验收标准依赖它）；
COW 是优化，应该等 E6 实验测出拷贝成本确实成问题后再做（先测量后优化）。

**后果**：+ 实现量可控（Variant 是很容易失控的模块，Godot 的 `variant.h` 三千多行）；− 深层嵌套 Dict 拷贝慢 → 用 E6 量化，必要时加 `SharedPtr` 语义。

**什么情况下改回来**：E6 显示 Variant 拷贝占主循环 >5% → 引入 COW 或 `Array/Dict` 改引用语义（写新 ADR）。

---

## D6 · 反射注册宏限制在 3 个以内，先手写后宏化
**状态**：暂定 · **里程碑**：M2

**决策**：只允许 `YR_CLASS(Type, Parent)` / `YR_PROPERTY(Type, name, member)` / `YR_BIND_METHOD(...)`（后者 stretch）。
实现顺序：**先手写一个不用宏的 `ClassInfo` 注册版本并跑通测试 → 再封装成宏 → 用 `clang -E` 展开验证 → 读懂展开的每一行**（展开结果太长不适合存档，读懂即可）。

**理由**：宏工程是本项目最大的调试黑洞（`02-roadmap.md` M2 常见坑列了 5 条）。先手写能确保你理解宏在生成什么，而不是在"调宏直到编译通过"。

**后果**：+ 可控、可调试、可解释；− 比 Unreal 的 UHT 代码生成方案"低级"（本项目不需要 UHT，那需要一整套 Python 工具链——虽然将来可以做一个极简版当 stretch）。

**备选**：*代码生成（Python 脚本扫头文件生成 `.gen.cpp`）*：更接近 Unreal/Godot（`*.gen.cpp`）的真实做法，学习价值高，但 M2 阶段成本过大 → **列入 stretch（S2 的扩展）**，若有富余精力可做。

---

## D7 · 渲染解耦 = POD 快照契约 + 单向抽取 + 零回调
**状态**：暂定 · **里程碑**：M5/M7

**决策**：见 `01-architecture.md` §4.11 与 §7。四条硬规则：
① 快照内禁止出现 `yr::scene::*` / `Object*`；② 唯一耦合点是 `yr_engine` 里的 `RenderExtractSystem`（SceneTree → Snapshot，单向）；
③ Backend 禁止回调 Runtime、禁止持有 `SceneTree*`；④ Runtime 侧禁止 include `<vulkan/*>` / `<GLFW/*>`。
`yr_render_iface` 只依赖 `yr_core`，使 ①④ 由构建系统物理保证。

**理由**：这是本项目 M5/M6/M7 的全部学习目标。Yo_Renderer 的现状（`render(items, vp, cameraPos, const void* lightsData, count, frame)`，即 V6）
是"没有契约的契约"——`void*` 让类型安全消失、参数列表让扩展必须改签名。快照结构体解决了这两点。

**验证手段**（比声明更重要）：NullBackend 在无 GPU CI 上跑全部测试；快照 dump → replay 逐字节一致；grep 门禁。

**后果**：+ 后端可替换、可测试、可独立线程；− 每帧要拷贝一份快照（用 E14 量化，1k~10k DrawItem 级别可忽略）；− 快照字段变更要同时改两侧（这正是"契约"应有的摩擦）。

**什么情况下改回来**：若 E14 显示 extract+copy 成为瓶颈 → 改为"命令流 + 双缓冲环形队列"（对照 Godot `command_queue_mt.h`），写新 ADR。

---

## D8 · 线程模型：逻辑单线程，工作线程只碰 POD 与不可变数据
**状态**：暂定 · **里程碑**：M9~M10

**决策**：铁律——**任何 `Object` 的构造与析构、任何 `SceneTree`/`ObjectDB`/`ClassDB` 的写操作，只发生在主线程。**
工作线程只能：读不可变数据、处理 POD、做 IO 与解码。跨边界方式只有两种：任务（`JobSystem`）与快照（`RenderSnapshot`）。
`ClassDB` 启动后 `freeze()`，工作线程只读。

**理由**：这条规则把并发 bug 的可能面缩小了一个数量级，且与 Godot `ResourceLoader` 的实际做法一致（IO/解码在线程，对象构造回主线程）。
在还不会熟练使用 TSan 的阶段，规则比技巧重要。

**后果**：− 无法把游戏逻辑本身并行化（本项目不需要）；− 异步加载的"最后一公里"必须在 `pump()` 里同步执行，可能产生帧尖峰（用 E10 量化，必要时分帧摊销）。

**演进路径**：M9 先做"假异步"（入队 + pump 同步执行）→ M10 换真线程 → M7 之后考虑独立渲染线程（S5）。每次演进写新 ADR。

---

## D9 · 序列化格式自研 `.scn`（文本）+ `.scnb`（二进制），JSON 仅调试
> 2026-10-30 更新：`.scnb` 二进制与 JSON 场景导出部分被 D25 取代；自研文本 `.scn` 的决策仍有效。

**状态**：部分被 D25 取代（文本部分仍有效）· **里程碑**：M8

**决策**：文本格式自研（类 `.tscn` 结构：段头 + key = value，见 `01-architecture.md` §4.9 样例）；二进制格式 `.scnb`（magic + version + 长度前缀）；JSON 仅作导出/调试。
**先把格式写下来**（在对话里过一遍：段结构、引用怎么表达、错误怎么报），定稿后写进 `engine/scene/include/yr/scene/scene_format.h` 的头注释，**再写解析器**。

**理由**：格式设计本身就是学习目标（引用、版本、循环三大难题）；自研文本格式可 diff、可手写、可版本化，这些性质 JSON 也能给，但自己写一遍才能理解 Godot `.tscn` 为什么长那样。

**备选**：*直接用 JSON*（省 1~2 周，但失去手写 lexer/parser 与格式设计的练习，且 JSON 表达"引用/子资源"很别扭）；*用 Protobuf/FlatBuffers*（引入依赖与代码生成，且看不到内部机制）。

**后果**：− M8 是全部里程碑里最容易超期的一个（已在 roadmap 给降级方案：二进制推到 Stretch）；+ 格式完全可控，round-trip 确定性可达成。

---

## D10 · 场景结构修改收敛到帧阶段 9
**状态**：暂定 · **里程碑**：M4

**决策**：帧阶段 5~8（pre_physics / physics / process / post_process）内**只能改数据**；
`add_child` / `remove_child` / `queue_free` 全部进待处理队列，由阶段 9 `apply_structure` 统一执行。
新增节点本帧不参与 process（与 Godot 一致，用双缓冲节点列表实现）。

**理由**：一次性消灭"遍历中修改容器"这类 bug，并让阶段 8 的并行化成为可能（没人改结构 → 无数据竞争面）。

**后果**：+ 语义确定、可测试、可并行；− 有一帧延迟（"我 add_child 之后立刻 get_node 拿不到"）→ 提供 `add_child_now()` 供**非遍历期**（如加载阶段、阶段 9 之后）使用，并加 assert 防止在遍历期调用。

---

## D11 · 分层 = 分层 CMake target，依赖方向由构建系统与 CI 强制
**状态**：暂定 · **里程碑**：M0

**决策**：11 个 target（`01-architecture.md` §2），依赖只向下；`tools/check_deps.py` 在 CI 里扫描 include 图，违反即 fail；同时扫描禁用符号（裸 new/delete、非白名单目录的 vulkan include）。

**理由**：Yo_Renderer 的 V1~V4 证明"靠自觉"必然失败（`core` 反向 include `render`）。**规则必须有机制保证，而不是靠自律**（该文档 §0 的原话，继续用）。

**后果**：− M0 多花 1~2 天写脚手架与检查脚本；− 新增一层要改 CMake（可接受）；+ 之后 8 个月的架构腐化速度显著降低。

---

## D12 · Linux-first，平台层保留薄抽象但不移植
**状态**：暂定 · **里程碑**：全程

**决策**：只在 Linux（本机 **Linux Mint 22.3 "Zena"**，基座 Ubuntu 24.04 noble / GCC 13 / Clang 18）开发与测试。平台相关代码集中在 `yr/platform/`（headless 实现 + 新 M6 的 GLFW/Xlib 实现），但不做 Windows/macOS 移植（列入 S12）。

**理由**：移植的学习价值远低于同等时间投入在 Runtime 核心上；且 Yo_Renderer 已标注"当前仅支持 Linux"。

**后果**：+ 无需处理路径/编码/线程/DLL 的平台差异；− 路径分隔符、文件锁、`sleep` 等仍要用可移植写法（`std::filesystem` / `std::this_thread`），避免把 Linux 假设写死进 core。

---

## D13 · 测试用 Catch2（系统包优先 + FetchContent 回退），benchmark 独立且不进 CI
**状态**：暂定 · **里程碑**：M0

**决策**：`find_package(Catch2 3 QUIET)` 优先用系统包（本机 3.7.1），**找不到则 FetchContent 回退**（pinned v3.7.1）。
benchmark 放 `benchmarks/` 独立 target，**手动运行**，结果集中写 `benchmarks/README.md`。

**理由**：系统包冷启动快；benchmark 在 CI 上噪声极大（共享 runner），跑出来的数字没有意义，且会拖慢反馈。

**备选**：*GoogleTest*（生态大但本机未装，且 Catch2 的 `SECTION` 更适合行为驱动的测试组织）；*doctest*（Godot 用它，编译更快，可作为将来对照实验）。

**后果**：+ 快、可离线；− 与 Godot 的测试风格不同（读 Godot 测试时注意它是 doctest 的 `TEST_CASE`/`ERR_FAIL_*` 宏）。

**复盘（2026-09-22，Day 4b）**：本决策隐含的前提"系统包到处都有"**在 CI 上不成立**。
Ubuntu 24.04（noble）的 apt 源里**没有** `libcatch2-dev` —— 本机那个 3.7.1 是从别处装的
（`apt-cache policy` 只显示 `/var/lib/dpkg/status`，无任何仓库来源，这就是证据）。
CI 首次运行时 `apt-get install libcatch2-dev` 退出码 100，job 失败。

修正（决策本身不变，Catch2 仍优于 GoogleTest）：
1. `tests/CMakeLists.txt` 改为 `find_package(Catch2 3 QUIET)` + **FetchContent 回退**（pinned `v3.7.1`、`GIT_SHALLOW TRUE`），
   并显式 `list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")` 让 `include(Catch)` 在两条路径下都能工作。
2. CI 的 apt 步骤把 `libcatch2-dev` 拆成单独一行并容错（装不到只发 warning）。
3. 代价：CI 的 configure 阶段要多花约 1~2 分钟克隆并构建 Catch2 → Day 4c 用 Actions 缓存 + ccache 缓解。

**教训（比这个 bug 本身值钱）**：原理由里写的"CI 无需网络"是想当然 —— 我并没有在干净环境里验证过。
**"本地能构建"和"别人能构建"是两件事**，只有 CI 能告诉你后者。以后凡是写进 ADR 的理由，
凡是涉及"某环境里有某个东西"的断言，都要么验证过、要么标注为假设。

---

## D14 · 不使用异常做控制流
**状态**：暂定 · **里程碑**：全程

**决策**：`engine/` 内禁用异常（`-fno-exceptions` 可选，先不禁用以保留第三方库兼容性）；错误经 `std::optional` / `Expected<T, Error>` / bool + 日志上报；
不变量破坏用 `YR_ASSERT`；启动期与 `tools/` 可用异常，顶层统一 catch。

**理由**：游戏引擎主流做法（Godot/Unreal 均不用异常做控制流）；异常在热路径的成本与"错误路径是否被测试过"的问题都很难处理；
断言 + 返回值的组合让错误处理显式可见。

**后果**：− 需要自己写 `Expected` 或大量用 `optional`（M0 决定：先 `optional` + 日志，不够再写 `Expected`）；− 构造函数无法报错 → 用两阶段初始化（`create()` 返回 `optional`/`Ref`）或工厂函数。

---

## D15 · Vulkan 后端由 Yo_Renderer 搬入并改名空间，而非 submodule 引用
**状态**：**已推翻（被 D19 取代）** · **里程碑**：M10（历史；新方案见 D19，落在 M6/M7）

> **2026-10-13 被 D19 取代**：Vulkan backend 改为**最小重写为主 + 选择性借鉴底层机制**，
> 不再整体搬入 `rhi/` + `render/`。保留原文作为当时的考虑记录。

**决策**（已推翻）：M10 时把 Yo_Renderer 的 `platform/`（窗口+Vulkan context+swapchain）、`rhi/`、`render/`、`asset/`(gltf/hdr loader) 搬进 `engine/render/vulkan/`，
统一放入 `yr::render::vk` 命名空间，并**先原样跑通再重构**。
**不搬**：`framework/`（Level/Entity/Component）、`system/`（Transform/Camera/Batch/Light）、`ui/`（ImGui panels）、`core/`（Ref/Handle/SparseSet/ObjectDB）——这些由 YRuntime 的对应层取代。

**理由**：submodule 引用会让 YRuntime 受旧架构（V1/V2 反向依赖）约束，解耦练习打折；
搬入 + 删除被取代的部分，正好强制你面对"哪些是渲染、哪些是运行时"这条线——**这个分类过程本身就是 M10 最大的学习产出**。

**后果**：− 4~6 周工作量（本项目最长单一里程碑）；− Yo_Renderer 与 YRuntime 出现代码重复（接受，Yo_Renderer 归档为独立作品）；
+ 可顺手修掉 V5/V6（光照布局三份副本、`void*` 参数），且 V6 由快照契约天然解决。

**风险控制**：搬迁与重构必须分开 commit（`refactor(vulkan): 搬运，无逻辑变化` → `feat(vulkan): 接入快照契约`）；
每步之后跑 Yo_Renderer 原有的 `YoCoreTests` 等价物 + 画面冒烟。

---

---

## D16 · Sanitizer 与 Debug 构建分离，而不是合并
**状态**：暂定 · **里程碑**：M0（Day 3c 讨论后确定）

**背景**：实现 `asan` preset 时提出的疑问——"debug 本来就是开发期用的，为什么不把 sanitizer 直接开在 debug 里？"
这个方案确实有项目在用，所以值得正式记录取舍。根源是一个概念混淆：
**Debug 构建（`-O0 -g`）的目的是"让调试器看得清"，sanitizer 的目的是"让隐藏错误显形"**——两件不同的事，只是都在开发期用。

**决策**：保持分离。`debug` preset 不含 sanitizer；`asan` preset = Debug + `YR_ENABLE_SANITIZERS=ON`。
工作流：写代码用 `debug` → **提交前**跑 `asan` → 测性能用 `release` → M10 起查竞争用 `tsan`。

**理由**（按对本项目的实际影响排序）
1. **benchmark 会失效**：ASan 的 redzone 与插桩开销约 2 倍且**不均匀**，会掩盖 `03-learning-map.md` E1~E16 想测量的 cache 行为与内存布局差异。M1 就要跑 E1，必须有干净的 Debug。
2. **干扰 gdb**：ASan 拦截 `malloc/free`、安装自己的信号处理器、改变内存布局 → 单步会跳进 sanitizer 内部、watchpoint 异常、崩溃点定位需要额外配 `ASAN_OPTIONS=abort_on_error=1`。
3. **拖慢迭代**：插桩增加编译时间，链接多链 `libasan`。项目变大后（M4 起）日常反馈回路明显变长。
4. **第三方噪音**：LeakSanitizer 会报告修不了的泄漏（Catch2 内部、将来的 GLFW/Vulkan 驱动），只能 suppress；噪音过多会让人对真报告麻木，比没有 sanitizer 更糟。
5. **TSan 与 ASan 互斥**：分离的 preset 天然容纳 M10 的 TSan；若 debug 默认开 ASan，反而要多做一个"关 ASan"的开关。
6. **CI 矩阵需要两者**：`debug`（快，覆盖逻辑）与 `asan`（慢，覆盖内存）各是一个 job。

**备选与否决理由**
- *debug 默认开 ASan*：省去"忘记跑 asan"的风险，但代价是上面 1~6 全部发生，且 benchmark 无处可跑。
- ***debug 只开 UBSan（开销约 1.2 倍，几乎不干扰 gdb，不做泄漏检查），ASan 单独 preset***：
  **这是最值得考虑的折中**，日常就能抓到整数溢出/空指针解引用，同时避开 ASan 的全部代价。部分项目采用此方案。
  暂不采用，理由见"什么情况下改回来"。

**后果**：+ 日常迭代快、benchmark 可信、gdb 好用、CI 覆盖两类问题；
− 存在"忘记跑 asan"的风险 → 两道兜底：`05-engineering.md` §10 提交前自检清单，以及 Day 5 的 CI（asan 是矩阵中一个 job，跑不掉）。

**什么情况下改回来**：若**连续两次**出现"本地自检通过、提交后 CI 才发现内存错误"（说明自检清单在实践中失效），
就改为备选方案 3（debug 并入 UBSan）。用事实触发，而不是用担心触发。

---

---

## D17 · 仓库内不产出笔记文件，记录只靠 commit message + ADR + checkbox
**状态**：已确认 · **里程碑**：M0（2026-09-22）

**背景**：规划期设计了 5 类过程记录（周记 / 设计笔记 / Godot 对照笔记 / benchmark 报告 / evidence），
散落在 120+ 处文档引用里。M0 实践中（Day 1~3c，4 天）**五类产出全部为 0，被提醒两次后仍为 0**，
而同期技术任务全部达标且快于估算、还主动补了 clangd 等未被要求的工作。

诊断结论：**不是执行力问题，是激励结构问题**——记录成本 ≈ 编码成本，回报却在 3 个月后。
任何"高频 + 延迟回报"的任务都会被系统性跳过，靠提醒无法解决。

**决策**：删除 `doc/notes/` 全部结构与模板。记录只保留三种载体：
1. **commit message 正文**——写"为什么这么改"。高频、寄生在已有动作上、成本接近零。
2. **`06-decisions.md` 的 ADR**——只收架构级取舍（改变模块边界，或改起来很贵）。
3. **`02-roadmap.md` 的 checkbox + 日期**——进度。

离开代码就会失效的细节（内存序选择、帧阶段顺序、快照字段的单位与矩阵序）写进**代码注释**，不写进文档。
章节性总结由作者自行整理，**不放进仓库**。

**备选与否决理由**
- *保留周记但降低频率*：仍是"额外动作"，仍会被跳过。
- *把模板从 43 行砍到 12 行*：成本降低但没归零，还增加了"该写多详细"的判断负担。
- *由 AI 从对话自动生成笔记*：产出的是 AI 的理解而非作者的理解，直接违反 `05-engineering.md` §9.1「必须自己写才能讲清」的要求。

**后果**：+ 记录成本归零，不再有系统性跳过；+ 文档数量与体积可控（可读性、可浏览性）；
− **"为什么"的信息只存在于 commit message 里** → 所以 commit message 的标准要提高（`00-vision.md` §4.5 已加对应验收项）；
− `07-portfolio.md` §2 的"证据链②：设计笔记时间戳早于代码"不再成立 → **2026-09-26 已修订**：该节改为「理解自检」（五个自问问题 + 四个只做不写的动作），不再要求任何笔记产出。

**什么情况下改回来**：若发现 `git log` 读下来无法还原设计演进（即 commit message 也不够），
说明需要更强的记录载体 —— 届时优先考虑"每里程碑一篇 ≤15 行总结"，而不是恢复周记。

---

## D18 · 项目的检验标准是"能否讲清楚"，不是"能否自证"
**状态**：已确认 · **里程碑**：M0（2026-09-26）

**背景**：`07-portfolio.md` §2 原本设计了四条"证据链"，要求产出维持"这是我自己做的"的证据：
① 设计笔记的时间戳必须早于代码；② 录 5~20 分钟讲解视频留证；③ 以"至少 2 条 ADR 被推翻"为指标；
④ 用 commit 数量衡量可信度。这套设计在 Day 1~3c（4 天）产出为 0——与 D17 记录的现象完全一致。

更根本的问题是：**这套规则把学习项目变成了表演项目。** 它会让人为"看起来像独立完成"做事，
而不是为"弄懂"做事；把"犯错"变成 KPI 甚至可能诱导为了推翻而推翻。

**决策**：**删掉全部"自证"要求。** 检验标准改为一条：**能不能不看代码把它讲清楚。**

- `07-portfolio.md` §2 改为「理解自检」：五个自问问题（为什么存在 / 边界 / 失败模式 / 与 Godot 的差异 / 推翻过什么）+ 四个"只做不写"的动作。
- 不设任何记录产出指标（不要求笔记篇数、不要求 ADR 数量、不要求视频）。
- 面向外部的部分（简历条目、开源合规）保留，但明确是**理解到位后的副产品**。

**为什么这反而更可信**：能脱稿讲清原理、能说出自己踩的坑与推翻的设计，比一份齐全的证据文件更难伪造，
也是面试官真正考察的东西。文件可以补，理解补不了。

**备选与否决理由**
- *保留证据链但降低要求*（例：只要 1 篇笔记）：仍是额外动作，仍会被跳过（D17 已证）；且它治不了"表演化"这个根本问题。
- *完全删掉 portfolio 文档*：面试题库（§5 的 40 题）和展示物清单仍有实际价值，保留。

**后果**：+ 评价标准从"产出物数量"回到"理解深度"；+ 消除 `notes/` 死引用与 D17 的矛盾；
− 失去了"时间戳可验证"这种低成本的外部信号 → 但那个信号本来也没被产出过，且可被有意构造，价值有限。

**什么情况下改回来**：如果要正式投递实习/求职且需要对外材料，
再按目标岗位的要求单独准备一份**作品说明**（不在本仓库的日常流程里）。

---

## D19 · 删除文字冒险；M4 后依次 Contract/Null → Vulkan Bootstrap → Snapshot；Yo_Renderer 只选择性借鉴；快照数据式契约
**状态**：暂定 · **里程碑**：M4~M7

**背景**：规划期把"10 分钟文字冒险 Demo"当作第一个作品节点，并计划在 M10 整体搬入 Yo_Renderer 的 `rhi/`+`render/`。重新评估后有三个问题：
① 文字冒险会引入房间图 / 命令解析 / 对话 / 自动通关等大量**内容工作**，与"理解 Runtime"的学习目标弱相关；
② 渲染不能绕过 M4 的 Node 生命周期、延迟删除、process/Transform 与最小帧阶段，否则 Runtime 会退化成渲染胶水；
③ 整体搬迁 Yo_Renderer 会把反向依赖、`void*`、场景 / GPU 生命周期耦合与重复类型带回 YRuntime。

**决策**：
1. **删除**原"文字冒险 Demo"里程碑及其内容项（房间 / 命令解析 / 对话 / 自动通关），不保留旧"作品节点 1/2"编号。
2. M4 最小闭环之后，渲染主线按 **M5 渲染契约 + NullBackend → M6 最小 Vulkan Bootstrap → M7 Snapshot 驱动画面** 推进；M7 的 Snapshot 驱动 Vulkan render sandbox 是**首个主要作品节点**（历史注：当时计划的 headless 阶段产物 `tick_sandbox` 后来落地为薄 host `apps/runtime_headless`，原 `apps/tick_sandbox` 已随 M4 收口删除）。
3. **Yo_Renderer 不整体引入、不作 subdirectory**：Vulkan backend 以最小重写为主，只选择性借鉴 / 逐文件搬
   `platform/VulkanContext`、`Swapchain`、`SyncObjects`/`FrameSync`、`rhi/command/CommandRecorder`、`render/VulkanResourceTable`，
   并适配 YRuntime 命名 / Handle / CMake 分层；**不搬** `app/*`、`framework/*`、`system/*`、`ui/*`、
   `core/ObjectDB/Ref/Handle/TextureCache`、现有 `RenderServer`、`asset/GltfLoader` 全链路。
4. 保持 **RenderSnapshot 数据式契约**（POD + 单向抽取 + 零回调），不照搬 Godot 命令式 `RenderingServer`；
   初期 `AssetHandle` 必须强类型，正式 `AssetUID`/`AssetDatabase` 到 M9 替换临时内建 triangle/default material 注册表；
   `DrawItem` 中禁止 `Object*`/`Mesh*`/`Ref<Mesh>`/`Vk*`。
5. **删除内容量 ≠ 删除 Runtime 验证**：保留三项验证——headless scene simulation 10000 帧（ObjectDB 归零、ASan 干净）、
   RenderSnapshot + NullBackend dump/replay 确定性统计、序列化 save→load→save 逐字节 round-trip。

**备选与否决理由**：
- *保留文字冒险但缩小到 5 分钟*：内容工作仍与 Runtime 目标弱相关，且挤占 M5~M7 的可视化链路时间。
- *继续整体搬入 Yo_Renderer 的 `rhi/`+`render/`*：会带回旧反向依赖与 `void*`、场景假设，违反 P1/P3，并让 Runtime 无法保持 renderer-neutral。
- *照搬 Godot 命令式 RenderingServer*：当前规模下命令流难以 dump/replay，验证成本高；数据式快照更适合"无 GPU CI + 可重放"。

**后果**：+ 渲染主线顺序与模块边界清晰，Runtime 不退化；+ 无内容量负担，验证可自动化；+ 复用 Yo_Renderer 的风险受控。
− 失去"用引擎做完整游戏"的展示（改用 render sandbox + simulation 传达 Runtime 价值）；− M6 需要自己重写较多 Vulkan 初始化代码。

**什么情况下改回来**：若后续想验证"Runtime 承载完整玩法"，把它作为 stretch 或新的独立里程碑重新立项，
并明确它是**内容 Demo** 而非 Runtime 学习目标。

---

## D20 · AI 协作下的学习重心：契约与边界归人，API 机制归 AI
**状态**：暂定 · **里程碑**：M6 起

**背景**：AI 已能稳定产出 Vulkan / CMake / 样板代码，"能不能写出 API 调用"不再是瓶颈，也不再是最有价值的学习内容。真正的瓶颈变成：**能不能判断这段结构对不对**——依赖顺序、所有权、失败路径、可诊断性、以及"该不该现在抽象"。M6 的 API 细节量很大，若沿用旧分工（人写实现、AI 只答疑），时间会耗在查字段和枚举上，而契约层面的判断力没有增长。

**决策**：
1. 知识分三层：**L1 形式**（有哪些对象、谁依赖谁）/ **L2 契约**（不变量、顺序、生命周期、失败语义、单一真相源）/ **L3 API 机制**（字段、枚举、扩展名）。人负责 L1 + L2，AI 负责 L3 与验证。
2. 每个新概念用**四问法**：没有它会怎样；依赖谁 / 谁依赖它；谁创建、谁销毁、何时；失败时怎么表现。
3. 每次 `@coder` 改动，review **只看六条**：① 新增所有者是谁、依赖谁、析构顺序对不对；② 失败路径有无半成品、异常边界是否唯一；③ 日志能否回答"为什么选它 / 为什么重建"；④ 有没有提前抽象或预埋字段；⑤ 公开头是否被图形 API 污染；⑥ 无 GPU 配置是否仍全绿。
4. **旧分工作废**：AI 可以写 `engine/` 实现代码，但**不做未定的设计决策**；决策仍由人拍板。AI 的报告必须按契约维度（所有权 / 顺序 / 失败 / 诊断）组织，而不是按文件罗列。
5. 每个里程碑收口时，人必须能脱稿回答该阶段的 3 个自测题，否则不算完成（承接 D18）。

**备选与否决理由**：
- *继续"人写实现、AI 只答疑"*：把时间花在 L3 上，而 L3 的边际学习价值最低，且几个月后会忘。
- *全交给 AI、人只看结果*：直接违反 D18（能否讲清楚），项目退化成"AI 产出一个能跑的东西"。
- *先系统学完 Vulkan 再继续*：M6 / M7 会反复用到同一批二十来个函数，系统学习会在真正动手前耗尽动力。

**后果**：+ 学到的是可迁移的结构判断力；+ 文档成为真正的产物，而不是代码的副产品；− 每步要写契约 / 做口试，前两周会显得慢；− 一旦文档漂移，学习会退化成"读 AI 的报告"。

**什么情况下改回来**：若连续两个里程碑无法在 3 分钟内讲清自测题，或文档维护时间超过里程碑总时间的 20%，说明这套节奏不成立，需要收窄检查项。

---

## D21 · 复用 Yo_Renderer 的基础 PBR 内容，按 YRuntime 的 Runtime/Asset 链路重构
**状态**：暂定 · **里程碑**：M9.5

**背景**：M6/M7 只证明渲染链路与快照解耦，画面仍是内建图元，不足以作为引擎岗作品的视觉证据。Yo_Renderer 已有一版可运行的 PBR 内容（Cook-Torrance + 材质贴图 + 光源 + 阴影），重新研究图形特性没有收益；需要的是把它接入 YRuntime 的 `SceneTree → RenderSnapshot → AssetDatabase → GPU` 链路。

> 2026-11-03 更新：第 3 条“节点只存 AssetUID”被 D28 修正——序列化仍写 AssetUID，运行时节点持 `Ref` 作为 liveness。

**决策**：
1. **保留**：Cook-Torrance（D/G/F）、metallic-roughness、BaseColor/Normal/MetallicRoughness/Emissive、Directional/Point（≤8）、单张平行光阴影（PCF）、alpha mask、glTF 场景。
2. **不做**：IBL/irradiance cubemap、skybox、spot light、alpha blend、ImGui/编辑器、sun orbit、shadow debug。
3. **架构**：不搬 ECS/Level/Systems；`MeshInstanceNode` / `LightNode` / `CameraNode` 放在 `yr_scene`，只存 `AssetUID` 与 POD 参数；`RenderExtractSystem`（`yr_engine`）负责解析成 `RenderSnapshot`，保持 `yr_scene` 不依赖 `yr_render_iface`。
4. **Snapshot 扩展**：增加 `LightPod` 与 `CameraPod.eye`；`DrawItem.mesh/material` 从占位变成真实 handle。字段只在 M9.5 有真实消费者时加入。
5. **Backend**：set 0（camera/lights/shadow）+ set 1（材质四贴图 + params）；PBR opaque/mask pipeline、shadow pass；GLSL + `glslc`，不引入 Slang。
6. **里程碑**：M9 之后插入 M9.5，M10/M11 顺延；默认资产用 ToyCar（约 12M），Sponza 等大场景不进仓库。

**备选与否决理由**：
- *完整搬 Yo_Renderer（含 ECS/ImGui/IBL/skybox）*：把 Runtime 项目变成渲染器移植，范围与依赖都失控。
- *只做 PBR 数学，不做材质/光源*：无法证明 AssetDatabase 与 GPU 资源生命周期，作品也没有视觉说服力。
- *保留 Slang*：当前环境只有 `glslc`；为一个 shader 引入新工具链不划算。

**后果**：+ 画面从“彩色图元”变成真实 PBR 场景，Asset/Snapshot/延迟释放链路被真实消费者验证；+ 与引擎岗的“资源生命周期 + 解耦”叙事一致。− 引入 descriptor set、pipeline、upload、shadow pass 等约 2~3k LOC 渲染代码；− 若控制不好会向图形项目漂移。

**什么情况下改回来**：若 M9.5 超过 4 周仍未出图，先降级为 PBR-min（无 shadow），把 IBL/skybox/GUI 永久留在 Stretch；若后续目标转为图形岗，另立项目，不在此处扩张。

---

## D22 · Snapshot ring 推迟到出现真实异步消费者
**状态**：暂定 · **里程碑**：M7 收口 / 后续

**背景**：M7 当前是单线程：`MainLoop` 阶段 10 写单份 `snapshot_`，阶段 11 同步调用 `backend->present()`；backend 在 record 阶段把 camera / world 复制进 command buffer / push constant，不保留 `RenderSnapshot` 指针。没有异步消费者时，双/三缓冲只会成为同 tick 写读的结构，无法实际制造 1~2 帧时间差。backend 的 `kFramesInFlight = 2` 是 CPU/GPU 提交重叠，不是 Runtime/Backend 的时间解耦。

**决策**：M7 以单快照收口；snapshot ring 推迟到出现真实异步消费者时再做。触发条件：独立渲染线程、延迟消费、per-frame UBO 直接引用快照内存、多消费者/多视图等。届时再决定 ring 数量、所有权、同步方式（fence / sequence / queue），并写新的 ADR。

**理由**：避免为不存在的消费者提前抽象；当前单快照在同步 `present` + record 时复制下是安全的；ring 的尺寸/同步策略应由真实 lag 决定。M7 的核心验收（键盘、validation、dump/replay、零 Vulkan include）不受影响。

**后果**：+ 不引入未使用的结构；+ 面试可讲清“为什么现在不做”；− M7 的“时间解耦”仍停留在设计层，§4.11 的双/三缓冲要标为推迟；− 若后续加渲染线程，需要补 ring + 测试。

**什么情况下改回来**：出现上述触发条件；或 E14 显示 snapshot/extract copy 成为瓶颈；或 M9.5 决定让 GPU 直接引用 snapshot 内存而不复制。

---

## D24 · `.scn` 不做文本版本号与迁移链
**状态**：已确认 · **里程碑**：M8b

**背景**：当前 `.scn` 只有本项目自己在用，没有外部存档、已发布资产或第三方工具依赖；版本号 + migrator 会带来双份格式文档、迁移测试和“迁移后是否等价”的维护成本。M8 的难点是引用、循环与确定性，不是兼容旧文件。

**决策**：
1. 文件头固定 `[scene]`，不带 `format` 字段。
2. 删除 `PackedScene::format_version`、`kSceneFormatVersion`、`SceneMigration` / `migrateScene` 及迁移测试。
3. 格式变更直接改；未知字段仍 warning + 跳过，缺失属性用默认值，作为最轻量的容忍策略。
4. 等出现真实兼容需求（外部存档、已发布资产、第三方工具）再引入版本号与迁移链。

**备选与否决理由**：
- *保留 `format=1`*：当前没有 v1 文件的真实消费者，字段只会变成“每次都要维护但从不读”的装饰。
- *只保留常量、不做迁移*：仍是半套机制，容易误导读者以为存在兼容保证。

**后果**：+ 格式与代码更少，文档只有一个真相源；+ 面试可讲清“为什么现在不做版本号”；− 将来若发生破坏性变更，旧文件无法自动升级，需要一次性脚本或重新导出。

**什么情况下改回来**：仓库外出现依赖 `.scn` 的存档/资产；或格式发生无法用“未知字段 warning + 缺失默认值”消化的破坏性变更。

---

## D25 · 场景源格式只做文本 `.scn`，二进制与 JSON 导出不进当前计划
**状态**：已确认 · **里程碑**：M8 收口

**背景**：M8 原本计划 `.scn` 文本 + `.scnb` 二进制 + JSON 调试导出。实际做完文本、引用、连接后，二进制没有真实消费者：Runtime 只读 `.scn`，没有编辑器、cook 管线、只读资产包或大场景加载压力；JSON 也没有消费者。继续做会让每加一个节点/属性都要维护 text/binary 两套 reader/writer 和两份测试。

**决策**：
1. `.scn` 是唯一的场景**源格式**；M8 只做文本，不做 `.scnb`。
2. JSON 场景导出不做；需要调试时直接看 `.scn`。
3. 二进制在出现真实 cooked/runtime 消费者时再引入（例如 M9 的 `.yrres` 或 S14 的 `.yrpak`），不预设它一定复用文本的结构。
4. 不保留 `yr_scene_conv`；headless 直接加载 `.scn`。

**备选与否决理由**：
- *保留 `.scnb`*：没有消费者，且每加字段都要双份维护；1000 节点文本只有几十~一百 KB，二进制优化的是不存在的瓶颈。
- *保留 JSON 导出*：`.scn` 已经可读、可 diff、可手写；多一种输出只会增加测试面。

**后果**：+ 序列化只有一条维护路径，M9/M9.5 加字段成本减半；+ 面试可讲清“源格式 vs cooked 格式”的边界；− 失去一次二进制布局/字节序练习，等 S14 有真实消费者时再补。

**什么情况下改回来**：出现必须二进制加载的场景（大场景/只读资产/移动平台）；或 `.scn` 解析成为可观测瓶颈（benchmark 证明）。

---

## D26 · 垂直切片优先：每个 Runtime 子系统必须有 demo 消费者
**状态**：已确认 · **里程碑**：M9 起
> 2026-11-03 更新：第 5 条被 D27 取代（用户不再手写核心，改为 review）。

**背景**：资源管理与 JobSystem 如果只以库或 benchmark 的形式存在，无法证明设计有效。最终目标不是“更完善的渲染器”，而是一个 Runtime 驱动的垂直切片；没有画面、流式加载或并行对比的子系统，做出来也可能无效。

**决策**：
1. 最终 demo 固定两个场景：**ToyCar**（仓库内，视觉/PBR）与 **Sponza**（外部路径，资源/并行压力测试；大资产不进仓库）。
2. 每个子系统必须有具名消费者与可测验收：
   - SceneTree → 层级/Transform/Extract；
   - Resources → `AssetDatabase` → GPU + streaming；
   - Jobs → IO/解码/Transform + `--jobs 0/8`；
   - Renderer → PBR 截图/GIF。
3. M9 顺序改为：**M9.0 walking skeleton**（真实资产 + 同步加载 + 一个 PBR 物体上屏）→ **M9.1** AssetDatabase/GC → **M9.2** 协作式异步 + streaming → **M9.5** ToyCar/Sponza 完整 PBR。
4. 到里程碑结束仍没有出现在视觉/流式/并行 demo 的子系统，删除，不保留“以后可能用”的代码。
5. 测试统一由 AI/coder 编写并单独提交；用户负责核心实现与 review。

**备选与否决理由**：
- *先做完整 AssetDatabase，再做资产类型与 PBR*：容易在没有真实资产的情况下设计接口；否决。
- *只做渲染器，不接资源/任务*：无法证明 Runtime 链路；否决。

**后果**：+ 每个功能都有落点，可按 demo 验收；+ 面试可讲清“为什么做/为什么砍”；− M9.0 需要同时碰资产类型与最小渲染，跨度比原计划大。

**什么情况下改回来**：如果 M9.0 一周内仍无法让一个真实 PBR 物体上屏，先降级为无贴图/无灯光的 mesh，保持切片成立；如果 Sponza 在目标机器上不可运行，降级为 ToyCar 多实例压力场景。

---

## D27 · 默认执行模式：AI 实现，用户 review
**状态**：已推翻（被 D36 取代，2026-12-04） · **里程碑**：M9 起

**背景**：用户确认未来大概率只有 AI coding 环节；手工实现不再是瓶颈，时间应放在契约、验收和关键 diff 的 review 上。

**决策**：
1. 默认由 coder 实现核心、测试、CMake、文档机械同步；用户 review 设计契约与关键 diff。
2. 不再保留 `TODO(user)` 手写骨架作为默认流程；只有用户明确要求时才创建。
3. 测试仍由 AI 编写；用户 review 测试是否覆盖关键失败路径，而不是自己写测试。
4. 每个任务独立提交，门禁全绿；涉及所有权、线程模型、格式契约的改动，coder 先给方案再实现。
5. 现有 `RefCounted`/`Ref` 手写脚手架由 coder 直接补完，不再等待用户实现。

**备选与否决理由**：
- *继续手写核心*：用户明确表示未来以 AI coding 为主，继续留 TODO 会阻塞进度。
- *AI 全自动、不做 review*：所有权/失败语义仍需要人判断，review 是质量门禁。

**后果**：+ 进度更快，用户聚焦判断结构是否合理；+ 测试与实现同源，少一层交接；− 用户对实现细节的“手感”会下降，需要靠 review 和复盘补。

**什么情况下改回来**：用户希望重新练习某个模块（例如 JobSystem/线程池）时，可单独开 `learn/` worktree 手写，不影响主分支节奏。

---

## D28 · 资源生命周期：Node 持 Ref；上传/卸载走 snapshot；单快照不做 generation
**状态**：已确认 · **里程碑**：M9.0

**背景**：如果场景节点只存 `AssetUID`，它不参与引用计数，`AssetDatabase` 的 `refcount()==1` GC 会在节点仍在使用时卸载资源。另一方面，单快照 + 同步 present 下，CPU 侧 release 一定早于 GPU 完成；只要延迟销毁队列保存具体 GPU 对象，就不需要为 UID 加 generation。

**决策**：
1. 序列化仍写 `AssetUID`；运行时 `MeshInstanceNode` / `Material` 持 `Ref<Mesh>` / `Ref<Material>`，作为 liveness 的唯一来源。
2. `AssetDatabase` 持强 `Ref<Resource>` 缓存；GC 用 `refcount()==1` 判断“只剩 DB”。
3. 上传/卸载走 `RenderSnapshot`：`uploads` / `releases`；`present` **先处理 releases，再处理 uploads**。
4. 延迟销毁队列保存**具体旧 GPU 资源**（VkImage/VkBuffer/descriptor），不是 UID/slot；CPU 侧 map entry 可立即复用，GPU 内存等 fence 后复用。
5. 当前单快照同步 present 不引入 `GpuHandle{slot, generation}` / `AssetHandle{uid,generation}`；等 D22 的 snapshot ring、独立渲染线程或热重载出现再加。
6. `collect_garbage()` 做 fixpoint，保证 `Material → Texture` 这类 DAG 能在一帧内收干净；不做环收集器。
7. M9 顺序：M9.0a AssetUID/Resource 类型 → M9.0b 同步加载 + glTF → M9.0c snapshot uploads/releases + 一个 PBR 物体上屏。

**备选与否决理由**：
- *给 AssetUID 加 generation*：单快照下没有 stale handle，属于未来 D22 的复杂度；否决。
- *backend 自己按 UID 上传*：`render_vulkan` 不能 include `yr/asset`，拿不到 CPU 数据；否决。
- *GC 单遍扫描*：`Material→Texture` 会留下残留；否决。

**后果**：+ 资源生命周期与快照契约一致，可 replay/NullBackend 验证；+ 单快照实现简单；− 未来加 ring/异步渲染线程时需要补 generation/epoch。

**什么情况下改回来**：出现 snapshot ring、独立渲染线程、跨帧快照存活或热重载；或 release 与 upload 不再由同一 present 顺序处理。

---

## D29 · glTF 同步加载：vendor tinyGLTF v3，loader 只产 CPU 资源
**状态**：已确认 · **里程碑**：M9.0b

**背景**：M9.0b 需要把 ToyCar 读成 `Ref<Mesh>` / `Ref<Material>` / `Ref<Texture>`。Yo_Renderer 的 `GltfLoader` 同时依赖 Vulkan、GLM、`framework::Level/Entity` 和 GPU 上传，无法直接搬进 `yr_asset`；但它的 `third_party/tinyGLTF`（tiny_gltf_v3 + tinygltf_json_c）和 `stb_image` 是纯 C/C++，可以复用。

**决策**：
1. 从 Yo_Renderer 复制 `tiny_gltf_v3.h/.c`、`tinygltf_json_c.h`、`stb_image.h` 到 `third_party/`，保持上游文件不变；作为 `yr_asset` 的 PRIVATE 实现依赖，不进入公共头，不新增 `yr::asset` 的公共依赖。
2. ToyCar（CC0）复制到 `assets/models/ToyCar/`，使用文本 `.gltf` + `.bin` + 外部 PNG；Sponza 仍只走外部路径，不进仓库。
3. 公共 API 固定为同步 `loadGltfScene(resPath, assetRoot) -> GltfLoadResult`；不接 `AssetDatabase`、不接渲染、不产生 snapshot、不依赖 Vulkan/GLM。第三方库的 include 只出现在 `.cpp` 和私有实现文件。
4. 资源身份：mesh 用 `resPath#mesh/<mesh>/primitive/<prim>`，material 用 `resPath#material/<i>`，texture 用图片自己的 `res://` 路径；全部经 `AssetUID::fromPath`。`sourcePath` 存拥有它的 glTF 或图片路径。
5. glTF primitive 扁平化：每个 primitive 生成一个 `Mesh`，`GltfPrimitive` 持有 `Ref<Mesh>` + `Ref<Material>`；`GltfNode` 保存 name、local `Mat4`、primitives、children，不预先乘父变换。
6. 支持的子集：triangle（mode 4/缺省）、POSITION 必需、NORMAL/TEXCOORD_0 可选、索引 u8/u16/u32、无索引时生成顺序索引；材质支持 PBR factors、baseColor/normal/metallicRoughness/emissive 四张贴图、alphaMode/alphaCutoff/doubleSided。忽略 KHR_materials_clearcoat/transmission/sheen 与 KHR_texture_transform（记 warning）；`extensionsRequired` 里出现不支持的扩展则整体失败。
7. 不做 tangent、morph target、skin、animation、camera、light、Draco/压缩网格；ToyCar 没有 TANGENT，M9.5 再决定“生成切线或 shader 导数”。
8. 测试由 coder 写：一个 data-URI 最小 triangle fixture 覆盖无索引/无材质/默认值，一个 ToyCar 集成测试覆盖顶点/索引/贴图尺寸/UID 确定性；全部不碰 GPU。

**备选与否决理由**：
- *直接复用 Yo_Renderer `GltfLoader`*：把 Vulkan/GLM/Level 带入 `yr_asset`，违反分层与 D26 的最小消费者原则；否决。
- *换回 tinygltf v2 / 自己写 JSON*：用户明确要求从 Yo_Renderer 复制；tiny_gltf_v3 已验证可在 C++20 下解析 ToyCar；否决。
- *loader 直接上传 GPU*：`yr_asset` 不能依赖 Vulkan，上传必须走 M9.0c 的 snapshot；否决。

**后果**：+ CPU-only、可单测、可直接作为 M9.0c 的数据源；+ 第三方依赖隔离，公共 API 干净；− 仓库增加约 5.6 MB ToyCar 资产；− 只支持 glTF 子集，扩展需要后续显式加；− tangent 推迟到 M9.5。

**什么情况下改回来**：M9.5 法线贴图需要 tangent；Sponza 出现 Draco/压缩网格；或需要相机/灯光导入时，再扩 loader 或引入独立导入工具。

---

## D30 · M9.0c：运行时 TRS + MeshInstanceNode + snapshot 增量上传 + Blinn-Phong
**状态**：已确认 · **里程碑**：M9.0c

**背景**：M9.0b 已能把 ToyCar 读成 `Ref<Mesh/Material/Texture>`，但运行时还没有可绘制节点，`Node` 只支持平移，`RenderSnapshot` 没有资源上传通道，Vulkan 后端仍画硬编码三角形。ToyCar 的节点变换是 `T * R * S`（含 0.0001 缩放），当前 `Node` 无法表达。

**决策**：
1. `Node` 运行时使用完整 TRS：`math::Transform{position, math::Quat rotation, scale}`；`refreshTransforms` 用 `parentGlobal * T*R*S`。`position()` 仍是便利接口，不改变现有调用方语义。
2. `.scn` 仍只序列化 `position`；`.scn` writer 对非单位 rotation/scale 返回错误，避免静默丢失。完整 TRS 的文本格式等真正需要保存 ToyCar 场景时再做。
3. 新增 `MeshInstanceNode : Node`，持 `Ref<Mesh>` / `Ref<Material>`，作为运行时 liveness 的唯一来源；普通 `Node` 不参与绘制。一个 glTF primitive 对应一个 `MeshInstanceNode`。
4. `RenderExtractSystem` 只抽取 `MeshInstanceNode`；`DrawItem.mesh/material` 填 `AssetUID.value`。它维护已上传资源的 `AssetUID` 集合，每帧生成增量 `uploads` / `releases`，但**只存 UID，不存 `Ref`**，避免阻止后续 AssetDatabase 的 GC。
5. `RenderSnapshot` 增加 `uploads` / `releases`；首帧包含 mesh 顶点/索引、baseColor 纹理字节、material 参数，后续帧只含 `DrawItem`。`present` 顺序固定为 releases → uploads → draw。单快照同步 present 仍不做 generation（D28）。
6. `CameraPod` 增加 `eye`，供 Blinn-Phong 计算视线；M9.0c 使用 backend 固定的单方向光，不引入 `LightNode/LightPod`。完整光源、阴影与 Cook-Torrance 留给 M9.5。
7. M9.0c 的材质只上传 baseColor texture/factor 与 metallic/roughness；Blinn-Phong 用 roughness 映射 shininess、metallic 插值 specular。normal/MR/emissive 贴图、alpha mask、阴影不做。
8. snapshot dump/replay 升到 version 2，编码 `CameraPod.eye`、`uploads`、`releases`；首帧 dump 自包含，后续帧是增量，不承诺单独 replay。
9. ToyCar 的 3 个 primitive 全部渲染；Sponza 仍留 M9.5 外部压力场景。

**备选与否决理由**：
- *Node 只存局部 Mat4*：能直接接 glTF，但失去 position/rotation/scale 的语义，后续编辑器/序列化不自然；否决。
- *相机逆变换 hack*：只能处理单个 ToyCar，M9.5 必删；否决。
- *现在扩展 `.scn` 的 rotation/scale*：需要给 `Variant` 加 Quat、改 codec 与 canonical 属性顺序，M9.0c 没有消费者；否决。
- *每帧全量上传资源*：ToyCar 首帧约 9 MB，每帧复制不可接受；否决。
- *M9.0c 直接上完整 PBR/光源*：与 D21 的 M9.5 重叠，会把 set 0/set 1 和阴影设计提前；否决。
- *extract 持 `Ref` 防悬垂*：会阻止 `refcount()==1` 的 GC；否决。

**后果**：+ ToyCar 真实资产与 Blinn-Phong 上屏；+ 资源上传/释放链路有真实消费者；+ M9.5 的 PBR/光源有直接落点；− snapshot v2 与旧 dump 不兼容；− `.scn` 暂不能保存 rotation/scale；− 固定光源与无阴影只是 M9.0c 的过渡。

**什么情况下改回来**：需要 `.scn` 保存 ToyCar 场景时补完整 TRS 序列化；M9.5 接 LightPod/阴影时替换固定光；backend 重建/device loss 时补资源重传 epoch。

---

## D31 · AssetDatabase：强 Ref 缓存 + fixpoint GC + evict 仅限 refcount==1
**状态**：已确认 · **里程碑**：M9.1

**背景**：M9.0b 的 glTF loader 每次同步加载都会新建 Mesh/Material/Texture，M9.0c 的节点只按自己的 `Ref` 维持 liveness。没有统一缓存时，同一资源会被重复加载；没有 GC 时，资源只能随场景节点一起释放，无法在场景仍持有引用时安全卸载未被引用的资源。

**决策**：
1. `AssetDatabase` 持有强 `Ref<Resource>` 缓存，key 为 `AssetUID`；entry 额外保存 `sourcePath`，供诊断与后续异步加载复用。
2. GC 采用 fixpoint：每轮收集所有 `refcount()==1`（只剩 DB）的资源，重复到一轮没有候选为止。`Material → Texture` 是 DAG，材质析构释放贴图后，贴图要到下一轮才只剩 DB。
3. `evict(uid)` 只在 `refcount()==1` 时成功；被场景、材质或临时 `Ref` 使用时返回 false，避免同一 UID 出现两个对象。
4. glTF loader 通过 `GltfResourceHooks` 的 `find`/`store` 复用与注册资源；`AssetDatabase` 是唯一缓存，但 UID 仍由既有 `AssetUID::fromPath` 与 loader 子资源规则生成。UID 集中化（资源注册表/重命名追踪）不在 M9.1。
5. 加载失败时回滚本次新增且仅 DB 持有的资源，失败路径不留下半成品条目。
6. 本阶段只做同步加载与帧末 GC：不接异步 `pump`、不接 `.scn` ExtResource 递归加载、不做弱引用缓存。

**备选与否决理由**：
- *弱引用缓存*：最后一个 `Ref` 死亡时释放，DB 需要回调或主动摘除，释放时机分散在任意 `Ref` 析构路径；否决。
- *单遍 GC*：`Material → Texture` 会残留一层贴图，`resident_count` 不能归零；否决。
- *强制 evict（忽略 refcount）*：场景仍在使用时卸载，会产生同 UID 双对象；否决。

**后果**：+ 资源驻留/卸载确定，`resident_count`/`cpu_bytes` 可直接验收；+ 后续异步只需替换执行后端，缓存与 GC 语义不变；− GC 需要多轮；− 表达式里的临时 `Ref` 会让资源延迟一帧回收。

**什么情况下改回来**：出现需要跨帧共享的弱引用缓存、热重载或异步加载与 GC 并发；或 GC 多轮遍历成为可观测瓶颈时，再评估增量/代际收集。

---

## D32 · M9.2a：单 LoaderWorker + 主线程 pump + glTF 纹理 defer
**状态**：已确认 · **里程碑**：M9.2a

**背景**：M9.1 的加载全程同步：ToyCar 的纹理解码与 memcpy 都在调用线程完成，慢 IO 会直接拉长帧时间；但 `Object`/`ObjectDB` 又只能在主线程触碰（D8）。需要一个"慢 IO 移出主线程、对象构造仍回主线程"的最小异步边界。

**决策**：
1. `IFileAccess` 使用 canonical `res://` 虚拟路径；`DiskFileAccess` 负责 root 映射，`MemoryFileAccess` 供测试，`ThrottledFileAccess` 包装慢 IO；未来 `PakFileAccess` 复用同一接口。
2. `AsyncLoader` 管请求状态 / in-flight 合并 / pump 预算；`ILoadBackend` 是执行后端 seam；`LoaderWorker` 是单线程实现；M10 可换成 JobSystem。
3. worker 只读原始字节，不构造 `Object`、不碰 `ObjectDB`；`AssetDatabase::pump` 在主线程解码并安装 Texture。
4. glTF `deferTextures`：为贴图创建 `kLoading` Texture 占位并注册，material 持 `Ref`，返回 `pendingTextures` 由 `AssetDatabase` 调度；`RenderExtract` 在 baseColor texture 未 ready 时跳过该 `MeshInstanceNode`，不画半成品。
5. `MainLoop` 阶段 4 `pump(1)` 每帧最多安装一个完成项，阶段 12 继续 GC；`evict`/GC 调 `AsyncLoader::forget`，避免已完成项被后续安装复活。
6. `render_demo --async-textures` 是 opt-in；默认仍走同步加载，保持 M9.0c demo 与 `--dump-snapshot` / `--replay-snapshot` 的首帧行为不变。
7. 本阶段只做纹理 streaming；mesh/scene streaming、accessor 并行解码与 Sponza 留 M9.2b。

**备选与否决理由**：
- *纯主线程 pump*：慢 IO 仍阻塞主线程，达不到本阶段目标；否决。
- *每个请求一个 `std::async`*：线程数随请求数增长、不可控；否决。
- *worker 直接构造 Resource/Object*：违反主线程 `ObjectDB` 约束，会引入跨线程注册与释放竞态；否决。
- *默认全异步*：首帧纹理必然缺位，破坏现有 dump/replay 的确定性基线；否决。

**后果**：+ 慢 IO 真正移出主线程；+ 纹理逐步出现，帧时间不再被单次大读拉长；− 多一个临时线程与生命周期顺序要求（async → worker join → access）；− 解码仍在主线程；− mesh/scene 仍同步加载。

**什么情况下改回来**：M10 接入 JobSystem 后可替换 `LoaderWorker`；若主线程解码成为瓶颈，则把 stb_image 解码也移入 worker（只回传 CPU 字节），但对象安装仍留在主线程。

---

## D33 · M9.2b：显式 mesh job + 主线程预算安装 + Sponza 外部路径
**状态**：已确认 · **里程碑**：M9.2b

**背景**：M9.2a 只把纹理读取/解码移出了主线程；Sponza 的 405 个 primitive、约 205 万顶点仍在 `loadGltfScene` 里一次性同步构建，首帧再一次性上传约 110MB，造成明显的启动卡顿。`ObjectDB` 只能在主线程触碰（D8），不能把 `Mesh` 构造放到 worker。

**决策**：
1. `deferMeshes` 时 loader 只做 accessor 校验、count 与 bounds 计算，注册 `kLoading` 的 Mesh 占位；真正的顶点/索引拼装留到 `AssetDatabase::pump`。
2. 延迟任务使用显式 `GltfDeferredMesh{uid, vertexCount, source, meshIndex, primitiveIndex}`；`source` 是 `shared_ptr<const GltfSourceData>`，持有 tinyGLTF model，保证 accessor 字节活到最后一个 job。
3. job **不持有** `obj::Ref<Mesh>`，只持 uid；否则会阻止 `evict/GC` 回收无人使用的占位对象。
4. `AssetDatabase` 用 `deque + unordered_set<AssetUID>` 接管 job、按 UID 去重；`pump(maxTextureCompletions, maxMeshVertices)` 先处理纹理 completion，再按顶点预算安装 mesh；至少安装 1 个，避免大 primitive 饥饿。
5. 安装时只查 cache：占位缺失（已被 evict/GC）就丢弃 job；不是 `kLoading` 就跳过；失败时 `markFailed` 并计入 `failed_loads`。不调用 `store` / `markLoading`，因为占位已经在 load 时注册。
6. `evict` / `collectGarbage` / `clear` 必须取消对应 pending job；GC 取消 job 可以尽早释放 `GltfSourceData`（Sponza 约 140MB）。
7. `Mesh` 增加 local AABB（`boundsMin/boundsMax/hasBounds`），defer 时来自 POSITION accessor 的 min/max（缺失时扫描兜底）；demo 相机用 AABB 角点，不再依赖 `vertices` 非空。
8. `skipTextures` 只作为调试/压力选项：不创建 Texture、不产生 pendingTextures；Sponza 4K 纹理（解码后约 4.6GB）留到 M9.5 的尺寸上限。
9. `render_demo` 增加 `--gltf` / `--asset-root` / `--stream-assets` / `--skip-textures` / `--trace`；默认仍同步，保持 M9.0c 的 dump/replay 基线。
10. 统一 `AssetDatabase::loadGltfScene(resPath, const GltfLoadOptions&)`；旧的 `bool deferTextures` 重载在 b-3 收口时删除。

**备选与否决理由**：
- *worker 构造 Mesh*：违反主线程 `ObjectDB` 约束；否决。
- *把 mesh job 塞进 AsyncLoader*：mesh 没有外部 IO 请求，会引入假的 `LoadRequest/payload` 语义；否决。
- *每个 primitive 一帧或逐顶点时间切片*：实测预算内 `pump` p95 2.6ms、max 7.7ms，暂时不值得增加恢复状态；先保留顶点预算，后续场景若出现 >10–15ms 尖峰再加 job 数上限/分片。
- *M9.2b 直接异步 parse glTF*：tinyGLTF 在 parse 阶段就读入外部 buffer；要做需要新的 scene 交接通道。实测 warm `load_ms` 115ms，先记录为 2b-4 条件项。
- *默认全 streaming*：小场景（ToyCar）会推迟完全 ready，且破坏默认同步基线；否决。

**后果**：+ Sponza 首帧资产卡顿从约 156ms 降到 19.5ms，首帧上传从 110.5MB 降到 2.0MB；+ items 逐帧出现，主线程不被一次性构建/上传占满；− 完全 ready 时间变长（347ms → 1441ms，Xephyr 40ms 帧率下）；− 峰值 RSS 约 +4.8%（model 驻留更久）；− glTF parse 与 `.bin` 读取仍在主线程。

**什么情况下改回来**：冷启动 `load_ms` 成为主要瓶颈 → 做 2b-4 异步 scene parse；未来场景单帧 `pump` 超过 10–15ms → 加 `maxMeshJobsPerPump` 或顶点分片；Sponza 纹理要在 M9.5 前先解决尺寸/解码预算。

**复盘**（2026-11-13）：debug-vk 472/472、ASan 472/472、format/deps 通过。Sponza（--skip-textures）sync 405 items / 3,747,018 triangles / validation 0；stream 最终一致，首帧 items=3，第 40 帧 ready。完整数据与原始 CSV 说明见 `doc/m9-2b-streaming-report.md`。

---

## D34 · M9.5：四贴图 Cook-Torrance + 多光源 + 单方向光阴影
**状态**：已确认 · **里程碑**：M9.5

**背景**：M9.0c 只有 baseColor 纹理 + Blinn-Phong + 一个硬编码方向光；Sponza 的 4K 纹理、normal/MR/emissive、多光源与阴影都未接入，无法作为最终 PBR 画面。

**决策**：
1. 材质使用 Cook-Torrance（GGX D / Smith-Schlick G / Schlick F）+ metallic-roughness；BaseColor/Normal/MetallicRoughness/Emissive 四贴图。
2. 色彩空间：BaseColor/Emissive 用 sRGB，Normal/MetallicRoughness 用 linear；Vulkan image/view 按 `TextureColorSpace` 选择 `eR8G8B8A8Srgb` / `eR8G8B8A8Unorm`。
3. 纹理导入：`maxTextureDimension` 默认 1024，box filter 等比下采样；ToyCar ≤1024 不受影响。解码仍在主线程（worker 只读字节），4K Sponza 的解码成本留给后续。
4. Snapshot v3：`TextureUpload.colorSpace`；`MaterialUpload` 四贴图 handle + normalScale/emissiveFactor/alphaCutoff/alphaMode；`RenderSnapshot` 增加 `LightPod[8] + lightCount` 与 `ShadowPod`。
5. 灯光：新增 `scene::LightNode`（Directional/Point，color/intensity/range/direction），demo 手动布光；不解析 `KHR_lights_punctual`（Sponza 资产内 intensity 全为 0），`.scn` 不序列化灯光。
6. 收集：`RenderExtractSystem` 前序收集 LightNode，最多 8 个，前 8 个保留；不做距离排序/优先级/光源剔除。
7. Vulkan：set 0 为 624B Frame UBO（camera + 8 lights + shadow）；set 1 为每材质 4 张贴图；push constants 128B（model/baseColor/emissive+normalScale/metallic+roughness+alphaCutoff+alphaMode/reserved）；默认纹理兜底。
8. 阴影：单张方向光 2048² D32 shadow map，depth-only pass，3×3 PCF；host 用 `Mat4::orthographic` + `lookAt` 计算 viewProj，经 `ShadowPod` 传入；点光不投影；shadow pass 暂不做 alpha mask。
9. 透明：alpha mask 用 `discard`；`alphaMode=BLEND` 按 opaque 渲染，不做排序/混合；pipeline 保持 cull none。
10. Sponza：M9.5 只跑几何 + PBR factors（`--skip-textures`）与室内相机；4K 纹理同步加载实测约 98s，纹理 Sponza 留到 worker 解码 / 1K 缓存后再验收。

**备选与否决理由**：
- *继续 Blinn-Phong，只加贴图*：高光不物理、金属/粗糙度不可信；否决。
- *IBL/skybox/env map*：D21 明确不做；否决。
- *解析 KHR_lights_punctual*：Sponza 的 intensity 全为 0，解析后仍需手动布光；本阶段手动更直接。
- *TANGENT 顶点属性*：Sponza 有、ToyCar 没有；先用 derivative TBN，避免改顶点格式。
- *worker 解码立即可做*：数据表明 4K 解码是瓶颈，但本阶段先 deferred；后续单独做（D32 预留 fallback）。
- *alpha blend/排序*：D21 不做；BLEND 按 opaque。

**后果**：+ ToyCar 有完整 PBR/多光源/阴影；+ Sponza 405 primitives 几何 PBR 可跑；+ snapshot v3/dump-replay 完整；− Sponza 带纹理未验收；− shadow pass 使 draw 数翻倍，Sponza 帧时间显著上升；− 无 light culling/mipmap/IBL；− 4K 解码阻塞。

**什么情况下改回来**：Sponza 纹理必须进入最终 demo → 先做 worker 解码或 1K 缓存；shadow 成为帧时间瓶颈 → 降低 map 尺寸/只给 ToyCar；需要资产自带灯光 → 补 `KHR_lights_punctual`；需要透明玻璃 → 设计排序与 blend。

**复盘**（2026-11-13）：debug-vk 504/504、ASan 504/504、format/deps 通过。ToyCar 3 items / 108,936 triangles / validation 0；Sponza `--skip-textures` 405 items / 3,747,018 triangles / validation 0。ToyCar PBR+3 光源+阴影在 Xephyr 下 p50≈29.2ms/p95≈42.5ms；Sponza 室内相机（no-shadow）p50≈43.6–58ms，开阴影约 69.5–107ms（Xephyr 波动）。截图 `doc/media/m9.5-toycar.png`、`doc/media/m9.5-sponza.png`，数据见 `doc/m9-5-pbr-report.md`。

---

## D35 · M11：以「AI 搭建并验证一个可玩场景」为终点的 Agent-Native 运行时
**状态**：已推翻（被 D36 取代，2026-12-04） · **里程碑**：M11

> **修订（2026-11-21）**：同日由「B-1/B-2/B-3 三层递进 + 脊髓/皮层双层决策」收敛为本闭环；前版未实现任何内容，故直接改写而非新增条目。

**背景**：M0–M10 已完成，YRuntime 是可 headless 确定性步进、带反射与文本场景、渲染走纯数据快照的运行时，但**没有任何面向外部 AI 的控制面与观测面**。传统 AI 接引擎的方式是截图 + 模拟键鼠：反馈慢、状态不准、失败不可解释。嵌入脚本 VM 会把复杂度转嫁给解释器、GC、绑定层与调试器；做 GUI 编辑器则与“AI 自己动手”的前提相反。

**决策**：
1. **终点是一个闭环，不是一套分层架构**：AI 只读文本写出 `pacman.scn` → headless 确定性步进自测（`score=1, pellets=4`）→ `yr_render_demo --scene pacman.scn` 打开即玩。
2. **不建 GUI 编辑器、不引入脚本 VM、不把大模型放进 tick**。决策只发生在建模阶段，运行时完全由静态编译的 C++ 与 `.scn` 数据驱动，离线可跑。
3. **表达能力来自「反射属性 + 少量正交行为节点 + `.scn` `[connection]`」**，不为每种交互写 $N \times M \times K$ 预制体。
4. **四块积木，顺序即依赖**：
   - `.scn` 运行时闭环：`MeshInstanceNode` / `LightNode` / `CameraNode` 注册进 `ClassDB`，`[sub_resource]` 实例化，`[connection]` 接线，仓库内置 `cube.glb`；
   - 输入即状态：GLFW 与 headless 注入写同一属性，不允许两条输入路径；
   - 网格化移动与阻挡：坐标吸附整数格，撞墙 = 查下一格，不做 AABB 穿透解算；
   - 触发 → 计分 → `queueFree`：复用 M4 延迟删除与 M7 快照 `releases`。
5. **所有能力必须落进 `.scn`**：不能被序列化 / round-trip 的能力不进 M11。

**备选与否决理由**：
- *三层递进（读写底座 → 正交行为节点 → 因果诊断与沙盒）*：架构上的依赖成立，但交付上是横向铺层，长期没有可演示产物，且后两层与本闭环无关；收敛为一条竖线。
- *实时回放 / 帧间 diff / `checkpoint`·`restore` 沙盒*：不影响闭环；砍。
- *运行时挂起等待外部 AI 推理*：模型往返是秒级，等于丢帧，并破坏确定性与离线可运行性；砍。
- *GUI 编辑器 / 嵌入 Lua·自研 bytecode / 为每种交互写 C++ 预制体*：分别带来无底洞工作量、解释器与绑定层复杂度、组合爆炸；维持否决。

**后果**：+ 交付可判定，且只依赖既有的反射 / 序列化 / 快照 / 确定性；+ 静态编译、无 VM、可离线确定性运行；− 玩法上限由已注册属性与原语决定；− `.scn` 运行时（`[sub_resource]` / `[connection]`）目前只有解析、没有执行，是本阶段最大的隐藏工作量，必须先做。

**什么情况下改回来**：若 `pacman.scn` 反复出现“必须写新 C++ 节点才能表达”的模式，补原语类别而不是引入脚本 VM；若某能力必须存在但 `.scn` 表达不了，先补序列化，而不是加运行时旁路；若闭环已跑通且余力充足，再从 Stretch 里挑回放与诊断。

---

## D36 · M11 重定位：大场景流式运行时、资产管线、诊断浮层与核心手写换血（v1.0 封版）
**状态**：已推翻（被 D37 取代，2026-12-30） · **里程碑**：M11（取代 D27、D35）

> **协作方式修订（2026-12-05）**：实践一轮后发现“要求大二学生在引擎级代码库中全量手写核心 + 阅读长篇四会话 Review”心智负担过高、正反馈极慢。现明确分工调整为：**YRuntime 工程代码与 P0 工程清理全面交由 AI 编写与维护（受自动化质量红线约束）；用户彻底聚焦“关键架构决策 + 亲手性能剖析验证（Tracy/`perf`/Godot 对标）+ 分阶段彻底讲透 3 个核心专题的原理与面试表达”**，AI 默认回复严格控制在 1 屏（≤15 行）、Review 每次最多提 1–2 个致命硬伤。详细规则见 `AGENTS.md` §3–§4。

**背景**：2026-12-03 全库工程审查（见 `doc/runtime-audit-2026-12.md`）暴露了两个根本问题：
① 在 D27“AI 默认实现”模式下，仓库约 80% 由 AI 辅助生成，虽然跑通了 Sponza 与基础链路，但底层积累了多处面试必穿帮的硬伤（`VulkanBackend` 材质 `DescriptorSet` 同步 UAF、`HOST_VISIBLE` 网格、每资源 `vkAllocateMemory`、`waitIdle()` 停顿、`JobSystem::finishTask_` 析构竞态、`JobLoadBackend` 空转、`RenderExtractSystem` 每帧 3× `unordered_set` + 5 次纹理深拷贝、`check_deps.py` 漏检全部双引号 include、Sponza `p95` 统计稀释、`yr_asset_thirdparty` 绕开 sanitizer）；
② D35 转向 Pacman 玩法后引入了 1605 行 `engine/gameplay` 胶水与 `SceneTree::inputState_` 跨层后门，与目标求职方向（**游戏引擎运行时 / 引擎工具链与资产管线 / C++ 客户端底层架构**）严重错配。

**决策**：
1. **M11 正式重定位为 `YRuntime v1.0` 封版里程碑（总投入预算 ~110–160 小时：寒假 2–3 周 + 新学期前 2 个月）**：
   - **Phase 1（寒假 2–3 周，止血与底座）**：彻底剥离 `engine/gameplay`、`tests/gameplay`、`assets/scenes/pacman.scn` 与 `SceneTree::inputState_` 后门（Sponza 漫游相机下沉为 `apps/render_demo` 轻量控制）；完成全套 `P0` 止血项（修实 `check_deps.py`/CI TSan/第三方 sanitizer、清零已知 UAF 与竞态、建立 Tracy + 离屏 Vulkan + 严谨流式窗口基线）；推进 `P1-B`（回填零 AI 手写 `SlotMap`/`FrameArena`/`FixedPool`/并发调度，实现稳态单帧 0 堆分配与可压测新 `JobSystem`）。
   - **Phase 2（新学期前 2 个月，资产管线 + Vulkan 流式 + 诊断浮层 + 封版）**：
     - 离线增量资产工具 **`yr_cook`**：glTF → 对齐二进制 `.yrmesh` + 预生成 mipmap 与 **BCn 块压缩纹理**（复用成熟轻量编码库，核心格式与 Content Hash 增量缓存手写），运行期 Mesh 与纹理全部上 `JobSystem` worker 并用池化 Scratch Buffer 消除 64 MiB `mmap` 缺页风暴，GPU 上传后释放 CPU 原始像素/顶点；
     - **Vulkan 内存与零停顿上传**：接入 **VMA** 管理显存分配与 VRAM 统计；亲手实现 **Graphics Queue 上的持久映射 Staging Ring Buffer + Fence 异步分帧上传**（零 `graphicsQueue().waitIdle()`，Mesh 进 `DEVICE_LOCAL` VRAM，合并 Barrier，解耦场景可见性与 GPU 驻留）；独立 Transfer Queue 与自研显存子分配器归入 Stretch；
     - **平台窗口解耦 + 数据驱动 ImGui 诊断浮层**：将 GLFW 窗口与输入从 `VulkanBackend` 剥离为独立薄平台层；ImGui 仅存在于 Vulkan/demo 可选编译目标中，消费纯 POD 运行时诊断快照（帧阶段、Streaming/Staging 水位、VMA 显存/RSS、每帧堆分配数、资产驻留表）并支持少量受控调控（每帧上传预算、阴影开关、触发 GC/热重载），**绝不做场景树编辑或 Inspector**，`engine/*` 核心层与 `runtime_headless` 保持零 ImGui/GLFW/Vulkan 依赖；
     - **轻量热重载**：作为 Phase 2 收口可降级加分项（优先确保 Cook + 流式上传 + Godot 4.x 同口径对标报告打穿）；
     - **量化终验收口**：5 次中位数冷/热缓存加载、严格流式窗口 P99 帧抖动、`perf stat` 缺页对比、稳态 0 堆分配证明，以及与 **Godot 4.x** 同份 Sponza 场景的外部基线对标报告；随后正式封版 `YRuntime v1.0`。
2. **正式推翻 D27，确立“核心热路径手写 + 红队测试与外围由 AI 辅助”协作模型**：
   - **人亲手写**：独立零 AI 底层组件（`SlotMap`/`FrameArena`/`FixedPool`/并发队列与 DAG）并回填、`P0` 关键并发/生命周期修复、Staging Ring 状态机、`yr_cook` 核心格式与流式控制流；
   - **AI 负责**：先红灯复现测试、独立新对话毒舌 Code Review（只指反例不代写核心）、CMake/VMA/ImGui/Tracy 胶水接线、CLI、边界/并发单测与文档同步；
   - **固定 4 类短会话拓扑**（架构拷打 / 红队测试与外围苦力 / 毒舌独立 Review / 模拟面试官）+ **单卡 5 步微循环**（先红灯或量化 → 自己出方案并拷打 → 纯手写核心 → 新对话 Review 与压测 → 写“为什么”的 Commit + 3 分钟脱稿面试过关）。
3. **明确不做（防范围失控）**：传统 GUI 场景编辑器（Hierarchy/Inspector/Gizmo/Undo-Redo）、任何新渲染特效（IBL/SSAO/SSR/Bloom/TAA/Deferred/RT）、脚本 VM、物理引擎、网络同步、Pacman 及一切玩法节点扩展。

**备选与否决理由**：
- *继续 D35 Pacman 闭环*：偏应用/玩法层且污染架构，对引擎运行时/资产管线求职几乎无竞争力；否决。
- *做传统 ImGui 场景编辑器*：与海量模板简历高度同质化，耗费大量 UI 布局精力却无底层增量；否决（仅保留极简诊断浮层）。
- *不引 VMA 全部手写 Vulkan 子分配器 + 独立 Transfer Queue*：在 110–160 小时预算内风险过高，易挤压大二下后半面试准备；移入 Stretch，先用 VMA + Graphics Queue Staging Ring 保核心闭环打穿。
- *沿用 D27 让 AI 写核心*：会导致“能跑但扛不住二面深挖”，无法根治 80% AI 生成代码的脆弱性；推翻。

**后果**：+ 项目定位与简历/面试目标 100% 对齐；+ 彻底消除 `engine/gameplay` 与 `SceneTree::inputState_` 架构异味；+ 既有底层性能硬数据，又有诊断浮层的直观工程展示；− 需要一次集中清理（剥离 `engine/gameplay` 与重写 `render_demo` 漫游相机）；− 引入 VMA、BCn 轻量编码库、Tracy 与可选 ImGui 四个工程依赖（均须严格隔离在对应 PRIVATE/可选 target 内）。

**什么情况下改回来**：若单张卡（如 BCn 压缩或热重载）超期超过 3 天影响封版节点，按 `START-HERE.md` R2 降级（先砍热重载、或先用预生成 mip 二进制 `.yrtex` 打通端到端再插 BCn），绝不妥协 P0 清零、稳态 0 分配、Staging Ring 零 `waitIdle` 和 Godot 4.x 严谨评测四条底线。

---

## D37 · M11 务实收敛：聚焦渲染系统底层（Tracy 剖析 + 消除 `vkQueueWaitIdle` 异步 Staging 上传）
**状态**：已确认（2026-12-30） · **里程碑**：M11（取代 D36）

**背景**：在完成 `P0-00`（剥离玩法）、`P0-01`（门禁/Sanitizer/TSan CI 修实）、`P0-07` 子步 1（Tracy CPU/GPU 剖析底座）与测试精简提速（全量 `ctest` 1.1s–5.3s）后，重新评估个人项目投入产出比：① D36 的 110–160 小时全库大重写（离线 `yr_cook`/BCn + 全面重写 `JobSystem`/零分配 + ImGui 浮层）对普通个人学习项目过于重型，容易挤占算法、CS 基础与开源引擎贡献等更高回报主线；② 曾探讨的“AI-Native 控制面 + `step_frames`/回滚”在缺乏物理与动态玩法逻辑的静态渲染运行时上缺少真实闭环，沦为造假需求；③ 与之相反，渲染系统底层（Vulkan 显式同步、异步分帧上传、GPU 资源生命周期与 Tracy/RenderDoc 性能归因）既是仓库真实存在的最痛瓶颈，也直接命中引擎运行时与客户端底层核心能力。

**决策**：
1. **停止扩张全库大重写**：不再推进 D36 中的 `yr_cook`/BCn 烘焙管线、ImGui 诊断浮层、全库手写替换与 AI-Native 控制面外壳。
2. **M11 收口聚焦 1 个高含金量渲染系统底层切口**（详见 `doc/render-audit.md`）：
   - 先用已接好的 `profile-vk` + Tracy 与 RenderDoc 抓出改造前 Sponza 真实上传与渲染基线；
   - 修复 `VulkanBackend` 材质释放直接销毁在飞 `DescriptorSet` 的 GPU UAF，并解除 255 材质硬上限；
   - 干掉 `createGpuTextures()` 中的 `graphicsQueue().waitIdle()` 同步停顿，改为 Graphics Queue 上基于 **Fence 的持久映射 Staging Ring 分帧异步上传**（并按需把 Mesh 迁入 `DEVICE_LOCAL` VRAM、合并批内 Barrier）；
   - 输出改造前后 Tracy/RenderDoc 实证对比，随后收尾封板。
3. **保持个人项目轻量纪律**：不做过度防御，Commit 保持简洁单行 subject，说明落盘文档；后续如需启动子代理统一使用 Helium 模型。

**备选与否决理由**：
- *继续执行 D36 全量 160h 重写*：范围过大、心智负担高，超出个人项目合理成本；否决。
- *转向静态场景 AI-Native 控制面 + 回滚 Demo*：无物理/动态规则支撑，刻意造假失败再回滚缺乏真实工程闭环；否决。
- *引入新渲染特效（IBL/SSAO/Deferred/光追）*：偏离运行时与系统底层定位，易陷入同质化渲染器内卷；否决。

**后果**：+ 范围极其干净，每一步改动都解决真实存在的崩溃或性能停顿；+ 避免过度工程化，把时间留给高 ROI 成长；− 不再内置离线 BCn 资产烘焙器与 ImGui 浮层（留待未来有真实需求再议）。

**什么情况下改回来**：若完成异步 Staging 上传后仍有充裕时间且希望继续演进资产管线，再从 `doc/runtime-audit-2026-12.md` 中按需单点挑选（如 `yr_cook` 或视锥剔除），仍坚持一次只切一刀。

---

## 附：ADR 模板（复制使用）

```markdown
## Dxx · <一句话标题>
**状态**：暂定 | 已确认 | 已推翻（被 Dyy 取代） · **里程碑**：M?

**背景**：<遇到什么问题，为什么现在必须决定>

**决策**：<具体做什么，越具体越好>

**备选与否决理由**：
- <方案 B>：<为什么不选>
- <方案 C>：<为什么不选>

**后果**：+ <好处>；− <代价/新风险>

**什么情况下改回来**：<可观测的触发条件，最好是某个 benchmark 数字或某类 bug>

**复盘**（实施后回填）：<实际与预期的差异，日期>
```
