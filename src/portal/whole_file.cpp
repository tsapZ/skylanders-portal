#include "portal/whole_file.h"

#include <chrono>
#include <fstream>
#include <system_error>
#include <thread>

namespace skylanders::portal {

bool WriteWholeFile(const std::filesystem::path& path, const std::string& text, std::string* why, int tries) {
  std::error_code ec;
  // Through a link, as writing in place did: the settings can be linked into a synced folder.
  std::filesystem::path target = path;
  if (std::filesystem::is_symlink(path, ec)) {
    if (const auto real = std::filesystem::weakly_canonical(path, ec); !ec) target = real;
  }
  const std::filesystem::path temp = std::filesystem::path(target) += ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();  // checked after it: a full disk shows only when the buffer goes out
    if (!out) {
      if (why) *why = "can't write next to it";
      std::filesystem::remove(temp, ec);
      return false;
    }
  }
  // A virus scan or another program may hold the file for a moment.
  for (int attempt = 0;; ++attempt) {
    std::filesystem::rename(temp, target, ec);
    if (!ec) return true;
    if (attempt + 1 >= tries) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  if (why) *why = ec.message();
  std::filesystem::remove(temp, ec);
  return false;
}

}  // namespace skylanders::portal
