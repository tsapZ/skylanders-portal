#include "portal/hybrid/toy_save.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

namespace skylanders::portal {

namespace {

// Blocks 2 to 6 without the trailer: in no save area, and nothing seen writes them.
constexpr SaveArea kFront{2, 6, -1};
// While nothing is being written, a block that couldn't be read for a check is asked for again after this.
constexpr std::chrono::milliseconds kCheckPause{1000};
constexpr std::array<uint8_t, 8> kMagic{'T', 'O', 'Y', 'L', 'E', 'F', 'T', '2'};
// By UnsavedToy::area.
constexpr SaveArea kAreas[] = {kMainAreas[0], kMainAreas[1], kExtraAreas[0], kExtraAreas[1], kHalves[0], kHalves[1], kFront};

bool SameBlock(const FigureData& a, const FigureData& b, int block) {
  const size_t at = size_t(block) * kBlockSize;
  return std::equal(a.begin() + at, a.begin() + at + kBlockSize, b.begin() + at);
}

void CopyBlock(const FigureData& from, FigureData& to, int block) {
  std::copy_n(from.begin() + size_t(block) * kBlockSize, kBlockSize, to.begin() + size_t(block) * kBlockSize);
}

// An area's blocks in the order they go out: the body, in a whole half the extra area's header second to last (as
// Imaginators writes them), the header.
std::vector<int> WriteOrder(const SaveArea& area) {
  int second = -1;
  for (int half = 0; half < 2; ++half) {
    if (area == kHalves[half]) second = kExtraAreas[half].header;
  }
  std::vector<int> order;
  for (int block = area.first; block <= area.last; ++block) {
    if (area.Has(block) && block != area.header && block != second) order.push_back(block);
  }
  if (second >= 0) order.push_back(second);
  if (area.header >= 0) order.push_back(area.header);
  return order;
}

bool SameArea(const FigureData& a, const FigureData& b, const SaveArea& area) {
  for (int block = area.first; block <= area.last; ++block) {
    if (area.Has(block) && !SameBlock(a, b, block)) return false;
  }
  return true;
}

}  // namespace

bool UnsavedToy::IsLeft(const FigureData& toy) const {
  std::bitset<kBlockCount> seen;
  if (unsure >= 0) seen.set(size_t(unsure));
  if (area >= 0) {
    // As wanted up to some block, that one with anything in it, the rest as before.
    bool written = true;
    for (const int block : WriteOrder(kAreas[area])) {
      if (seen[size_t(block)]) continue;
      seen.set(size_t(block));
      if (written && SameBlock(toy, want, block)) continue;
      if (!written && !SameBlock(toy, left, block)) return false;
      written = false;
    }
  }
  for (int block = 0; block < int(kBlockCount); ++block) {
    if (!seen[size_t(block)] && !SameBlock(toy, left, block)) return false;
  }
  return true;
}

bool SaveUnsavedToy(const std::filesystem::path& path, const UnsavedToy& unsaved) {
  std::filesystem::path part = path;
  part += ".part";
  std::error_code ec;
  {
    std::ofstream file(part, std::ios::binary | std::ios::trunc);
    const char numbers[2] = {char(uint8_t(unsaved.unsure)), char(uint8_t(unsaved.area))};
    file.write(reinterpret_cast<const char*>(kMagic.data()), std::streamsize(kMagic.size()));
    file.write(numbers, sizeof(numbers));
    file.write(reinterpret_cast<const char*>(unsaved.left.data()), std::streamsize(unsaved.left.size()));
    file.write(reinterpret_cast<const char*>(unsaved.want.data()), std::streamsize(unsaved.want.size()));
    file.close();
    if (!file) {
      std::filesystem::remove(part, ec);
      return false;
    }
  }
  std::filesystem::rename(part, path, ec);
  if (!ec) return true;
  std::filesystem::remove(part, ec);
  return false;
}

std::optional<UnsavedToy> LoadUnsavedToy(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::nullopt;
  std::array<uint8_t, kMagic.size()> magic{};
  uint8_t block = 0, area = 0;
  UnsavedToy unsaved;
  file.read(reinterpret_cast<char*>(magic.data()), std::streamsize(magic.size()));
  file.read(reinterpret_cast<char*>(&block), 1);
  file.read(reinterpret_cast<char*>(&area), 1);
  file.read(reinterpret_cast<char*>(unsaved.left.data()), std::streamsize(unsaved.left.size()));
  file.read(reinterpret_cast<char*>(unsaved.want.data()), std::streamsize(unsaved.want.size()));
  if (!file || magic != kMagic || file.peek() != std::ifstream::traits_type::eof()) return std::nullopt;
  if (!SameToy(unsaved.left, unsaved.want)) return std::nullopt;
  unsaved.unsure = block < kBlockCount ? int(block) : -1;
  unsaved.area = area < std::size(kAreas) ? int(area) : -1;
  return unsaved;
}

ToySave::ToySave(const FigureData& toy, const Limits& limits)
    : limits_(limits), toy_(toy), want_(toy), locked_(!HeaderIsRight(toy)) {}

void ToySave::Want(const FigureData& want, const std::array<uint32_t, kBlockCount>& wrote, Clock::time_point at) {
  if (!SameToy(want, toy_)) return;
  if (locked_) {
    if (want != toy_ && !tell_) event_ = Event::kLocked;
    tell_ = tell_ || want != toy_;
    return;
  }
  want_ = want;
  wrote_ = wrote;
  if (IsSigned(toy_)) {
    for (const int block : kSignatureBlocks) {
      CopyBlock(toy_, want_, block);
      wrote_[size_t(block)] = 0;
    }
  }
  changed_ = at;
  look_ = true;
}

bool ToySave::Differs(const SaveArea& area) const {
  return !SameArea(want_, toy_, area);
}

uint32_t ToySave::LastWrote(const SaveArea& area) const {
  uint32_t last = 0;
  for (int block = area.first; block <= area.last; ++block) {
    if (area.Has(block)) last = std::max(last, wrote_[size_t(block)]);
  }
  return last;
}

bool ToySave::HeaderLast(const SaveArea& area) const {
  return area.header < 0 || (wrote_[size_t(area.header)] != 0 && wrote_[size_t(area.header)] == LastWrote(area));
}

bool ToySave::Finished(const SaveArea& area, const SaveArea* other, Clock::time_point now) const {
  if (want_areas_.Number(area)) return true;
  // A trap's or a crystal's checksums are known also before its first save.
  const bool known = other && (layout_ == SaveLayout::kWhole ||
                               (layout_ == SaveLayout::kSplit &&
                                (toy_areas_.Number(area) || toy_areas_.Number(*other) || want_areas_.Number(*other))));
  if (known) return HeaderLast(area) && now - changed_ >= limits_.quiet_wrong;
  return now - changed_ >= limits_.quiet;
}

void ToySave::Look(Clock::time_point now) {
  if (look_) {
    toy_areas_ = ReadSaveAreas(toy_);
    want_areas_ = ReadSaveAreas(want_);
    layout_ = toy_areas_.layout != SaveLayout::kUnknown ? toy_areas_.layout : want_areas_.layout;
  }
  look_ = false;
  again_.reset();
  const bool split = layout_ == SaveLayout::kSplit;
  const SaveArea* pairs[2] = {split ? kMainAreas : kHalves, split ? kExtraAreas : nullptr};
  std::optional<SaveArea> next;
  bool news = false;  // a finished save the toy doesn't have
  const auto offer = [&](const SaveArea& area, const SaveArea* other) {
    if (!Finished(area, other, now)) {
      again_ = now + std::chrono::milliseconds(50);
      return;
    }
    news = true;
    if (area_ && area == *area_ && !SameArea(save_, want_, area)) {
      save_ = want_;  // a newer save of the area being written: its body first again
      Plan();
    }
    if (!next || LastWrote(area) < LastWrote(*next)) next = area;
  };
  for (const SaveArea* pair : pairs) {
    if (!pair) continue;
    const bool first = Differs(pair[0]), second = Differs(pair[1]);
    if (!first && !second) continue;
    int which = first ? 0 : 1;
    if (first && second) {
      // The one that isn't whole on the toy, else the older one: the best save on it is the last to be touched.
      const auto a = toy_areas_.Number(pair[0]), b = toy_areas_.Number(pair[1]);
      if (a.has_value() != b.has_value()) {
        which = a ? 1 : 0;
      } else if (a && *a != *b) {
        which = OlderSaveNumber(*a, *b) ? 0 : 1;
      } else {
        which = LastWrote(pair[0]) <= LastWrote(pair[1]) ? 0 : 1;
      }
    }
    offer(pair[which], &pair[1 - which]);
  }
  if (Differs(kFront)) offer(kFront, nullptr);
  if (area_) {
    if (waiting_ && news && changed_ > pause_ - limits_.round_pause) {
      if (now - changed_ < limits_.quiet) {
        again_ = changed_ + limits_.quiet;  // still saving, perhaps
        return;
      }
      waiting_ = false;  // the game's next save: a round of its own, as on a console
      round_ = 0;
      tries_ = reads_ = 0;
      pause_ = now;
      Plan();
    }
    return;
  }
  if (next && !closing_) {
    area_ = next;
    save_ = want_;
    Plan();
    begun_ = false;
    block_ = -1;
    tries_ = reads_ = round_ = 0;
  }
}

int ToySave::NextBlock() const {
  // The one not read back yet before anything else is written, also when a newer save came in meanwhile.
  for (int block = 0; block < int(kBlockCount); ++block) {
    if (unsure_[size_t(block)]) return block;
  }
  for (const int block : WriteOrder(*area_)) {
    if (!SameBlock(save_, toy_, block)) return block;
  }
  return -1;
}

void ToySave::Recheck() {
  CheckToy();
  for (const SaveArea* pair : {kMainAreas, kExtraAreas}) check_.set(size_t(pair[0].header)).set(size_t(pair[1].header));
  // The save made elsewhere may be in the very area whose header is the block not read back yet: then every block counts.
  if (unsure_.any()) {
    for (int block = 2; block < int(kBlockCount); ++block) {
      if (block % 4 != 3) check_.set(size_t(block));
    }
    check_ &= ~unsure_;
  }
}

std::optional<ToySave::Command> ToySave::Next(Clock::time_point now) {
  if (look_ || (again_ && now >= *again_)) Look(now);
  if (area_ && waiting_ && !closing_ && round_ < limits_.rounds && now >= pause_) {
    waiting_ = false;
    ++round_;
    tries_ = reads_ = 0;
    Plan();
  }
  if (closing_ && !Writing()) return std::nullopt;
  if (check_.any()) {
    if (now < (Writing() ? pause_ : check_at_)) return std::nullopt;
    Command command;
    while (!check_[size_t(command.block)]) ++command.block;
    return command;
  }
  if (!Writing() || now < pause_) return std::nullopt;
  const int block = NextBlock();
  if (block < 0) {
    area_.reset();
    look_ = true;  // the toy has changed
    Look(now);
    if (!area_) {
      if (tell_ && !again_) {
        event_ = Event::kSaved;
        tell_ = false;
      }
      return std::nullopt;
    }
    return Next(now);
  }
  if (block != block_) {
    block_ = block;
    tries_ = reads_ = 0;
  }
  Command command;
  command.block = block;
  if (unsure_[size_t(block)]) return command;
  const bool signature = std::find(std::begin(kSignatureBlocks), std::end(kSignatureBlocks), block) != std::end(kSignatureBlocks);
  if (!fresh_ && (block == area_->header || signature)) {
    CheckToy();
    return Next(now);
  }
  fresh_ = false;
  command.write = true;
  std::copy_n(save_.begin() + size_t(block) * kBlockSize, kBlockSize, command.bytes.begin());
  unsure_.set(size_t(block));
  begun_ = true;
  reads_ = 0;
  return command;
}

void ToySave::GiveUp(int block, Clock::time_point now) {
  waiting_ = true;
  pause_ = now + limits_.round_pause;
  if (failed_block_ != block || !tell_) event_ = Event::kGaveUp;
  tell_ = true;
  failed_block_ = block;
}

void ToySave::BlockRead(int block, const uint8_t* bytes, Clock::time_point now) {
  if (check_[size_t(block)]) {
    if (!std::equal(bytes, bytes + kBlockSize, toy_.begin() + size_t(block) * kBlockSize)) {
      event_ = Event::kOtherToy;
      return;
    }
    check_.reset(size_t(block));
    reads_ = 0;
    fresh_ = check_.none();
    if (fresh_) wrong_ = -1;
    return;
  }
  if (!unsure_[size_t(block)]) return;  // nobody asked
  unsure_.reset(size_t(block));
  std::copy_n(bytes, kBlockSize, toy_.begin() + size_t(block) * kBlockSize);
  reads_ = 0;
  if (!area_ || !area_->Has(block)) return;
  if (SameBlock(save_, toy_, block)) {
    ++arrived_;
    return;
  }
  CheckToy();
  wrong_ = block;
  if (++tries_ >= limits_.tries) return GiveUp(block, now);
  pause_ = now + limits_.pause;
}

void ToySave::ReadMissed(Clock::time_point now) {
  if (!Writing()) {
    check_at_ = now + kCheckPause;
    return;
  }
  if (++reads_ >= limits_.reads) {
    int block = block_;
    for (int b = int(kBlockCount) - 1; b >= 0; --b) {
      if (check_[size_t(b)]) block = b;
    }
    return GiveUp(block, now);
  }
  pause_ = now + limits_.pause;
}

ToySave::Event ToySave::TakeEvent() {
  const Event event = event_;
  event_ = Event::kNone;
  return event;
}

std::optional<UnsavedToy> ToySave::Rest(bool ahead) const {
  UnsavedToy rest;
  rest.left = toy_;
  rest.want = toy_;
  // What came back wrong may have been another toy's already, and this one may have the block as written.
  rest.unsure = wrong_;
  for (int block = 0; block < int(kBlockCount); ++block) {
    if (unsure_[size_t(block)]) rest.unsure = block;
  }
  const SaveAreas toy = ReadSaveAreas(toy_), want = ReadSaveAreas(want_);
  const SaveLayout layout = toy.layout != SaveLayout::kUnknown ? toy.layout : want.layout;
  const auto take = [&](const SaveArea& area, const SaveArea* other) {
    const bool own = area_ && (begun_ || ahead) && area == *area_;
    // The game writes no more of it: a header written last is all there is to go by without checksums.
    const bool whole = !(own && ahead) && ((other && want.Number(area)) ||
                                           ((!other || layout == SaveLayout::kUnknown) && HeaderLast(area)));
    if (!whole && !own) return;
    for (int block = area.first; block <= area.last; ++block) {
      if (area.Has(block)) CopyBlock(whole ? want_ : save_, rest.want, block);
    }
  };
  const SaveArea* main = layout == SaveLayout::kSplit ? kMainAreas : kHalves;
  for (int half = 0; half < 2; ++half) {
    take(main[half], &main[1 - half]);
    if (layout == SaveLayout::kSplit) take(kExtraAreas[half], &kExtraAreas[1 - half]);
  }
  take(kFront, nullptr);
  if (ahead && area_) {
    rest.area = int(std::find(std::begin(kAreas), std::end(kAreas), *area_) - std::begin(kAreas));
    // Its layout may be another one than at the last Look, for a toy whose first save this is.
    for (const int block : WriteOrder(*area_)) CopyBlock(save_, rest.want, block);
  }
  if (rest.want == rest.left && rest.unsure < 0) return std::nullopt;
  return rest;
}

}  // namespace skylanders::portal
