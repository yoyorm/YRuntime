#include <catch2/catch_test_macros.hpp>

#include <yr/core/assert.h>
#include <yr/event/event_bus.h>
#include <yr/event/subscription.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

  using yr::evt::EventBus;
  using yr::evt::Subscription;

  struct DamageEvent {
    int amount = 0;
  };

  struct HealEvent {
    int amount = 0;
  };

  // 仅供 globalEventBus 测试使用的唯一事件类型，避免与其他用例共享全局分表。
  struct GlobalBusProbeEvent {
    int value = 0;
  };

  // 只按 const& 读取，因此事件类型本身可以是 move-only —— 验证类型擦除不要求可拷贝。
  struct MoveOnlyEvent {
    std::unique_ptr<int> payload;
  };

  // Subscription 必须是 move-only 的 RAII 句柄。
  static_assert(!std::is_copy_constructible_v<Subscription>);
  static_assert(!std::is_copy_assignable_v<Subscription>);
  static_assert(std::is_move_constructible_v<Subscription>);
  static_assert(std::is_move_assignable_v<Subscription>);

  // 确定性重放用的两类事件：跨类型 post + flush 派发中再次 post。
  struct ReplayAEvent {
    int value = 0;
  };

  struct ReplayBEvent {
    int value = 0;
  };

  // 构造固定输入并返回完整回调日志。每次调用都新建局部 EventBus，不依赖 globalEventBus 残留状态。
  std::vector<std::string> runDeterministicReplayScenario() {
    EventBus bus;
    std::vector<std::string> log;

    const Subscription a = bus.subscribe<ReplayAEvent>([&bus, &log](const ReplayAEvent& event) {
      log.push_back("A" + std::to_string(event.value));
      if (event.value == 1) {
        bus.post(ReplayBEvent{10}); // 跨类型 post：进入下一缓冲，不在本轮派发
      }
    });
    const Subscription b = bus.subscribe<ReplayBEvent>([&bus, &log](const ReplayBEvent& event) {
      log.push_back("B" + std::to_string(event.value));
      if (event.value == 10) {
        bus.post(ReplayAEvent{2}); // flush 派发中再次 post：进入下一轮 flush
      }
    });

    bus.post(ReplayAEvent{1});
    bus.post(ReplayBEvent{20});
    bus.flush(); // 派发 A1、B20；A1 回调再 post B10
    bus.flush(); // 派发 B10；B10 回调再 post A2
    bus.flush(); // 派发 A2

    return log;
  }

  // EventBus 保持公开可构造（局部实例合法），但禁止复制/移动。
  static_assert(std::is_default_constructible_v<EventBus>);
  static_assert(!std::is_copy_constructible_v<EventBus>);
  static_assert(!std::is_copy_assignable_v<EventBus>);
  static_assert(!std::is_move_constructible_v<EventBus>);
  static_assert(!std::is_move_assignable_v<EventBus>);

  // 递归 flush 测试需要让断言"报告后继续"，否则默认 handler 会直接 trap。
#if YR_ENABLE_ASSERTS
  int g_flushAssertCount = 0;
  yr::core::AssertAction flushCountingHandler(const yr::core::AssertInfo&) noexcept {
    ++g_flushAssertCount;
    return yr::core::AssertAction::kContinue;
  }
#endif

} // namespace

TEST_CASE("event bus: 订阅分表、顺序派发与无订阅 publish", "[event][event_bus]") {
  EventBus bus;
  bus.publish(DamageEvent{1}); // 无订阅者时为 no-op

  std::vector<int> damageOrder;
  int healCount = 0;

  const Subscription first =
      bus.subscribe<DamageEvent>([&damageOrder](const DamageEvent& event) { damageOrder.push_back(event.amount); });
  const Subscription second = bus.subscribe<DamageEvent>(
      [&damageOrder](const DamageEvent& event) { damageOrder.push_back(event.amount + 100); });
  const Subscription heal = bus.subscribe<HealEvent>([&healCount](const HealEvent&) { ++healCount; });
  REQUIRE(first.valid());
  REQUIRE(second.valid());
  REQUIRE(heal.valid());

  bus.publish(DamageEvent{5});
  CHECK(damageOrder == std::vector<int>{5, 105});
  CHECK(healCount == 0);

  bus.publish(HealEvent{});
  CHECK(healCount == 1);
}

