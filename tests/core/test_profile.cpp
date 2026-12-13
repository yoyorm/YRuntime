#include <catch2/catch_test_macros.hpp>

#include <yr/core/profile.h>

#include <cstddef>
#include <cstdint>

namespace {

  int g_evalCalls = 0;

  std::int64_t readSampleInt() {
    ++g_evalCalls;
    return 4096;
  }

  double readSampleFloat() {
    ++g_evalCalls;
    return 16.67;
  }

  const char* dynamicThreadName() {
    ++g_evalCalls;
    return "yr_test_worker";
  }

} // namespace

TEST_CASE("profile: 全部剖析宏在嵌套作用域与循环中可编译执行", "[core][profile]") {
  YR_PROFILE_THREAD("yr_test_main");
  YR_PROFILE_FRAME();

  {
    YR_PROFILE_ZONE();
    {
      YR_PROFILE_ZONE_N("inner_zone");
      int sum = 0;
      for (int i = 0; i < 4; ++i) {
        YR_PROFILE_ZONE_N("loop_iter");
        sum += i;
        YR_PROFILE_PLOT_INT("loop_idx", i);
        YR_PROFILE_PLOT_FLOAT("loop_half", static_cast<double>(i) * 0.5);
      }
      CHECK(sum == 6);
    }
  }

  SUCCEED();
}

TEST_CASE("profile: 宏可安全用于无花括号 if-else 分支", "[core][profile]") {
  bool branchOk = false;

  if (false)
    YR_PROFILE_FRAME();
  else
    branchOk = true;
  REQUIRE(branchOk);

  // Zone 宏在开启态展开为 RAII 局部作用域变量，须置于块作用域内；关闭态仍保持 do-while(false) 语句安全。
#if !YR_ENABLE_TRACY
  branchOk = false;
  if (false)
    YR_PROFILE_ZONE();
  else
    branchOk = true;
  REQUIRE(branchOk);

  branchOk = false;
  if (false)
    YR_PROFILE_ZONE_N("if_zone");
  else
    branchOk = true;
  REQUIRE(branchOk);
#endif

  branchOk = false;
  if (false) {
    YR_PROFILE_ZONE();
  } else {
    branchOk = true;
  }
  REQUIRE(branchOk);

  branchOk = false;
  if (false) {
    YR_PROFILE_ZONE_N("if_zone_block");
  } else {
    branchOk = true;
  }
  REQUIRE(branchOk);

  branchOk = false;
  if (false)
    YR_PROFILE_PLOT_INT("if_int", 1);
  else
    branchOk = true;
  REQUIRE(branchOk);

  branchOk = false;
  if (false)
    YR_PROFILE_PLOT_FLOAT("if_float", 1.5);
  else
    branchOk = true;
  REQUIRE(branchOk);

  branchOk = false;
  if (false)
    YR_PROFILE_THREAD("if_thread");
  else
    branchOk = true;
  REQUIRE(branchOk);
}

TEST_CASE("profile: 支持各类整数与浮点表达式且无 unused 告警", "[core][profile]") {
  const int intVal = 7;
  const std::uint32_t u32Val = 99U;
  const std::size_t sizeVal = 128U;
  const std::int64_t i64Val = -42;
  const float f32Val = 2.5F;
  const double f64Val = 3.25;
  // Tracy ZoneScopedN 要求名称为编译期常量表达式，用于填充静态 SourceLocationData。
  constexpr const char* zoneName = "expr_zone";
  const char* threadName = "expr_thread";

  YR_PROFILE_THREAD(threadName);
  YR_PROFILE_ZONE_N(zoneName);
  YR_PROFILE_PLOT_INT("int_val", intVal);
  YR_PROFILE_PLOT_INT("u32_val", u32Val + 1U);
  YR_PROFILE_PLOT_INT("size_val", sizeVal);
  YR_PROFILE_PLOT_INT("i64_val", i64Val);
  YR_PROFILE_PLOT_FLOAT("f32_val", f32Val);
  YR_PROFILE_PLOT_FLOAT("f64_val", f64Val * 2.0);

  g_evalCalls = 0;
  YR_PROFILE_PLOT_INT("fn_int", readSampleInt());
  YR_PROFILE_PLOT_FLOAT("fn_float", readSampleFloat());
  YR_PROFILE_THREAD(dynamicThreadName());

#if YR_ENABLE_TRACY
  CHECK(g_evalCalls == 3);
#else
  CHECK(g_evalCalls == 0);
#endif
}
