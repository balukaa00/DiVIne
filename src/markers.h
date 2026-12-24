// Collectables and other spots on the game's own map: the nearest ones you don't have yet.
#pragma once
#include "menu.h"
#include "game.h"

namespace markers {
extern OptB on;
using Go = std::function<void(float x, float y, std::wstring name)>;   // script thread
void init(Go go);                                                // before the menu opens, after items::init
void tick(double now, V3 at, bool onFoot);                       // script thread
Items page();                                                    // UI thread
}
