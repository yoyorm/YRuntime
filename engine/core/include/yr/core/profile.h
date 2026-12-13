#pragma once

// 统一剖析宏封装：仅本头文件与 engine/render/vulkan/ 允许引入 <tracy/...>（由 tools/check_deps.py
// 门禁强制）。这样上层模块在 YR_ENABLE_TRACY=0 时零第三方头文件与运行期依赖，开启时统一
// 切换到 Tracy 原语，并避免业务代码散落 C 风格强转或裸 Tracy 宏导致警告/耦合。

#if !defined(YR_ENABLE_TRACY)
#define YR_ENABLE_TRACY 0
#endif

#if YR_ENABLE_TRACY

#include <cstdint>
#include <tracy/Tracy.hpp>

#define YR_PROFILE_FRAME()                                                                                             \
  do {                                                                                                                 \
    FrameMark;                                                                                                         \
  } while (false)

#define YR_PROFILE_ZONE() ZoneScoped
#define YR_PROFILE_ZONE_N(name) ZoneScopedN(name)

#define YR_PROFILE_PLOT_INT(name, value)                                                                               \
  do {                                                                                                                 \
    TracyPlot(name, static_cast<std::int64_t>(value));                                                                 \
  } while (false)

#define YR_PROFILE_PLOT_FLOAT(name, value)                                                                             \
  do {                                                                                                                 \
    TracyPlot(name, static_cast<double>(value));                                                                       \
  } while (false)

#define YR_PROFILE_THREAD(name)                                                                                        \
  do {                                                                                                                 \
    tracy::SetThreadName(name);                                                                                        \
  } while (false)

#else

// 关闭态严禁引入 <tracy/...>，且禁止 C 风格 (void) 强转（会触发 -Wold-style-cast -Werror）。
// 使用 do { if (false) { static_cast<void>(...); } } while (false) 既能保留类型检查并抑制
// -Wunused-* 告警，又能保证传入的统计表达式在关闭剖析时不产生运行期求值与副作用。
#define YR_PROFILE_FRAME()                                                                                             \
  do {                                                                                                                 \
  } while (false)

#define YR_PROFILE_ZONE()                                                                                              \
  do {                                                                                                                 \
  } while (false)

#define YR_PROFILE_ZONE_N(name)                                                                                        \
  do {                                                                                                                 \
    if (false) {                                                                                                       \
      static_cast<void>(name);                                                                                         \
    }                                                                                                                  \
  } while (false)

#define YR_PROFILE_PLOT_INT(name, value)                                                                               \
  do {                                                                                                                 \
    if (false) {                                                                                                       \
      static_cast<void>(name);                                                                                         \
      static_cast<void>(value);                                                                                        \
    }                                                                                                                  \
  } while (false)

#define YR_PROFILE_PLOT_FLOAT(name, value)                                                                             \
  do {                                                                                                                 \
    if (false) {                                                                                                       \
      static_cast<void>(name);                                                                                         \
      static_cast<void>(value);                                                                                        \
    }                                                                                                                  \
  } while (false)

#define YR_PROFILE_THREAD(name)                                                                                        \
  do {                                                                                                                 \
    if (false) {                                                                                                       \
      static_cast<void>(name);                                                                                         \
    }                                                                                                                  \
  } while (false)

#endif
