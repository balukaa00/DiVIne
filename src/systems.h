// Game systems that go beyond a single native: spawning, items, money, relationship, outfits, story flow.
#pragma once
#include "game.h"

namespace sys {
using Done = std::function<void(Ent, const char* error)>;        // error is null on success
void spawnVehicle(u64 key, V3 pos, float heading, Done done);
void spawnPed(u64 key, V3 pos, float heading, Done done);
bool giveItem(Ent ped, u32 item, int count);                     // weapons are inventory items

struct Balance { i64 cash = -1, bank = -1; };
Balance balance();
const char* addCash(i64 amount);                                 // each returns null on success, else why not
const char* setCash(i64 amount);
const char* addBank(i64 amount);

// Books up to 25 pieces of clothing into the wardrobe with this id, in one transaction. looked: how many of ids were dealt with.
const char* addPieces(Ent ped, const u32* ids, int n, const u64 wardrobe[2], int* added, int* noRoom, int* looked, bool* fatal);

// Puts up to 25 items wherever the game keeps their kind, in one transaction. The same item more than once adds up.
const char* addItems(Ent ped, const u32* ids, int n, int* added, int* noRoom, bool* fatal);

// An item inside an item, like a scope on a rifle. offers: which owners have a free or full slot of that type for it.
struct Offer { u64 owner[2]; u32 slot; i64 fits; }; enum class PartAdd { Ok, NoSlot, Refused, Off };
int partOffers(Ent ped, u32 item, u32 slot, Offer* out, int max);
PartAdd addPart(Ent ped, int invId, u32 item, const u64 owner[2], u32 slot);   // it arrives over the next frames
bool giveItemKeep(Ent ped, u32 item); bool giveItemSwap(Ent ped, u32 item);
int carryClass(u32 weapon); bool checkPartSignatures();

float relationship();                                            // 0..100, -1 when unknown
const char* setRelationship(int points);

int lookCount(Ent ped);
void wearLook(Ent ped, int index, std::function<void(const char* error)> done);

struct Mission { u32 node; const char* title; int chapter; };
extern const Mission kMissions[]; extern const int kMissionCount;
const Mission* findMission(u32 node);
bool missionActive();
std::vector<u32> activeNodes();                                  // snapshot, any thread
const char* storyStatus();                                       // last result, any thread
void refreshStory();
void jumpToMission(u32 node);
void passNode(u32 node);
bool checkSignatures();                                          // every direct function this file calls, against known bytes
}
