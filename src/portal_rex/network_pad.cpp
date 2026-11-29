// The network pad (network_pad.h): the co-op add-on's shared block read as one more controller.

#include "portal_rex/network_pad.h"
#include "portal_rex/portal_menu_input.h"

#include <cstring>
#include <mutex>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/input_driver.h>
#include <rex/logging.h>
#include <rex/ui/virtual_key.h>

#if REX_PLATFORM_WIN32
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(coop_network_pad, true, "Input",
                    "A co-op guest's controller, from the co-op add-on, as one more controller "
                    "(nothing shows without the add-on)");

namespace skylanders {
namespace {

#if REX_PLATFORM_WIN32

using rex::input::DeviceId;
using rex::X_RESULT;
using rex::X_STATUS;

constexpr auto kNetworkPadDevice = static_cast<DeviceId>(0x4E504144);  // "NPAD"
// The add-on writes on every change of the guest's pad and at least every 50 ms; a block older than
// this means the guest (or the add-on) is gone.
constexpr uint64_t kStaleMs = 1000;
// How often a missing block is looked for again: OpenFileMappingW is a kernel call on the game's input path, so not
// often (review 2026-11-29); a guest connecting waits at most this long to show up.
constexpr uint64_t kRetryMs = 2000;

class NetworkPadDriver final : public rex::input::InputDriver {
 public:
  NetworkPadDriver() : InputDriver(nullptr, 0) {}
  ~NetworkPadDriver() override {
    if (view_) UnmapViewOfFile(view_);
    if (mapping_) CloseHandle(mapping_);
  }

  X_STATUS Setup() override {
    // The guest plays as player 2 (the host's own controller is player 1). Without this the pad counted
    // as the first real controller: player 1, and its first press took player 1 over (FirstPadIsPlayerOne),
    // so a second figure stayed "without a player" (2026-11-29 test). The player menu can still move it.
    menu_input::SetDevicePlayer(kNetworkPadDevice, 1);
    // Mute outside play (portal_menu_input.cpp GuestMuted): a guest pressing at the title became player 1.
    menu_input::SetDeviceGuest(kNetworkPadDevice);
    return X_STATUS_SUCCESS;
  }

  void EnumerateDevices(std::vector<rex::input::DeviceInfo>& out) override {
    NetworkPadBlock block;
    if (!Read(block)) return;
    rex::input::DeviceInfo info;
    info.id = kNetworkPadDevice;
    // It plays like an Xbox 360 pad (the guest's XInput pad), so the menus draw that pad for it.
    info.name = "Network pad (co-op guest, Xbox 360 pad)";
    out.push_back(info);
  }

  X_RESULT GetDeviceState(DeviceId id, rex::input::X_INPUT_STATE* out_state) override {
    if (id != kNetworkPadDevice) return X_ERROR_DEVICE_NOT_CONNECTED;
    NetworkPadBlock block;
    if (!Read(block)) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (!out_state) return X_ERROR_SUCCESS;
    std::memset(out_state, 0, sizeof(*out_state));
    out_state->packet_number = block.sequence;
    out_state->gamepad.buttons = block.buttons;
    out_state->gamepad.left_trigger = block.left_trigger;
    out_state->gamepad.right_trigger = block.right_trigger;
    out_state->gamepad.thumb_lx = block.thumb_lx;
    out_state->gamepad.thumb_ly = block.thumb_ly;
    out_state->gamepad.thumb_rx = block.thumb_rx;
    out_state->gamepad.thumb_ry = block.thumb_ry;
    return X_ERROR_SUCCESS;
  }

  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t,
                                 rex::input::X_INPUT_CAPABILITIES* out_caps) override {
    if (id != kNetworkPadDevice) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (out_caps) {
      std::memset(out_caps, 0, sizeof(*out_caps));
      out_caps->type = 0x01;
      out_caps->sub_type = 0x01;
      out_caps->gamepad.buttons = 0xFFFF;
      out_caps->gamepad.left_trigger = 0xFF;
      out_caps->gamepad.right_trigger = 0xFF;
      out_caps->gamepad.thumb_lx = static_cast<int16_t>(0x7FFF);
      out_caps->gamepad.thumb_ly = static_cast<int16_t>(0x7FFF);
      out_caps->gamepad.thumb_rx = static_cast<int16_t>(0x7FFF);
      out_caps->gamepad.thumb_ry = static_cast<int16_t>(0x7FFF);
      out_caps->vibration.left_motor_speed = 0xFFFF;
      out_caps->vibration.right_motor_speed = 0xFFFF;
    }
    return X_ERROR_SUCCESS;
  }

  // The game's rumble into the block, for the add-on to send to the guest.
  X_RESULT SetDeviceVibration(DeviceId id, rex::input::X_INPUT_VIBRATION* vibration) override {
    if (id != kNetworkPadDevice) return X_ERROR_DEVICE_NOT_CONNECTED;
    std::lock_guard lock(mutex_);
    if (!view_ || !vibration) return X_ERROR_SUCCESS;
    view_->rumble_left = vibration->left_motor_speed;
    view_->rumble_right = vibration->right_motor_speed;
    MemoryBarrier();
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(&view_->rumble_sequence));
    return X_ERROR_SUCCESS;
  }

