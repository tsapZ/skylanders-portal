#include "portal/guest_marks.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>

#include "portal/menu_favourites.h"

namespace skylanders::portal {

namespace {

// As network_figures.cpp: the counters are atomics, what is between them plain copies ordered by them.
uint32_t Load(uint32_t& field) { return std::atomic_ref<uint32_t>(field).load(std::memory_order_acquire); }

// Whole UTF-8 as far as a screen or a file cares: every lead byte with as many bytes behind it as it says.
bool IsUtf8(std::string_view text) {
  for (size_t i = 0; i < text.size();) {
    const auto c = static_cast<unsigned char>(text[i]);
    const size_t more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
    if (more == 9 || i + more >= text.size()) return false;
    for (size_t k = 1; k <= more; ++k) {
      if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) return false;
    }
    i += more + 1;
  }
  return true;
}

// The same figure in both: a half of a Swapper counts, as in the portal menu's recent list.
bool Shares(const GuestMarkEntry& a, const GuestMarkEntry& b) {
  for (const int16_t x : a.figures) {
    for (const int16_t y : b.figures) {
      if (x >= 0 && x == y) return true;
    }
  }
  return false;
}

// A whole entry of a list with `figures` figures: the first one there, the second one there or none, not twice the same.
bool Fits(const GuestMarkEntry& entry, size_t figures) {
  const auto listed = [&](int16_t at) { return at >= 0 && size_t(at) < figures; };
  return listed(entry.figures[0]) && (entry.figures[1] == -1 || (listed(entry.figures[1]) && entry.figures[1] != entry.figures[0]));
}

std::vector<std::string> ReadLines(const char (*lines)[kGuestMarkText], size_t count, bool versions) {
  std::vector<std::string> out;
  for (size_t i = 0; i < std::min(count, kGuestMarkLines); ++i) {
    const std::string_view line(lines[i], size_t(std::find(lines[i], lines[i] + kGuestMarkText, '\0') - lines[i]));
    if (IsGuestMarkText(line, versions)) out.emplace_back(line);
  }
  return out;
}

std::vector<GuestMarkEntry> ReadEntries(const GuestMarkEntry* entries, size_t count, size_t figures) {
  std::vector<GuestMarkEntry> out;
  for (size_t i = 0; i < count; ++i) {
    if (Fits(entries[i], figures) && std::find(out.begin(), out.end(), entries[i]) == out.end()) out.push_back(entries[i]);
  }
  return out;
}

}  // namespace

bool IsGuestMarkText(std::string_view text, bool version) {
  if (text.empty() || text.size() >= kGuestMarkText || !IsUtf8(text)) return false;
  size_t tabs = 0;
  for (const char c : text) {
    if (c == '\t') {
      ++tabs;
    } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F || c == '/' || c == '\\' || c == ':') {
      return false;
    }
  }
  return version ? tabs == 1 && text.front() != '\t' && text.back() != '\t' : tabs == 0;
}

bool ChangeGuestMarks(GuestMarks& marks, const GuestMarkChange& change) {
  const bool named = change.kind <= GuestMarkKind::kVersion;
  if (named ? !IsGuestMarkText(change.text, change.kind == GuestMarkKind::kVersion) : !Fits(change.figures, SIZE_MAX)) return false;
  switch (change.kind) {
    case GuestMarkKind::kFavourite:
      if (HasFavourite(marks.favourites, change.text) || marks.favourites.size() >= kGuestMarkLines) return false;
      marks.favourites.push_back(change.text);
      return true;
    case GuestMarkKind::kNoFavourite:
      return std::erase(marks.favourites, change.text) > 0;
    case GuestMarkKind::kVersion: {
      const size_t tab = change.text.find('\t');
      const std::string character = change.text.substr(0, tab), version = change.text.substr(tab + 1);
      const std::string before = PickedVersion(marks.versions, character);
      if (before == version || (before.empty() && marks.versions.size() >= kGuestMarkLines)) return false;
      SetPickedVersion(marks.versions, character, version);
      return true;
    }
    case GuestMarkKind::kPlayed:
      if (!marks.recent.empty() && marks.recent.front() == change.figures) return false;
      std::erase_if(marks.recent, [&](const GuestMarkEntry& entry) { return Shares(entry, change.figures); });
      marks.recent.insert(marks.recent.begin(), change.figures);
      if (marks.recent.size() > kGuestRecent) marks.recent.resize(kGuestRecent);
      return true;
    case GuestMarkKind::kPinned:
      if (std::find(marks.pinned.begin(), marks.pinned.end(), change.figures) != marks.pinned.end() ||
          marks.pinned.size() >= kGuestPins) {
        return false;
      }
      marks.pinned.push_back(change.figures);
      return true;
    case GuestMarkKind::kNotPinned:
      return std::erase(marks.pinned, change.figures) > 0;
    case GuestMarkKind::kForget: {
      const size_t gone = std::erase(marks.pinned, change.figures) + std::erase(marks.recent, change.figures);
      return gone > 0;
    }
  }
  return false;
}

uint32_t GuestMarksGame(std::string_view game) {
  constexpr std::string_view kGames[] = {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers", "Imaginators"};
  const auto it = std::find(std::begin(kGames), std::end(kGames), game);
  return it == std::end(kGames) ? 0 : uint32_t(it - std::begin(kGames)) + 1;
}

void AskForGuestMarks(NetworkFiguresMarksBlock& block, uint32_t game) {
  std::atomic_ref<uint32_t>(block.game).store(game, std::memory_order_relaxed);
  std::atomic_ref<uint32_t>(block.asked).fetch_add(1, std::memory_order_release);
}

uint32_t GuestMarksSequence(NetworkFiguresMarksBlock& block) { return Load(block.marks_sequence); }

std::optional<GuestMarks> ReadGuestMarks(NetworkFiguresMarksBlock& block, uint32_t game, size_t figures) {
  const uint32_t before = Load(block.marks_sequence);
  if ((before & 1) || !game || Load(block.marks_game) != game) return std::nullopt;
  GuestMarks marks;
  marks.favourites = ReadLines(block.favourites, Load(block.favourite_count), false);
  marks.versions = ReadLines(block.versions, Load(block.version_count), true);
  marks.pinned = ReadEntries(block.pinned, std::min<size_t>(Load(block.pinned_count), kGuestPins), figures);
  marks.recent = ReadEntries(block.recent, std::min<size_t>(Load(block.recent_count), kGuestRecent), figures);
  for (int i = 0; i < kWheelSlots; ++i) {
    const GuestMarkEntry place = block.wheel[i];
    if (Fits(place, figures)) marks.wheel[size_t(i)] = place;
  }
  std::atomic_thread_fence(std::memory_order_acquire);
  if (Load(block.marks_sequence) != before) return std::nullopt;
  return marks;
}

void WriteGuestMarkChange(NetworkFiguresMarksBlock& block, const GuestMarkChange& change) {
  std::atomic_ref<uint32_t> sequence(block.change_sequence);
  NetworkMarkChange& out = block.changes[sequence.load(std::memory_order_relaxed) % kGuestChanges];
  out.kind = uint32_t(change.kind);
  out.figures = change.figures;
  std::memset(out.text, 0, sizeof out.text);
  std::memcpy(out.text, change.text.data(), std::min(change.text.size(), sizeof out.text - 1));
  sequence.fetch_add(1, std::memory_order_release);
}

}  // namespace skylanders::portal