TEST_CASE("event bus: Subscription RAII、退订幂等与所有权转移", "[event][event_bus]") {
  Subscription empty;
  CHECK_FALSE(empty.valid());
  empty.reset();
  CHECK_FALSE(empty.valid());

  EventBus bus;
  int damageCount = 0;
  int healCount = 0;

  {
    const Subscription scoped = bus.subscribe<DamageEvent>([&damageCount](const DamageEvent&) { ++damageCount; });
    bus.publish(DamageEvent{});
    CHECK(damageCount == 1);
  } // 析构自动退订
  bus.publish(DamageEvent{});
  CHECK(damageCount == 1);

  Subscription first = bus.subscribe<DamageEvent>([&damageCount](const DamageEvent&) { ++damageCount; });
  Subscription second = bus.subscribe<HealEvent>([&healCount](const HealEvent&) { ++healCount; });
  bus.unsubscribe(first);
  CHECK_FALSE(first.valid());
  bus.unsubscribe(first); // 幂等
  bus.publish(DamageEvent{});
  bus.publish(HealEvent{});
  CHECK(damageCount == 1);
  CHECK(healCount == 1);

  // move 构造与 move 赋值（覆盖原有 Heal 绑定）
  Subscription movedSrc = bus.subscribe<DamageEvent>([&damageCount](const DamageEvent&) { ++damageCount; });
  Subscription moved = std::move(movedSrc);
  CHECK_FALSE(movedSrc.valid());
  REQUIRE(moved.valid());
  second = std::move(moved);
  CHECK_FALSE(moved.valid());
  REQUIRE(second.valid());

  bus.publish(DamageEvent{});
  bus.publish(HealEvent{});
  CHECK(damageCount == 2);
  CHECK(healCount == 1);

  second.reset();
  CHECK_FALSE(second.valid());
  bus.publish(DamageEvent{});
  CHECK(damageCount == 2);
}

TEST_CASE("event bus: move-only 事件与 globalEventBus 单例", "[event][event_bus][global]") {
  EventBus bus;
  int observed = 0;
  const Subscription sub =
      bus.subscribe<MoveOnlyEvent>([&observed](const MoveOnlyEvent& event) { observed = *event.payload; });
  MoveOnlyEvent event{std::make_unique<int>(7)};
  bus.publish(event);
  CHECK(observed == 7);

  CHECK(&yr::evt::globalEventBus() == &yr::evt::globalEventBus());
  int globalReceived = 0;
  {
    const Subscription globalSub = yr::evt::globalEventBus().subscribe<GlobalBusProbeEvent>(
        [&globalReceived](const GlobalBusProbeEvent& e) { globalReceived = e.value; });
    REQUIRE(globalSub.valid());
    yr::evt::globalEventBus().publish(GlobalBusProbeEvent{99});
    CHECK(globalReceived == 99);
  }
  globalReceived = 0;
  yr::evt::globalEventBus().publish(GlobalBusProbeEvent{7});
  CHECK(globalReceived == 0);
}

TEST_CASE("event bus: post/flush 保序、双缓冲隔离与空队列安全", "[event][event_bus][post_flush]") {
  EventBus bus;
  bus.flush();
  bus.flush();
  CHECK(bus.pending() == 0);

  std::vector<int> order;
  const Subscription damage = bus.subscribe<DamageEvent>([&bus, &order](const DamageEvent& event) {
    order.push_back(event.amount);
    if (event.amount == 1) {
      bus.post(DamageEvent{99}); // flush 期间 post 的事件留到下一轮
    }
  });
  const Subscription heal =
      bus.subscribe<HealEvent>([&order](const HealEvent& event) { order.push_back(100 + event.amount); });

  bus.post(DamageEvent{1});
  HealEvent second{2};
  bus.post(second);
  bus.post(DamageEvent{3});
  CHECK(order.empty());
  CHECK(bus.pending() == 3);

  bus.flush();
  CHECK(order == std::vector<int>{1, 102, 3});
  CHECK(bus.pending() == 1);

  bus.flush();
  CHECK(order == std::vector<int>{1, 102, 3, 99});
  CHECK(bus.pending() == 0);
}

