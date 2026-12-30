# YRuntime 文档索引

> **开工直接看 [`START-HERE.md`](START-HERE.md)**；渲染改造前看 [`render-audit.md`](render-audit.md)。

## 索引

| 文档 | 内容 | 性质 |
|---|---|---|
| ⭐ [`START-HERE.md`](START-HERE.md) | 当前进度、下一步聚焦（D37）、决策与记录规则 | **活文档**，每次开工看 |
| ⭐ [`render-audit.md`](render-audit.md) | 当前渲染链路（`RenderExtractSystem` + `VulkanBackend`）完整代码调查、瓶颈清单与异步上传切口 | **活文档**，渲染改造入口 |
| [`06-decisions.md`](06-decisions.md) | 架构决策记录（ADR D1–D37，只增不改） | **活文档** |
| [`02-roadmap.md`](02-roadmap.md) | M0–M11 里程碑清单与 Stretch 边界 | **活文档** |
| [`layers/`](layers/) | 各层代码级 API 契约（core / math / object / event / scene / engine / job / render） | **活文档**，改 API 时同步 |
| [`tasks/`](tasks/) | 已完成 P0 / Tracy 卡片与实测记录 | 归档与参考 |
| [`00-vision.md`](00-vision.md) | 项目定位、目标与非目标、成功判据 | 参考 |
| [`01-architecture.md`](01-architecture.md) | 分层、模块职责、帧循环与线程模型 | 参考 |
| [`04-godot-study.md`](04-godot-study.md) | Godot 4.8 源码路径索引与对照方法 | 参考 |
| [`05-engineering.md`](05-engineering.md) | 构建、测试、Sanitizer、CI、代码风格规范 | 参考 |
| [`runtime-audit-2026-12.md`](runtime-audit-2026-12.md) | 2026-12 全库深度代码审计与 10 道面试追问清单 | 历史审计与面试自检 |
| `m9-*-report.md` / `m9-5d-0-sponza-benchmark.md` | M9–M9.5 流式加载、PBR 与 Sponza 历史实测数据 | 历史数据 |
| `media/` | 演示截图与 GIF | — |

## 维护规则

1. **文档与代码不一致时先同步文档**，保持简洁准确，不为琐碎过程新建文档。
2. **进度只记两处**：根 `README.md` 里程碑表 + `02-roadmap.md`。
3. **Commit 保持简洁单行 subject**；设计取舍记进 `06-decisions.md`，阶段实测记进 `doc/tasks/` 或专题文档。
