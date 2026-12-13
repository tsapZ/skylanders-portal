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

  // The game's write goes into `written`, counted.
  FigureData played = guest;
  played[0x90] = 0x7F;  // more XP
  WriteNetworkFigureBack(*block, played);
  CHECK(block->written_sequence == 1);
  CHECK(std::memcmp(block->written, played.data(), kFigureSize) == 0);
  WriteNetworkFigureBack(*block, played);
  CHECK(block->written_sequence == 2);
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
  // The pick: the index, then the count up.
  WriteNetworkGuestPick(*block, 1);
  CHECK(block->pick_sequence == 1 && block->pick_index == 1);
  WriteNetworkGuestPick(*block, -1);
  CHECK(block->pick_sequence == 2 && block->pick_index == -1);
  // The request part stays as it was.
  CHECK(ReadNetworkFigureRequest(*block).has_value());

  return Finish("network_figures");
}