TEST_CASE("event bus: 递归 flush 直接返回且不处理下一队列", "[event][event_bus][post_flush][assert]") {
  EventBus bus;
  std::vector<int> received;
  bool reentered = false;
  const Subscription sub = bus.subscribe<DamageEvent>([&](const DamageEvent& event) {
    received.push_back(event.amount);
    if (!reentered) {
      reentered = true;
      bus.post(DamageEvent{99}); // 进入下一队列
      bus.flush();               // 递归 flush：应为无副作用的 no-op
    }
  });

  bus.post(DamageEvent{1});

#if YR_ENABLE_ASSERTS
  g_flushAssertCount = 0;
  yr::core::setAssertHandler(flushCountingHandler);
#endif
  bus.flush();
#if YR_ENABLE_ASSERTS
  yr::core::setAssertHandler(nullptr);
  CHECK(g_flushAssertCount == 1); // 触发断言但 handler 允许继续
#endif

  REQUIRE(received.size() == 1); // 递归 flush 没有提前派发 99
  CHECK(received[0] == 1);
  CHECK(bus.pending() == 1);

  bus.flush();

  REQUIRE(received.size() == 2);
  CHECK(received[1] == 99);
  CHECK(bus.pending() == 0);
}

TEST_CASE("event bus: move-only 事件可以 post/flush", "[event][event_bus][post_flush]") {
  EventBus bus;
  int observed = 0;
  const Subscription sub =
      bus.subscribe<MoveOnlyEvent>([&observed](const MoveOnlyEvent& event) { observed = *event.payload; });

  bus.post(MoveOnlyEvent{std::make_unique<int>(7)});
  CHECK(observed == 0);
  CHECK(bus.pending() == 1);

  bus.flush();

  CHECK(observed == 7);
  CHECK(bus.pending() == 0);
}

TEST_CASE("event bus: 连续多次 flush 正确切换队列，不重复不丢事件", "[event][event_bus][post_flush]") {
  EventBus bus;
  std::vector<int> received;
  const Subscription sub = bus.subscribe<DamageEvent>([&bus, &received](const DamageEvent& event) {
    received.push_back(event.amount);
    if (event.amount % 2 == 1) {
      bus.post(DamageEvent{event.amount + 1}); // 每次奇数事件派生一个偶数事件到下一轮
    }
  });

  bus.post(DamageEvent{1});
  bus.flush();
  REQUIRE(received == std::vector<int>{1});
  CHECK(bus.pending() == 1);

  bus.flush();
  REQUIRE(received == std::vector<int>{1, 2}); // 2 为偶数，不再派生
  CHECK(bus.pending() == 0);

  bus.post(DamageEvent{3});
  bus.flush();
  REQUIRE(received == std::vector<int>{1, 2, 3});
  CHECK(bus.pending() == 1);

  bus.flush();
  REQUIRE(received == std::vector<int>{1, 2, 3, 4});
  CHECK(bus.pending() == 0);

  bus.flush(); // 已空，再次 flush 不应重复
  REQUIRE(received == std::vector<int>{1, 2, 3, 4});
}

TEST_CASE("event bus: 确定性重放——固定输入两次运行的完整回调日志逐项相同", "[event][event_bus][determinism]") {
  const std::vector<std::string> first = runDeterministicReplayScenario();
  const std::vector<std::string> second = runDeterministicReplayScenario();

  CHECK(first == second); // 同输入 → 同顺序，逐项相同
  CHECK(first == std::vector<std::string>{"A1", "B20", "B10", "A2"});
}

