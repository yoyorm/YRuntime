#!/usr/bin/env python3
"""针对 tools/check_deps.py 的反例与词法自测，防止门禁自身静默漏报。"""

from __future__ import annotations

import unittest
from pathlib import Path

import check_deps


class CheckDepsSelfTest(unittest.TestCase):
    def test_quoted_graphic_include_blocked(self) -> None:
        errors, inc_count, _ = check_deps.check_source(
            Path("engine/core/src/leak.cpp"),
            '#include "vulkan/vulkan.h"\n#include "GLFW/glfw3.h"\n',
        )
        self.assertEqual(inc_count, 2)
        self.assertEqual(len(errors), 2)
        self.assertIn("图形 API 头文件泄漏", errors[0])

    def test_quoted_reverse_dep_blocked(self) -> None:
        errors, inc_count, _ = check_deps.check_source(
            Path("engine/core/src/reverse.cpp"),
            '#include "yr/scene/node.h"\n',
        )
        self.assertEqual(inc_count, 1)
        self.assertEqual(len(errors), 1)
        self.assertIn("反向依赖 core → scene", errors[0])

    def test_vulkan_backend_header_not_treated_as_iface(self) -> None:
        errors, _, _ = check_deps.check_source(
            Path("engine/engine/src/leak_vk.cpp"),
            "#include <yr/render/vk/vulkan_backend.h>\n",
        )
        self.assertEqual(len(errors), 1)
        self.assertIn("反向依赖 engine → render_vulkan", errors[0])

    def test_null_backend_allowed_in_engine_tests_only(self) -> None:
        prod_errs, _, _ = check_deps.check_source(
            Path("engine/engine/src/use_null.cpp"),
            "#include <yr/render/null_backend.h>\n",
        )
        test_errs, _, _ = check_deps.check_source(
            Path("tests/engine/test_main_loop.cpp"),
            "#include <yr/render/null_backend.h>\n",
        )
        self.assertEqual(len(prod_errs), 1)
        self.assertIn("反向依赖 engine → render_null", prod_errs[0])
        self.assertEqual(test_errs, [])

    def test_digit_separator_does_not_hide_naked_new(self) -> None:
        src = "const int limit = 10'000;\nint* p = new int(42);\n"
        errors, _, _ = check_deps.check_source(Path("engine/core/src/sep.cpp"), src)
        self.assertEqual(len(errors), 1)
        self.assertIn("禁用裸 `new`", errors[0])

    def test_u8_char_literal_still_stripped(self) -> None:
        src = "const char ch = u8'n'; // new\nconst char* s = \"new delete\";\nconst char* r = R\"tag(new delete)tag\";\n"
        errors, _, _ = check_deps.check_source(Path("engine/core/src/lit.cpp"), src)
        self.assertEqual(errors, [])

    def test_tests_render_is_checked_and_unregistered_engine_dir_fails(self) -> None:
        render_errs, _, _ = check_deps.check_source(
            Path("tests/render/test_bad.cpp"),
            "#include <yr/scene/node.h>\n",
        )
        unreg_errs, _, _ = check_deps.check_source(
            Path("engine/unknown_layer/foo.cpp"),
            "#include <vector>\n",
        )
        self.assertEqual(len(render_errs), 1)
        self.assertIn("反向依赖 render_null → scene", render_errs[0])
        self.assertEqual(len(unreg_errs), 1)
        self.assertIn("未登记", unreg_errs[0])

    def test_tracy_include_blocked_outside_whitelist(self) -> None:
        core_src_errs, inc_count, _ = check_deps.check_source(
            Path("engine/core/src/leak_tracy.cpp"),
            "#include <tracy/Tracy.hpp>\n",
        )
        scene_errs, _, _ = check_deps.check_source(
            Path("engine/scene/src/leak_tracy.cpp"),
            '#include "tracy/Tracy.hpp"\n',
        )
        test_errs, _, _ = check_deps.check_source(
            Path("tests/core/test_profile.cpp"),
            "#include <tracy/Tracy.hpp>\n",
        )
        self.assertEqual(inc_count, 1)
        self.assertEqual(len(core_src_errs), 1)
        self.assertIn("Tracy 头文件泄漏", core_src_errs[0])
        self.assertEqual(len(scene_errs), 1)
        self.assertIn("Tracy 头文件泄漏", scene_errs[0])
        self.assertEqual(len(test_errs), 1)
        self.assertIn("Tracy 头文件泄漏", test_errs[0])

    def test_tracy_include_allowed_in_whitelist_paths(self) -> None:
        profile_errs, inc1, _ = check_deps.check_source(
            Path("engine/core/include/yr/core/profile.h"),
            "#include <tracy/Tracy.hpp>\n",
        )
        vk_errs, inc2, _ = check_deps.check_source(
            Path("engine/render/vulkan/src/vulkan_backend.cpp"),
            '#include "tracy/TracyVulkan.hpp"\n',
        )
        self.assertEqual(inc1, 1)
        self.assertEqual(profile_errs, [])
        self.assertEqual(inc2, 1)
        self.assertEqual(vk_errs, [])


if __name__ == "__main__":
    unittest.main()
