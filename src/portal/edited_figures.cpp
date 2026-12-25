#include "portal/edited_figures.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <system_error>

namespace skylanders::portal {
namespace {

std::filesystem::path ListIn(const std::filesystem::path& figures_dir) { return figures_dir / "edited_figures.txt"; }

}  // namespace

bool EditsProgress(const FigureEdit& before, const FigureEdit& after) {
  FigureEdit looks = after;
  looks.hat = before.hat;
  looks.nickname = before.nickname;
  return !(looks == before);
}

std::string EditedFigureKey(const FigureData& data) {
  // The toy's number (0 to 3), its kind (0x10, 0x11) and its version (0x1C, 0x1D).
  if (std::all_of(data.begin(), data.begin() + 4, [](uint8_t b) { return b == 0; })) return {};
  char text[17];
  std::snprintf(text, sizeof(text), "%02X%02X%02X%02X%02X%02X%02X%02X", data[0], data[1], data[2], data[3], data[0x10],
                data[0x11], data[0x1C], data[0x1D]);
  return text;
}

std::set<std::string> ReadEditedFigures(const std::filesystem::path& figures_dir) {
  std::set<std::string> out;
  std::ifstream in(ListIn(figures_dir));
  for (std::string line; std::getline(in, line);) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.size() == 16 && line.find_first_not_of("0123456789ABCDEF") == std::string::npos) out.insert(line);
  }
  return out;
}

bool SetFigureEdited(const std::filesystem::path& figures_dir, const FigureData& data, bool edited) {
  const std::string key = EditedFigureKey(data);
  if (key.empty()) return false;
  std::set<std::string> list = ReadEditedFigures(figures_dir);
  if (edited == list.contains(key)) return true;
  if (edited) {
    list.insert(key);
  } else {
    list.erase(key);
  }
  // Whole or not at all: a game may read it at the same time.
  const std::filesystem::path file = ListIn(figures_dir);
  std::filesystem::path next = file;
  next += ".new";
  std::error_code ec;
  {
    std::ofstream out(next, std::ios::trunc);
    for (const std::string& line : list) out << line << '\n';
    out.close();
    if (out.fail()) {
      std::filesystem::remove(next, ec);
      return false;
    }
  }
  std::filesystem::rename(next, file, ec);
  if (!ec) return true;
  std::error_code ignored;
  std::filesystem::remove(next, ignored);
  return false;
}

}  // namespace skylanders::portal
