#include "portal/zip_file.h"

#include <algorithm>
#include <array>
#include <utility>

namespace skylanders::portal {
namespace {

constexpr size_t kLocalHeader = 30, kDirectoryEntry = 46, kEnd = 22;
constexpr size_t kMost = 0x7FFFFFFF;  // far below what needs ZIP64

constexpr std::array<uint32_t, 256> kCrcTable = [] {
  std::array<uint32_t, 256> table{};
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t value = i;
    for (int bit = 0; bit < 8; ++bit) value = (value >> 1) ^ ((value & 1) ? 0xEDB88320u : 0);
    table[i] = value;
  }
  return table;
}();

uint32_t Crc32(std::string_view data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (const char c : data) crc = (crc >> 8) ^ kCrcTable[(crc ^ uint8_t(c)) & 0xFF];
  return ~crc;
}

void Put16(std::string& out, uint32_t value) {
  out += char(value & 0xFF);
  out += char((value >> 8) & 0xFF);
}

void Put32(std::string& out, uint32_t value) {
  Put16(out, value & 0xFFFF);
  Put16(out, value >> 16);
}

bool GoodName(std::string_view name) {
  if (name.empty() || name.size() > 200 || name.front() == '/' || name.back() == '/') return false;
  if (name.find_first_of(":\\") != std::string_view::npos) return false;
  for (size_t at = 0; at <= name.size();) {
    const size_t end = std::min(name.find('/', at), name.size());
    const std::string_view part = name.substr(at, end - at);
    if (part.empty() || part == "." || part == "..") return false;
    at = end + 1;
  }
  return true;
}

}  // namespace

ZipFile::ZipFile(const std::tm& when)
    : date_(uint32_t(std::clamp(when.tm_year - 80, 0, 127) << 9 | (when.tm_mon + 1) << 5 | when.tm_mday)),
      time_(uint32_t(when.tm_hour << 11 | when.tm_min << 5 | when.tm_sec / 2)) {}

bool ZipFile::Add(std::string_view name, std::string_view data) {
  if (!GoodName(name) || std::find(names_.begin(), names_.end(), name) != names_.end()) return false;
  if (names_.size() >= 0xFFFF || data.size() > kMost || SizeWith(name, data.size()) > kMost) return false;
  const uint32_t offset = uint32_t(bytes_.size()), crc = Crc32(data), size = uint32_t(data.size());

  // What both headers have, from "version needed" to the length of the extra field.
  std::string shared;
  Put16(shared, 20);      // version needed: 2.0
  Put16(shared, 0x0800);  // the name is UTF-8
  Put16(shared, 0);       // stored
  Put16(shared, time_);
  Put16(shared, date_);
  Put32(shared, crc);
  Put32(shared, size);
  Put32(shared, size);
  Put16(shared, uint32_t(name.size()));
  Put16(shared, 0);

  Put32(bytes_, 0x04034B50);
  bytes_ += shared;
  bytes_ += name;
  bytes_ += data;

  Put32(directory_, 0x02014B50);
  Put16(directory_, 20);  // made by: 2.0
  directory_ += shared;
  Put16(directory_, 0);  // comment
  Put16(directory_, 0);  // disk
  Put16(directory_, 0);  // internal attributes
  Put32(directory_, 0);  // external attributes
  Put32(directory_, offset);
  directory_ += name;
  names_.emplace_back(name);
  return true;
}

size_t ZipFile::SizeWith(std::string_view name, size_t size) const {
  return bytes_.size() + kLocalHeader + name.size() + size + directory_.size() + kDirectoryEntry + name.size() + kEnd;
}

std::string ZipFile::Finish() && {
  const size_t begin = bytes_.size(), size = directory_.size();
  std::string out = std::move(bytes_);
  out += directory_;
  Put32(out, 0x06054B50);
  Put16(out, 0);  // this disk
  Put16(out, 0);  // the list's disk
  Put16(out, uint32_t(names_.size()));
  Put16(out, uint32_t(names_.size()));
  Put32(out, uint32_t(size));
  Put32(out, uint32_t(begin));
  Put16(out, 0);  // comment
  return out;
}

}  // namespace skylanders::portal
