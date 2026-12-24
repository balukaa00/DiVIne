// Vehicles > Mod shop, and taking trackers off.
#pragma once
#include "menu.h"
#include "game.h"
#include <utility>

namespace shop {
void init(std::vector<std::pair<u64, std::wstring>> titles);     // model key -> name, for the heading
void tick(double now, Ent car);                                  // script thread, every frame; empty Ent on foot
Items page();                                                    // UI thread
bool partName(u32 part, u32 slot, std::wstring* name, std::wstring* group);   // any thread, after init; slot may be 0
// Vehicles > Garage: whole vehicles saved by name. spawn makes one of that model and hands it back.
using Spawn = std::function<void(u64 model, std::wstring name, std::function<void(Ent)> then)>;
Items garagePage(Spawn spawn);
game::Task stripTracker(Ent car, bool say);                      // script thread: takes trackers off, and again as late ones appear
}
