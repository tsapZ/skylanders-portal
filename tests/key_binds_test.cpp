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
  return Finish("key_binds");
}
