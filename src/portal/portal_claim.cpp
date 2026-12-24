#include "portal/portal_claim.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace skylanders {

#if defined(_WIN32)

bool PortalClaim::Take() {
  if (handle_) return true;
  // The object's existence is the claim, nobody waits for it. "Global\": all sessions.
  const std::string name = std::string("Global") + char(92) + name_;
  HANDLE mutex = CreateMutexW(nullptr, FALSE, std::wstring(name.begin(), name.end()).c_str());
  // Not made: another user's or an administrator's game has it.
  if (!mutex) return false;
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    CloseHandle(mutex);
    return false;
  }
  handle_ = mutex;
  return true;
}

void PortalClaim::Release() {
  if (handle_) CloseHandle(handle_);
  handle_ = nullptr;
}

#else

bool PortalClaim::Take() { return true; }
void PortalClaim::Release() {}

#endif

}  // namespace skylanders
