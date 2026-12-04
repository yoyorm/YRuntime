# M11 任务卡说明与索引（ADR D36）

> **定位**：任务卡是单卡执行边界的唯一入口，对应总账本 [`doc/runtime-audit-2026-12.md`](../runtime-audit-2026-12.md)。
> **硬红线（AGENTS.md §3 & D36）**：任务卡只写**问题边界、真实代码证据、待用户拍板的架构问题、红灯复现目标与验收标准**；**严禁**预先替用户写好核心头文件模板、结构体字段或完整算法实现。
> 历史已完成/已归档任务卡统一存放在 [`finished/`](finished/)。

## 当前活跃卡片（Phase 1 · P0 第一批）

| 卡片 | 主题 | 状态 | 核心手写归属 | 对应面试题 |
|---|---|---|---|---|
| [`p0-00-strip-gameplay.md`](p0-00-strip-gameplay.md) | 彻底剥离冗余玩法与 `SceneTree` 跨层后门 | 待开工 | 漫游相机控制逻辑（人）/ 清理接线（协作） | 架构分层 |
| [`p0-01-gates-sanitizers-tests.md`](p0-01-gates-sanitizers-tests.md) | 修实架构门禁、第三方 Sanitizer 与静默失效测试 | 待开工 | 门禁策略与拆 flag 方案拍板（人）/ 脚本测试（协作） | `Q9` |
| [`p0-02-object-memory-safety.md`](p0-02-object-memory-safety.md) | 修复对象、内存与事件基础层 UAF / 异常安全 / 假线程安全 | 待开工 | `Ref` / `RefCounted` / `Variant` / `EventBus` 核心修复（人） | `Q4` |
| [`p0-03-job-system-hardening.md`](p0-03-job-system-hardening.md) | 修复 `JobSystem` 析构竞态、双重锁与异常死锁 | 待开工 | `engine/job/` 全量核心修复（人） | `Q3` |

> 后续卡片（`P0-04`~`P0-07`、`P1-B`、`P1-A`）待前 4 张卡推进消化后再按需展开，避免文档超前代码漂移。

## 单卡执行节奏（一卡一对话，五步微循环）

1. **红灯复现 / 量化现状**：在「红队测试对话」中先写出能稳定暴露 Bug 的失败测试（或抓出当前基线数据），**不动核心源码**。
2. **架构拷打与拍板**：你先回答卡内「架构讨论问题清单」，必要时用 `/grill-me` 厘清所有权、线程边界与失败语义，将结论回填进本卡「已确定的架构结论」。
3. **核心纯手写**：由你手写核心数据结构、生命周期修复与同步控制流；AI 只做外围胶水、CMake 与扩展测试。
4. **独立新对话毒舌 Review + 红队压测**：写完核心 diff 后新开干净会话做代码审查（只指反例不代写），并跑通 `debug` / `asan` / `tsan` / `check_format` / `check_deps`。
5. **收口提交 + 3 分钟模拟面试**：写清“为什么”的 commit message，脱稿过关对应 `Q1`–`Q10`，更新总账本与 `02-roadmap.md` checkbox，完成后将本卡移入 `finished/`。
