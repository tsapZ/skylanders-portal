// finish_once: the work before the end of the program is done once, and the end waits for it only so long.
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>

#include "portal/finish_once.h"
#include "test_util.h"

using skylanders::portal::FinishOnce;
using namespace std::chrono_literals;

int main() {
  {
    // The toy and the figures first, neither waiting for the other; the health kept is the one after both.
    std::string order;
    int health = 100, kept = 0;
    std::atomic<bool> toys{false}, figures{false};
    const auto meet = [](std::atomic<bool>& mine, std::atomic<bool>& other) {
      mine = true;
      for (int i = 0; i < 5000 && !other; ++i) std::this_thread::sleep_for(1ms);
      return other.load();
    };
    bool toys_met = false, figures_met = false;
    skylanders::portal::ClosingWork{[&] { toys_met = meet(toys, figures), health = 60; },
                                    [&] { figures_met = meet(figures, toys); },
                                    [&] { order += 'h', kept = health; }, [&] { order += 'l'; }}();
    CHECK(toys_met && figures_met);
    CHECK(order == "hl");
    CHECK(kept == 60);
  }
  const auto now = [] { return std::chrono::steady_clock::now(); };
  {
    // Nothing to do: quick. Once, however often the program ends (the window's X, then the teardown).
    FinishOnce once;
    std::atomic<int> runs{0};
    const auto begin = now();
    CHECK(once.Run([&] { ++runs; }, 5000ms));
    CHECK(once.Run([&] { ++runs; }, 5000ms));
    CHECK(now() - begin < 1000ms);
    CHECK(runs == 1);
  }
  {
    // A second call while the first one works waits for the same work (Windows shuts down while the window closes).
    FinishOnce once;
    std::atomic<int> runs{0};
    std::atomic<bool> through{false};
    std::thread other([&] {
      once.Run([&] {
        ++runs;
        std::this_thread::sleep_for(200ms);
        through = true;
      }, 5000ms);
    });
    while (runs == 0) std::this_thread::yield();
    CHECK(once.Run([&] { ++runs; }, 5000ms));
    CHECK(through);
    CHECK(runs == 1);
    other.join();
  }
  {
    // Work that hangs holds nobody up, and may outlive the object.
    auto stop = std::make_shared<std::atomic<bool>>(false);
    auto ended = std::make_shared<std::atomic<bool>>(false);
    const auto begin = now();
    {
      FinishOnce once;
      CHECK(!once.Run([stop, ended] {
        while (!*stop) std::this_thread::sleep_for(1ms);
        *ended = true;
      }, 100ms));
      CHECK(!once.Run([] {}, 0ms));
    }
    CHECK(now() - begin >= 100ms);
    CHECK(now() - begin < 3000ms);
    *stop = true;
    while (!*ended) std::this_thread::sleep_for(1ms);
    std::this_thread::sleep_for(50ms);  // its last lines, on the state it shares
  }
  return Finish("finish_once");
}
