// The criminal record: each character's Criminal Profile, and what the police and witnesses know.
#pragma once
#include "game.h"
#include "menu.h"

namespace record {
Items page();                                                    // menu thread
void tick(double now, Ent player);                               // script thread, while the player exists
void locksOff();

// Police search records in the game's memory. Exposed for the tests.
struct Found { u64 at; u32 tier; };
bool isRecord(u64 at, u32* tier = nullptr);
std::vector<Found> search(u64 from, u64 to);                     // reads only; any thread
bool clearHeat(u64 at);                                          // each checks the record again and writes only what it read
bool clearLooks(u64 at);
}
