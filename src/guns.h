// Weapons > Gun workshop and Saved loadouts: attachments, camos and finishes on the guns the character carries.
#pragma once
#include "game.h"
#include "menu.h"

namespace guns {
void init(const std::vector<std::pair<u32, std::wstring>>& names);   // before the menu opens
void tick(double now, Ent ped);                                  // script thread, every frame
Items workshopPage(); Items loadoutPage();                       // UI thread
std::wstring picture(u32 weapon);                                // for Item::picture, empty when the game has none
}
