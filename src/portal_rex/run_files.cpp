#include "portal_rex/run_files.h"

#include <fstream>
#include <iterator>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/whole_file.h"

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
  // Whole or not at all: a cut-off file would lose every Skylander freed in all six games.
  std::string why;
  if (portal::WriteWholeFile(path, text, &why)) return true;
  REXLOG_WARN("Run: could not write {} next to the figures ({})", path.filename().string(), why);
  return false;
}

std::filesystem::path CopyOf(const std::filesystem::path& path) { return std::filesystem::path(path) += ".bak"; }

}  // namespace skylanders::run
