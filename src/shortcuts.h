// Favourites and hotkeys: rows of the menu remembered by id, kept in DiVIne\shortcuts.txt.
#pragma once
#include "menu.h"

namespace shortcuts {
constexpr const wchar_t* kSep = L" > ";
constexpr int kCtrl = 0x100, kShift = 0x200;                     // a key is a virtual key code plus these
struct Entry { std::wstring id, name; int key = 0; };
void load();
std::vector<Entry> favourites(); std::vector<Entry> hotkeys();   // any thread
bool isFavourite(const std::wstring& id);
void setFavourite(const std::wstring& id, const std::wstring& name, bool on);
int keyOf(const std::wstring& id);                               // 0: none
void bind(int key, const std::wstring& id, const std::wstring& name);   // takes the key from whatever had it
void rename(const std::wstring& from, const std::wstring& to);  // the row lives somewhere else now
void unbind(const std::wstring& id);
int match(int vk, int mods);                                     // the bound key this press means, 0 when none; called by the keyboard hook
bool entryFor(int key, Entry* out);
const wchar_t* refuse(int vk);                                   // why a key can't be a hotkey, or null
std::wstring keyName(int key);
std::wstring where(const std::wstring& id);                      // where the row lives, for people
std::vector<std::wstring> split(const std::wstring& id);
Items options(const std::wstring& id, const std::wstring& name, bool keyOnly);
}
void captureKey(const std::wstring& id, const std::wstring& name);   // ui.cpp: the next key pressed becomes the hotkey
