// The network pad (network_pad.h): the co-op add-on's shared blocks read as more controllers, one per guest slot.

#include "portal_rex/network_pad.h"
#include "portal_rex/portal_menu_input.h"

#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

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

std::atomic<bool> g_addon_seen{false};  // NetworkPadAddonSeen
// Guest slots (bits) whose guest is there, and whose guest was there and is gone: for the input layer and the menus,
// which must not wait for the driver.
std::atomic<uint32_t> g_here_slots{0}, g_gone_slots{0};

#if REX_PLATFORM_WIN32

using rex::input::DeviceId;
using rex::X_RESULT;
using rex::X_STATUS;

// One device per slot. Slot 0 keeps the first version's id ("NPAD"); "NPA2" and "NPA3" for the others.
constexpr std::array<DeviceId, kNetworkPadSlots> kSlotDevices = {static_cast<DeviceId>(kNetworkPadDeviceIds[0]),
                                                                  static_cast<DeviceId>(kNetworkPadDeviceIds[1]),
                                                                  static_cast<DeviceId>(kNetworkPadDeviceIds[2])};
// How often a missing block is looked for again: OpenFileMappingW is a kernel call on the game's input path, so not
// often (review 2026-11-29); a guest connecting waits at most this long to show up. Three slots: three calls per 2 s
// while no add-on runs.
constexpr uint64_t kRetryMs = 2000;

// "Network pad" for slot 0 (the first version's log lines, which tests look for), "Network pad 2" / "3" for the others.
std::string SlotName(int slot) { return slot == 0 ? "Network pad" : "Network pad " + std::to_string(slot + 1); }

class NetworkPadDriver final : public rex::input::InputDriver {
 public:
  NetworkPadDriver() : InputDriver(nullptr, 0) {
    std::lock_guard lock(DriverMutex());
    Driver() = this;
  }
  ~NetworkPadDriver() override {
    {
      std::lock_guard lock(DriverMutex());
      if (Driver() == this) Driver() = nullptr;
    }
    for (Slot& s : slots_) {
      if (s.view) UnmapViewOfFile(s.view);
      if (s.mapping) CloseHandle(s.mapping);
    }
  }

  // The driver of this process, for LeaveForGoneGuest and EndGuestLeave; under DriverMutex.
  static std::mutex& DriverMutex() {
    static std::mutex mutex;
    return mutex;
  }
  static NetworkPadDriver*& Driver() {
    static NetworkPadDriver* driver = nullptr;
    return driver;
  }

  // LeaveForGoneGuest for the slots that play as the player the game asks.
  bool Ask(uint32_t slots, uint16_t button) {
    std::lock_guard lock(mutex_);
    const bool nobody = guests_.Ask(slots, button, GetTickCount64());
    if (nobody) SayLeaving();
    return nobody;
  }
  void EndAsk() {
    std::lock_guard lock(mutex_);
    guests_.EndAsk();
  }

  X_STATUS Setup() override {
    for (int i = 0; i < kNetworkPadSlots; ++i) {
      // A guest plays as player 2, 3 or 4 by slot (the host's own controller is player 1). Without this the first
      // guest's pad counted as the first real controller: player 1, and its first press took player 1 over
      // (FirstPadIsPlayerOne), so a second figure stayed "without a player" (2026-11-29 test). The player menu can
      // still move it.
      menu_input::SetDevicePlayer(kSlotDevices[i], NetworkPadSlotPlayer(i));
      // Mute outside play (portal_menu_input.cpp GuestMuted): a guest pressing at the title became player 1. Its
      // home (the player menu's "back to its slot") is its slot's player.
      menu_input::SetDeviceGuest(kSlotDevices[i], NetworkPadSlotPlayer(i));
    }
    return X_STATUS_SUCCESS;
  }

  void EnumerateDevices(std::vector<rex::input::DeviceInfo>& out) override {
    for (int i = 0; i < kNetworkPadSlots; ++i) {
      NetworkPadBlock block;
      if (!Read(i, block)) continue;
      rex::input::DeviceInfo info;
      info.id = kSlotDevices[i];
      // It plays like an Xbox 360 pad (the guest's XInput pad), so the menus draw that pad for it.
      info.name = i == 0 ? "Network pad (co-op guest, Xbox 360 pad)"
                         : SlotName(i) + " (co-op guest " + std::to_string(i + 1) + ", Xbox 360 pad)";
      // Not one of this PC's controllers: it takes no connection slot (the SDK gives ordinals to physical devices
      // only), so the host's own controllers keep their players by connection order with guests coming and going
      // (a guest took the lowest free slot, and the host's next controller came after it: player 3 instead of 2).
      // Its player comes from SetDevicePlayer below anyway. The host's Nintendo layout isn't put on the guest's pad,
      // and the remapper twin check (portal_menu_input.cpp) doesn't count it as an Xbox pad.
      info.synthetic = true;
      out.push_back(info);
    }
  }

