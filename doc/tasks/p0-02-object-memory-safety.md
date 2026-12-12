# P0-02 · 修复对象、内存与事件基础层的 UAF、异常安全与假线程安全

> **状态**：待 AI 批量执行
> **阶段**：Phase 1 · 工程卫生层（ADR D36，2026-12-05 轻量化修订）
> **最近更新**：2026-12-05
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-02`、§5 `Q4`、`AGENTS.md` §4–§5

---

## 1. 目标与改动清单

清零 `core` / `object` / `event` 基础层的隐蔽内存破坏、假线程安全与异常陷阱：

- **`Ref<T>` 所有权修复（`engine/object/include/yr/object/ref.h:43-62`）**：修复 `operator=(Ref&&)` 先 `release()` 再读 `other.ptr_` 导致的自包含转移 UAF（如 `node = std::move(node->child)`），同时保护 `operator=(const Ref&)` 在析构副作用下的赋值安全性；
- **消除 `RefCounted` 假线程安全（`ref_counted.h:28`、`object.cpp:8-13`、`object_db.cpp:30-41`、`string_interner.cpp`）**：
  - `RefCounted` 用了 `std::atomic` 却走无锁 `ObjectDB` 析构，且 `Object`/`ObjectDB`/`StringInterner`/`EventBus` 从未调用 `YR_ASSERT_MAIN_THREAD()`；
  - `ObjectDB::unregisterObject()` 标 `noexcept` 却调用可抛异常的 `freelist_.push_back()`；
- **`Variant` 异常安全与虚假 `noexcept`（`variant.h:49-131`、`variant.cpp:21-29`）**：修复拷贝赋值在 `copyFrom()` 抛 `bad_alloc` 时先改 `type_` 导致的双释放 UB，去掉堆分配/容器拷贝函数上的虚假 `noexcept`，并补上 `assign(std::move(value))`；
- **`Assert` 并发 Data Race（`engine/core/src/assert.cpp:6-7`）**：把全局 `bool g_handling` 改为 `thread_local`，`g_handler` 改为原子读取/设置；
- **`EventBus` 生命周期与泄漏（`event_bus.cpp:7-52`、`subscription.h:32`）**：`unsubscribe()` 立即清空回调并在非发布期清理，`flush()` 异常时保证不遗留乱序事件，守护 `Subscription` 晚于 `EventBus` 析构时的安全解绑。

---

## 2. 默认执行方案（AI 直接落地）

1. **统一采用单线程主线程模型（严守 `AGENTS.md` §5 铁律）**：把 `RefCounted::refcount_` 改为非原子 `std::uint32_t`（消除“看似线程安全”的假象与无谓原子 RMW 开销），并在 `Object` 构造/析构、`ObjectDB`、`StringInterner`、`EventBus` 落地 `YR_ASSERT_MAIN_THREAD()`；
2. **让 `ObjectDB::unregisterObject()` 真正 `noexcept`**：用预留 `freelist_` 容量（`slots_` 扩容时同步保底）或侵入式 freelist 确保注销路径零堆分配、绝不触发 `std::terminate()`；
3. **先写必炸回归测试再修复（`AGENTS.md` §4 红线）**：至少覆盖自包含 `Ref` 移动赋值 ASan UAF、`EventBus::unsubscribe()` 回调释放、`flush()` 异常不乱序、多线程并发触发 `Assert` TSan 干净；
4. **明确不做**：暂不把 `ObjectDB` 合并进 `SlotMap`（留专题 3 `P1-B2`），暂不把 `EventBus::post` 改成线性 Arena（留专题 3 `P1-B1`）。

---

## 3. 验收与交付格式

- [ ] 新增的 `Ref` 移动 UAF、`EventBus` 泄漏/异常、`Assert` 多线程竞态回归测试全部红→绿；
- [ ] `debug` / `asan` / `tsan` / `check_format` / `check_deps` 全绿，且无任何虚假 `noexcept`；
- [ ] **交付给用户（严格 ≤ 15 行）**：只用 3–5 句白话讲清“为什么 `RefCounted` 原子计数是个坑、`Ref` 移动赋值为什么会 UAF”，并附上验证测试运行指令（对齐 `Q4`）。
