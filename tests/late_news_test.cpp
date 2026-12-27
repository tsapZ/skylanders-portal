// late_news: what a run is told while its file can't be read isn't lost, and stays in order.
#include <chrono>
#include <string>

#include "portal/late_news.h"
#include "test_util.h"

using skylanders::portal::LateNews;
using std::chrono::milliseconds;
using std::chrono::seconds;

int main() {
  LateNews news;
  LateNews::Time now{};
  bool readable = true;
  int tried = 0;
  std::string told;
  const auto tell = [&](const char* what) {
    return news.Tell(
        [&, what] {
          ++tried;
          if (readable) told += what;
          return readable;
        },
        now);
  };

  // As a rule: told at once, nothing waits.
  CHECK(tell("a") && told == "a" && !news.Waits());
  CHECK(news.Again(now) && tried == 1);

  // The file is held: kept, and what comes later doesn't overtake it.
  readable = false;
  CHECK(!tell("b") && news.Waits());
  tried = 0;
  CHECK(!tell("c") && tried == 1);  // only the first one is asked
  readable = true;
  now += seconds(60);
  CHECK(news.Again(now) && told == "abc" && !news.Waits());
  CHECK(news.Again(now) && told == "abc");  // each one once

  // A new one takes the waiting ones along, in order, without their time having come.
  readable = false;
  tell("d");
  readable = true;
  CHECK(tell("e") && told == "abcde");

  // Not in every frame: after 1 s, then 2, 4, 8 and every 16.
  readable = false;
  tell("f");
  tried = 0;
  const LateNews::Time start = now;
  std::string at;
  while (now < start + seconds(50)) {
    now += milliseconds(100);
    const int before = tried;
    CHECK(!news.Again(now));
    if (tried != before) at += std::to_string(std::chrono::duration_cast<seconds>(now - start).count()) + " ";
  }
  CHECK(at == "1 3 7 15 31 47 ");
  // Told after all, the next time begins with 1 s again.
  readable = true;
  now += seconds(16);
  CHECK(news.Again(now) && told == "abcdef");
  readable = false;
  tell("g");
  now += seconds(1);
  tried = 0;
  CHECK(!news.Again(now) && tried == 1);

  // A new run: the old one's gem doesn't count in it.
  news.Forget();
  readable = true;
  now += seconds(60);
  CHECK(!news.Waits() && news.Again(now) && told == "abcdef");

  // One of two is told, then the file is held again: the first isn't told twice.
  readable = false;
  tell("h");
  int left = 1;
  std::string some;
  LateNews two;
  const auto once = [&](const char* what) {
    return [&, what] {
      if (left == 0) return false;
      --left;
      some += what;
      return true;
    };
  };
  left = 0;
  two.Tell(once("1"), now);
  two.Tell(once("2"), now);
  left = 1;
  now += seconds(20);
  CHECK(!two.Again(now) && some == "1");
  left = 1;
  now += seconds(20);
  CHECK(two.Again(now) && some == "12");

  return Finish("late_news");
}
