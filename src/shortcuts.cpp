#include "shortcuts.h"
#include "game.h"
#include "paths.h"
#include <algorithm>
#include <fstream>
#include <mutex>

namespace {
std::mutex g_lock; std::vector<shortcuts::Entry> g_favs, g_keys;
std::wstring clean(std::wstring s) { for (auto& c : s) if (c == L'\t' || c == L'\n' || c == L'\r') c = L' '; return s; }
void save() {                                                    // with the lock held
    const std::wstring path = g_data + L"\\shortcuts.txt", tmp = path + L".tmp";
    { std::ofstream f(tmp, std::ios::trunc); for (auto& e : g_favs) f << "0\t" << narrow(e.id) << '\t' << narrow(e.name) << '\n'; for (auto& e : g_keys) f << e.key << '\t' << narrow(e.id) << '\t' << narrow(e.name) << '\n'; f.flush(); if (!f) { logf("shortcuts: couldn't save"); return; } }
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
auto at(std::vector<shortcuts::Entry>& v, const std::wstring& id) { return std::find_if(v.begin(), v.end(), [&](auto& e) { return e.id == id; }); }
}  // namespace

namespace shortcuts {
void load() {
    std::lock_guard l(g_lock); g_favs.clear(); g_keys.clear(); std::ifstream f(g_data + L"\\shortcuts.txt");
    for (std::string s; std::getline(f, s);) {
        while (!s.empty() && s.back() == '\r') s.pop_back();
        const size_t a = s.find('\t'), b = a == std::string::npos ? a : s.find('\t', a + 1); if (b == std::string::npos) continue;
        Entry e{widen(s.substr(a + 1, b - a - 1)), widen(s.substr(b + 1)), atoi(s.c_str())}; if (e.id.empty()) continue;
        if (!e.key) g_favs.push_back(e); else if ((e.key & ~(0xFF | kCtrl | kShift)) == 0 && !refuse(e.key & 0xFF)) g_keys.push_back(e);
    }
}
std::vector<Entry> favourites() { std::lock_guard l(g_lock); return g_favs; }
std::vector<Entry> hotkeys() { std::lock_guard l(g_lock); return g_keys; }
bool isFavourite(const std::wstring& id) { std::lock_guard l(g_lock); return at(g_favs, id) != g_favs.end(); }
void setFavourite(const std::wstring& id, const std::wstring& name, bool on) {
    std::lock_guard l(g_lock); const auto it = at(g_favs, id); if ((it != g_favs.end()) == on) return;
    if (on) g_favs.push_back({clean(id), clean(name)}); else g_favs.erase(it);
    save();
}
int keyOf(const std::wstring& id) { std::lock_guard l(g_lock); const auto it = at(g_keys, id); return it == g_keys.end() ? 0 : it->key; }
void bind(int key, const std::wstring& id, const std::wstring& name) {
    std::lock_guard l(g_lock); std::erase_if(g_keys, [&](auto& e) { return e.key == key || e.id == id; }); g_keys.push_back({clean(id), clean(name), key}); save();
}
void rename(const std::wstring& from, const std::wstring& to) {
    std::lock_guard l(g_lock); bool any = false; for (auto* v : {&g_favs, &g_keys}) if (const auto it = at(*v, from); it != v->end() && at(*v, to) == v->end()) { it->id = to; any = true; } if (any) save();
}
void unbind(const std::wstring& id) { std::lock_guard l(g_lock); if (std::erase_if(g_keys, [&](auto& e) { return e.id == id; })) save(); }
int match(int vk, int mods) {                                    // Shift is sprint and Ctrl is crouch: held by chance, they don't stop a plain key
    std::lock_guard l(g_lock); int plain = 0;
    for (auto& e : g_keys) if ((e.key & 0xFF) == vk) { if (e.key == (vk | mods)) return e.key; if (e.key == vk) plain = e.key; }
    return plain;
}
bool entryFor(int key, Entry* out) { std::lock_guard l(g_lock); for (auto& e : g_keys) if (e.key == key) { *out = e; return true; } return false; }
const wchar_t* refuse(int vk) {
    switch (vk) {
        case 'W': case 'A': case 'S': case 'D': case VK_SPACE: return L"The game needs that key to move";
        case 'Z': case 'U': case 'B': return L"That key is already bullet time, rewind or boost";
        case VK_F3: case VK_INSERT: case VK_F11: return L"That key opens the menu";
        case VK_RETURN: case VK_BACK: case VK_TAB: case VK_ESCAPE: case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: return L"The menus need that key";
        case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL: case VK_RCONTROL: case VK_LMENU: case VK_RMENU: case VK_CAPITAL: case VK_LWIN: case VK_RWIN: case VK_APPS: case VK_NUMLOCK: case VK_SCROLL: return L"Pick another key";
    }
    return vk < 8 || vk > 0xFE ? L"Pick another key" : nullptr;
}
std::wstring keyName(int key) {
    const int vk = key & 0xFF; std::wstring s; if (key & kCtrl) s += L"Ctrl + "; if (key & kShift) s += L"Shift + ";
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return s + wchar_t(vk);
    if (vk >= VK_F1 && vk <= VK_F24) return s + L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return s + L"Num " + std::to_wstring(vk - VK_NUMPAD0);
    static const struct { int vk; const wchar_t* n; } names[] = {{VK_MULTIPLY, L"Num *"}, {VK_ADD, L"Num +"}, {VK_SUBTRACT, L"Num -"}, {VK_DIVIDE, L"Num /"}, {VK_DECIMAL, L"Num ."}, {VK_HOME, L"Home"}, {VK_END, L"End"}, {VK_PRIOR, L"Page Up"}, {VK_NEXT, L"Page Down"}, {VK_DELETE, L"Delete"}, {VK_PAUSE, L"Pause"}, {VK_SNAPSHOT, L"Print Screen"}};
    for (auto& n : names) if (n.vk == vk) return s + n.n;
    const wchar_t c = wchar_t(MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0x7FFF); return c > 32 ? s + c : s + L"Key " + std::to_wstring(vk);
}
std::vector<std::wstring> split(const std::wstring& id) {
    std::vector<std::wstring> o; const size_t n = wcslen(kSep); size_t a = 0;
    for (size_t b; (b = id.find(kSep, a)) != std::wstring::npos; a = b + n) o.push_back(id.substr(a, b - a));
    o.push_back(id.substr(a)); return o;
}
std::wstring where(const std::wstring& id) {
    for (auto [p, n] : {std::pair{L"car:", L"Vehicle"}, {L"ped:", L"Person"}, {L"gun:", L"Weapon"}, {L"place:", L"Place"}, {L"play:", L"Person"}}) if (!id.compare(0, wcslen(p), p)) return n;
    const auto p = split(id); return p.size() > 2 ? p[p.size() - 2] : p[0];
}
Items options(const std::wstring& id, const std::wstring& name, bool keyOnly) {
    Items o; Item target; const bool there = findItem(id, target), fav = isFavourite(id); const int key = keyOf(id);
    if (!keyOnly || fav) { Item f = action(fav ? L"Remove from Favourites" : L"Add to Favourites", {}); f.icon = fav ? 0xE8D9 : 0xE734; f.local = [=] { setFavourite(id, name, !fav); toast(fav ? L"Removed from Favourites" : L"Added to Favourites"); }; if (fav || there) o.push_back(f); }
    const bool can = there && !target.confirm && (target.kind == Kind::Toggle || target.kind == Kind::Choice || target.kind == Kind::Action);
    if (can) { Item k = action(key ? L"Change hotkey\u2026" : L"Set hotkey\u2026", {}, L"Then press the key you want. Ctrl and Shift combinations work too."); k.icon = 0xE765; k.local = [=] { captureKey(id, name); }; if (key) k.value = [=] { return keyName(key); }; o.push_back(k); }
    else if (there) { Item n = info(L"No hotkey for this one", L"", target.confirm ? L"It asks you to confirm, so it stays in the menu." : L"Hotkeys work for switches, choices and actions."); n.icon = 0xE765; o.push_back(n); }
    if (key) { Item r = action(L"Remove hotkey", {}); r.icon = 0xE711; r.local = [=] { unbind(id); toast(keyName(key) + L" is free again"); }; if (!can) r.value = [=] { return keyName(key); }; o.push_back(r); }
    if (o.empty()) o.push_back(info(L"Nothing to set here", L"")); return o;
}
}  // namespace shortcuts
