# 任务记录索引

> 本目录只保留已落地的核心改造记录与剖析导读；历史 M10 过程卡与已放弃的旧 D36 全库重写草稿已清理（对应决策见 [`doc/06-decisions.md`](../06-decisions.md) **D37**，全库审计问题与面试追问保留在 [`doc/runtime-audit-2026-12.md`](../runtime-audit-2026-12.md)）。

## 已完成记录

| 文档 | 主题 | 对应提交 |
|---|---|---|
| [`p0-00-strip-gameplay.md`](p0-00-strip-gameplay.md) | 剥离冗余玩法层与 `SceneTree::inputState_` 后门 | `9bda184` |
| [`p0-01-gates-sanitizers-tests.md`](p0-01-gates-sanitizers-tests.md) | 修实 `check_deps.py`、第三方 Sanitizer/Debug `-O2`、TSan CI 与解码/竞态修复 | `96ffa94` |
| [`p0-07-tracy-integration.md`](p0-07-tracy-integration.md) | 接入可选 Tracy `v0.11.1` CPU/GPU 剖析底座与 49 处核心埋点 | `88feec6` |

## 下一步入口

- **渲染系统底层调查与切口规划**：见 [`doc/render-audit.md`](../render-audit.md)（聚焦 Tracy/RenderDoc 基线 + 材质 GPU UAF 修复 + 消除 `vkQueueWaitIdle` 的 Fence / Staging Ring 异步分帧上传）。
