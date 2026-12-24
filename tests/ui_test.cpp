// Draws menu pages to PNG files without a game or a window.
#include "../src/ui.h"
#include "../src/menu.h"
#include "../src/pad.h"
#include "../src/shortcuts.h"
#include "../src/paths.h"
#include <windows.h>
#include <cstdio>
#include <thread>
#include <fstream>
#include <iterator>
#include <objbase.h>
#include "../src/guns.h"
#include "../src/picturekeys.h"
extern RECT g_testView; extern int g_testMods;
extern HMODULE g_module;
int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0); CoInitializeEx(nullptr, COINIT_MULTITHREADED); g_module = GetModuleHandleW(nullptr); g_data = argc > 1 ? argv[1] : L"."; DeleteFileW((g_data + L"\\shortcuts.txt").c_str()); initFeatures();
    int bad = 0; auto shot = [&](const wchar_t* n, int sec, int row, const wchar_t* typed = L"", int depth = 0) { const bool ok = uiSnapshot(g_data + L"\\" + n + L".png", sec, row, typed, depth); printf("%s  %ls\n", ok ? "PASS" : "FAIL", n); bad += !ok; };
    for (bool sony : {true, false}) { uiTestPadMode(true, sony); auto n = [&](const wchar_t* a) { static std::wstring s; s = std::wstring(a) + (sony ? L"_ps" : L"_xbox"); return s.c_str(); }; shot(n(L"pad_nav"), 1, -1); shot(n(L"pad_list"), 3, 0, L"", 2); shot(n(L"pad_confirm"), 7, 2, L"", 3); shot(n(L"pad_input"), 7, 0, L"", 2); shot(n(L"pad_search"), 1, 0, L"buff"); shot(n(L"pad_hint"), 5, 0); }
    uiTestPadMode(false, true);
    shot(L"nav", 1, -1); shot(L"player", 1, 2); shot(L"police", 1, 2, L"", 1); shot(L"wardrobe", 2, 0); shot(L"vehicles", 3, 0); shot(L"cars", 3, 0, L"", 1); shot(L"carlist", 3, 0, L"", 2); shot(L"vehicles2", 3, 10); shot(L"weapons", 4, 1); shot(L"world", 5, 1); shot(L"people", 5, 1, L"", 1); shot(L"camera", 5, 5, L"", 1); shot(L"teleport", 6, 0); shot(L"story", 7, 0); shot(L"money", 7, 0, L"", 1); shot(L"bond", 7, 1, L"", 1); shot(L"unlocks", 7, 3, L"", 1); shot(L"settings", 8, 6); shot(L"favourites_empty", 0, 0); shot(L"search", 1, 0, L"buff"); shot(L"search_money", 1, 0, L"wallet"); shot(L"toasts", 0, -2); shot(L"telemetry", 0, -3);
    { auto check = [&](bool ok, const char* n) { printf("%s  %s\n", ok ? "PASS" : "FAIL", n); bad += !ok; }; int most = 0; for (auto& x : sections()) if (x.title != L"Weapons") most = (std::max)(most, int(x.build().size())); printf("      %zu sections, %d rows at most\n", sections().size(), most); check(sections().size() == 9 && most <= 13, "few sections, short pages");
      using namespace shortcuts; const std::pair<const wchar_t*, const wchar_t*> old[] = {{L"Money > Keep wallet topped up", L"Story > Money > Keep wallet topped up"}, {L"Player > Noclip", L"Player > Movement > Noclip"}, {L"Extras > Telemetry", L"Settings > Telemetry"}, {L"Criminal record > Jason's profile > Psycho", L"Player > Police and criminal record > Jason's profile > Psycho"}, {L"World > Game speed", L"World > Camera and slow motion > Game speed"}, {L"Extras > Chaos mode", L"World > Chaos and fun > Chaos mode"}, {L"People > People around you", L"World > People > People around you"}, {L"Vehicles > Always clean", L"Vehicles > Repairs and protection > Always clean"}, {L"Relationship > Close", L"Story > Relationship > Close"}, {L"Missions > Jump to chapter 2", L"Story > Missions > Jump to chapter 2"}, {L"Player > Never wanted", L"Player > Police and criminal record > Never wanted"}};
      bool all = true; for (auto& [o, n] : old) { Item i, k; if (!findItem(o, i) || !findItem(n, k) || i.label != k.label) { all = false; printf("      lost: %ls\n", o); } } check(all, "favourites from before still find their rows"); Item i; check(!findItem(L"Extras > Nope", i) && !searchAll(L"wallet").empty() && !searchAll(L"noclip").empty(), "and search looks inside the new pages");
      bool rowsOk = true; for (auto& x : searchAll(L"a")) { Item f; if (!findItem(x.id, f)) { rowsOk = false; printf("      search row without a way back: %ls\n", x.id.c_str()); } } check(rowsOk, "what search finds can be a favourite"); }
    { using namespace shortcuts; bind('K' | kCtrl, L"car:buffalo", L"Buffalo"); bind('K', L"Player > God mode", L"God mode"); bind(VK_F7, L"Player > Heal", L"Heal"); setFavourite(L"car:buffalo", L"Buffalo", true); setFavourite(L"gun:00000001", L"Lost gun", true);
      shot(L"favourites", 0, 0); std::function<Items()> h; for (auto& i : sections()[8].build()) if (i.label == L"Hotkeys") h = i.page; uiSnapshotPage(g_data + L"\\hotkeys.png", 8, L"Hotkeys", h, 0); uiSnapshotPage(g_data + L"\\options_page.png", 0, L"Heal", [] { return options(L"Player > Heal", L"Heal", false); }, 1);
      uiTestPadMode(true, true); shot(L"pad_footer", 3, 9); uiTestPadMode(false, true); shot(L"nav_last", 0, -1); DeleteFileW((g_data + L"\\shortcuts.txt").c_str()); load(); }
    // pictures of vehicles, from the game's own store
    const bool store = argc > 2; auto wait = [](const wchar_t* m) { pics::Shown s; for (int k = 0; k < 600; ++k) { s = pics::get(m); if (s.state != pics::State::Loading) break; Sleep(5); } return s; };
    if (store) {
        auto check = [&](bool ok, const char* n) { printf("%s  %s\n", ok ? "PASS" : "FAIL", n); bad += !ok; }; extern HMODULE g_module;
        const DWORD t = GetTickCount(); pics::Shown s = wait(L"buffalo"); printf("      first picture after %lu ms\n", GetTickCount() - t); check(s.state == pics::State::Ready && s.pic && s.pic->w == 512, "the store is found by itself, a picture loads"); uiSnapshotCard(g_data + L"\\card.png", L"buffalo", L"Buffalo", L"", s);
        int ready = 0, none = 0; for (auto& c : sections()[3].build()) if (c.label == L"Spawn a vehicle") for (auto& k : c.page()) if (k.page) for (auto& v : k.page()) if (!v.picture.empty()) (wait(v.picture.c_str()).state == pics::State::Ready ? ready : none)++; printf("      %d with, %d without\n", ready, none); check(ready == 279 && none == 48, "every vehicle row has its picture, or says there is none");
        uiSnapshotCard(g_data + L"\\card_none.png", L"x", L"Freight Train", L"", wait(L"freight")); uiSnapshotCard(g_data + L"\\card_garage.png", L"comet7", L"My weekend car with a rather long name", L"Comet S2 Cabrio", wait(L"comet7"));
        const pics::Shown again = pics::get(L"comet7"); check(again.pic && again.pic == pics::get(L"comet7").pic, "a picture is kept, not read again"); for (auto m : {L"a1", L"a2", L"a3", L"a4"}) pics::get(m); check(wait(L"../..").state == pics::State::None, "a made-up name has none");
        { int ok = 0, no = 0, animals = 0, lost = 0; double wide = 0; for (auto& w : picture_keys::weapons) { const std::wstring p = guns::picture(u32(w.row)); const auto g = wait(p.c_str()); if (g.state == pics::State::Ready) { ++ok; wide = g.pic->w / double(g.pic->h); } else ++no; }
          Item m; for (auto n : {L"crm_raccoon_northern_f_00", L"crb_chicken_leghorn_m_00", L"crb_dodo_generic_f_02"}) if (findItem(L"ped:" + std::wstring(n), m) && !m.picture.empty() && wait(m.picture.c_str()).state == pics::State::Ready) ++animals; else ++lost;
          printf("      weapons: %d with, %d without, %.2f wide; animals %d, %d\n", ok, no, wide, animals, lost); check(ok > 50 && ok > no * 4 && animals > 0, "weapons and animals have pictures too"); const auto key = guns::picture(0xD20C3144); if (!key.empty()) uiSnapshotCard(g_data + L"\\card_gun.png", key, L"AdB FRA", L"", wait(key.c_str())); if (!m.picture.empty()) uiSnapshotCard(g_data + L"\\card_animal.png", m.picture, L"Dodo", L"", wait(m.picture.c_str())); }
        Item f; check(findItem(L"car:buffalo", f) && f.picture == L"buffalo" && !searchAll(L"buffalo").empty() && searchAll(L"buffalo")[0].picture == L"buffalo", "also in search and favourites");
    }
    // the live overlay, off-screen, driven through the keyboard hook's own code
    auto check = [&](bool ok, const char* n) { printf("%s  %s\n", ok ? "PASS" : "FAIL", n); bad += !ok; };
    g_testView = {-9000, -9000, -7080, -7920}; std::thread(uiThread).detach(); Sleep(500);
    const HWND h = FindWindowW(L"DiVIneOverlay", nullptr); check(h != nullptr, "overlay window exists");
    auto soon = [](auto f) { const DWORD t = GetTickCount(); while (!f() && GetTickCount() - t < 3000) Sleep(5); printf("      %lu ms\n", GetTickCount() - t); return bool(f()); };
    auto press = [&](int vk) { const bool e = uiTestKey(vk); Sleep(60); return e; };
    check(!press(VK_DOWN), "arrow keys reach the game while the menu is closed");
    check(press(VK_F3) && soon([] { return bool(g_menuOpen); }), "F3 opens the menu"); Sleep(250);
    auto visible = [] { int n = 0; for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"DiVIneOverlay", nullptr)) != nullptr;) { RECT r; DWORD pid; GetWindowThreadProcessId(w, &pid); GetWindowRect(w, &r); n += pid == GetCurrentProcessId() && IsWindowVisible(w) && r.right - r.left > 600; } return n; };
    check(soon([&] { return visible() == 1; }), "menu window is showing"); check(!press('W'), "W still reaches the game with the menu open");
    for (int i = 0; i < 8; ++i) press(VK_DOWN);   // the pictures above left it on the first section
    press(VK_RETURN); for (int i = 0; i < 6; ++i) press(VK_DOWN);
    check(!optTelemetry && press(VK_RETURN) && soon([] { return bool(optTelemetry); }), "Settings > Telemetry switches on");
    press(VK_TAB); check(soon([] { return bool(g_typing); }) && press('B'), "typing in search is kept from the game"); press(VK_ESCAPE); check(soon([] { return !g_typing; }) && g_menuOpen, "Esc leaves search");
    Sleep(1300); { std::ifstream f(g_data + L"\\DiVIne.ini"); std::string t((std::istreambuf_iterator<char>(f)), {}); check(t.find("telemetry=1") != std::string::npos, "settings are saved"); }
    optTelemetry = false; loadOptions(); check(optTelemetry, "settings load again");
    // favourites and hotkeys, on the row that is selected: Extras > Telemetry
    g_testMods = 0; const std::wstring tele = L"Settings > Telemetry"; using namespace shortcuts;
    press(VK_RETURN); for (int i = 0; i < 6; ++i) press(VK_DOWN); press(VK_F4); press(VK_RETURN); check(soon([&] { return isFavourite(tele); }), "F4, Enter keeps a row in Favourites");
    press(VK_DOWN); press(VK_RETURN); check(soon([] { return bool(g_typing); }), "Set hotkey waits for a key"); press('W'); Sleep(100); check(!keyOf(tele) && g_typing, "W is refused");
    press(VK_F7); check(soon([&] { return keyOf(tele) == VK_F7; }) && !g_typing, "F7 becomes its hotkey"); printf("      bound: %ls (%x)\n", keyName(keyOf(tele)).c_str(), keyOf(tele));
    { const bool was = optTelemetry; check(press(VK_F7) && soon([&] { return optTelemetry != was; }), "the hotkey works with the menu open"); }
    if (store) {                                                 // the card, beside the menu
        auto card = [&] { for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"DiVIneOverlay", nullptr)) != nullptr;) { DWORD pid; GetWindowThreadProcessId(w, &pid); RECT r; GetWindowRect(w, &r); if (pid == GetCurrentProcessId() && IsWindowVisible(w) && r.right - r.left == 400) return r; } return RECT{}; }; const LONG menuRight = -9000 + 40 + 656;
        press(VK_TAB); for (char c : std::string("BUFFALO")) press(c); check(soon([&] { return card().right != 0; }) && card().left > menuRight && card().right < -7080, "a vehicle is selected: its picture is beside the menu"); optSide = 1; check(soon([&] { return card().right && card().right < -7080 - 40 - 656; }), "on the other side when the menu is on the right"); optSide = 0;
        optPictures = false; check(soon([&] { return !card().right; }), "off in Settings: no card"); optPictures = true; check(soon([&] { return card().right != 0; }), "and back"); g_testView = {-9000, -9000, -8000, -7920}; check(soon([&] { return !card().right; }), "a window too narrow for it does without"); g_testView = {-9000, -9000, -7080, -7920}; check(soon([&] { return card().right != 0; }), "a wide one has it again");
        press(VK_F3); check(soon([&] { return !card().right; }), "it closes with the menu"); press(VK_F3); Sleep(300); press(VK_ESCAPE); Sleep(200); check(!card().right, "no card on other rows");
    }
    load(); check(isFavourite(tele) && keyOf(tele) == VK_F7, "favourites and hotkeys load again");
    press(VK_BACK); press(VK_BACK);
    press(VK_BACK); check(soon([] { return !g_menuOpen; }), "Backspace closes from the sidebar"); Sleep(200); check(soon([&] { return visible() == 0; }), "menu window hides");
    { const bool was = optTelemetry; check(press(VK_F7) && soon([&] { return optTelemetry != was; }) && !g_menuOpen, "the hotkey works with the menu closed"); g_testMods = kShift; { const bool was2 = optTelemetry; check(press(VK_F7) && soon([&] { return optTelemetry != was2; }), "also while sprinting"); } g_testMods = 0; check(!press(VK_F8) && !press(VK_F4), "other keys, F4 too, stay the game's"); }
    { Item i; check(findItem(L"car:" + std::wstring(L"buffalo"), i) && i.kind == Kind::Action, "a vehicle can be found by its id"); check(findItem(L"Vehicles > Spawn a vehicle", i) && i.kind == Kind::Link && !findItem(L"Vehicles > Nope", i) && !findItem(L"car:nope", i), "a page can, and what isn't there can't");
      check(findItem(L"Criminal record > Jason's profile > Psycho", i), "a row two pages down can"); int miss = 0, rows = 0; for (auto& s : sections()) for (auto& r : s.build()) if (r.kind != Kind::Info) { Item f; ++rows; if (!findItem(r.id.empty() ? s.title + kSep + r.label : r.id, f) || f.label != r.label) { ++miss; printf("      can't find %ls > %ls\n", s.title.c_str(), r.label.c_str()); } } printf("      %d rows\n", rows); check(!miss, "every row of every section can be a favourite"); }
    bind('K' | kCtrl, L"car:buffalo", L"Buffalo"); bind('K', L"Player > God mode", L"God mode"); check(match('K', kCtrl) == ('K' | kCtrl) && match('K', 0) == 'K' && match('K', kShift) == 'K' && !match('J', 0), "Ctrl + K and K are two keys, and sprinting doesn't block one");
    bind(VK_F7, L"Player > Heal", L"Heal"); check(!keyOf(tele) && hotkeys().size() == 3, "a key belongs to one thing"); setFavourite(L"car:buffalo", L"Buffalo", true); setFavourite(L"gun:00000001", L"Lost gun", true);
    { std::function<Items()> h; for (auto& i : sections()[8].build()) if (i.label == L"Hotkeys") h = i.page; check(h && h().size() == 3, "Settings > Hotkeys lists them"); }
    unbind(L"Player > Heal"); check(!keyOf(L"Player > Heal"), "a hotkey can be removed");
    // a controller, fed the way the pad thread does it: down, held, up
    { using namespace pad; uint32_t held = 0; auto feed = [&](int ms) { State s; s.connected = s.playstation = true; s.buttons = held; for (int k = 0; k <= ms / 10; ++k) { padFeed(s, GetTickCount64() / 1000.0); Sleep(10); } };
      auto tap = [&](uint32_t b, int ms = 40) { held |= b; feed(ms); held &= ~b; feed(30); };
      feed(50); check(padHidden() == 0, "nothing is hidden from the game while the menu is closed"); tap(A); tap(Left); check(!g_menuOpen && !padHidden(), "single buttons don't open it and stay the game's");
      held = Left; feed(40); check(!g_menuOpen, "D-pad left alone doesn't open it"); held |= R1; feed(40); check(soon([] { return bool(g_menuOpen); }), "D-pad left + R1 opens the menu");
      check((padHidden() & (A | B | Up | Left | R1)) == (A | B | Up | Left | R1) && !(padHidden() & (Start | Select | L3 | R3)), "the menu's buttons are hidden, pause isn't"); feed(600); check(g_menuOpen, "holding the combo doesn't close it again"); held = 0; feed(200);
      // Search > "telemetry" > switch it off, all with the pad
      optTelemetry = true; tap(Y); check(soon([] { return bool(g_typing); }), "Triangle opens search with the keyboard");
      tap(Right); tap(Right); tap(Right); tap(Right); tap(A);  // q w e r [t]
      auto go = [&](uint32_t b, int n) { while (n--) tap(b); };
      go(Left, 2); tap(A); tap(Down); go(Right, 6); tap(A); tap(X); tap(A);  // e, l, delete it, l again
      tap(Up); go(Left, 6); tap(A); go(Down, 2); go(Right, 4); tap(A);  // e, m
      tap(Down); check(g_typing, "still typing on the bottom row"); tap(Right); tap(A); check(soon([] { return !g_typing; }) && g_menuOpen, "Done shows the results as a list");
      tap(A); check(soon([] { return !optTelemetry; }), "Cross uses the first result: Telemetry off");
      tap(B); tap(B); check(soon([] { return !g_menuOpen; }), "Circle goes back, then closes");
      held = Left; feed(20); held |= R1; feed(60); held = 0; feed(200); check(g_menuOpen, "opens again"); held = B; feed(60); check(soon([] { return !g_menuOpen; }) && (padHidden() & B), "the Circle that closed the menu is still hidden while held"); held = 0; feed(200); check(!padHidden(), "and free once released");
      optPad = false; held = Left; feed(20); held |= R1; feed(60); held = 0; feed(50); check(!g_menuOpen && !padHidden(), "Controller off: the combo does nothing"); }
    fflush(stdout); TerminateProcess(GetCurrentProcess(), bad);
}
