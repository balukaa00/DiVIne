// People > Play as someone else: the player moves into another body while Jason or Lucia waits, hidden, and then back.
#pragma once
#include "game.h"
#include "menu.h"

namespace morph {
struct Model { std::wstring group, model, title; };
void init(std::vector<Model> all, std::wstring (*picture)(const std::wstring& model));   // before the menu opens
void tick(double now, Ent ped);                                  // script thread, every frame, also without a player (empty Ent)
bool away();                                                     // any thread: you're somebody else right now
Ent waiting();                                                   // script thread: Jason or Lucia while you're away
void goBack();                                                   // script thread
Items page();                                                    // UI thread
}