  X_RESULT GetDeviceState(DeviceId id, rex::input::X_INPUT_STATE* out_state) override {
    const int slot = SlotOf(id);
    if (slot < 0) return X_ERROR_DEVICE_NOT_CONNECTED;
    NetworkPadBlock block;
    if (!Read(slot, block)) return X_ERROR_DEVICE_NOT_CONNECTED;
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
    if (SlotOf(id) < 0) return X_ERROR_DEVICE_NOT_CONNECTED;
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

  // The game's rumble into the slot's block, for the add-on to send to that guest.
  X_RESULT SetDeviceVibration(DeviceId id, rex::input::X_INPUT_VIBRATION* vibration) override {
    const int slot = SlotOf(id);
    if (slot < 0) return X_ERROR_DEVICE_NOT_CONNECTED;
    std::lock_guard lock(mutex_);
    NetworkPadBlock* view = slots_[slot].view;
    if (!view || !vibration) return X_ERROR_SUCCESS;
    view->rumble_left = vibration->left_motor_speed;
    view->rumble_right = vibration->right_motor_speed;
    MemoryBarrier();
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(&view->rumble_sequence));
    return X_ERROR_SUCCESS;
  }

  // Key events from the pad's state, one down or up event per call for each button that changed
  // (as the input script's driver makes them): screens that read XInputGetKeystroke see the guest.
  X_RESULT GetDeviceKeystroke(DeviceId id, uint32_t,
                              rex::input::X_INPUT_KEYSTROKE* out_keystroke) override {
    const int slot = SlotOf(id);
    if (slot < 0) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (!out_keystroke) return X_ERROR_BAD_ARGUMENTS;
    NetworkPadBlock block;
    if (!Read(slot, block)) return X_ERROR_DEVICE_NOT_CONNECTED;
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
    uint32_t& keys_down = slots_[slot].keys_down;
    const uint32_t changed = now ^ keys_down;
    for (const Key& k : kKeys) {
      const uint32_t mask = 1u << k.bit;
      if (!(changed & mask)) continue;
      keys_down ^= mask;
      std::memset(out_keystroke, 0, sizeof(*out_keystroke));
      out_keystroke->virtual_key = uint16_t(k.vk);
      out_keystroke->flags = (now & mask) ? rex::input::X_INPUT_KEYSTROKE_KEYDOWN
                                          : rex::input::X_INPUT_KEYSTROKE_KEYUP;
      return X_ERROR_SUCCESS;
    }
    return X_ERROR_EMPTY;
  }

  static int SlotOf(DeviceId id) {
    for (int i = 0; i < kNetworkPadSlots; ++i) {
      if (kSlotDevices[i] == id) return i;
    }
    return -1;
  }

 private:
  struct Slot {
    HANDLE mapping = nullptr;
    NetworkPadBlock* view = nullptr;
    uint64_t last_try_ms = 0;
    NetworkPadBlock last_good{};  // the last clean copy (Read)
    bool have_good = false;
    uint32_t keys_down = 0;  // GetDeviceKeystroke's last reported state
  };

  static void SayLeaving() {
    REXLOG_INFO("Network pad: the game asks for the Skylander of a guest who is gone; leaving the game for it");
  }