  // Key events from the pad's state, one down or up event per call for each button that changed
  // (as the input script's driver makes them): screens that read XInputGetKeystroke see the guest.
  X_RESULT GetDeviceKeystroke(DeviceId id, uint32_t,
                              rex::input::X_INPUT_KEYSTROKE* out_keystroke) override {
    if (id != kNetworkPadDevice) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (!out_keystroke) return X_ERROR_BAD_ARGUMENTS;
    NetworkPadBlock block;
    if (!Read(block)) return X_ERROR_DEVICE_NOT_CONNECTED;
    struct Key {
      uint32_t bit;  // the 16 buttons, then 16 = LT, 17 = RT
      rex::ui::VirtualKey vk;
    };
    using rex::ui::VirtualKey;
    static constexpr Key kKeys[] = {
        {0, VirtualKey::kXInputPadDpadUp},      {1, VirtualKey::kXInputPadDpadDown},
        {2, VirtualKey::kXInputPadDpadLeft},    {3, VirtualKey::kXInputPadDpadRight},
        {4, VirtualKey::kXInputPadStart},       {5, VirtualKey::kXInputPadBack},
        {6, VirtualKey::kXInputPadLThumbPress}, {7, VirtualKey::kXInputPadRThumbPress},
        {8, VirtualKey::kXInputPadLShoulder},   {9, VirtualKey::kXInputPadRShoulder},
        {12, VirtualKey::kXInputPadA},          {13, VirtualKey::kXInputPadB},
        {14, VirtualKey::kXInputPadX},          {15, VirtualKey::kXInputPadY},
        {16, VirtualKey::kXInputPadLTrigger},   {17, VirtualKey::kXInputPadRTrigger},
    };
    const uint32_t now = block.buttons | (block.left_trigger > 0x40 ? 1u << 16 : 0) |
                         (block.right_trigger > 0x40 ? 1u << 17 : 0);
    std::lock_guard lock(mutex_);
    const uint32_t changed = now ^ keys_down_;
    for (const Key& k : kKeys) {
      const uint32_t mask = 1u << k.bit;
      if (!(changed & mask)) continue;
      keys_down_ ^= mask;
      std::memset(out_keystroke, 0, sizeof(*out_keystroke));
      out_keystroke->virtual_key = uint16_t(k.vk);
      out_keystroke->flags = (now & mask) ? rex::input::X_INPUT_KEYSTROKE_KEYDOWN
                                          : rex::input::X_INPUT_KEYSTROKE_KEYUP;
      return X_ERROR_SUCCESS;
    }
    return X_ERROR_EMPTY;
  }

 private:
  // A consistent copy of the block while a guest is connected and the add-on writes; false otherwise.
  bool Read(NetworkPadBlock& out) {
    std::lock_guard lock(mutex_);
    const uint64_t now = GetTickCount64();
    if (!view_) {
      if (now - last_try_ms_ < kRetryMs) return false;
      last_try_ms_ = now;
      mapping_ = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kNetworkPadBlockName);
      if (!mapping_) return false;
      view_ = static_cast<NetworkPadBlock*>(
          MapViewOfFile(mapping_, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(NetworkPadBlock)));
      if (!view_) {
        CloseHandle(mapping_);
        mapping_ = nullptr;
        return false;
      }
      REXLOG_INFO("Network pad: the co-op add-on's block is there");
    }
    // The writer makes the sequence odd while it writes: copy until a copy fell between two writes.
    bool copied = false;
    for (int attempt = 0; attempt < 8 && !copied; ++attempt) {
      const uint32_t before = *reinterpret_cast<volatile const uint32_t*>(&view_->sequence);
      MemoryBarrier();
      std::memcpy(&out, view_, sizeof(out));
      MemoryBarrier();
      const uint32_t after = *reinterpret_cast<volatile const uint32_t*>(&view_->sequence);
      copied = !(before & 1) && before == after;
    }
    // No clean copy in eight tries (the writer preempted mid-write, or killed mid-write and its sequence left odd):
    // the last good copy stands rather than the pad vanishing for a call (review 2026-11-29).
    if (copied) {
      last_good_ = out;
      have_good_ = true;
    } else if (have_good_) {
      out = last_good_;
    } else {
      return false;
    }
    // The time read after the copy: a heartbeat written after an earlier read would make `now - heartbeat` wrap round.
    const uint64_t after_copy = GetTickCount64();
    const bool fresh = out.heartbeat_ms >= after_copy || after_copy - out.heartbeat_ms < kStaleMs;
    const bool connected = out.magic == kNetworkPadMagic && out.version == kNetworkPadVersion && out.connected == 1 &&
                           fresh;
    if (connected != was_connected_) {
      was_connected_ = connected;
      REXLOG_INFO("Network pad: {}", connected ? "a co-op guest's pad is connected"
                                               : "the co-op guest's pad is gone");
    }
    return connected;
  }

  std::mutex mutex_;
  HANDLE mapping_ = nullptr;
  NetworkPadBlock* view_ = nullptr;
  uint64_t last_try_ms_ = 0;
  NetworkPadBlock last_good_{};  // the last clean copy (Read)
  bool have_good_ = false;
  bool was_connected_ = false;
  uint32_t keys_down_ = 0;  // GetDeviceKeystroke's last reported state
};

#endif

}  // namespace

std::unique_ptr<rex::input::InputDriver> CreateNetworkPadDriver() {
#if REX_PLATFORM_WIN32
  if (!REXCVAR_GET(coop_network_pad)) return nullptr;
  return std::make_unique<NetworkPadDriver>();
#else
  return nullptr;
#endif
}

}  // namespace skylanders
