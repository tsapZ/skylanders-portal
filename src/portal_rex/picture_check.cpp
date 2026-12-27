#include "portal_rex/picture_check.h"

#include <atomic>
#include <chrono>
#include <fstream>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#if __has_include(<rex/graphics/util/refresh_test.h>)  // an SDK from before it: no check
#include <rex/graphics/util/refresh_test.h>
#define SKYLANDERS_REFRESH_TEST 1
#endif
#include <rex/logging.h>

#include "portal/picture_grid.h"
#include "portal_rex/png_file.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/settings_schema.h"

namespace skylanders {
namespace {

using Clock = std::chrono::steady_clock;

std::atomic<bool> g_stop{false};     // the game closes
std::atomic<int> g_under_way{0};
std::thread g_thread;  // the last check's. UI thread

class Check final : public PictureCheck {
 public:
  Check(std::filesystem::path note, portal::PictureGrid first, bool keep_picture)
      : picture_(std::move(note)), before1_(std::move(first)), keep_picture_(keep_picture) {
    picture_ += "-reloaded.png";
  }

  std::string LinesOrLater(const std::filesystem::path& later, std::string heading) override {
    std::lock_guard lock(mutex_);
    if (!lines_) later_.emplace_back(later, std::move(heading));
    return lines_.value_or(std::string());
  }

  void CopyPictureTo(const std::filesystem::path& file) override {
    std::lock_guard lock(mutex_);
    if (state_ == State::kPacked) {
      Copy(file);
    } else if (state_ == State::kRunning) {
      copies_.push_back(file);
    }
  }

  void Drop() override {
    std::lock_guard lock(mutex_);
    dropped_.store(true);
    later_.clear();
    copies_.clear();
    std::error_code ec;
    if (state_ == State::kPacked) std::filesystem::remove(picture_, ec);
  }

  void Finish(std::string lines) {
    std::lock_guard lock(mutex_);
    for (const auto& [file, heading] : later_) {
      std::ofstream out(file, std::ios::binary | std::ios::app);
      out << heading << lines;
    }
    later_.clear();
    lines_ = std::move(lines);
  }

  // On a thread of its own.
  void Run() {
    int width = 0, height = 0;
    std::vector<uint8_t> after;
    bool found = false;
    std::string lines = Look(width, height, after, found);
    if (!lines.empty()) REXLOG_INFO("Picture check: {}", lines.substr(0, lines.find('\n')));
    Finish(std::move(lines));
    const bool packed = !after.empty() && (found || keep_picture_) && !Stopped() && WritePng(picture_, width, height, after.data());
    std::lock_guard lock(mutex_);
    state_ = packed ? State::kPacked : State::kNone;
    std::error_code ec;
    if (packed && dropped_.load()) std::filesystem::remove(picture_, ec);
    for (const std::filesystem::path& file : copies_) {
      if (packed) Copy(file);
    }
    copies_.clear();
  }

  void SkipPicture() { state_ = State::kNone; }

 private:
  enum class State { kRunning, kPacked, kNone };

  bool Stopped() const { return dropped_.load() || g_stop.load(); }

  void Copy(const std::filesystem::path& file) {
    std::error_code ec;
    std::filesystem::copy_file(picture_, file, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) REXLOG_WARN("Problem report: the picture after the reload could not be put next to it ({})", ec.message());
  }

