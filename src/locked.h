// Extras > What's still locked: the game's own unlock list, read while you play and given names.
#pragma once
#include "menu.h"

namespace locked {
void init();                                                     // before the menu opens
Items page();                                                    // UI thread
std::wstring summary();                                          // how many are locked, empty until the list has been read
}
