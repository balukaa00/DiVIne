#pragma once
#include <string>
#include <functional>
#include "menu.h"
#include "pictures.h"
void uiThread();                                                 // owns the overlay windows; never returns
void keyThread();                                                // owns the keyboard hook; never returns
bool uiSnapshot(const std::wstring& png, int section, int row, const std::wstring& typed, int depth);  // tests: draws the menu to a file
bool uiTestKey(int vk);
void uiTestPadMode(bool on, bool sony);                         // tests: draw as if a controller were in use
bool uiSnapshotPage(const std::wstring& png, int section, const std::wstring& title, std::function<Items()> build, int sel);
bool uiSnapshotCard(const std::wstring& png, const std::wstring& model, const std::wstring& name, const std::wstring& more, pics::Shown shown);
