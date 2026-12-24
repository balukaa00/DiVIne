// People > Crowd: what everyone around you does. Script thread, except where noted.
#pragma once
#include "game.h"
#include <atomic>
#include <string>

namespace crowd {
enum Mode { Off, Run, HandsUp, Cower, Dance, Follow, Brawl, Riot };
extern std::atomic<int> mode;                                    // any thread; never remembered between sessions
const std::vector<std::wstring>& names();
void tick(double now, Ent me, const std::vector<Ent>& leave, u32 gun);   // leave: your own people, never touched
}
