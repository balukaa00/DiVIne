// Any item the game has, into the inventory of whoever you are, and which ones you have or have found.
#pragma once
#include "menu.h"
#include "game.h"

namespace items {
void init();                                                     // before the menu opens
void track(const std::vector<u32>& more);                        // before the menu opens: also find out about these
void tick(double now, Ent ped);                                  // script thread
void need();                                                     // somebody wants to know what you have; keep asking while they do
bool known();                                                    // it has been read at least once
bool got(u32 item);                                              // in the inventory, or found before. Any thread
Items page();                                                    // UI thread
bool row(const std::wstring& id, Item& out);                     // "item:1234ABCD"
void each(const std::function<void(const std::wstring& name, const std::wstring& more, std::function<Item()>)>& f);   // for the search
}
