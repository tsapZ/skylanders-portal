// network_figures: the co-op add-on's figure block (SkylandersCoop docs/guest-figures.md), read and
// written as the game does, without Windows' shared memory.

#include <cstring>
#include <memory>

#include "portal/network_figures.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

FigureData MakeFigure(uint8_t serial, uint8_t fill) {
  FigureData data{};
  for (size_t i = 0; i < data.size(); ++i) data[i] = static_cast<uint8_t>(fill + i);
  data[0] = serial;
  return data;
}

// What the add-on's Put does (SkylandersCoop src/input/network_figures_win.cpp).
void AddOnPut(NetworkFiguresBlock& block, const FigureData* figure) {
  ++block.sequence;
  block.magic = kNetworkFiguresMagic;
  block.version = kNetworkFiguresVersion;
  block.present = figure ? 1 : 0;
  if (figure) std::memcpy(block.figure, figure->data(), kFigureSize);
  ++block.request;
  ++block.sequence;
}

}  // namespace

int main() {
  auto block = std::make_unique<NetworkFiguresBlock>();
  std::memset(block.get(), 0, sizeof(NetworkFiguresBlock));

  // A block nobody wrote yet (no magic) is not a request.
  CHECK(!ReadNetworkFigureRequest(*block));

  // The add-on's start: nothing on.
  AddOnPut(*block, nullptr);
  auto request = ReadNetworkFigureRequest(*block);
  REQUIRE_OR_RETURN(request.has_value());
  CHECK(!request->present);
  CHECK(request->request == 1);

  // The guest's figure.
  const FigureData guest = MakeFigure(0x31, 5);
  AddOnPut(*block, &guest);
  request = ReadNetworkFigureRequest(*block);
  REQUIRE_OR_RETURN(request.has_value());
  CHECK(request->present);
  CHECK(request->request == 2);
  CHECK(request->figure == guest);

  // While the add-on writes (odd sequence) nothing is read.
  ++block->sequence;
  CHECK(!ReadNetworkFigureRequest(*block));
  ++block->sequence;
  CHECK(ReadNetworkFigureRequest(*block).has_value());

  // Another layout version is not ours.
  block->version = kNetworkFiguresVersion + 1;
  CHECK(!ReadNetworkFigureRequest(*block));
  block->version = kNetworkFiguresVersion;

  // The game's write goes into `written`, counted twice (odd only while it copies).
  FigureData played = guest;
  played[0x90] = 0x7F;  // more XP
  WriteNetworkFigureBack(*block, played);
  CHECK(block->written_sequence == 2);
  CHECK(std::memcmp(block->written, played.data(), kFigureSize) == 0);
  WriteNetworkFigureBack(*block, played);
  CHECK(block->written_sequence == 4);
  // The request part stays as the add-on wrote it.
  request = ReadNetworkFigureRequest(*block);
  REQUIRE_OR_RETURN(request.has_value());
  CHECK(request->figure == guest);

  // Same figure: blocks 0 and 1 decide, the rest (progress) may differ.
  CHECK(SameFigure(guest, played));
  FigureData other = guest;
  other[0] ^= 1;
  CHECK(!SameFigure(guest, other));
  other = guest;
  other[31] ^= 1;
  CHECK(!SameFigure(guest, other));
  other = guest;
  other[32] ^= 1;
  CHECK(SameFigure(guest, other));

  // Version 2: the guest's list, as the add-on's SetList writes it.
  CHECK(ReadNetworkGuestList(*block).has_value());
  CHECK(ReadNetworkGuestList(*block)->empty());
  ++block->list_sequence;  // writing
  block->list[0] = {0x1C, 0x0000, "Eruptor"};
  block->list[1] = {0x1E, 0x1801, {}};
  std::memset(block->list[1].name, 'a', kGuestNameSize);  // no NUL: read only up to the field's end
  block->list_count = 2;
  CHECK(!ReadNetworkGuestList(*block));
  ++block->list_sequence;
  auto list = ReadNetworkGuestList(*block);
  REQUIRE_OR_RETURN(list.has_value() && list->size() == 2);
  CHECK((*list)[0].index == 0 && (*list)[0].id == 0x1C && (*list)[0].name == "Eruptor");
  CHECK((*list)[1].index == 1 && (*list)[1].variant == 0x1801 && (*list)[1].name.size() == kGuestNameSize);
  // A count past the field is cut to it.
  block->list_count = 100000;
  list = ReadNetworkGuestList(*block);
  REQUIRE_OR_RETURN(list.has_value());
  CHECK(list->size() == kGuestListMax);
  block->list_count = 2;
  // The longer part: read on from 256, its count cut to the field, and only behind a full first part.
  auto whole = std::make_unique<NetworkFiguresLongBlock>();
  std::memcpy(&whole->block, block.get(), sizeof *block);
  whole->more[1] = {0x10, 0x0000, "Spyro"};
  whole->more_count = 2;
  list = ReadNetworkGuestList(whole->block, whole.get());
  REQUIRE_OR_RETURN(list.has_value() && list->size() == 2);
  whole->block.list_count = kGuestListMax;
  list = ReadNetworkGuestList(whole->block, whole.get());
  REQUIRE_OR_RETURN(list.has_value() && list->size() == kGuestListMax + 2);
  CHECK(list->back().index == 257 && list->back().id == 0x10 && list->back().name == "Spyro");
  whole->more_count = 100000;
  list = ReadNetworkGuestList(whole->block, whole.get());
  REQUIRE_OR_RETURN(list.has_value());
  CHECK(list->size() == kGuestListMax + kGuestListMore);
  // What the figures hold: only once it is there, whole, and the listed figure's own.
  auto held = std::make_unique<NetworkFiguresDataBlock>();
  const NetworkGuestFigure wanted{257, 0x10, 0x0000, "Spyro"};
  CHECK(!ReadNetworkGuestData(*held, wanted));
  held->data[257][0x10] = 0x10;
  held->data[257][0x100] = 0x5A;
  held->has[257] = 1;
  const auto got = ReadNetworkGuestData(*held, wanted);
  REQUIRE_OR_RETURN(got.has_value());
  CHECK((*got)[0x100] == 0x5A);
  held->data_sequence = 1;
  CHECK(!ReadNetworkGuestData(*held, wanted));
  held->data_sequence = 2;
  CHECK(!ReadNetworkGuestData(*held, {257, 0x11, 0x0000, "Another"}));
  CHECK(!ReadNetworkGuestData(*held, {-1, 0x10, 0x0000, "Spyro"}));
  CHECK(!ReadNetworkGuestData(*held, {1024, 0x10, 0x0000, "Spyro"}));
  // The pick: the index, then the count up.
  WriteNetworkGuestPick(*block, 1);
  CHECK(block->pick_sequence == 1 && block->pick_index == 1);
  WriteNetworkGuestPick(*block, -1);
  CHECK(block->pick_sequence == 2 && block->pick_index == -1);
  // The request part stays as it was.
  CHECK(ReadNetworkFigureRequest(*block).has_value());

  // A pick or a placed figure finds its place in the list: the hint when it fits, else the first that does.
  std::vector<NetworkGuestFigure> guests = {
      {0, 0x1C, 0x0000, "Eruptor"}, {1, 0x1C, 0x0000, "Eruptor 2"}, {2, 0x1E, 0x1801, "Stealth Elf"}};
  const std::string second = "Eruptor 2";
  const std::string elf = "Stealth Elf";
  CHECK(FindGuestFigure(guests, 0x1C, 0, nullptr, 1) == 1);
  CHECK(FindGuestFigure(guests, 0x1C, 0, nullptr, -1) == 0);
  CHECK(FindGuestFigure(guests, 0x1C, 0, nullptr, 2) == 0);     // the hint is another figure
  CHECK(FindGuestFigure(guests, 0x1C, 0, &second, 0) == 1);     // the file name decides
  CHECK(FindGuestFigure(guests, 0x1E, 0, nullptr, 2) == -1);    // another variant
  CHECK(FindGuestFigure(guests, 0x1E, 0x1801, &second, 2) == -1);
  // A new list (the guest joined again with one more file in front): the same file at its new place.
  guests.insert(guests.begin(), NetworkGuestFigure{0, 0x30, 0x0000, "Zap"});
  for (size_t i = 0; i < guests.size(); ++i) guests[i].index = static_cast<int32_t>(i);
  CHECK(FindGuestFigure(guests, 0x1E, 0x1801, &elf, 2) == 3);
  CHECK(FindGuestFigure({}, 0x1E, 0x1801, &elf, 2) == -1);

  return Finish("network_figures");
}
