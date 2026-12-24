// Player > Body and fitness, and Player > Rest.
#pragma once
#include "menu.h"
#include "game.h"

namespace body {
Items fitnessPage(); Items restPage();                           // UI thread
void tick(double now, Ent me);                                   // script thread, while the player exists
}
