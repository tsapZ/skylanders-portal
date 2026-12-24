#pragma once

#include <string>
#include <utility>

namespace skylanders {

// One program of ours per real portal. Windows shares a HID portal among all that open it, and every one of them gets all
// its answers: two games at once would each write their own saves to the same toy, by turns, and could spoil both of its
// save areas. So a game takes this before it opens the HID portal and leaves the portal alone when another one has it. A
// named object for the whole PC (also for another user's session); it ends with the process that holds it, however that
// ends. Not needed, and always given, elsewhere: a portal on WinUSB opens once only, and on Linux hidapi's libusb takes
// the device for itself.
class PortalClaim {
 public:
  // `name`: for the test.
  explicit PortalClaim(std::string name = "SkylandersRealPortal") : name_(std::move(name)) {}
  ~PortalClaim() { Release(); }
  PortalClaim(const PortalClaim&) = delete;
  PortalClaim& operator=(const PortalClaim&) = delete;

  // True when this object has it now, also when it had it already.
  bool Take();
  void Release();

 private:
  std::string name_;
  void* handle_ = nullptr;
};

}  // namespace skylanders
