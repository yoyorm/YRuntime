#include <catch2/catch_test_macros.hpp>

#include <yr/core/timer.h>
#include <yr/engine/frame_stats.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using yr::core::Duration;
using yr::engine::FrameStats;
using yr::engine::FrameStatsConfig;

TEST_CASE("frame_stats: nearest-rank percentiles over a full window", "[engine][frame_stats][percentile]") {
  FrameStats stats(FrameStatsConfig{8, 0});

  for (int i = 1; i <= 8; ++i) {
    stats.recordFrame(Duration{i}, 0);
  }

  CHECK(stats.frameCount() == 8);
  CHECK(stats.windowCount() == 8);
  // 最近秩：p50 -> ceil(0.5*8)=4 -> 第 4 个（升序索引 3）= 4ns；p95 -> ceil(7.6)=8 -> 8ns。
  CHECK(stats.totalP50() == Duration{4});
  CHECK(stats.totalP95() == Duration{8});
  CHECK(stats.totalMax() == Duration{8});
}

TEST_CASE("frame_stats: ring window keeps only the most recent samples", "[engine][frame_stats][ring]") {
  FrameStats stats(FrameStatsConfig{4, 0});

  for (int i = 1; i <= 6; ++i) {
    stats.recordFrame(Duration{i}, 0);
  }

  CHECK(stats.frameCount() == 6);
  CHECK(stats.windowCount() == 4); // 1、2 已被覆盖，窗口为 {3,4,5,6}
  CHECK(stats.totalP50() == Duration{4});
  CHECK(stats.totalMax() == Duration{6});
}

TEST_CASE("frame_stats: report interval can be configured", "[engine][frame_stats][report]") {
  FrameStats stats(FrameStatsConfig{4, 1000});
  CHECK(stats.reportInterval() == 1000);
  stats.setReportInterval(2);
  CHECK(stats.reportInterval() == 2);

  stats.recordFrame(Duration{10}, 0);
  stats.recordFrame(Duration{20}, 1);
  CHECK(stats.frameCount() == 2);
  CHECK(stats.totalMax() == Duration{20});
}

TEST_CASE("frame_stats: physics steps accumulate across frames", "[engine][frame_stats][physics]") {
  FrameStats stats(FrameStatsConfig{8, 0});

  stats.recordFrame(Duration{10}, 1);
  stats.recordFrame(Duration{10}, 0);
  stats.recordFrame(Duration{10}, 2);

  CHECK(stats.frameCount() == 3);
  CHECK(stats.totalPhysicsSteps() == 3);
}

TEST_CASE("frame_stats: CSV export writes header and one row per frame", "[engine][frame_stats][csv]") {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto tid = std::hash<std::thread::id>{}(std::this_thread::get_id());
  const std::filesystem::path csvPath =
      std::filesystem::temp_directory_path() /
      ("yr_frame_stats_test_" + std::to_string(stamp) + "_" + std::to_string(tid) + ".csv");
  const std::string path = csvPath.string();
  std::remove(path.c_str());

  {
    FrameStats stats(FrameStatsConfig{8, 0});
    REQUIRE(stats.enableCsv(path));
    stats.recordFrame(Duration{10}, 1);
    stats.recordFrame(Duration{20}, 0);
    stats.recordFrame(Duration{30}, 2);
    stats.finish(); // 显式关闭；析构再调也幂等
  }

  std::ifstream input(path);
  REQUIRE(input.is_open());
  std::vector<std::string> lines;
  for (std::string line; std::getline(input, line);) {
    lines.push_back(line);
  }
  input.close();
  std::remove(path.c_str());

  REQUIRE(lines.size() == 4); // header + 3 帧
  CHECK(lines[0] == "frame,total_ns,physics_steps");
  CHECK(lines[1] == "1,10,1");
  CHECK(lines[2] == "2,20,0");
  CHECK(lines[3] == "3,30,2");
}

TEST_CASE("frame_stats: disabled CSV path fails cleanly and writes nothing", "[engine][frame_stats][csv]") {
  FrameStats stats(FrameStatsConfig{4, 0});
  CHECK_FALSE(stats.enableCsv(""));
}