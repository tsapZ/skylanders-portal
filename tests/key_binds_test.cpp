// key_binds: keys and mouse clicks side by side in one row of the page Keyboard (Core of Light #344).

#include <string>

#include "portal/key_binds.h"
#include "test_util.h"

using namespace skylanders::portal::key_binds;

int main() {
  // A click takes the place of the click, the keys stay.
  CHECK(With("Semicolon,Space", "LMB") == "Semicolon,Space,LMB");
  CHECK(With("L,LMB", "RMB") == "L,RMB");
  CHECK(With("", "LMB") == "LMB");
  // A key takes the place of the keys, the click stays.
  CHECK(With("L,LMB", "E") == "E,LMB");
  CHECK(With("Q,I", "E") == "E");
  CHECK(With("Shift+Up", "Up") == "Up");
  // The same again changes nothing.
  CHECK(With("L,LMB", "LMB") == "L,LMB");
  // The other rows lose that click and only that.
  CHECK(Without("L,LMB", "LMB") == "L");
  CHECK(Without("P, RMB", "LMB") == "P,RMB");
  CHECK(Without("LMB", "LMB") == "");
  CHECK(Without("", "LMB") == "");
  CHECK(Part("L,LMB", true) == "LMB");
  CHECK(Part("L,E,LMB", false) == "L,E");
  CHECK(Part("RMB", false) == "");

  // Spyro's Adventure: nothing set.
  const auto rows = [](AttackRows file) {
    const AttackRows r = SpyroRows(file);
    return *r.a + " " + *r.x + " " + *r.y;
  };
  CHECK(rows({}) == "Semicolon,Space,LMB L,RMB P");
  // An old file that has X as it was: the left click stays there and does one attack, not both.
  CHECK(rows({{}, "L,LMB", {}}) == "Semicolon,Space L,LMB P,RMB");
  // An old file with only A on another key: the left click charges as before.
  CHECK(rows({"J", {}, {}}) == "J L,LMB P,RMB");
  // One key changed in this version: every click stays where it is.
  CHECK(rows({"J,LMB", {}, {}}) == "J,LMB L,RMB P");
  CHECK(rows({{}, "J,RMB", {}}) == "Semicolon,Space,LMB J,RMB P");
  // A click moved to a row of its own.
  CHECK(rows({{}, {}, "P,RMB"}) == "Semicolon,Space,LMB L P,RMB");
  CHECK(rows({"J", "K", "P,LMB"}) == "J K P,LMB");
  // Never one click on two rows.
  for (const char* a : {"", "J", "J,LMB", "J,RMB"}) {
    for (const char* x : {"", "K", "K,LMB", "K,RMB"}) {
      AttackRows file;
      if (*a) file.a = a;
      if (*x) file.x = x;
      if (file.a && file.x && Part(a, true) == Part(x, true)) continue;
      const AttackRows r = SpyroRows(file);
      for (const char* click : {"LMB", "RMB"}) {
        int with = 0;
        for (const std::string& row : {*r.a, *r.x, *r.y}) with += Part(row, true) == click;
        CHECK(with <= 1);
      }
    }
  }
  return Finish("key_binds");
}
