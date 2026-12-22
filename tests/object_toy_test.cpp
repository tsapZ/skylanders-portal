// object_toy: which figure an object in a level is, by its name (the swap wheel over the Skylander, SkylandersCoreOfLight #280).

#include "portal/object_toy.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  CHECK(ToyOfObjectName("467_Void") == 467u);
  CHECK(ToyOfObjectName("000_AirDragon") == 0u);  // Whirlwind is toy 0, not "no figure"
  CHECK(ToyOfObjectName("004_Rock_Dragon_Legendary") == 4u);

  // Trap Team's Minis: folder and toy differ, and 505 is one Mini's folder and another one's toy.
  CHECK(ToyOfObjectName("495_Mini_Terrabite") == 505u);
  CHECK(ToyOfObjectName("505_Mini_Drobot") == 510u);
  CHECK(ToyOfObjectName("503_Mini_Spyro") == 503u);

  // Swap Force halves, and Trap Team's villains with the bottoms' numbers.
  CHECK(ToyOfObjectName("1001_FreeRanger_Bot_Legendary") == 1001u);
  CHECK(ToyOfObjectName("2001_FreeRanger_Top") == 2001u);
  CHECK(!ToyOfObjectName("1001_ChompyMage"));

  // Other objects, and names that end early.
  CHECK(!ToyOfObjectName(""));
  CHECK(!ToyOfObjectName("467"));
  CHECK(!ToyOfObjectName("46_Door"));
  CHECK(!ToyOfObjectName("12345_Rock"));
  CHECK(!ToyOfObjectName("Void_467"));

  CHECK(FolderToy(28) == 16 && FolderToy(416) == 16 && FolderToy(404) == 4 && FolderToy(430) == 30);
  CHECK(FolderToy(450) == 450 && FolderToy(0) == 0);
  return Finish("object_toy");
}