TEST_CASE("event bus: 1000 个有序事件 flush 后数量正确、保序、不重复不丢失", "[event][event_bus][stress]") {
  EventBus bus;
  std::vector<int> received;
  const Subscription sub =
      bus.subscribe<DamageEvent>([&received](const DamageEvent& event) { received.push_back(event.amount); });

  constexpr int kEventCount = 1000;
  for (int i = 0; i < kEventCount; ++i) {
    bus.post(DamageEvent{i});
  }
  REQUIRE(bus.pending() == static_cast<std::size_t>(kEventCount));

  bus.flush();

  REQUIRE(received.size() == static_cast<std::size_t>(kEventCount)); // 数量正确、无丢失
  for (int i = 0; i < kEventCount; ++i) {
    CHECK(received[static_cast<std::size_t>(i)] == i); // 严格保序
  }

  std::vector<int> sorted = received;
  std::sort(sorted.begin(), sorted.end());
  CHECK(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end()); // 无重复
  CHECK(bus.pending() == 0);                                               // 无残留
}

namespace {

  using yr::evt::EventBus;
  using yr::evt::Subscription;

  struct SelfUnsubEvent {
    int value = 0;
  };

  struct AbEvent {};

  struct GrowthEvent {
    int value = 0;
  };

  struct OuterEvent {};

  struct NestEvent {
    int value = 0;
  };

  struct CleanupEvent {};

  struct ThrowEvent {};

  // 递归深度测试：同类型与跨类型各一组事件。
  struct DepthEvent {};
  struct DepthAEvent {};
  struct DepthBEvent {};

  // 深度超限断言需要"报告后继续"，否则默认 handler 会直接 trap。
#if YR_ENABLE_ASSERTS
  int g_depthAssertCount = 0;
  yr::core::AssertAction depthCountingHandler(const yr::core::AssertInfo&) noexcept {
    ++g_depthAssertCount;
    return yr::core::AssertAction::kContinue;
  }
#endif

  // 一组互不相同的空事件类型：在一次 publish 回调中批量插入新 key，逼出 unordered_map rehash。
  template <int N> struct TaggedEvent {};

  template <std::size_t... I>
  void subscribeTaggedRange(EventBus& bus, std::vector<Subscription>& out, std::index_sequence<I...>) {
    (out.push_back(bus.subscribe<TaggedEvent<static_cast<int>(I)>>([](const TaggedEvent<static_cast<int>(I)>&) {})),
     ...);
  }

} // namespace

TEST_CASE("event bus（重入）: 回调中退订自己当前继续执行、后续不再调用", "[event][event_bus][reentrancy]") {
  EventBus bus;
  std::vector<int> calls;
  Subscription self;
  self = bus.subscribe<SelfUnsubEvent>([&self, &calls](const SelfUnsubEvent& event) {
    calls.push_back(event.value);
    self.reset();
  });

  bus.publish(SelfUnsubEvent{1}); // 当前回调执行完
  CHECK(calls == std::vector<int>{1});

  bus.publish(SelfUnsubEvent{2}); // 已退订，不再调用
  CHECK(calls == std::vector<int>{1});
}

TEST_CASE("event bus（重入）: 回调退订尚未执行的其他订阅者本轮即时生效", "[event][event_bus][reentrancy]") {
  EventBus bus;
  std::vector<int> order;
  Subscription second;
  const Subscription first = bus.subscribe<AbEvent>([&second, &order](const AbEvent&) {
    order.push_back(1);
    second.reset(); // second 尚未执行，本轮应跳过
  });
  second = bus.subscribe<AbEvent>([&order](const AbEvent&) { order.push_back(2); });

  bus.publish(AbEvent{});
  CHECK(order == std::vector<int>{1});
}

