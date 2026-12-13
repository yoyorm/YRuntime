# P0-01 · 修实架构门禁、第三方 Sanitizer 覆盖与静默失效测试

> **状态**：已完成（`feat/m11-v1-push`，2026-12-13）
> **阶段**：Phase 1 · 工程卫生层（ADR D36，2026-12-05 轻量化修订）
> **最近更新**：2026-12-13
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-01`、§5 `Q9`、`AGENTS.md` §4

---

## 1. 目标与改动清单

堵住让“门禁假绿”的 4 个系统漏洞，确保后续所有自动化测试与性能基线真实可信：

- **修实 `tools/check_deps.py`**：
  - 修复 `strip_comments_and_literals()`（L127–140）把 `"..."` 抹空导致 **83/83 条双引号 `#include "..."` 全漏检**的问题；
  - 修复 `INCLUDE_TO_LAYER`（L82）把 `yr/render` 一刀切算成 `render_iface` 导致 `yr/render/vk/...` 和 `yr/render/null_backend.h` 可被 `engine` 偷引用的漏洞；
  - 修复 `'` 把 C++14 数字分隔符（如 `10'000`）当字符字面量截断文件、未处理 `R"(...)"` 原始字符串、`layer_of()`（L165）漏检 `tests/render/`、以及自检（L231–235）不扫 `engine/` 磁盘子目录的缺陷；
- **修复第三方库编译标志盲区（`engine/asset/CMakeLists.txt:1-8`）**：让 `yr_asset_thirdparty`（`stb_image_impl.cpp`、`tinygltf_impl.cpp`）接入 sanitizer 插桩并在 Debug 构建下启用 `-O2`；
- **补全 CI TSan 门禁（`.github/workflows/ci.yml:35`）**：把 `tsan`（经 `tools/ctest_tsan.sh`）纳入必跑检查；
- **清理隐藏/敷衍测试与已知解码 Bug**：
  - 移除 `tests/object/test_ref_counted.cpp:12` 的 `[.]` 隐藏标签，让全部 7 条 `RefCounted`/`Ref<T>` 用例进入默认 `ctest`；
  - 修复 `engine/render/iface/src/snapshot_io.cpp:361` 的 `kMeshVertexBytes + 8` 误校验（应为 `kMeshVertexBytes`），并补多顶点网格往返测试；
  - 让 `NullBackend::present()` 校验 `initialized_`、补齐 `test_null_backend.cpp:110-116` 与 `test_engine.cpp:119-127` 真实断言，并将 `test_frame_stats.cpp:87` 的固定 `/tmp/yr_frame_stats_test.csv` 改为防并发冲突的唯一路径。

---

## 2. 默认执行方案（AI 直接落地）

1. **门禁脚本与反例测试**：先提取注释并独立匹配 `#include [<"]([^>"]+)[>"]`，再剥字面量查 `new`/`delete`（正确跳过数字分隔符 `'` 与原始字符串）；`INCLUDE_TO_LAYER` 按最长前缀将 `yr/render/vk`→`render_vulkan`、`yr/render/null`→`render_null`、`yr/render`→`render_iface` 分开映射；同时新增反例测试脚本验证上述违规全部非 0 退出；
2. **CMake 标志拆分**：把根 `CMakeLists.txt` 的 `yr_build_flags` 拆分为「基础与 Sanitizer 选项（C++20 + `-fsanitize=*` + `-fno-omit-frame-pointer`）」和「项目严格警告集」；`yr_asset_thirdparty` 只链接前者且在 Debug 下附加 `-O2`，保证既不被第三方警告刷爆又全量受 ASan/TSan 监控；
3. **回归优先**：先在 `tests/render/test_snapshot_io.cpp` 写入 48 顶点网格用例确认红灯，再修复 `snapshot_io.cpp:361` 观察红→绿；
4. **明确不做**：不改动各模块的业务 `PUBLIC`/`PRIVATE` 重构（避免扩大 diff）。

---

## 3. 验收与交付格式

- [x] `check_deps.py` 对 `#include "vulkan/vulkan.h"`、`#include <yr/render/vk/vulkan_backend.h>`、`10'000` 后非法 `new` 与未登记子目录均能准确拦截；
- [x] `compile_commands.json` 证实 `stb_image_impl.cpp` 在 `debug-vk` 含 `-O2`，在 `asan`/`tsan` 含对应 `-fsanitize`；
- [x] `test_ref_counted` 7 条用例、多顶点 `snapshot_io` 用例、`./tools/ctest_tsan.sh`、`debug`、`asan` 全绿；
- [ ] **交付给用户（严格 ≤ 15 行）**：只用 3–5 句白话总结门禁漏洞修法与 `snapshot_io` 效果，给出 1 条一眼复现命令，并将 `Q9` 关键点用一句话点透。

---

## 4. 实施说明与实测记录（`96ffa94`）

- **核心改动**：
  - [tools/check_deps.py](../../tools/check_deps.py) 改用注释/字面量双通道扫描：匹配 `#include` 时保留双引号内容（修复此前 82/83 条双引号包含漏检），匹配裸 `new`/`delete` 时正确跳过 `10'000` 数字分隔符与 `R"(...)"`；细化 `yr/render/vk`→`render_vulkan`、`yr/render/null`→`render_null`，并补 7 项正反例自测 [tools/test_check_deps.py](../../tools/test_check_deps.py)；
  - 根 [CMakeLists.txt](../../CMakeLists.txt) 与 [engine/asset/CMakeLists.txt](../../engine/asset/CMakeLists.txt) 拆出 `yr_base_flags`（C++20 + Sanitizer）与 `yr_build_flags`（严格告警），`yr_asset_thirdparty` 仅链 `yr_base_flags` 并在 Debug 下开 `-O2`；[.github/workflows/ci.yml](../../.github/workflows/ci.yml) 接入 `tsan` 与自测门禁；
  - 移除 [test_ref_counted.cpp](../../tests/object/test_ref_counted.cpp) `[.]` 隐藏标签；修复 [snapshot_io.cpp:361](../../engine/render/iface/src/snapshot_io.cpp#L361) `kMeshVertexBytes + 8` 错位并补 48 顶点网格往返测试；为 `NullBackend::present()` 补 `initialized_` 校验；修复 [job_load_backend.cpp:117-124](../../engine/asset/src/job_load_backend.cpp#L117-L124) `cv_.notify_all()` 在释放 `mutex_` 后调用导致的析构数据竞争。
- **关键取舍**：拆 `yr_base_flags`/`yr_build_flags` 让第三方库吃 Sanitizer 与 `-O2`，而不修改第三方代码也不放宽项目 `-Werror`；持锁唤醒保证 `execute()` 严格早于 `~JobLoadBackend()` 销毁 `cv_`。
- **实测结果**：
  - `./tools/check_format.sh` 通过；`test_check_deps.py` **7/7 OK**；`check_deps.py` 扫描 212 文件 / 1443 条 `#include` 通过；
  - `compile_commands.json` 证实 `stb_image_impl.cpp`、`tinygltf_impl.cpp` 在 `debug-vk` 含 `-O2`，在 `asan`/`tsan` 含 `-O2` 及各自 `-fsanitize`；
  - 打开第三方 `-O2` + TSan 后抓出并清零 `JobLoadBackend` 24 项失败；`debug`（6.23s）、`asan`（19.17s）、`tsan`（43.63s）、`debug-vk`（148 targets 编译 + 6.99s 测试）均 **611/611 全绿**。
