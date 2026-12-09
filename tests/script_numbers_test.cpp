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
  CHECK(!ScriptWait(0.0, 1e300));
  CHECK(ScriptWait(0.0, kScriptMaxSeconds));
  CHECK(!ScriptWait(0.0, kScriptMaxSeconds + 1.0));

  // Rounding: `wait 0.3; wait -0.1; wait -0.2` comes to a hair below 0 in doubles and is still back at the start.
  double t = 0.0;
  for (const double seconds : {0.3, -0.1, -0.2}) {
    CHECK(ScriptWait(t, seconds));
    t = ScriptAfterWait(t, seconds);
  }
  CHECK(t == 0.0);
  CHECK(!ScriptWait(t, -0.001));

  // Lengths: none negative, up to a day.
  CHECK(ScriptLength(0.0));
  CHECK(ScriptLength(1500.0));
  CHECK(!ScriptLength(-1.0));
  CHECK(!ScriptLength(inf));
  CHECK(!ScriptLength(nan));
  CHECK(!ScriptLength(1e300));

  // Stick axes: -1 to 1.
  CHECK(ScriptAxis(-1.0) && ScriptAxis(0.0) && ScriptAxis(1.0) && ScriptAxis(0.35));
  CHECK(!ScriptAxis(1.01));
  CHECK(!ScriptAxis(-2.0));
  CHECK(!ScriptAxis(nan));

  return Finish("script_numbers");
}
