# P0-01 · 修实架构门禁、第三方 Sanitizer 覆盖与静默失效测试

> **状态**：待开工
> **阶段**：Phase 1 · P0 止血（ADR D36）
> **最近更新**：2026-12-04
> **关联文档**：`doc/runtime-audit-2026-12.md` §3 `P0-01`、§5 `Q9`

---

## 1. 推进方向与要解决的问题

当前仓库的“自动化门禁”看似齐全，但 2026-12 审查证实存在 **4 处系统性失守**，会让人产生“CI 全绿 = 没有问题”的虚假安全感，且在面试追问 `Q9` 时一问即穿帮：

1. **`tools/check_deps.py` 存在 100% 漏检漏洞**：
   - `strip_comments_and_literals()`（L127–140）在正则扫描 `#include` 之前把所有 `"..."` 抹成空格，导致仓库里 **83/83 条双引号 `#include "..."` 全被跳过**（例如在 `engine/core` 写 `#include "vulkan/vulkan.h"` 会直接 PASS）；
   - `INCLUDE_TO_LAYER`（L82）把 `yr/render` 一刀切映射为 `render_iface`，导致 `engine` 可以 `#include <yr/render/vk/vulkan_backend.h>` 且门禁不报错；
   - `strip_comments_and_literals()`（L127）把 C++14 数字分隔符 `10'000` 误判为字符字面量起点，吞掉后续代码（已在 `tests/core/test_string_id.cpp:88-90` 实证），且未处理原始字符串 `R"(...)"`；
   - `layer_of()`（L165）漏检 `tests/render/`；自检（L231–235）只遍历配置字典不扫 `engine/` 磁盘目录，新增未登记目录会静默绕过。
2. **第三方库绕开 Sanitizer 且 Debug 下以 `-O0` 编译**：
   - `engine/asset/CMakeLists.txt:1-8` 让 `yr_asset_thirdparty`（`stb_image_impl.cpp`、`tinygltf_impl.cpp`）跳过 `yr_build_flags`；
   - `compile_commands.json` 实证：在 `asan` / `tsan` 下两者**零 `-fsanitize` 插桩**（多线程解 PNG 根本没被 TSan 监控）；在 `debug`/`debug-vk` 下以 **`-O0`** 编译（把 Sponza 同步解码拖慢到 98.4 s）。
3. **CI 门禁缺口**：
   - `.github/workflows/ci.yml:35` 只跑 `[debug, release, asan]`，**CI 从未运行过 `tsan`**（并发回归完全靠本地记忆）。
4. **隐藏的失效测试与被掩盖的生产 Bug**：
   - `tests/object/test_ref_counted.cpp:12` 用 `kTodoTags = "[object][ref][.][todo]"` 把全部 7 条 `RefCounted`/`Ref<T>` 测试藏在 `[.]` 后，默认 `ctest` 与 CI 从未跑过；
   - `engine/render/iface/src/snapshot_io.cpp:361` 写成了 `readCount(reader, vertexCount, kMeshVertexBytes + 8)`（要求每顶点 40 B 而实际 32 B），导致任意多顶点合法网格 `decodeSnapshot()` 必败；`tests/render/test_snapshot_io.cpp:204` 因只测 1 个顶点而漏检；
   - `tests/render/test_null_backend.cpp:110-116` 走过场（`NullBackend::present()` 根本未检查 `initialized_`）；`tests/engine/test_engine.cpp:119-127` 标题宣称测帧预算却未断言耗时；`tests/engine/test_frame_stats.cpp:87` 硬编码 `/tmp/yr_frame_stats_test.csv` 在 `ctest -j` 并行下会互踩。

**本卡明确不做**：
- 不在本卡里大改 `CMakeLists.txt` 的所有 `PUBLIC`/`PRIVATE` 依赖图重构（只修 `yr_build_flags` 拆分与 sanitizer 覆盖）；
- 不强求在 GitHub Actions 无 GPU runner 上运行 Vulkan 演示（CI 先保 `tsan` 落地，后续按需考虑仅编译检查）。

---

## 2. 架构讨论问题清单（开工前由你拍板）

