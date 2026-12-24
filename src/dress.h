// What a character is wearing, piece by piece, and the game's own routines that change it. Script thread only.
#pragma once
#include "game.h"

namespace dress {
struct On { u32 item = 0, kind = 0; };                           // kind: the game's own category, joaat of names like "hats"
struct alignas(16) Key { u8 b[16]{}; };
bool ok();                                                       // every routine is where this build has it, and none has faulted
bool worn(Ent ped, std::vector<On>* out);
bool keyFor(Ent ped, u32 item, Key* k);                          // false: the game has no such piece for this body
bool loaded(const Key& k); void request(const Key& k);
bool wear(Ent ped, const Key& k);                                // a loaded piece, on top of what is on
void takeOff(Ent ped, u32 item); void clear(Ent ped, const std::vector<u32>& kinds);
const char* build(Ent ped, const std::vector<u32>& items);       // the whole look again from these; lands about a second later. Null when started
bool keep(Ent ped, u32 character);                               // what is on becomes the outfit the game keeps in the save
}
