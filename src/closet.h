// Wardrobe: putting any piece on, hair, tattoos and makeup included, and adding pieces to the current character's wardrobe.
#pragma once
#include "menu.h"
#include "game.h"

namespace closet {
void init();                                                     // before the menu opens
// Which part of the inventory belongs to the character you are. Script thread; start it and wait for done.
struct Self { bool done = false; const wchar_t* error = nullptr; int inv = -1, who = 0; unsigned long long node[2]{}; };
game::Task findSelf(Self* out);
void tick(double now, Ent ped, bool watches);                     // script thread; watches: whoever you are gets their collectable ones, once
Items page(); Items wearPage(); Items outfitPage();                                  // UI thread
}