TEST_CASE("event bus（重入）: publish 中新增同类型订阅下轮生效且不因扩容失效", "[event][event_bus][reentrancy]") {
  EventBus bus;
  std::vector<int> order;
  std::vector<Subscription> added;

  const Subscription spawner = bus.subscribe<GrowthEvent>([&](const GrowthEvent& event) {
    order.push_back(event.value);
    if (event.value == 1) {
      // 数量远大于 deque 块大小；若分表是 vector，此处会多次扩容并移动正在执行的 std::function。
      for (int i = 0; i < 256; ++i) {
        added.push_back(bus.subscribe<GrowthEvent>([i, &order](const GrowthEvent&) { order.push_back(10000 + i); }));
      }
    }
  });

  bus.publish(GrowthEvent{1});
  REQUIRE(order == std::vector<int>{1}); // 本轮只调用旧订阅

  order.clear();
  bus.publish(GrowthEvent{2});
  REQUIRE(order.size() == 257);
  CHECK(order.front() == 2); // 旧订阅仍在，且顺序在前
  CHECK(order[1] == 10000);
  CHECK(order[256] == 10255);
}

TEST_CASE("event bus（重入）: publish 中新增其他事件类型触发 rehash 不影响当前遍历", "[event][event_bus][reentrancy]") {
  EventBus bus;
  std::vector<int> calls;
  std::vector<Subscription> extraTypes;
  bool populated = false;

  const Subscription first = bus.subscribe<OuterEvent>([&](const OuterEvent&) {
    calls.push_back(1);
    if (!populated) {
      populated = true;
      // 插入 64 个新 key：map 会 rehash，但分表引用仍有效。
      subscribeTaggedRange(bus, extraTypes, std::make_index_sequence<64>{});
    }
  });
  const Subscription second = bus.subscribe<OuterEvent>([&](const OuterEvent&) { calls.push_back(2); });

  bus.publish(OuterEvent{});
  CHECK(calls == std::vector<int>{1, 2}); // rehash 后仍遍历到第二个订阅者
  CHECK(extraTypes.size() == 64);

  // 回调中新增的事件类型订阅之后可用。
  int taggedHits = 0;
  const Subscription tagged = bus.subscribe<TaggedEvent<63>>([&taggedHits](const TaggedEvent<63>&) { ++taggedHits; });
  bus.publish(TaggedEvent<63>{});
  CHECK(taggedHits == 1);
}

TEST_CASE("event bus（重入）: 嵌套 publish 中的退订延迟到最外层清理", "[event][event_bus][reentrancy]") {
  EventBus bus;
  std::vector<int> calls;
  Subscription second;

  const Subscription first = bus.subscribe<NestEvent>([&](const NestEvent& event) {
    calls.push_back(1);
    if (event.value == 1) {
      bus.publish(NestEvent{2}); // 嵌套：内层返回时不得清理 inactive
    } else if (event.value == 2) {
      second.reset(); // 内层回调退订外层尚未执行到的 second
    }
  });
  second = bus.subscribe<NestEvent>([&](const NestEvent&) { calls.push_back(2); });

  // 外层 first(1) → 内层 first(2，退订 second)；内层 second 已 inactive 跳过；
  // 回到外层继续 second：仍 inactive 跳过。若内层返回时就 erase，外层索引会失效。
  bus.publish(NestEvent{1});
  CHECK(calls == std::vector<int>{1, 1});

  calls.clear();
  bus.publish(NestEvent{3}); // 最外层结束后 second 已被清理；first 仍有效
  CHECK(calls == std::vector<int>{1});
}

TEST_CASE("event bus（重入）: 最外层 publish 后 inactive Entry 被物理清理", "[event][event_bus][reentrancy]") {
  EventBus bus;
  auto token = std::make_shared<int>(1);
  std::weak_ptr<int> weak = token;
  {
    Subscription sub = bus.subscribe<CleanupEvent>([token](const CleanupEvent&) {});
    sub.reset(); // 只标记 inactive，分表仍持有捕获 token 的 std::function
  }
  token.reset(); // 现在只剩分表里的闭包持有 token

  CHECK_FALSE(weak.expired());

  bus.publish(CleanupEvent{}); // 最外层 publish 返回时清理 inactive
  CHECK(weak.expired());
}

