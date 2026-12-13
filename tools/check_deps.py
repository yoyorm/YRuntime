#!/usr/bin/env python3
"""YRuntime 架构门禁：依赖方向 + 禁用符号检查。

对应文档：doc/01-architecture.md §2（分层）与 §8（强制机制）、ADR D11。
核心原则：**规则必须有机制保证，而不是靠自觉。**

用法：
    python3 tools/check_deps.py            # 检查，有问题退出码 1
    python3 tools/check_deps.py -v         # 额外打印扫描统计

它检查四件事：
  1. 反向依赖：某层 include 了它不允许 include 的层（例：core 里出现 <yr/scene/...>）
  2. 禁用符号：裸 new / delete（= delete 与 operator new 除外）
  3. 图形 API 泄漏：vulkan / GLFW 头文件出现在 engine/render/vulkan/ 之外
     （这是"Runtime 与 Renderer 解耦"的硬指标，见 00-vision.md §4.3）
  4. Tracy 头文件泄漏：tracy/ 头文件出现在 engine/core/include/yr/core/profile.h 与
     engine/render/vulkan/ 之外
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

# ============================================================================
# 允许矩阵：唯一的真相来源。新增一层时必须在这里加一行。
# 依据 doc/01-architecture.md §2 的依赖图。key 可以依赖 value 里列出的层。
# ============================================================================
ALLOWED_DEPS: dict[str, set[str]] = {
    "core":          set(),                                        # 叶子：只依赖 std
    # math：Vec3 / Mat4 独立成层，仍使用 core 的断言宏（YR_ASSERT_MSG），
    # 故是 core 的直接上层；core 不可反向依赖 math（会成环）。
    "math":          {"core"},
    "job":           {"core"},
    "object":        {"core", "math"},
    "render_iface":  {"core"},
    "event":         {"object", "core", "math"},
    "input":         {"core", "event"},
    "serialize":     {"object", "core"},
    "asset":         {"object", "job", "math", "core"},
    "scene":         {"object", "event", "serialize", "asset", "core", "math"},
    "engine":        {"scene", "asset", "event", "serialize", "object", "job",
                      "render_iface", "core", "input"},
    "render_null":   {"render_iface", "core"},
    "render_vulkan": {"math", "render_iface", "core"},
}

# 仅对 tests/<layer>/ 额外放行的依赖（如 YrTests_engine 需使用 NullBackend 测 MainLoop）。
TEST_EXTRA_DEPS: dict[str, set[str]] = {
    "engine": {"render_null"},
}

# 目录 → 层名。engine/ 下按目录分；render 的三个后端在 engine/render/ 下。
DIR_TO_LAYER: dict[str, str] = {
    "engine/core":          "core",
    "engine/math":          "math",
    "engine/job":           "job",
    "engine/object":        "object",
    "engine/event":         "event",
    "engine/input":         "input",
    "engine/serialize":     "serialize",
    "engine/asset":         "asset",
    "engine/scene":         "scene",
    "engine/engine":        "engine",
    "engine/render/iface":  "render_iface",
    "engine/render/null":   "render_null",
    "engine/render/vulkan": "render_vulkan",
}

# include 前缀 → 层名。最长前缀优先匹配，防止 render_vulkan/render_null 混进 render_iface。
INCLUDE_TO_LAYER: dict[str, str] = {
    "yr/core":                  "core",
    "yr/math":                  "math",
    "yr/job":                   "job",
    "yr/object":                "object",
    "yr/event":                 "event",
    "yr/input":                 "input",
    "yr/serialize":             "serialize",
    "yr/asset":                 "asset",
    "yr/scene":                 "scene",
    "yr/engine":                "engine",
    "yr/render/vk":             "render_vulkan",
    "yr/render/null_backend.h": "render_null",
    "yr/render/null":           "render_null",
    "yr/render":                "render_iface",
}

# 扫描这些顶层目录
SCAN_DIRS = ("engine", "tests", "tools", "apps", "benchmarks")
SOURCE_SUFFIXES = {".h", ".hpp", ".hh", ".cpp", ".cc", ".cxx", ".inl"}
SKIP_DIR_NAMES = {"build", ".git", ".cache", "third_party", "out", ".github"}

# 图形 API 头文件：只允许出现在这些目录里
GRAPHIC_INCLUDE_RE = re.compile(r'#\s*include\s*[<"](vulkan/|vk_video/|GLFW/|glfw3)')
GRAPHIC_ALLOWED_DIRS = ("engine/render/vulkan/",)

# Tracy 头文件：只允许出现在 profile.h 封装头与 Vulkan 渲染后端里
TRACY_INCLUDE_RE = re.compile(r'#\s*include\s*[<"]tracy/')
TRACY_ALLOWED_FILES = ("engine/core/include/yr/core/profile.h",)
TRACY_ALLOWED_DIRS = ("engine/render/vulkan/",)

# 禁用符号。在剥离注释与字符串/字符字面量后再匹配，避免误报。
NEW_RE = re.compile(r"\bnew\b")
DELETE_RE = re.compile(r"\bdelete\b")
# 合法用法白名单：删除的函数、operator new/delete 重载
LEGIT_DELETE_RE = re.compile(r"=\s*delete\b")
LEGIT_NEW_RE = re.compile(r"\boperator\s+new\b")
LEGIT_DELETE_OP_RE = re.compile(r"\boperator\s+delete\b")

INCLUDE_RE = re.compile(r'#\s*include\s*[<"]([^>"]+)[>"]')


def _is_digit_separator(src: str, quote_pos: int) -> bool:
    """判断单引号是否为 C++14 数字分隔符（如 10'000 / 0xFF'AA），避免误作字符字面量。"""
    if quote_pos == 0 or quote_pos + 1 >= len(src):
        return False
    prev_ch = src[quote_pos - 1]
    next_ch = src[quote_pos + 1]
    if not (prev_ch in "0123456789abcdefABCDEF" and next_ch in "0123456789abcdefABCDEF"):
        return False
    # 向前回溯整段数字 token：必须以数字开头且前面不是字母/下划线（排除 u8'a' 这类字面量前缀）。
    j = quote_pos - 1
    while j >= 0 and (src[j] in "0123456789abcdefABCDEFxXbB'"):
        j -= 1
    token_start = src[j + 1]
    if token_start not in "0123456789":
        return False
    if j >= 0 and (src[j].isalnum() or src[j] == "_"):
        return False
    return True


def _try_raw_string_bounds(src: str, r_pos: int) -> tuple[int, int] | None:
    """若 src[r_pos:] 是 C++ raw string literal (R"delim(...)delim")，返回 (开引号位置, 结束后位置)。"""
    n = len(src)
    if r_pos + 1 >= n or src[r_pos] != "R" or src[r_pos + 1] != '"':
        return None
    # 检查前缀合法性：不能紧跟在普通标识符之后（允许 u8 / u / U / L 前缀）。
    if r_pos > 0:
        p = r_pos - 1
        if src[p].isalnum() or src[p] == "_":
            prefix_ok = (
                src[p] in ("u", "U", "L")
                and (p == 0 or not (src[p - 1].isalnum() or src[p - 1] == "_"))
            ) or (
                p >= 1
                and src[p - 1 : p + 1] == "u8"
                and (p == 1 or not (src[p - 2].isalnum() or src[p - 2] == "_"))
            )
            if not prefix_ok:
                return None

    delim_start = r_pos + 2
    paren = src.find("(", delim_start)
    if paren == -1 or paren - delim_start > 16:
        return None
    delim = src[delim_start:paren]
    if any(ch in " ()\\\t\r\n\v\f" for ch in delim):
        return None

    close_seq = ")" + delim + '"'
    end = src.find(close_seq, paren + 1)
    if end == -1:
        return r_pos + 1, n
    return r_pos + 1, end + len(close_seq)


def strip_comments_and_split_literals(src: str) -> tuple[str, str]:
    """返回 (no_comments, no_comments_or_literals)，均保留原始换行行号。

    - no_comments: 仅剥离 // 与 /* */ 注释，完整保留引号字面量（供 #include "..." 检查）。
    - no_comments_or_literals: 同时剥离字符串/raw string/字符字面量（供裸 new/delete 检查），
      并跳过 C++14 数字分隔符（10'000）。
    """
    no_comments: list[str] = []
    no_literals: list[str] = []
    i, n = 0, len(src)

    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ""

        if c == "/" and nxt == "/":                      # 行注释
            while i < n and src[i] != "\n":
                no_comments.append(" ")
                no_literals.append(" ")
                i += 1
            continue

        if c == "/" and nxt == "*":                      # 块注释
            no_comments.append("  ")
            no_literals.append("  ")
            i += 2
            while i < n and not (src[i] == "*" and i + 1 < n and src[i + 1] == "/"):
                ch = "\n" if src[i] == "\n" else " "
                no_comments.append(ch)
                no_literals.append(ch)
                i += 1
            if i + 1 < n:
                no_comments.append("  ")
                no_literals.append("  ")
                i += 2
            continue

        if c == "R" and nxt == '"':                      # C++ raw string literal
            bounds = _try_raw_string_bounds(src, i)
            if bounds is not None:
                _, end = bounds
                chunk = src[i:end]
                no_comments.append(chunk)
                no_literals.extend("\n" if ch == "\n" else " " for ch in chunk)
                i = end
                continue

        if c == '"':                                     # 普通字符串字面量
            start = i
            i += 1
            while i < n and src[i] != '"':
                if src[i] == "\\" and i + 1 < n:
                    i += 2
                else:
                    i += 1
            if i < n:
                i += 1
            chunk = src[start:i]
            no_comments.append(chunk)
            no_literals.extend("\n" if ch == "\n" else " " for ch in chunk)
            continue

        if c == "'":
            if _is_digit_separator(src, i):              # C++14 数字分隔符：原样保留
                no_comments.append(c)
                no_literals.append(c)
                i += 1
                continue
            start = i                                    # 字符字面量
            i += 1
            while i < n and src[i] != "'":
                if src[i] == "\\" and i + 1 < n:
                    i += 2
                else:
                    i += 1
            if i < n:
                i += 1
            chunk = src[start:i]
            no_comments.append(chunk)
            no_literals.extend("\n" if ch == "\n" else " " for ch in chunk)
            continue

        no_comments.append(c)
        no_literals.append(c)
        i += 1

    return "".join(no_comments), "".join(no_literals)


def iter_sources() -> list[Path]:
    files: list[Path] = []
    for top in SCAN_DIRS:
        root = REPO_ROOT / top
        if not root.is_dir():
            continue
        for path in sorted(root.rglob("*")):
            if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                continue
            if any(part in SKIP_DIR_NAMES for part in path.relative_to(REPO_ROOT).parts):
                continue
            files.append(path)
    return files


def layer_of(rel: Path) -> str | None:
    """文件属于哪一层。tests/<layer>/ 视同 engine/<layer>（测试也要守分层）。"""
    rel_posix = rel.as_posix()
    parts = rel.parts
    if parts and parts[0] == "tests" and len(parts) > 1:
        if parts[1] == "render":
            return "render_null"
        if parts[1] in DIR_TO_LAYER.values():
            return parts[1]
    for prefix, layer in sorted(DIR_TO_LAYER.items(), key=lambda kv: -len(kv[0])):
        if rel_posix.startswith(prefix + "/"):
            return layer
    return None            # apps/ tools/ benchmarks/：允许 include 任何层


def included_layer(inc: str) -> str | None:
    for prefix, layer in sorted(INCLUDE_TO_LAYER.items(), key=lambda kv: -len(kv[0])):
        if inc == prefix or inc.startswith(prefix + "/"):
            return layer
    return None            # std / 第三方


def check_source(rel: Path, raw: str) -> tuple[list[str], int, str | None]:
    """检查单个源文件，返回 (errors, include_count, src_layer)。"""
    errors: list[str] = []
    include_count = 0
    rel_posix = rel.as_posix()

    no_comments, no_literals = strip_comments_and_split_literals(raw)
    src_layer = layer_of(rel)
    if rel.parts and rel.parts[0] == "engine" and src_layer is None:
        errors.append(f"{rel_posix}: 位于未登记到 DIR_TO_LAYER 的 engine/ 目录，无法校验层依赖")

    is_test = bool(rel.parts and rel.parts[0] == "tests")
    allowed_for_src = set(ALLOWED_DEPS.get(src_layer, set())) if src_layer else set()
    if is_test and src_layer:
        allowed_for_src |= TEST_EXTRA_DEPS.get(src_layer, set())

    comment_lines = no_comments.split("\n")
    literal_lines = no_literals.split("\n")

    for lineno, (c_line, l_line) in enumerate(zip(comment_lines, literal_lines), 1):
        # ---- 1. 依赖方向 & 3. 图形 API 泄漏（保留引号，匹配所有 #include "..." 与 <...>） ----
        m = INCLUDE_RE.search(c_line)
        if m:
            inc = m.group(1)
            include_count += 1
            target = included_layer(inc)
            if target and src_layer and target != src_layer:
                if target not in allowed_for_src:
                    want = "、".join(sorted(allowed_for_src)) if allowed_for_src else "无（叶子层）"
                    errors.append(
                        f"{rel_posix}:{lineno}: 反向依赖 {src_layer} → {target}"
                        f"（#include \"{inc}\"）。{src_layer} 只允许依赖：{want}"
                    )
            if GRAPHIC_INCLUDE_RE.search(c_line):
                if not rel_posix.startswith(GRAPHIC_ALLOWED_DIRS):
                    errors.append(
                        f"{rel_posix}:{lineno}: 图形 API 头文件泄漏（#include \"{inc}\"）。"
                        f"只有 {'、'.join(GRAPHIC_ALLOWED_DIRS)} 可以 include vulkan/GLFW"
                        f"（见 00-vision.md §4.3 的解耦硬指标）"
                    )
            if TRACY_INCLUDE_RE.search(c_line):
                if rel_posix not in TRACY_ALLOWED_FILES and not rel_posix.startswith(TRACY_ALLOWED_DIRS):
                    errors.append(
                        f"{rel_posix}:{lineno}: Tracy 头文件泄漏（#include \"{inc}\"）。"
                        f"只有 {'、'.join(TRACY_ALLOWED_FILES)} 与 {'、'.join(TRACY_ALLOWED_DIRS)} 可以 include tracy/"
                    )

        # ---- 2. 禁用符号（剥离字符串/字符字面量后匹配） ----
        if NEW_RE.search(l_line) and not LEGIT_NEW_RE.search(l_line):
            errors.append(
                f"{rel_posix}:{lineno}: 禁用裸 `new`（用 make_ref / make_unique / SlotMap）。"
                f"见 05-engineering.md §12"
            )
        if DELETE_RE.search(l_line) and not LEGIT_DELETE_RE.search(l_line) \
                and not LEGIT_DELETE_OP_RE.search(l_line):
            errors.append(f"{rel_posix}:{lineno}: 禁用裸 `delete`（用 RAII / Ref<T>）")

    return errors, include_count, src_layer


def check() -> tuple[list[str], dict[str, int]]:
    errors: list[str] = []
    stats: dict[str, object] = {"files": 0, "includes": 0, "layers": set()}

    for path in iter_sources():
        rel = path.relative_to(REPO_ROOT)
        stats["files"] = int(stats["files"]) + 1  # type: ignore[arg-type]
        try:
            raw = path.read_text(encoding="utf-8", errors="replace")
        except OSError as exc:                              # pragma: no cover
            errors.append(f"{rel.as_posix()}: 读取失败：{exc}")
            continue
        file_errors, inc_count, src_layer = check_source(rel, raw)
        errors.extend(file_errors)
        stats["includes"] = int(stats["includes"]) + inc_count  # type: ignore[arg-type]
        if src_layer:
            stats["layers"].add(src_layer)                  # type: ignore[attr-defined]

    # ---- 自检：扫描 engine/ 磁盘子目录与配置矩阵，避免"新层悄悄绕过检查" ----
    engine_dir = REPO_ROOT / "engine"
    if engine_dir.is_dir():
        for child in sorted(engine_dir.iterdir()):
            if not child.is_dir() or child.name in SKIP_DIR_NAMES:
                continue
            rel_prefix = f"engine/{child.name}"
            if child.name == "render":
                for sub in sorted(child.iterdir()):
                    if not sub.is_dir() or sub.name in SKIP_DIR_NAMES:
                        continue
                    sub_prefix = f"engine/render/{sub.name}"
                    if sub_prefix not in DIR_TO_LAYER:
                        errors.append(f"tools/check_deps.py: 目录 {sub_prefix}/ 未登记在 DIR_TO_LAYER")
            elif rel_prefix not in DIR_TO_LAYER:
                errors.append(f"tools/check_deps.py: 目录 {rel_prefix}/ 未登记在 DIR_TO_LAYER")

    for prefix, layer in DIR_TO_LAYER.items():
        if (REPO_ROOT / prefix).is_dir() and layer not in ALLOWED_DEPS:
            errors.append(f"tools/check_deps.py: 层 '{layer}' 不在 ALLOWED_DEPS 里 —— 请补上它的允许依赖")
    known = set(ALLOWED_DEPS)
    for layer, deps in ALLOWED_DEPS.items():
        unknown = deps - known
        if unknown:
            errors.append(f"tools/check_deps.py: 层 '{layer}' 依赖了未登记的层 {sorted(unknown)}")

    stats["layers"] = sorted(stats["layers"])               # type: ignore[attr-defined]
    return errors, stats                                    # type: ignore[return-value]


def main() -> int:
    ap = argparse.ArgumentParser(description="YRuntime 架构门禁检查")
    ap.add_argument("-v", "--verbose", action="store_true", help="打印扫描统计")
    args = ap.parse_args()

    errors, stats = check()

    if args.verbose:
        print(f"扫描 {stats['files']} 个源文件，{stats['includes']} 条 #include，"
              f"涉及层：{stats['layers'] or '（暂无）'}")

    if not errors:
        print("✓ check_deps: 依赖方向、禁用符号、图形 API 隔离全部通过")
        return 0

    print(f"✗ check_deps: 发现 {len(errors)} 处违规\n", file=sys.stderr)
    for e in errors:
        print(f"  {e}", file=sys.stderr)
    print("\n如何修：① 真的是反向依赖 → 重新设计（把共有的东西下沉到更低的层）；"
          "\n        ② 允许矩阵该更新 → 改 tools/check_deps.py 的 ALLOWED_DEPS，"
          "并在 doc/06-decisions.md 写一条 ADR 说明为什么。", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
