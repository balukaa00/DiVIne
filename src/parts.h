// A vehicle's parts, read and changed through the game's own code. Everything here runs on the script thread.
#pragma once
#include "game.h"
#include <unordered_map>

namespace parts {
constexpr u32 kTracker = 0x8C570222;                             // the slot police and owners' trackers sit in
struct Api {                                                     // the tests put a pretend vehicle behind these
    bool (*exists)(Ent);
    bool (*catalogue)(std::unordered_map<u32, u32>* slotOf);     // part -> slot; false until the game has loaded it
    bool (*fitted)(Ent, std::vector<u32>*);                      // every part on the vehicle; false when it has no part list
    bool (*slots)(Ent, std::vector<u32>*);                       // slots a mod shop would offer for it
    bool (*options)(Ent, u32 slot, std::vector<u32>*);           // parts a mod shop would offer for one slot
    u32 (*inSlot)(Ent, u32 slot);
    bool (*add)(Ent, u32 part);                                  // replaces what is in the part's slot
    bool (*remove)(Ent, u32 part);
    bool (*rgb)(u32 part, u32* out);                             // colour of a paint
    u64 (*model)(Ent);
    const char* (*plate)(Ent, const char* text);                 // null on success, else why not
    bool (*plateOf)(Ent, char out[9]);                           // what the plate says
};
extern Api api;
bool checkSignatures();
}
