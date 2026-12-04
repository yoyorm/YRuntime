# P0-02 · 修复对象、内存与事件基础层的 UAF、异常安全与假线程安全

> **状态**：待开工
> **阶段**：Phase 1 · P0 止血（ADR D36）
> **最近更新**：2026-12-04
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-02`、§5 `Q4`

---

## 1. 推进方向与要解决的问题

`core` / `object` / `event` 是整个 `YRuntime` 的底座，审查发现 5 处典型的 AI 生成生命周期、异常安全与假线程安全漏洞，属于面试官扫一眼头文件就能问穿的死穴：

1. **`Ref<T>` 移动赋值堆 UAF & 拷贝赋值重入隐患**（`engine/object/include/yr/object/ref.h:43-62`）：
   - `operator=(Ref&& other)` 先 `release()` 再读 `other.ptr_` 并置空。当 `other` 隶属于 `*this->ptr_`（例如链表/树缩并 `node = std::move(node->child)`）时，`release()` 直接销毁 `other` 所在对象，随后读写已释放堆内存；
   - `operator=(const Ref&)` 若在 `release()` 触发的析构中副作用修改了 `*this`，后续 `ptr_ = incoming` 会覆盖状态。
2. **`RefCounted` 假线程安全陷阱 + 主线程铁律未落地**（`engine/object/include/yr/object/ref_counted.h:28`、`engine/object/src/object.cpp:8-13`、`engine/object/src/object_db.cpp:30-41`、`engine/core/src/string_interner.cpp`）：
   - `RefCounted::refcount_` 是 `std::atomic<uint32_t>`（每次拷贝/释放都付原子 RMW 成本），但 `~Object()` 调用**完全无锁**的 `globalObjectDB().unregisterObject(id_)`；一旦 worker 释放最后一个 `Ref<Resource>`，立刻踩坏 `ObjectDB`；
   - `YR_ASSERT_MAIN_THREAD()` 在 `core`/`object`/`event` 中 **0 次调用**，主线程铁律仅停留在注释里；
   - `ObjectDB::unregisterObject()`（L30, L38）标了 `noexcept`，却调用可能分配并抛 `std::bad_alloc` 的 `freelist_.push_back(id.index())`（析构路径触发 `std::terminate()`）。
3. **`Variant` 拷贝赋值异常双释放 UB + 虚假 `noexcept` + 隐式多拷贝**（`engine/object/src/variant.cpp:21-29`、`engine/object/include/yr/object/variant.h:49-131`）：
   - `operator=(const Variant&)` 先把 `type_` 改为新类型再调用 `copyFrom()`（内部 `std::make_unique`），若内存不足抛异常，`~Variant()` 会按新类型销毁未构造的 union 成员导致双释放/UB；
   - `Variant(T)`、`set(T)`、`assign(T)`、`as<T>()`、`tryAs<T>()` 全标了 `noexcept`（实际会 `make_unique` 或值拷贝容器）；
   - `Variant(T value)` / `set(T value)` 调 `assign(value)` 漏了 `std::move(value)`，每次构造白白多拷贝一次。
4. **`Assert` 并发 Data Race**（`engine/core/src/assert.cpp:6-7`）：
   - 全局 `bool g_handling` 非 `thread_local` 且非原子，多线程同时触发断言会造成 TSan Data Race 并误判“断言重入”。
5. **`EventBus` 取消订阅泄漏、异常乱序与析构悬垂**（`engine/event/src/event_bus.cpp:7-52`、`engine/event/include/yr/event/subscription.h:32`）：
   - `unsubscribe()` 仅置 `active = false`，不清空 `callback` 也不在 `publishDepth_ == 0` 时清理；极少发布但频繁订阅/退订的事件类型会永久泄漏捕获对象（如 `Ref<Resource>`）；
   - `flush()` 中若某回调抛异常，剩余事件滞留在非活跃读队列中，两轮后乱序派发；
   - `Subscription` 持有裸 `EventBus*`，若比 `EventBus` 晚析构会直接 UAF。

**本卡明确不做**：
- 不在本卡把 `ObjectDB` 合并进新 `SlotMap`（留给 `P1-B2` 用你零 AI 手写的单数组 `SlotMap` 一次性替换）；
- 不在本卡改 `EventBus::post` 的零堆分配队列（留给 `P1-B1` 回填 `FrameArena` 时统一做）；
- 不改 `Variant` 的底层存储布局（是否取消 `unique_ptr` / 引入只读视图按需决定，不扩张为大重构）。

---

## 2. 架构讨论问题清单（开工前由你拍板）

1. **`RefCounted` 的线程模型到底选哪一条？**
   - 方案 A：明确 `Object` / `RefCounted` / `Resource` **全部严格主线程**——把 `RefCounted::refcount_` 改为普通 `uint32_t`（省去无意义的原子 RMW，消除“看起来线程安全”的误导），并在 `Object` 构造/析构、`ObjectDB`、`StringInterner`、`EventBus` 统一落地 `YR_ASSERT_MAIN_THREAD()`；
   - 方案 B：保留原子计数，并把 `Resource` 与 `ObjectDB` 解耦（或给 `ObjectDB` 加锁）。
   - 对比两种方案与 `AGENTS.md` §5 铁律的契合度及对后续 `AssetDatabase` 的影响，由你拍板。
2. **`ObjectDB::unregisterObject()` 如何真正做到 `noexcept`？**
   - 对比「侵入式 freelist（把下一个空闲索引直接存进空 `ObjectSlot` 内部，零额外 `vector` 分配）」与「预先保证 `freelist_` 容量 ≥ `slots_` 容量」两种做法的复杂度与局部性。
3. **`EventBus` 晚于/早于 `Subscription` 析构的契约怎么定？**
   - 是用轻量控制块/反向解绑保证任意析构顺序安全，还是明确要求 `EventBus` 析构时断言所有 `Subscription` 已解绑（并在 Debug 直接暴露生命周期错误）？

---

## 3. 红灯复现目标（Step 1 必须先看到失败）

在改生产代码前，先让 AI 在 `tests/` 写最小红灯用例（不改 `engine/`）：
1. **ASan 必炸**：构造自包含 `Ref<NodeLike>` 链表，执行 `head = std::move(head->next)` → 稳定触发 heap-use-after-free；
2. **内存/引用泄漏必现**：向 `EventBus` 订阅携带 `std::shared_ptr<int>` 的回调后立刻 `unsubscribe()`（且不调用 `publish()`），断言 `use_count() == 1` → 当前必失败；
3. **异常顺序必现**：`EventBus::flush()` 连续 3 个事件，第 1 个抛异常，断言下一次 `flush()` 不会把第 2/3 个旧事件乱序派发 → 当前必失败；
4. **TSan 必炸**：多线程并发调用自定义不中止的 `AssertHandler` → 稳定触发 `g_handling` Data Race；
5. **异常安全复现**：构造自定义在拷贝/分配期抛异常或校验 `Variant` 虚假 `noexcept` / 多余拷贝次数的测试。

---

## 4. 人机分工与执行步序

- **你负责**：拍板 §2 的 3 个设计决策；**亲手编写** `Ref`、`RefCounted`/`Object`/`ObjectDB`、`Variant`、`Assert`、`EventBus` 的核心修复代码。
- **AI 负责**：Step 1 先写上述红灯复现测试；你写完后，新开干净对话做毒舌 Code Review（检查生命周期、异常路径、`noexcept` 诚实度与主线程断言）；最后补齐边界回归单测并跑通 `debug` / `asan` / `tsan`。

---

## 5. 验收标准

- [ ] Step 1 的全部红灯复现用例在修复后 100% 转绿（`debug` / `asan` / `tsan`）；
- [ ] `Ref<T>::operator=(Ref&&)` 与 `operator=(const Ref&)` 在自包含所有权转移与自赋值下 ASan 零报错；
- [ ] `Object` / `ObjectDB` / `StringInterner` / `EventBus` 的线程亲和性边界清晰且有测试锁定（不留“原子计数 + 无锁全局表”假线程安全）；
- [ ] `ObjectDB::unregisterObject()` 与 `Variant` 所有接口不再存在“标 `noexcept` 却可能抛 `bad_alloc`”的陷阱，且 `Variant` 拷贝赋值具备强/基本异常安全（无双释放 UB）；
- [ ] `Assert` 在多线程并发触发自定义 handler 下 TSan 零告警；
- [ ] **面试通关自检**：脱稿答清 `doc/runtime-audit-2026-12.md` §5 **`Q4`**。

---

## 6. 已确定的架构结论（讨论后填入）

> 待开工前讨论拍板后填写。