TEST_CASE("event bus（重入）: 回调抛异常后 RAII 恢复深度并仍执行清理", "[event][event_bus][reentrancy][exception]") {
  EventBus bus;
  bool shouldThrow = true;
  int afterCalls = 0;

  auto token = std::make_shared<int>(2);
  std::weak_ptr<int> weak = token;
  {
    Subscription victim = bus.subscribe<ThrowEvent>([token](const ThrowEvent&) {});
    victim.reset(); // inactive，分表仍持有 token
  }
  token.reset();
  CHECK_FALSE(weak.expired());

  const Subscription thrower = bus.subscribe<ThrowEvent>([&shouldThrow](const ThrowEvent&) {
    if (shouldThrow) {
      throw std::runtime_error("boom");
    }
  });
  const Subscription after = bus.subscribe<ThrowEvent>([&afterCalls](const ThrowEvent&) { ++afterCalls; });

  CHECK_THROWS_AS(bus.publish(ThrowEvent{}), std::runtime_error);
  CHECK(afterCalls == 0); // 异常中断本轮，后续订阅者未执行
  // guard 在异常展开时把 publishDepth_ 归零并清理 inactive。
  CHECK(weak.expired());

  shouldThrow = false;
  bus.publish(ThrowEvent{}); // 深度已恢复，后续 publish 正常
  CHECK(afterCalls == 1);
}

TEST_CASE("event bus（重入）: 同类型递归 publish 只执行到深度上限，第 9 层被拒绝",
          "[event][event_bus][reentrancy][depth][assert]") {
  EventBus bus;
  int callbackCount = 0;
  bool recurse = true;
  const Subscription sub = bus.subscribe<DepthEvent>([&](const DepthEvent&) {
    ++callbackCount;
    if (recurse) {
      bus.publish(DepthEvent{});
    }
  });

#if YR_ENABLE_ASSERTS
  g_depthAssertCount = 0;
  yr::core::setAssertHandler(depthCountingHandler);
#endif
  bus.publish(DepthEvent{});
#if YR_ENABLE_ASSERTS
  yr::core::setAssertHandler(nullptr);
  CHECK(g_depthAssertCount == 1); // 第 9 层恰好报告一次
#endif

  // 第 1..8 层各执行一次回调；第 9 层被拒绝（Release 断言被编译掉，但同样停在 8 层）。
  CHECK(callbackCount == static_cast<int>(EventBus::kMaxPublishDepth));

  // 超限调用返回后深度已归零：后续普通 publish 仍正常。
  recurse = false;
  callbackCount = 0;
  bus.publish(DepthEvent{});
  CHECK(callbackCount == 1);
}

TEST_CASE("event bus（重入）: 跨事件类型嵌套共享同一深度上限", "[event][event_bus][reentrancy][depth][assert]") {
  EventBus bus;
  int aCount = 0;
  int bCount = 0;
  const Subscription a = bus.subscribe<DepthAEvent>([&](const DepthAEvent&) {
    ++aCount;
    bus.publish(DepthBEvent{});
  });
  const Subscription b = bus.subscribe<DepthBEvent>([&](const DepthBEvent&) {
    ++bCount;
    bus.publish(DepthAEvent{});
  });

#if YR_ENABLE_ASSERTS
  g_depthAssertCount = 0;
  yr::core::setAssertHandler(depthCountingHandler);
#endif
  bus.publish(DepthAEvent{});
#if YR_ENABLE_ASSERTS
  yr::core::setAssertHandler(nullptr);
  CHECK(g_depthAssertCount == 1);
#endif

  // A/B 交替嵌套：层 1..8 共 8 次回调。若深度按类型分别计数，两种类型会各自跑满 8 层。
  CHECK(aCount == 4);
  CHECK(bCount == 4);
  CHECK(aCount + bCount == static_cast<int>(EventBus::kMaxPublishDepth));
}