  // A consistent copy of the slot's block while its guest is connected and the add-on writes, a pad with nothing held
  // once that guest is gone; false for a slot that never had one.
  bool Read(int slot, NetworkPadBlock& out) {
    std::lock_guard lock(mutex_);
    Slot& s = slots_[slot];
    const uint64_t now = GetTickCount64();
    if (!s.view) {
      if (now - s.last_try_ms < kRetryMs) return false;
      s.last_try_ms = now;
      s.mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kNetworkPadBlockNames[slot]);
      if (!s.mapping) return false;
      s.view = static_cast<NetworkPadBlock*>(
          MapViewOfFile(s.mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(NetworkPadBlock)));
      if (!s.view) {
        CloseHandle(s.mapping);
        s.mapping = nullptr;
        return false;
      }
      g_addon_seen = true;
      REXLOG_INFO("{}: the co-op add-on's block is there", SlotName(slot));
    }
    // The writer makes the sequence odd while it writes: copy until a copy fell between two writes.
    bool copied = false;
    for (int attempt = 0; attempt < 8 && !copied; ++attempt) {
      const uint32_t before = *reinterpret_cast<volatile const uint32_t*>(&s.view->sequence);
      MemoryBarrier();
      std::memcpy(&out, s.view, sizeof(out));
      MemoryBarrier();
      const uint32_t after = *reinterpret_cast<volatile const uint32_t*>(&s.view->sequence);
      copied = !(before & 1) && before == after;
    }
    // No clean copy in eight tries (the writer preempted mid-write, or killed mid-write and its sequence left odd):
    // the last good copy stands rather than the pad vanishing for a call (review 2026-11-29).
    if (copied) {
      s.last_good = out;
      s.have_good = true;
    } else if (s.have_good) {
      out = s.last_good;
    } else {
      return false;
    }
    // The time read after the copy (NetworkPadConnected says why).
    const uint64_t read_ms = GetTickCount64();
    const bool connected = NetworkPadConnected(out, read_ms);
    if (connected && NetworkPadQuiet(out, read_ms)) ReleaseNetworkPad(out);
    if (guests_.SetHere(slot, connected, read_ms)) {
      const uint32_t bit = 1u << slot;
      if (connected) {
        g_gone_slots &= ~bit;
        g_here_slots |= bit;
      } else {
        g_here_slots &= ~bit;
        g_gone_slots |= bit;
      }
      REXLOG_INFO("{}: {}", SlotName(slot),
                  connected ? "a co-op guest's pad is connected" : "the co-op guest's pad is gone");
      if (!connected && ((guests_.asked >> slot) & 1u) && guests_.NobodyAnswers()) SayLeaving();
    }
    if (guests_.Gone(slot)) {
      // A guest who is gone keeps a controller that does nothing. Without it the game stops for everybody: "Please
      // reconnect controller 2", until it is back (lobby test r6, 2026-12-17; the game's player 2 had been sent home).
      // So a guest whose line drops holds nobody up either, and one who comes back plays on with it.
      ReleaseNetworkPad(out);
      if (guests_.asked) {
        out.buttons = guests_.Buttons(slot, read_ms);
        out.sequence = uint32_t(read_ms);  // the packet number: new at every change
      }
      return true;
    }
    return connected;
  }

  std::mutex mutex_;
  std::array<Slot, kNetworkPadSlots> slots_{};
  NetworkPadGuests guests_;
};

#endif

}  // namespace

bool NetworkPadAddonSeen() { return g_addon_seen; }

int CoopGuestsHere() {
  const uint32_t here = g_here_slots.load(std::memory_order_relaxed);
  int count = 0;
  for (int slot = 0; slot < kNetworkPadSlots; ++slot) count += int((here >> slot) & 1u);
  return count;
}

bool LeaveForGoneGuest(uint32_t user, uint16_t button) {
#if REX_PLATFORM_WIN32
  if (!g_addon_seen) return false;
  // Somebody at this PC plays as this player: the screen is theirs (the host's second controller, the keyboard).
  uint32_t slots = 0;
  if (!menu_input::LocalDeviceOfUser(user)) {
    for (int slot = 0; slot < kNetworkPadSlots; ++slot) {
      if (menu_input::UserOf(kSlotDevices[slot]) == user) slots |= 1u << slot;
    }
  }
  std::lock_guard lock(NetworkPadDriver::DriverMutex());
  NetworkPadDriver* driver = NetworkPadDriver::Driver();
  return driver && driver->Ask(slots, button);
#else
  (void)user;
  (void)button;
  return false;
#endif
}

void EndGuestLeave() {
#if REX_PLATFORM_WIN32
  std::lock_guard lock(NetworkPadDriver::DriverMutex());
  if (NetworkPadDriver* driver = NetworkPadDriver::Driver()) driver->EndAsk();
#endif
}

bool GuestPadGone(uint32_t device) {
  const uint32_t gone = g_gone_slots.load(std::memory_order_relaxed);
  if (!gone) return false;
  for (int slot = 0; slot < kNetworkPadSlots; ++slot) {
    if (kNetworkPadDeviceIds[slot] == device) return ((gone >> slot) & 1u) != 0;
  }
  return false;
}

bool CoopGuestGone(uint32_t user) {
  const uint32_t gone = g_gone_slots, here = g_here_slots;
  if (!gone) return false;
  bool was_theirs = false;
  for (int slot = 0; slot < kNetworkPadSlots; ++slot) {
    if (!(((gone | here) >> slot) & 1u)) continue;
    if (menu_input::UserOf(static_cast<rex::input::DeviceId>(kNetworkPadDeviceIds[slot])) != user) continue;
    if ((here >> slot) & 1u) return false;
    was_theirs = true;
  }
  return was_theirs && !menu_input::LocalDeviceOfUser(user);
}

std::unique_ptr<rex::input::InputDriver> CreateNetworkPadDriver() {
#if REX_PLATFORM_WIN32
  if (!REXCVAR_GET(coop_network_pad)) return nullptr;
  return std::make_unique<NetworkPadDriver>();
#else
  return nullptr;
#endif
}

}  // namespace skylanders
