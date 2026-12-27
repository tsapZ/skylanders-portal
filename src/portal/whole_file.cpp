#include "portal/whole_file.h"

#include <chrono>
#include <cstdio>
#include <system_error>
#include <thread>

#include "portal/flush_to_disk.h"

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
#ifdef _WIN32
    std::FILE* out = _wfopen(temp.c_str(), L"wb");
#else
    std::FILE* out = std::fopen(temp.c_str(), "wb");
#endif
    bool written = out && std::fwrite(text.data(), 1, text.size(), out) == text.size() && FlushToDisk(out);
    if (out && std::fclose(out) != 0) written = false;
    if (!written) {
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
