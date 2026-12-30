#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <yr/job/job_system.h>

namespace {

  using yr::job::JobSystem;
  using yr::job::TaskHandle;

  // 让 watchdog 在测试完成时立即退出，避免固定 sleep_for 轮询拖慢测试。
  class SignalFlag {
  public:
    void signal() {
      {
        std::lock_guard lock(mutex_);
        signaled_ = true;
      }
      cv_.notify_all();
    }

    bool waitFor(std::chrono::milliseconds timeout) {
      std::unique_lock lock(mutex_);
      return cv_.wait_for(lock, timeout, [this] { return signaled_; });
    }

  private:
    std::mutex mutex_;
    std::condition_variable cv_;
    bool signaled_ = false;
  };

} // namespace

// 1 个 worker 被 blocker 占住；releaser 还在队列里。
// 如果 waitAll 帮忙执行，releaser 会在 main 线程运行并释放 blocker。
TEST_CASE("wait_help: waitAll executes queued tasks on the main thread", "[job][wait_help]") {
  JobSystem jobs(1);

  std::atomic<bool> blocker_started{false};
  std::atomic<bool> release{false};
  std::atomic<bool> helper_ran_on_main{false};
  SignalFlag done;
  const std::thread::id mainThread = std::this_thread::get_id();

  (void)jobs.submit([&] {
    blocker_started.store(true, std::memory_order_release);
    while (!release.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  while (!blocker_started.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  (void)jobs.submit([&] {
    if (std::this_thread::get_id() == mainThread) {
      helper_ran_on_main.store(true, std::memory_order_release);
    }
    release.store(true, std::memory_order_release);
    done.signal();
  });

  std::thread watchdog([&] {
    if (!done.waitFor(std::chrono::milliseconds(500))) {
      release.store(true, std::memory_order_release);
    }
  });

  jobs.waitAll();
  done.signal();
  watchdog.join();

  CHECK(helper_ran_on_main.load(std::memory_order_acquire));
}

// 等待期间才提交的任务：主线程已经睡在 cv 上，提交方必须能把它叫醒并交由主线程执行。
TEST_CASE("wait_help: waitAll executes tasks submitted during the wait", "[job][wait_help]") {
  JobSystem jobs(1);

  std::atomic<bool> blocker_started{false};
  std::atomic<bool> release{false};
  std::atomic<bool> releaser_ran_on_main{false};
  std::atomic<bool> rescued{false};
  SignalFlag done;
  const std::thread::id mainThread = std::this_thread::get_id();

  (void)jobs.submit([&] {
    blocker_started.store(true, std::memory_order_release);
    while (!release.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  while (!blocker_started.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  std::thread submitter([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    (void)jobs.submit([&] {
      if (std::this_thread::get_id() == mainThread) {
        releaser_ran_on_main.store(true, std::memory_order_release);
      }
      release.store(true, std::memory_order_release);
      done.signal();
    });
  });

  std::thread watchdog([&] {
    if (!done.waitFor(std::chrono::milliseconds(500))) {
      rescued.store(true, std::memory_order_release);
      release.store(true, std::memory_order_release);
      (void)jobs.submit([] {});
    }
  });

  jobs.waitAll();
  done.signal();
  submitter.join();
  watchdog.join();

  CHECK_FALSE(rescued.load(std::memory_order_acquire));
  CHECK(releaser_ran_on_main.load(std::memory_order_acquire));
}

// 主线程帮忙执行了最后一个任务时，同样必须唤醒其他等待者。
TEST_CASE("wait_help: every waiter wakes when a helper finishes the last task", "[job][wait_help]") {
  JobSystem jobs(1);
  std::atomic<bool> first_started{false};
  std::atomic<bool> release_first{false};
  std::atomic<bool> second_started{false};
  std::atomic<bool> allow_second_finish{false};
  SignalFlag other_done;

  (void)jobs.submit([&] {
    first_started.store(true, std::memory_order_release);
    while (!release_first.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  while (!first_started.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  (void)jobs.submit([&] {
    second_started.store(true, std::memory_order_release);
    while (!allow_second_finish.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  std::thread other([&] {
    while (!second_started.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    release_first.store(true, std::memory_order_release);
    jobs.waitAll();
    other_done.signal();
  });

  std::thread releaser([&] {
    while (!second_started.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    allow_second_finish.store(true, std::memory_order_release);
  });

  jobs.waitAll();
  releaser.join();

  const bool woke = other_done.waitFor(std::chrono::milliseconds(500));
  CHECK(woke);
  if (!woke) {
    release_first.store(true, std::memory_order_release);
    allow_second_finish.store(true, std::memory_order_release);
    (void)jobs.submit([] {});
  }
  other.join();
}

// waitAll 返回时不能还有任务在跑。
TEST_CASE("wait_help: waitAll does not return while a task is still running", "[job][wait_help]") {
  JobSystem jobs(2);

  SignalFlag stop_watchdog;
  std::atomic<bool> rescued{false};

  std::thread watchdog([&] {
    if (!stop_watchdog.waitFor(std::chrono::milliseconds(2000))) {
      rescued.store(true, std::memory_order_release);
      (void)jobs.submit([] {});
    }
  });

  bool premature = false;
  constexpr int kRounds = 5;
  for (int round = 0; round < kRounds && !premature; ++round) {
    std::atomic<bool> blocker_started{false};
    std::atomic<bool> release_blocker{false};
    std::atomic<bool> waiter_entered{false};
    std::atomic<bool> long_started{false};
    std::atomic<bool> release_long{false};
    std::atomic<bool> long_finished{false};
    std::atomic<bool> saw_finished{false};

    const TaskHandle blocker = jobs.submit([&] {
      blocker_started.store(true, std::memory_order_release);
      while (!release_blocker.load(std::memory_order_acquire) && !rescued.load(std::memory_order_acquire)) {
        std::this_thread::yield();
      }
    });

    while (!blocker_started.load(std::memory_order_acquire) && !rescued.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }

    std::thread waiter([&] {
      waiter_entered.store(true, std::memory_order_release);
      jobs.waitAll();
      saw_finished.store(long_finished.load(std::memory_order_acquire), std::memory_order_release);
    });

    while (!waiter_entered.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }

    // blocker 仍被门闩按住，确保提交 long_task 时 waiter 不可能提前结束 waitAll。
    (void)jobs.submit([&] {
      long_started.store(true, std::memory_order_release);
      while (!release_long.load(std::memory_order_acquire) && !rescued.load(std::memory_order_acquire)) {
        std::this_thread::yield();
      }
      long_finished.store(true, std::memory_order_release);
    });

    while (!long_started.load(std::memory_order_acquire) && !rescued.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }

    // 先放行 blocker 并等待它结束，制造“有任务结束触发唤醒、但 long_task 仍在跑”的窗口。
    release_blocker.store(true, std::memory_order_release);
    blocker.wait();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));

    release_long.store(true, std::memory_order_release);
    waiter.join();
    // 兜底排空：即使 waitAll 提前返回，也避免局部变量析构后任务继续写入导致 UAF。
    jobs.waitAll();
    premature = !saw_finished.load(std::memory_order_acquire);
  }

  stop_watchdog.signal();
  watchdog.join();

  CHECK_FALSE(rescued.load(std::memory_order_acquire));
  CHECK_FALSE(premature);
}

// 1 个 worker 被 blocker 占住；target 还在队列里。
// 主线程调 target.wait() 时应主动从队列取出 target 执行并立即返回，不必等 blocker 结束。
TEST_CASE("handle_wait_help: wait executes queued target task on the main thread", "[job][handle_wait_help]") {
  JobSystem jobs(1);

  std::atomic<bool> blocker_started{false};
  std::atomic<bool> release_blocker{false};
  std::atomic<bool> target_ran_on_main{false};
  SignalFlag done;
  const std::thread::id mainThread = std::this_thread::get_id();

  const TaskHandle blocker = jobs.submit([&] {
    blocker_started.store(true, std::memory_order_release);
    while (!release_blocker.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  while (!blocker_started.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  const TaskHandle target = jobs.submit([&] {
    if (std::this_thread::get_id() == mainThread) {
      target_ran_on_main.store(true, std::memory_order_release);
    }
    done.signal();
  });

  std::thread watchdog([&] {
    if (!done.waitFor(std::chrono::milliseconds(500))) {
      release_blocker.store(true, std::memory_order_release);
    }
  });

  target.wait();
  const bool blocker_still_running = !blocker.ready();

  release_blocker.store(true, std::memory_order_release);
  done.signal();
  watchdog.join();
  jobs.waitAll();

  CHECK(target.ready());
  CHECK(target_ran_on_main.load(std::memory_order_acquire));
  CHECK(blocker_still_running);
}

// 1 个 worker 被 blocker 占住且依赖队列里的 releaser；
// 主线程调 blocker.wait() 时帮忙执行 releaser，从而解开 blocker。
TEST_CASE("handle_wait_help: wait executes queued helper task to unblock its own task", "[job][handle_wait_help]") {
  JobSystem jobs(1);

  std::atomic<bool> blocker_started{false};
  std::atomic<bool> release{false};
  std::atomic<bool> helper_ran_on_main{false};
  SignalFlag done;
  const std::thread::id mainThread = std::this_thread::get_id();

  const TaskHandle blocker = jobs.submit([&] {
    blocker_started.store(true, std::memory_order_release);
    while (!release.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  while (!blocker_started.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  (void)jobs.submit([&] {
    if (std::this_thread::get_id() == mainThread) {
      helper_ran_on_main.store(true, std::memory_order_release);
    }
    release.store(true, std::memory_order_release);
    done.signal();
  });

  std::thread watchdog([&] {
    if (!done.waitFor(std::chrono::milliseconds(500))) {
      release.store(true, std::memory_order_release);
    }
  });

  blocker.wait();
  done.signal();
  watchdog.join();
  jobs.waitAll();

  CHECK(blocker.ready());
  CHECK(helper_ran_on_main.load(std::memory_order_acquire));
}

// 主线程在 blocker.wait() 中睡下后，另一线程才提交 releaser；
// 验证 submit 能唤醒正在 TaskHandle::wait() 中等待的主线程并由其帮忙执行。
TEST_CASE("handle_wait_help: wait executes tasks submitted during the wait", "[job][handle_wait_help]") {
  JobSystem jobs(1);

  std::atomic<bool> blocker_started{false};
  std::atomic<bool> release{false};
  std::atomic<bool> releaser_ran_on_main{false};
  std::atomic<bool> rescued{false};
  SignalFlag done;
  const std::thread::id mainThread = std::this_thread::get_id();

  const TaskHandle blocker = jobs.submit([&] {
    blocker_started.store(true, std::memory_order_release);
    while (!release.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  while (!blocker_started.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  std::thread submitter([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    (void)jobs.submit([&] {
      if (std::this_thread::get_id() == mainThread) {
        releaser_ran_on_main.store(true, std::memory_order_release);
      }
      release.store(true, std::memory_order_release);
      done.signal();
    });
  });

  std::thread watchdog([&] {
    if (!done.waitFor(std::chrono::milliseconds(500))) {
      rescued.store(true, std::memory_order_release);
      release.store(true, std::memory_order_release);
    }
  });

  blocker.wait();
  done.signal();
  submitter.join();
  watchdog.join();
  jobs.waitAll();

  CHECK_FALSE(rescued.load(std::memory_order_acquire));
  CHECK(blocker.ready());
  CHECK(releaser_ran_on_main.load(std::memory_order_acquire));
}

// 2 个 worker：worker 1 跑慢任务，worker 2 跑快任务；
// fast.wait() 必须在 fast 完成时立即返回，不能退化成等所有 pending 归零。
TEST_CASE("handle_wait_help: wait returns when its own task finishes without waiting for slow tasks",
          "[job][handle_wait_help]") {
  JobSystem jobs(2);

  std::atomic<bool> slow_started{false};
  std::atomic<bool> allow_slow_finish{false};
  std::atomic<bool> rescued{false};
  SignalFlag fast_returned;

  const TaskHandle slow = jobs.submit([&] {
    slow_started.store(true, std::memory_order_release);
    while (!allow_slow_finish.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
  });

  while (!slow_started.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }

  const TaskHandle fast = jobs.submit([] {});

  std::thread watchdog([&] {
    if (!fast_returned.waitFor(std::chrono::milliseconds(500))) {
      rescued.store(true, std::memory_order_release);
      allow_slow_finish.store(true, std::memory_order_release);
    }
  });

  fast.wait();
  fast_returned.signal();
  const bool slow_was_still_running = !slow.ready();

  allow_slow_finish.store(true, std::memory_order_release);
  watchdog.join();
  slow.wait();

  CHECK_FALSE(rescued.load(std::memory_order_acquire));
  CHECK(fast.ready());
  CHECK(slow_was_still_running);
  CHECK(slow.ready());
}
