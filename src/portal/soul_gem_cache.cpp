#include "portal/soul_gem_cache.h"

#include "portal/slot_saves.h"

namespace skylanders::portal {
namespace {

std::string_view Trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

// A name as the file can hold it: no separator, no line break.
std::string Clean(std::string_view s) {
  std::string out(Trim(s));
  for (char& c : out) {
    if (c == ';' || c == '\n' || c == '\r') c = ' ';
  }
  return out;
}

std::string Joined(const std::vector<std::string>& names) {
  std::string out;
  for (const std::string& name : names) {
    const std::string clean = Clean(name);
    if (clean.empty()) continue;
    if (!out.empty()) out += "; ";
    out += clean;
  }
  return out;
}

std::vector<std::string> Split(std::string_view list) {
  std::vector<std::string> out;
  while (!list.empty()) {
    const size_t end = list.find(';');
    const std::string_view name = Trim(list.substr(0, end));
    if (!name.empty()) out.emplace_back(name);
    if (end == std::string_view::npos) break;
    list.remove_prefix(end + 1);
  }
  return out;
}

}  // namespace

std::string SoulGemCacheText(const SoulGemCache& cache) {
  std::string out =
      "# The Soul Gems in this game's slot saves, for Core of Light (written by the game when it reads a save).\n"
      "# all: the game's Soul Gem Skylanders; slot <folder>: the ones that slot has found (A|B: one of the two).\n";
  out += "all = " + Joined(cache.all) + "\n";
  for (const SoulGemSlot& slot : cache.slots) {
    std::string label = Clean(slot.label);
    for (char& c : label) {
      if (c == '=') c = '-';
    }
    if (label.empty()) continue;
    out += "slot " + label + " = " + Joined(slot.gems) + "\n";
  }
  return out;
}

SoulGemCache ParseSoulGemCache(std::string_view text) {
  SoulGemCache cache;
  while (!text.empty()) {
    const size_t end = text.find('\n');
    const std::string_view line = Trim(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (line.empty() || line.front() == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string_view::npos) continue;
    const std::string_view key = Trim(line.substr(0, eq)), value = line.substr(eq + 1);
    if (key == "all") {
      cache.all = Split(value);
    } else if (key.size() > 5 && key.substr(0, 5) == "slot ") {
      const std::string_view label = Trim(key.substr(5));
      // Imaginators' photos, which builds before 2026-12-24 took for slots.
      if (label.empty() || IsPhotoFolder(label)) continue;
      cache.slots.push_back({std::string(label), Split(value)});
    }
  }
  return cache;
}

}  // namespace skylanders::portal
