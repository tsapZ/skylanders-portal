#include "portal_rex/run_files.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <system_error>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DECLARE(std::string, portal_figures_dir);

namespace skylanders::run {

std::filesystem::path ProfileFile(std::string_view name) {
  const std::string dir = REXCVAR_GET(portal_figures_dir);
  if (dir.empty()) return {};
  return std::filesystem::path(std::u8string(dir.begin(), dir.end())) / name;
}

std::optional<std::string> ReadAll(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) return std::nullopt;
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool Replace(const std::filesystem::path& path, const std::string& text) {
  std::error_code ec;
  const std::filesystem::path temp = std::filesystem::path(path) += ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << text;
    // Checked after the close: a full disk shows only when the buffer goes out, and a cut-off file
    // renamed over the run would lose every Skylander freed in all six games.
    out.close();
    if (!out) {
      REXLOG_WARN("Run: could not write {} next to the figures", path.filename().string());
      std::filesystem::remove(temp, ec);
      return false;
    }
  }
  // A virus scan or another program may hold the file for a moment: three tries.
  for (int attempt = 0; attempt < 3; ++attempt) {
    std::filesystem::rename(temp, path, ec);
    if (!ec) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  REXLOG_WARN("Run: could not keep {} ({})", path.filename().string(), ec.message());
  return false;
}

std::filesystem::path CopyOf(const std::filesystem::path& path) { return std::filesystem::path(path) += ".bak"; }

}  // namespace skylanders::run
