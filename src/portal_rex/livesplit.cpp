#include "portal_rex/livesplit.h"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "dev/where.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32")
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

REXCVAR_DEFINE_BOOL(livesplit, false, "General",
                    "Tells LiveSplit's TCP server on this PC when a level loads (game time without the loads)");
REXCVAR_DEFINE_INT32(livesplit_port, 16834, "General",
                     "The port of LiveSplit's TCP server (LiveSplit: Control > Start TCP Server)");
REXCVAR_DEFINE_BOOL(livesplit_split_levels, false, "General",
                    "With livesplit: also a split each time a new level has its player");

namespace skylanders {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
void CloseSocket(Socket s) { closesocket(s); }
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
void CloseSocket(Socket s) { close(s); }
#endif

// One connection to LiveSplit's server on 127.0.0.1. Commands are lines ending in "\r\n".
class Server {
 public:
  ~Server() { Close(); }
  bool connected() const { return socket_ != kNoSocket; }

  bool Connect(int port) {
    Close();
    const Socket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kNoSocket) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this PC only
    if (::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
      CloseSocket(s);
      return false;
    }
    socket_ = s;
    return true;
  }

  bool Send(const char* command) {
    if (!connected()) return false;
    const std::string line = std::string(command) + "\r\n";
#ifdef _WIN32
    const int sent = ::send(socket_, line.data(), static_cast<int>(line.size()), 0);
#else
    const ssize_t sent = ::send(socket_, line.data(), line.size(), MSG_NOSIGNAL);  // no SIGPIPE when LiveSplit quits
#endif
    if (sent != static_cast<decltype(sent)>(line.size())) {
      Close();
      return false;
    }
    return true;
  }

  void Close() {
    if (socket_ != kNoSocket) CloseSocket(socket_);
    socket_ = kNoSocket;
  }

 private:
  Socket socket_ = kNoSocket;
};

void Run() {
#ifdef _WIN32
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    REXLOG_WARN("LiveSplit: Windows sockets didn't start; LiveSplit stays off");
    return;
  }
#endif
  Server server;
  bool was_on = false;
  bool loading = true;   // what LiveSplit was told last: game time paused (true) or running
  std::string split_at;  // the last level that had its player (a split comes when another one does)
  auto next_try = std::chrono::steady_clock::now();
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const bool on = REXCVAR_GET(livesplit);
    if (!on) {
      if (was_on) REXLOG_INFO("LiveSplit: off");
      was_on = false;
      server.Close();
      continue;
    }
    if (!server.connected()) {
      const auto now = std::chrono::steady_clock::now();
      if (now < next_try) continue;
      next_try = now + std::chrono::seconds(2);  // LiveSplit's server may not be started yet: try now and then
      const int port = REXCVAR_GET(livesplit_port);
      if (!server.Connect(port)) {
        if (!was_on) REXLOG_INFO("LiveSplit: waiting for its TCP server on port {} (Control > Start TCP Server)", port);
        was_on = true;
        continue;
      }
      was_on = true;
      REXLOG_INFO("LiveSplit: connected on port {}", port);
      // Tell it where things stand now; a game that is in a level keeps running game time.
      const std::string level = dev::CurrentLevel();
      loading = level.empty() || !dev::LevelReady(level);
      server.Send(loading ? "pausegametime" : "unpausegametime");
      split_at = loading ? std::string() : level;
      continue;
    }
    // A load is a level change: from the moment the level's name moves on (in Swap Force, SuperChargers and
    // Imaginators the new level archive, while the old level's player is still reported: dev/where.h) until the new
    // level has its player (LevelReady). Not a player gone in the same level: a figure taken off the portal (the
    // "put a Skylander on" screen) is part of the run, not a load.
    const std::string level = dev::CurrentLevel();
    if (!loading && !level.empty() && level != split_at) {
      server.Send("pausegametime");
      loading = true;
    } else if (loading && !level.empty() && dev::LevelReady(level)) {
      server.Send("unpausegametime");
      if (REXCVAR_GET(livesplit_split_levels) && !split_at.empty() && level != split_at) server.Send("split");
      split_at = level;
      loading = false;
    }
  }
}

}  // namespace

void StartLiveSplit() {
  static bool started = false;
  if (started) return;
  started = true;
  std::thread(Run).detach();
}

Setting LiveSplitSetting() {
  return {"livesplit", "LiveSplit load removal", "LiveSplit ohne Ladezeiten",
          "For speedruns: tells LiveSplit on this PC when a level loads, so its Game Time leaves the loads out. In "
          "LiveSplit: Control > Start TCP Server, and compare against Game Time. Nothing goes anywhere else.",
          "F\xC3\xBCr Speedruns: sagt LiveSplit auf diesem PC, wann ein Level l\xC3\xA4" "dt, damit seine Spielzeit "
          "die Ladezeiten ausl\xC3\xA4sst. In LiveSplit: Control > Start TCP Server, und mit Game Time vergleichen. "
          "Sonst geht nichts irgendwohin."};
}

Setting LiveSplitSplitLevelsSetting() {
  return {"livesplit_split_levels", "LiveSplit: split per level", "LiveSplit: Split pro Level",
          "With LiveSplit load removal: also a split each time a new level has its player.",
          "Mit LiveSplit ohne Ladezeiten: dazu ein Split, sobald ein neues Level seinen Spieler hat."};
}

}  // namespace skylanders
