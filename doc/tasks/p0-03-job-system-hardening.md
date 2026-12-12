# P0-03 · 修复 `JobSystem` 析构竞态、双重锁与异常死锁

> **状态**：待 AI 批量执行
> **阶段**：Phase 1 · 工程卫生层（ADR D36，2026-12-05 轻量化修订；彻底重写见专题 3 `P1-B3`）
> **最近更新**：2026-12-05
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-03`、§5 `Q3`、`doc/layers/job.md`

---

## 1. 目标与改动清单

先止血现有 `engine/job/` 中会引发真实崩溃、Data Race 和死锁的并发漏洞（后续在专题 3 `P1-B3` 再替换为零堆分配 + Work-Stealing 版）：

- **消除 `finishTask_()` 析构竞态 UAF（`engine/job/src/job_system.cpp:201-221`）**：当前执行完 `job.task()` 后先写 `completed = true`、减 `pendings_` 并 `notify_all()`，函数返回时才销毁 `job.task`；若 lambda 按值捕获了指向调用方栈变量的 RAII 守卫，主线程 `wait()` 返回销毁栈帧后会与 worker 析构发生 UAF；
- **消除 `waitAll()` 冗余锁（`job_system.cpp:126-147`）**：补齐 `try_pop` 帮完任务后的 `continue;`，去掉每帮一次多锁两次并掉进 `cv_.wait` 的低级 bug，消除双锁嵌套（`JobSystem::mutex_` 内再锁 `MtQueue::mutex_`）；
- **封堵异常路径死锁与 `std::terminate()`（`job_system.cpp:54-68,99-123,172-202`）**：任务体内抛异常、构造线程失败、`submit()`/`parallelFor()` 中途抛异常时，保证 `pendings_` 不会泄漏、worker 不会静默退出或让 `~JobSystem()` 永久死锁；
- **补全并发边界防呆**：检测跨 `JobSystem` 传入 `TaskHandle` 依赖（避免无锁改写他系统 `dependents`）；用 `thread_local` 标记本池 worker，拦截 worker 内部调用 `waitAll()`/`parallelFor()` 并正确区分 `helperCompleted_`；修平空 `TaskHandle` 调 `wait()` 后 `ready() == false` 的契约冲突，兜底 `hardware_concurrency() == 0` 情况。

---

## 2. 默认执行方案（AI 直接落地）

1. **析构偏序**：在 `finishTask_()` 与内联路径中，执行完 `job.task()` 后**立刻在释放锁之前或加锁标记 `completed = true` 之前**用局部作用域销毁 `job.task = nullptr`，确保 `task 析构 → completed=true → 唤醒 waiter → waiter 栈销毁` 严格成立；
2. **队列与单锁收口**：保留 `MtQueue<T>` 供其自身单测使用；`JobSystem` 内部直接由单把 `mutex_` + `std::deque<Job>` 驱动（干掉双锁嵌套与 `noteReadyDepthLocked()` 重复加锁）；
3. **异常契约**：任务系统按无异常传播契约执行——外包一层安全守卫记录错误并触发断言/安全完成计数（在异常路径下仍清理 `task`、递增 `completed` 并减 `pendings_`），绝不让 worker 线程因未捕获异常终止或让 `~JobSystem()` 死锁；
4. **回归先红后绿**：先写出“lambda 捕获栈守卫在 `waitAll()` 返回后滞后析构”的 ASan/TSan 必炸复现测试，再修复验证；
5. **明确不做**：本卡暂不做 Work-Stealing、定长内联 Callable 或 `FixedPool` 无锁 DAG 池（归专题 3 `P1-B3`）。

---

## 3. 验收与交付格式

- [ ] 栈守卫滞后析构 UAF 用例、worker 递归检测、跨系统依赖检测与空 `TaskHandle` 用例全绿；
- [ ] `tests/job/` 全量测试、`debug` / `asan` / `./tools/ctest_tsan.sh` / `check_format` / `check_deps` 全绿；
- [ ] **交付给用户（严格 ≤ 15 行）**：只用 3–5 句白话讲清“为什么 `finishTask_` 之前会在 `wait()` 返回后发生 UAF、单锁收口去掉了哪两层锁”，给出复现测试命令方便用户一眼验证（对齐 `Q3`）。