1. **`tools/check_deps.py` 如何既修实漏洞又不引入脆弱的正则补丁？**
   - 扫描顺序应该怎么改（例如：先只剥注释而不剥引号抽取 `#include`，还是对预处理指令行与普通代码行分别词法处理）？
   - 怎么对 `check_deps.py` 自身建立**反例自测**（确认 `#include "vulkan/vulkan.h"`、`#include <yr/render/vk/vulkan_backend.h>`、`10'000` 后紧跟非法 `new`、新建未登记 `engine/foo/` 目录全部必报非 0）？
2. **CMake 编译标志如何干净拆分？**
   - 把 `yr_build_flags` 拆为「基础与 Sanitizer 选项（`C++20` + `-fsanitize=*`）」与「项目严格警告集（`-Wall -Wextra ... -Werror`）」，让 `yr_asset_thirdparty` 继承前者并仅在 Debug 下追加 `-O2`（或按 generator expression 控制），会不会对 `asan`/`tsan` 的符号栈质量产生影响（提示：保留 `-g -fno-omit-frame-pointer`）？
3. **`NullBackend::present()` 在 `shutdown()` 后应表现为何种语义？**
   - 是未初始化/已关闭时 `present()` 直接 no-op 且不更新 stats，还是保持宽容但修正测试名与契约文档？选定后保持代码与测试一致。

---

## 3. 红灯复现目标（Step 1 必须先看到失败）

在改生产代码前，先逐一触发以下红灯：
1. 在 `tests/render/test_snapshot_io.cpp` 增加一个 48 顶点 / 72 索引（无纹理）的合法网格快照往返用例 → **复现 `decodeSnapshot()` 返回 `false`**；
2. 去掉 `tests/object/test_ref_counted.cpp:12` 的 `[.]` 标签并运行 `ctest` → 确认测试真正被发现并纳入统计；
3. 编写 `check_deps.py` 临时/独立反例测试，验证当前版本对 `#include "vulkan/vulkan.h"` 和 `#include <yr/render/vk/vulkan_backend.h>` 错误返回 `0`。

---

## 4. 人机分工与执行步序

- **你负责**：拍板 §2 的 3 个设计决策；亲手修复 `engine/render/iface/src/snapshot_io.cpp:361`、核验 `CMakeLists.txt` 标志拆分逻辑与 `NullBackend` 契约；逐行 Review `check_deps.py` 的词法剥离逻辑。
- **AI 负责**：先写出上述红灯复现用例与 `check_deps.py` 反例自测脚本；辅助实现 `check_deps.py` 改造、`.github/workflows/ci.yml` 增加 `tsan` job（调用 `tools/ctest_tsan.sh`）以及 `test_frame_stats.cpp` 唯一临时文件路径修复。

---

## 5. 验收标准

- [ ] `check_deps.py` 附带反例自测并全过：双引号 `#include "..."`、`#include <yr/render/vk/...>`、C++14 数字分隔符 `10'000`、原始字符串 `R"(...)"`、未登记 `engine/` 子目录与 `tests/render/` 均正确拦截；
- [ ] 检查 `build/debug-vk/compile_commands.json`、`build/asan/compile_commands.json`、`build/tsan/compile_commands.json`：`stb_image_impl.cpp` 与 `tinygltf_impl.cpp` 在 Debug 含 `-O2`，在 ASan/TSan 含对应 `-fsanitize` 且保留 `-fno-omit-frame-pointer`；
- [ ] `tests/object/test_ref_counted.cpp` 全部 7 条用例纳入默认 `ctest` 且在 `debug` / `asan` / `tsan` 下全绿；
- [ ] 多顶点 `RenderSnapshot` encode/decode 往返测试通过；`test_null_backend` / `test_engine` / `test_frame_stats` 假测试与 `/tmp` 竞态清理完毕；
- [ ] `.github/workflows/ci.yml` 新增 `tsan` 门禁并在本地 `./tools/ctest_tsan.sh` 验证全绿；
- [ ] **面试通关自检**：脱稿答清 `doc/runtime-audit-2026-12.md` §5 **`Q9`**。

---

## 6. 已确定的架构结论（讨论后填入）

> 待开工前讨论拍板后填写。
