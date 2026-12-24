// The real portal's claim (portal/portal_claim.h): one holder at a time, free again when it lets go or its process ends.

#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

#include "portal/portal_claim.h"
#include "test_util.h"

int main(int argc, char** argv) {
  using skylanders::PortalClaim;
  // Another process: takes the claim and ends without letting go (exit 0), or finds it taken (exit 3).
  if (argc == 3 && std::string(argv[1]) == "take") {
    auto* claim = new PortalClaim(argv[2]);
    std::_Exit(claim->Take() ? 0 : 3);
  }
  const std::string name = "SkylandersClaimTest-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
#if defined(_WIN32)
  const std::string other = "call \"" + std::string(argv[0]) + "\" take " + name;
  {
    PortalClaim first(name), second(name);
    CHECK(first.Take());
    CHECK(first.Take());  // its own already
    CHECK(!second.Take());
    CHECK(!second.Take());
    CHECK(std::system(other.c_str()) == 3);
    first.Release();
    CHECK(second.Take());
    CHECK(!first.Take());
    CHECK(PortalClaim(name + "b").Take());  // another name, another claim
  }
  CHECK(std::system(other.c_str()) == 0);
  // That process is gone, and its claim with it.
  PortalClaim after(name);
  CHECK(after.Take());
#else
  // hidapi's libusb has the portal for itself there: never in the way.
  PortalClaim first(name), second(name);
  CHECK(first.Take() && second.Take());
#endif
  return Finish("portal claim");
}
