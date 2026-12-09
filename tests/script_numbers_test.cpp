// script_numbers: the number checks of the dev kits' input scripts (next47 lib review).

#include <limits>

#include "dev/script_numbers.h"
#include "test_util.h"

using namespace skylanders::dev;

int main() {
  const double inf = std::numeric_limits<double>::infinity();
  const double nan = std::numeric_limits<double>::quiet_NaN();

  // Waits: forward any amount, back as far as the script's start.
  CHECK(ScriptWait(0.0, 2.5));
  CHECK(ScriptWait(0.0, 0.0));
  CHECK(ScriptWait(10.0, -1.5));
  CHECK(ScriptWait(1.5, -1.5));
  CHECK(!ScriptWait(1.0, -1.5));
  CHECK(!ScriptWait(0.0, inf));
  CHECK(!ScriptWait(0.0, nan));

  // Lengths: none negative.
  CHECK(ScriptLength(0.0));
  CHECK(ScriptLength(1500.0));
  CHECK(!ScriptLength(-1.0));
  CHECK(!ScriptLength(inf));
  CHECK(!ScriptLength(nan));

  // Stick axes: -1 to 1.
  CHECK(ScriptAxis(-1.0) && ScriptAxis(0.0) && ScriptAxis(1.0) && ScriptAxis(0.35));
  CHECK(!ScriptAxis(1.01));
  CHECK(!ScriptAxis(-2.0));
  CHECK(!ScriptAxis(nan));

  return Finish("script_numbers");
}