  template <typename Done>
  bool Wait(std::chrono::seconds limit, const Done& done) const {
    const Clock::time_point until = Clock::now() + limit;
    while (!done()) {
      if (Stopped() || Clock::now() >= until) return false;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
  }

#if defined(SKYLANDERS_REFRESH_TEST)
  bool WaitFrames(uint64_t count) const {
    const uint64_t until = rex::graphics::GpuRefreshFrames() + count;
    return Wait(std::chrono::seconds(3), [&] { return rex::graphics::GpuRefreshFrames() >= until; });
  }

  bool Ask(rex::graphics::GpuRefresh what, std::chrono::seconds limit, std::string& text) const {
    const uint32_t request = rex::graphics::RequestGpuRefresh(what);
    return Wait(limit, [&] { return rex::graphics::GpuRefreshDone(request, text); });
  }

  portal::PictureGrid Grid() const {
    int width = 0, height = 0;
    std::vector<uint8_t> picture;
    if (!CaptureGamePicture(width, height, picture)) return {};
    return portal::ShrinkPicture(width, height, picture);
  }

  // The report's lines, and the picture after the loading. `found`: something was old or looks different.
  std::string Look(int& width, int& height, std::vector<uint8_t>& after, bool& found) {
    using rex::graphics::GpuRefresh;
    constexpr uint64_t kApart = 10;  // frames between the pictures of a pair
    std::string lines, text;
    // The frame right after the picture, the same one as the draw list's.
    if (!Ask(GpuRefresh::kCount, std::chrono::seconds(3), text)) return "Picture check: the game drew nothing new\n";
    lines += text;
    if (!WaitFrames(kApart)) return lines + "Picture check: the game drew nothing new\n";
    const portal::PictureGrid before2 = Grid();
    if (!Ask(GpuRefresh::kCompareAndReload, std::chrono::seconds(20), text)) return lines + "Picture check: not finished in time\n";
    if (text.empty()) return lines + "Picture check: something else had the picture loaded again in between\n";
    lines += text;
    found = text.find("\n  ") != std::string::npos;  // a line for each old thing
    if (text.find("can't do it yet") != std::string::npos) return lines;
    // The SDK waited until the new data is in the picture.
    if (!CaptureGamePicture(width, height, after)) after.clear();
    const portal::PictureGrid after1 = portal::ShrinkPicture(width, height, after);
    if (!WaitFrames(kApart)) return lines + "Picture check: the game drew nothing new after the reload\n";
    const portal::PictureChange change = portal::ComparePictures(before1_, before2, after1, Grid());
    found |= change.changed > 0;
    return lines + portal::PictureChangeText(change);
  }
#else
  std::string Look(int&, int&, std::vector<uint8_t>&, bool&) { return {}; }
#endif

  std::filesystem::path picture_;
  const portal::PictureGrid before1_;
  const bool keep_picture_;
  std::atomic<bool> dropped_{false};
  std::mutex mutex_;  // guards the rest
  State state_ = State::kRunning;
  std::optional<std::string> lines_;
  std::vector<std::pair<std::filesystem::path, std::string>> later_;
  std::vector<std::filesystem::path> copies_;
};

}  // namespace

std::shared_ptr<PictureCheck> PictureCheck::Start(const std::filesystem::path& note, int width, int height,
                                                  const std::vector<uint8_t>& first, bool keep_picture) {
  auto check = std::make_shared<Check>(note, portal::ShrinkPicture(width, height, first), keep_picture);
  if (g_under_way.load() > 0) {
    check->SkipPicture();
    check->Finish("Picture check: left out, the one of the note before was still running\n");
    return check;
  }
  if (g_thread.joinable()) g_thread.join();  // over, but for its last line
  g_under_way.fetch_add(1);
  g_thread = std::thread([check] {
    check->Run();
    g_under_way.fetch_sub(1);
  });
  return check;
}

bool PictureCheckUnderWay() { return g_under_way.load() > 0; }

void ShutdownPictureCheck() {
  g_stop.store(true);
  if (g_thread.joinable()) g_thread.join();
}

bool CanReloadPicture() {
#if defined(SKYLANDERS_REFRESH_TEST)
  return !VulkanRenderer();  // the SDK has it for Direct3D 12 only so far
#else
  return false;
#endif
}

void ReloadPicture() {
#if defined(SKYLANDERS_REFRESH_TEST)
  rex::graphics::RequestGpuRefresh(rex::graphics::GpuRefresh::kReload);
  REXLOG_INFO("Picture reloaded by the player");
  PostPortalToast("Picture reloaded.", "Bild neu geladen.");
#endif
}

}  // namespace skylanders
