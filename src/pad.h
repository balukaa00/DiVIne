// Controllers: reads the pad for the menu, and keeps the menu's buttons from the game.
#pragma once
#include <cstddef>
#include <cstdint>
namespace pad {
enum Button : uint32_t { Start = 0x1, Select = 0x2, A = 0x4, B = 0x8, X = 0x10, Y = 0x20, Up = 0x40, Down = 0x80, Left = 0x100, Right = 0x200, L1 = 0x400, R1 = 0x800, L3 = 0x1000, R3 = 0x2000 };  // the game's own bits; Cross is A
struct State { uint32_t buttons = 0; float lx = 0, ly = 0; bool connected = false, playstation = false; };
State now();                                                     // any thread
void thread();                                                   // reads every pad; never returns
void keepFromGame();                                             // script thread, now and then: sets up the filter
bool filtering();
bool parseSony(bool dualSense, bool bluetooth, const uint8_t* report, size_t n, State* out);
}
void padFeed(const pad::State& s, double t);                     // ui.cpp: the pad as it is now, called at least every 20 ms while one is connected
uint32_t padHidden();                                            // ui.cpp: buttons the game must not see right now
