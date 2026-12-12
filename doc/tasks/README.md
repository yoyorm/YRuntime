# M11 任务卡说明与索引（轻量化节奏）

> **定位**：任务卡记录当前阶段的边界与验收标准，对应总账本 [`doc/runtime-audit-2026-12.md`](../runtime-audit-2026-12.md) 与 `AGENTS.md` §2–§4。
> **推进原则（2026-12-05）**：P0 工程卫生项由 AI 直接分批清完（用户验收测试与 5 行摘要）；3 个核心专题（异步流式/`yr_cook`、VMA + Staging Ring、稳态 0 分配 + 诊断浮层与 Godot 对标）拆小阶段精学、亲手跑剖析并用 2–3 个面试短问收口。
> 历史归档卡片存放在 [`finished/`](finished/)。

## 当前 P0 止血批（可委托 AI 依次清完）

| 卡片 | 主题 | 状态 | 对应面试点 |
|---|---|---|---|
| [`p0-00-strip-gameplay.md`](p0-00-strip-gameplay.md) | 彻底剥离冗余玩法与 `SceneTree` 跨层后门 | 已完成（`9bda184`） | 分层隔离 |
| [`p0-01-gates-sanitizers-tests.md`](p0-01-gates-sanitizers-tests.md) | 修实架构门禁、第三方 Sanitizer 与静默失效测试 | 进行中 | `Q9` |
| [`p0-02-object-memory-safety.md`](p0-02-object-memory-safety.md) | 修复对象、内存与事件基础层 UAF / 异常安全 / 假线程安全 | 待执行 | `Q4` |
| [`p0-03-job-system-hardening.md`](p0-03-job-system-hardening.md) | 修复 `JobSystem` 析构竞态、双重锁与异常死锁 | 待执行 | `Q3` |
