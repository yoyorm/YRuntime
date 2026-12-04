# P0-03 · 修复 `JobSystem` 析构竞态、双重锁与异常死锁

> **状态**：待开工
> **阶段**：Phase 1 · P0 止血（ADR D36，为 `P1-B3` 彻底重写热身）
> **最近更新**：2026-12-04
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-03`、§5 `Q3`、`doc/layers/job.md`

---

## 1. 推进方向与要解决的问题

`engine/job/` 是你亲手写的核心模块，面试官**极高概率逐行打开来看**。审查发现 5 类必须立刻止血的正确性与并发隐患：

1. **`finishTask_()` 任务体析构时机 UAF / 跨线程析构竞态**（`engine/job/src/job_system.cpp:201-221`）：
   - `finishTask_(Job job, bool helped)` 按值接收 `Job`。执行完 `job.task()`（L202）后，先置 `completed = true`、`pendings_--`、`cv_.notify_all()`（L205–220），函数退出时才析构 `job.task`；
   - 结果：主线程从 `wait()` / `waitAll()` / `parallelFor()` 返回并销毁栈帧后，worker 线程才在析构 lambda 捕获的对象（例如指向调用方栈变量的 RAII 守卫，或要求主线程析构的资源包装器）——构成真实栈 UAF 或数据竞争。
2. **`waitAll()` 漏写 `continue` 导致每帮完一个任务多加两次锁**（`engine/job/src/job_system.cpp:126-147`）：
   - `queue_.try_pop(job)` 成功并帮完任务后，`finish` 仍是 `false`，代码继续掉进 L142 锁 `mutex_` + `cv_.wait`（谓词里又锁 `MtQueue::mutex_`）；而 `try_pop` 失败分支（L135–142）也先锁 `mutex_` 读 `pendings_`、解锁、再立刻重锁进 `cv_.wait`。
3. **异常路径直接 `std::terminate()` 或永久死锁**：
   - `finishTask_`（L202）不捕获 `job.task()` 抛出的异常：worker 线程抛异常直接 `std::terminate()`；helper 线程在 `waitAll`/`waitFor` 中抛异常跳过 `pendings_--`，随后栈展开调 `~JobSystem()` → `waitAll()` 永久死锁；
   - 构造函数（L54–68）创建第 `k` 个 `jthread` 失败抛异常时，`~JobSystem()` 不会执行，`workers_` 析构尝试 `join` 前 `k` 个永远阻塞在 `wait_pop` 的线程 → 永久死锁；
   - `submit()`（L101–114）在 `dependents.push_back` / `queue_.push` 前递增了 `pendings_`，失败时永久泄漏 `pendings_`；
   - `parallelFor()`（L187–198）提交中途抛异常时，已提交的批次未等待直接栈展开，造成调用方栈引用悬垂；空 `fn` 会在 worker 上抛 `std::bad_function_call`。
4. **并发边界防呆缺失与跨系统 Data Race**：
   - `submit(task, deps)`（L105–111）未校验 `dep.owner_ == this`，传入另一个 `JobSystem` 的 `TaskHandle` 会无锁并发写其 `dependents` 构成 UB；
   - 注释禁止 worker 线程调用 `waitAll()` / `parallelFor()`，但无 `thread_local` 检测或断言；worker 调 `TaskHandle::wait()` 进入 `waitFor()` 会把 `helped` 记成 `true` 污染 `helperCompleted_` 并可能递归死锁；
   - 默认构造的空 `TaskHandle`：`ready()` 返回 `false`（L26），`wait()` 却立即返回（L30–31），破坏 `h.wait(); assert(h.ready());` 后置条件；
   - `JobSystem(workerCount = std::thread::hardware_concurrency())`（`job_system.h:49`）：若 `hardware_concurrency()` 返回 0 会静默退化成主线程内联模式。
5. **多余锁嵌套（止血级清理）**：
   - `JobSystem::mutex_` 内反复嵌套 `MtQueue::mutex_`（每次 `submit` 锁 3 次：外部锁 + `push` + `noteReadyDepthLocked()` 里的 `queue_.size()`），且 `JobSystem` 已自带 `mutex_` 与 `cv_`。

**本卡范围边界（严防膨胀）**：
- 本卡聚焦 **P0 正确性、生命周期、异常安全与清晰锁设计**；
- **不做** Work-Stealing 双端队列、定长内联零堆分配 Callable、以及 `FixedPool` 无锁 DAG 节点池——那些留给你在轨道 1 零 AI 手写完并发调度后，于 **`P1-B3`** 整体替换。

---

## 2. 架构讨论问题清单（开工前由你拍板）

1. **如何用 happens-before 偏序彻底堵死 `finishTask_` 析构竞态？**
   - 在 `job.task()` 返回后、获取 `mutex_` 标记 `completed = true` 之前，把 `job.task` 显式置空/移入局部作用域析构；确认在 `workerCount == 0` 内联路径及依赖链唤醒路径（`dependent->task`）中是否同样满足“任务体析构先于完成可见”。
2. **任务内部抛异常的统一契约怎么定？**
   - 引擎任务系统常见两种取舍：① **不允许任务抛异常**（明确契约：异常触发记录日志 + 捕获后 `YR_ASSERT` / 终止，或按 `TaskHandle` 存 `std::exception_ptr` 在 `wait()` 重抛）；② 无论采用哪种策略，必须保证 **`pendings_`、依赖后继与 `~JobSystem()` 绝不死锁**。你选哪一种，为什么？
3. **现阶段是否合并 `JobSystem::mutex_` 与内部队列，去掉 `MtQueue` 二次加锁？**
   - 注意 `tests/job/test_mt_queue.cpp` 仍独立测试 `MtQueue<T>`（可保留 `MtQueue` 本身作为独立组件或单测对象），而在 `JobSystem` 内部思考：是直接用受同一把 `mutex_` 保护的 `std::deque<Job>` 消除嵌套锁与重复唤醒，还是继续复用 `MtQueue` 但去掉 `noteReadyDepthLocked()` 的二次加锁？
4. **如何可靠识别“当前线程是否为本 `JobSystem` 的 worker”？**
   - 思考用 `thread_local JobSystem* currentSystem` 在 worker 入口登记/退出清空，从而在 `waitAll()`、`parallelFor()` 和 `waitFor()` 里精确拦截非法递归调用，并正确区分 `helperCompleted_`。

---

## 3. 红灯复现目标（Step 1 必须先看到失败）

在改 `engine/job/` 前，先让 AI 在 `tests/job/` 写能稳定暴露问题的红灯测试：
1. **析构竞态复现**：lambda 按值捕获一个析构函数故意 `sleep` 数毫秒并写入调用方栈上 `std::atomic<bool>`（或检查栈上对象是否仍存活）的守卫；主线程 `handle.wait()` 返回后立刻销毁栈守卫并断言析构已完成 → **稳定复现 ASan UAF 或断言失败**；
2. **默认 `TaskHandle` 契约复现**：`TaskHandle h; h.wait(); CHECK(h.ready());`（按你拍板的语义验证一致）；
3. **跨 `JobSystem` 依赖 / 空 `fn` 调 `parallelFor` / 异常路径测试**：明确在修复前触发失败或崩溃（异常用例先确认测试框架可捕获而不卡死）。

---

## 4. 人机分工与执行步序

- **你负责**：拍板 §2 全部 4 个问题；**100% 亲手编写 `engine/job/` 的所有修改**（因为 `engine/job` 是你简历里最核心的手写底气模块）。
- **AI 负责**：Step 1 编写上述红灯复现测试；你改完后新开干净对话做毒舌 Code Review（逐行检查内存序、锁粒度、唤醒丢失、异常与停机顺序）；补齐高并发/异常/递归/跨系统边界测试并验证 `debug` / `asan` / `tsan`。

---

## 5. 验收标准

- [ ] `finishTask_` 任务体析构严格先于 `completed = true` 与 `pendings_--`，Step 1 栈捕获析构竞态用例在 ASan + TSan 下连续高轮次压测全绿；
- [ ] `waitAll()` 不再在每次帮完任务后多余加锁进 `cv_.wait`；
- [ ] 任务异常、空 `parallelFor` 回调、构造失败与停机路径均不死锁且行为符合已拍板契约；
- [ ] worker 线程非法调用 `waitAll()` / `parallelFor()` 与跨 `JobSystem` 依赖均有明确防呆断言/拦截；
- [ ] 全部 `tests/job/`（含 `test_mt_queue`、`test_job_deps`、`test_wait_help`、`test_parallel_for`、`test_job_stats`）与 `tools/ctest_tsan.sh` 全绿；
- [ ] **面试通关自检**：脱稿答清 `doc/runtime-audit-2026-12.md` §5 **`Q3`**。

---

## 6. 已确定的架构结论（讨论后填入）

> 待开工前讨论拍板后填写。
