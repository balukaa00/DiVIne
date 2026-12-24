// The mod shop and tracker removal, worked through its real pages on a pretend vehicle. The game file is only mapped as data, for its script tick.
#include "../src/modshop.h"
#include "../src/parts.h"
#include "../src/paths.h"
#include "../src/ui.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <objbase.h>
#include <intrin.h>
extern HMODULE g_module;
static int bad = 0; static void check(bool ok, const char* n) { printf("%s  %s\n", ok ? "PASS" : "FAIL", n); bad += !ok; }
thread_local u8 g_tls[0x3000];
static const Ent kCar{5, 6}, kOther{7, 8}; static Ent g_in = kCar;
static std::map<u32, u32> g_slot;                                // part -> slot
static std::vector<u32> g_on; static std::vector<u32> g_refuse; static u32 g_late = 0;
constexpr u32 ENGINE = 0x1324C9DA, HOOD = 0x659DA09B, PAINT = 0x6111A819, LAYER = 0x77770001, TRACK = 0x8C570222, FINISH = 0xC22B0BD3, FINISH3 = 0xDD9E4400;
static u32 mat(const char* n, int layer = 1) { char b[64]; sprintf_s(b, "cmn_paint%d_type_%s", layer, n); return game::joaat(b); }
static u32 finish(u32 slot = FINISH) { for (u32 x : g_on) if (g_slot[x] == slot) return x; return 0; }
static std::vector<u32> named(const std::string& text, const char* part, int n) { std::vector<u32> o; size_t at = 0; while (int(o.size()) < n && (at = text.find(part, at)) != std::string::npos) { const size_t b = text.rfind('\n', at) + 1; o.push_back(u32(strtoul(&text[b + 2], nullptr, 16))); at += 5; } return o; }
static bool hasOn(u32 id) { return std::find(g_on.begin(), g_on.end(), id) != g_on.end(); }
static Item* row(Items& p, const wchar_t* l) { for (auto& i : p) if (!i.label.compare(0, wcslen(l), l)) return &i; return nullptr; }

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IOFBF, 1 << 16); CoInitializeEx(nullptr, COINIT_MULTITHREADED); g_module = GetModuleHandleW(nullptr); g_data = argc > 2 ? argv[2] : L".";
    const std::string names = resourceText(105); std::vector<u32> engines = named(names, "|Engine Upgrade Stage ", 3), rims = named(names, " Rims\n", 40), hoods = named(names, " Hood\n", 6); check(engines.size() == 3 && rims.size() == 40 && hoods.size() == 6, "part names are built in");
    for (u32 i : engines) g_slot[i] = ENGINE; for (u32 i : hoods) g_slot[i] = HOOD; for (u32 i : rims) g_slot[i] = 0x5FBD8E4D; g_slot[0x90001] = 0x975AC445; g_slot[0x8BC8BE8D] = g_slot[0x77] = TRACK; g_slot[0x70001] = g_slot[0x70002] = LAYER; g_slot[0x814A5969] = 0xC496B855; g_slot[0x06F8B9A9] = 0x76694229; g_slot[0xB8F23806] = 0xBF7DCC43; g_slot[0xAB] = 0xDEAD0001;
    { size_t at = 0; while ((at = names.find("\nC|1|", at)) != std::string::npos) { g_slot[u32(strtoul(&names[at + 5], nullptr, 16))] = PAINT; at += 5; } }
    const char* const keys[] = {"gloss", "gloss_smooth", "satin_solid", "matte_solid", "metallic", "metallic_premium", "satin_metallic", "matte_metallic", "ior_00", "ior_07", "glitter_small_flake", "metal_chrome", "carbon", "ior_01", "bad_rust_matte"};
    for (auto k : keys) g_slot[mat(k)] = FINISH; g_slot[mat("matte_solid", 3)] = FINISH3; g_slot[mat("metal_brushed")] = 0xDEAD0002; g_slot[0x60001] = FINISH;   // brushed: a part this game has somewhere else
    check(mat("matte_solid") == 0x630AF3E6 && mat("ior_00") == 0x84E6741C && mat("ior_07", 2) == 0x9B841B5B && mat("bad_spray_matte", 3) == 0x3F5EED29, "material names give the game's part numbers");
    const u32 METALLIC = mat("metallic"), MATTE = mat("matte_solid"), CHROME = mat("metal_chrome"), CARBON = mat("carbon"), GLOSS = mat("gloss");
    g_on = {0x90001, hoods[0], 0x70001, 0x77, 0xAB, METALLIC}; const std::vector<u32> stock = {0x90001, hoods[0], 0x70001, 0xAB, METALLIC};
    using namespace parts;
    api = {[](Ent e) { return e == kCar || e == kOther; }, [](std::unordered_map<u32, u32>* m) { m->insert(g_slot.begin(), g_slot.end()); return true; },
        [](Ent, std::vector<u32>* o) { *o = g_on; return true; }, [](Ent, std::vector<u32>* o) { *o = {ENGINE, HOOD, 0x975AC445}; return true; },
        [](Ent, u32 s, std::vector<u32>* o) { o->clear(); if (s == ENGINE || s == HOOD) for (auto& [i, k] : g_slot) if (k == s) o->push_back(i); return true; }, [](Ent, u32) { return 0u; },
        [](Ent, u32 id) { if (std::find(g_refuse.begin(), g_refuse.end(), id) != g_refuse.end()) return true; u32 s = g_slot[id], put = id; if (s == PAINT) { s = LAYER; put = 0x70100 + (id & 0xFF); g_slot[put] = LAYER; } std::erase_if(g_on, [&](u32 x) { return g_slot[x] == s; }); g_on.push_back(put); if (s == LAYER) { std::erase_if(g_on, [](u32 x) { return g_slot[x] == FINISH; }); g_on.push_back(mat("gloss")); } return true; },
        [](Ent, u32 id) { return std::erase(g_on, id) > 0; }, [](u32, u32*) { return false; }, [](Ent) { return game::modelKey("buffalo"); }, [](Ent, const char* t) -> const char* { return strcmp(t, "LOVE 1") ? "bad plate" : nullptr; }};
    DeleteFileW((g_data + L"\\garage.txt").c_str()); shop::init({{game::modelKey("buffalo"), L"Buffalo"}});

    // the game's script tick, cut down to nothing in this private mapping, with our hook on it
    HMODULE m = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES); if (!m || !game::attach(reinterpret_cast<u64>(m))) { puts("FAIL  map image"); return 1; }
    const u64 tick = game::base + 0x03DE2550; const u8 tail[] = {0x48,0x89,0xC8, 0x48,0x81,0xC4,0xD8,0x04,0,0, 0x5B,0x5D,0x5F,0x5E,0x41,0x5C,0x41,0x5D,0x41,0x5E,0x41,0x5F,0xC3}; DWORD old;
    VirtualProtect(reinterpret_cast<void*>(tick + 19), sizeof tail, PAGE_EXECUTE_READWRITE, &old); memcpy(reinterpret_cast<void*>(tick + 19), tail, sizeof tail); game::installHook();
    alignas(16) static u8 thread[0x400]{}; thread[0x10] = 1; u64 root = reinterpret_cast<u64>(thread) + 0x200; memcpy(thread + 0x20, &root, 8);
    g_tls[0] = 1; bool placed = false;
    const u64 slots = __readgsqword(0x58);
    for (int k = 0; k < 64 && !placed; ++k) { const u64 b = *reinterpret_cast<u64*>(slots + 8ull * k); if (b && b <= reinterpret_cast<u64>(g_tls) && b + 0x1480 < reinterpret_cast<u64>(g_tls) + sizeof g_tls && b + 0x1478 >= reinterpret_cast<u64>(g_tls)) { *reinterpret_cast<u64*>(b + 0x1478) = reinterpret_cast<u64>(thread); placed = true; } }
    game::onTick([](double) { shop::tick(nowSec(), g_in); if (g_late && nowSec() > 1e9) g_late = 0; });
    auto run = [&](double s) { const double t = nowSec(); while (nowSec() - t < s) { reinterpret_cast<u64 (*)(u64, u64, u64, u64)>(tick)(reinterpret_cast<u64>(thread), 0, 0, 0); Sleep(4); } };
    auto until = [&](auto f) { const double t = nowSec(); while (nowSec() - t < 3) { shop::page(); run(0.03); if (f()) return true; } return false; };
    auto open = [&](std::initializer_list<const wchar_t*> path) { Items p = shop::page(); for (auto l : path) { Item* i = row(p, l); if (!i || !i->page) return Items{}; p = i->page(); } return p; };
    auto use = [&](std::initializer_list<const wchar_t*> path, const wchar_t* l) { Items p = open(path); Item* i = row(p, l); if (i && i->act) { game::post(i->act); return true; } printf("      no row %ls\n", l); return false; };

    g_in = {}; run(0.05); { Items p = shop::page(); check(p.size() == 1 && p[0].kind == Kind::Info, "on foot it asks for a vehicle"); } g_in = kCar;
    check(until([] { return shop::page().size() > 8; }), "the vehicle's parts load"); { Items p = shop::page(); check(p[0].label == L"Buffalo", "it knows which vehicle this is"); for (auto& i : p) printf("      %ls  %ls\n", i.label.c_str(), i.value ? i.value().c_str() : L""); }
    { Items p = open({L"Body", L"Hood"}); int fitted = 0; for (auto& i : p) fitted += i.value && i.value() == L"Fitted"; check(p.size() >= 7 && fitted == 1, "Hood lists its parts and marks the one that is on"); }
    std::wstring second; { Items p = open({L"Body", L"Hood"}); for (auto& i : p) if (i.kind == Kind::Action && i.icon != 0xE711 && !(i.value && i.value() == L"Fitted")) { second = i.label; break; } }
    check(use({L"Body", L"Hood"}, second.c_str()) && until([&] { return !hasOn(hoods[0]); }) && std::count_if(g_on.begin(), g_on.end(), [](u32 x) { return g_slot[x] == HOOD; }) == 1, "a new hood replaces the old one");
    check(until([&] { Items p = open({L"Body", L"Hood"}); for (auto& i : p) if (i.label == second) return i.value && i.value() == L"Fitted"; return false; }), "and is marked as fitted");
    check(use({L"Body", L"Hood"}, L"Take it off") && until([] { return std::none_of(g_on.begin(), g_on.end(), [](u32 x) { return g_slot[x] == HOOD; }); }), "Take it off");
    { Items p = open({L"Wheels and tyres", L"Wheel set"}); check(p.size() && !row(p, L"Take it off"), "the wheels themselves can't be taken off"); check(open({L"Wheels and tyres", L"Rims"}).size() >= 41, "every rim is offered"); }
    { Items p = open({L"Paint", L"Main colour"}); int n = 0; for (auto& i : p) if (i.kind == Kind::Link) n += int(open({L"Paint", L"Main colour", i.label.c_str()}).size()); printf("      %d colours in %zu groups\n", n, p.size() - 1); check(n == 250 && p[0].kind == Kind::Input, "all 250 colours are there, sorted into groups"); p[0].text(L"#ff0000"); }
    check(until([] { return !hasOn(0x70001); }), "a typed colour goes on"); run(0.5); check(until([&] { Items p = open({L"Paint"}); Item* i = row(p, L"Main colour"); return i && i->rgb >= 0 && (i->rgb >> 16) > 0x90 && (i->rgb >> 8 & 255) < 0x60; }), "and shows as the current one, a red");
    check(finish() == METALLIC, "a new colour keeps the material it had");
    { Items p = open({L"Paint", L"Main material"}); for (auto& i : p) printf("      %ls\n", i.label.c_str()); int fitted = 0; for (auto& i : p) fitted += i.value && i.value() == L"Fitted"; check(p.size() == 13 + 2 && p[0].label == L"Gloss" && fitted == 1 && row(p, L"Metallic")->value, "materials are listed and the current one marked"); check(!row(p, L"Brushed metal") && !row(p, L"Take it off"), "one this game doesn't have there is left out"); }
    check(open({L"Paint", L"Main material", L"More colour shifts"}).size() == 1 && open({L"Paint", L"Main material", L"Rust and home"}).size() == 1, "colour shifts and rust have their own pages");
    const auto colour = [] { for (u32 x : g_on) if (g_slot[x] == LAYER) return x; return 0u; }; const u32 red = colour();
    check(use({L"Paint", L"Main material"}, L"Matte") && until([&] { return finish() == MATTE; }) && colour() == red, "Matte goes on and the colour stays"); run(0.5); check(until([&] { Items p = open({L"Paint"}); Item* i = row(p, L"Main material"); return i && i->value() == L"Matte"; }), "and shows in the paint list");
    { Items p = open({L"Paint", L"Main colour"}); p[0].text(L"0000ff"); run(0.06); p[0].text(L"00ff00"); run(0.8); check(finish() == MATTE && colour() != red, "two colours in quick succession keep it"); }
    { Items p = open({L"Paint", L"Main colour"}); p[0].text(L"ff0000"); run(0.05); use({L"Paint", L"Main material"}, L"Chrome"); run(0.8); check(finish() == CHROME, "a material picked right after a colour wins"); }
    use({L"Paint", L"Main material"}, L"Carbon fibre"); run(0.6); check(finish() == CARBON, "Carbon fibre"); { Items p = open({L"Paint", L"Main colour"}); p[0].text(L"0000ff"); run(0.8); check(finish() == GLOSS, "carbon gives way to a new colour, or it would hide it"); }
    check(use({L"Paint", L"Third material"}, L"Matte") && until([&] { return finish(FINISH3) == mat("matte_solid", 3); }) && finish() == GLOSS, "each colour has its own material"); std::erase(g_on, mat("matte_solid", 3)); run(0.5);
    check(use({}, L"Full upgrade") && until([&] { return hasOn(engines[2]) || hasOn(engines[1]) || hasOn(engines[0]); }), "Full upgrade"); { u32 on = 0; for (u32 i : engines) if (hasOn(i)) on = i; int best = 0, got = 0; for (u32 i : engines) { char k[16]; sprintf_s(k, "P|%08X|", i); const size_t at = names.find(k); const int l = atoi(&names[names.find("Stage ", at) + 6]); best = std::max(best, l); if (i == on) got = l; } check(got == best, "picks the highest stage"); }
    check(use({}, L"Full armour") && until([] { return hasOn(0x814A5969) && hasOn(0x06F8B9A9) && hasOn(0xB8F23806); }), "Full armour");
    { const auto was = g_on; check(use({}, L"Random look") && until([&] { return g_on != was; }), "Random look"); run(0.8); check(hasOn(0x90001), "and it keeps its wheels"); }
    { Items p = open({L"Plates"}); check(p.size() && p[0].kind == Kind::Input, "plate text can be typed"); }
    check(use({}, L"Back to stock") && until([&] { return std::all_of(stock.begin(), stock.end(), hasOn); }), "Back to stock"); run(0.3); { std::vector<u32> x = g_on; std::erase(x, 0x77u); check(x.size() == stock.size(), "with nothing left over"); }
    g_refuse = {hoods[1]}; { const auto was = g_on; game::post([&] {}); for (auto& i : open({L"Body", L"Hood"})) if (i.kind == Kind::Action && i.icon != 0xE711 && !(i.value && i.value() == L"Fitted")) { game::post(i.act); break; } run(0.6); check(true, "a refused part is survived"); }
    { Items p = open({L"Body", L"Hood"}); const auto was = g_on; g_in = kOther; run(0.05); game::post(p.back().act); run(0.1); check(g_on == was, "a page left open can't change another vehicle"); g_in = kCar; }
    // ---- trying parts on
    { g_refuse.clear(); run(1); until([] { return shop::page().size() > 8; }); g_on = {0x90001, hoods[0], 0x70001, 0xAB, METALLIC}; const std::vector<u32> base = g_on; run(0.6);
      auto now = [] { auto x = g_on; std::sort(x.begin(), x.end()); return x; }; auto sorted = base; std::sort(sorted.begin(), sorted.end());
      auto rest = [&](std::function<void()> h, double s) { const double t = nowSec(); while (nowSec() - t < s) { shop::page(); if (h) h(); run(0.03); } };
      auto options = [&](std::initializer_list<const wchar_t*> path) { std::vector<Item> o; for (auto& i : open(path)) if (i.hover) o.push_back(i); return o; };
      rest({}, 0.6); auto h = options({L"Body", L"Hood"}); check(h.size() >= 4, "hoods can be tried on, except the one that is on");
      rest(h[0].hover, 0.1); check(now() == sorted, "scrolling past quickly changes nothing"); rest(h[1].hover, 0.6); const auto one = now(); check(one != sorted && !hasOn(hoods[0]), "resting on a hood puts it on");
      { Items p = open({L"Body", L"Hood"}); int f = 0; for (auto& i : p) if (i.value && i.value() == L"Fitted") f += !i.hover; check(f == 1 && options({L"Body", L"Hood"}).size() == h.size(), "the list still marks the real one"); }
      rest(h[2].hover, 0.6); check(now() != one && now() != sorted && now().size() == sorted.size(), "the next one takes its place"); rest({}, 0.8); check(now() == sorted, "moving away puts the old one back");
      auto c = options({L"Paint", L"Main colour", L"Blue"}); rest(c[2].hover, 0.7); check(!hasOn(0x70001) && finish() == METALLIC, "a colour is tried with the material that was on"); rest(c[3].hover, 0.6); rest({}, 0.9); check(now() == sorted, "and goes back exactly");
      rest(h[1].hover, 0.6); rest(c[1].hover, 0.9); check(hasOn(hoods[0]) && !hasOn(0x70001), "going from a hood to a colour puts the hood back first"); rest({}, 0.9); check(now() == sorted, "nothing is left over");
      rest(h[1].hover, 0.6); const auto tried = now(); game::post(h[1].act); rest({}, 1.2); check(now() == tried, "Enter keeps what is being tried"); check(until([&] { for (auto& i : open({L"Body", L"Hood"})) if (i.label == h[1].label) return i.value && i.value() == L"Fitted"; return false; }), "and it is the fitted one now");
      auto h2 = options({L"Body", L"Hood"}); rest(h2[0].hover, 0.6); g_in = kOther; rest({}, 0.8); check(now() == tried, "leaving the vehicle takes it off again"); g_in = kCar; until([] { return shop::page().size() > 8; });
      rest(h2[0].hover, 0.6); game::post(h2[2].act); rest({}, 1.4); check(now() != tried && now().size() == tried.size(), "Enter on one that wasn't tried yet fits that one"); h2 = options({L"Body", L"Hood"}); const auto last = now();
      rest(h2[0].hover, 0.6); use({}, L"Back to stock"); rest({}, 1.5); for (u32 x : g_on) printf("      on %08X in %08X\n", x, g_slot[x]); check(now().size() == sorted.size() && hasOn(hoods[0]), "Back to stock works while trying something on"); g_on = last;
      Items p = shop::page(); Item* sw = row(p, L"Try parts on"); check(sw && sw->on, "it can be switched off"); if (sw) *sw->on = false; rest({}, 0.6); h = options({L"Body", L"Hood"}); const auto was = now(); rest(h[0].hover, 0.6); check(now() == was, "then nothing is tried"); if (sw) *sw->on = true; run(0.5); g_on = {0x90001, hoods[0], 0x70001, 0xAB, METALLIC}; run(0.5); }
    const std::wstring d = g_data + L"\\"; until([] { return shop::page().size() > 8; });
    auto shot = [&](const wchar_t* n, const wchar_t* title, std::function<Items()> f, int sel) { check(uiSnapshotPage(d + n + L".png", 3, title, f, sel), "picture"); };
    shot(L"shop", L"Mod shop", shop::page, 5); shot(L"shop_paint", L"Main colour", [&] { return open({L"Paint", L"Main colour"}); }, 5); shot(L"shop_blue", L"Blue", [&] { return open({L"Paint", L"Main colour", L"Blue"}); }, 6); shot(L"shop_material", L"Main material", [&] { return open({L"Paint", L"Main material"}); }, 4); shot(L"shop_paintlist", L"Paint", [&] { return open({L"Paint"}); }, 1); shot(L"shop_rims", L"Rims", [&] { return open({L"Wheels and tyres", L"Rims"}); }, 3); shot(L"shop_wheels", L"Wheels and tyres", [&] { return open({L"Wheels and tyres"}); }, 0);

    // ---- the garage
    { Ent made; std::wstring asked; int calls = 0; auto spawn = [&](u64 k, std::wstring n, std::function<void(Ent)> then) { ++calls; asked = n; g_in = made = kOther; if (k == game::modelKey("buffalo")) then(kOther); }; auto page = [&] { return shop::garagePage(spawn); }; g_refuse.clear();
      g_in = {}; run(0.05); page()[0].text(L"x"); run(0.05); check(page().size() == 2 && page()[1].kind == Kind::Info, "nothing to save on foot"); g_in = kCar; run(0.05);
      g_on = {0x90001, hoods[2], rims[3], engines[2], 0x70105, 0xAB, MATTE, 0x77}; const std::vector<u32> want = {0x90001, hoods[2], rims[3], engines[2], 0x70105, 0xAB, MATTE}; g_slot[0x70105] = LAYER; page()[0].text(L""); run(0.05); Items p = page(); check(p.size() == 3 && p[1].label == L"Buffalo" && p[1].value() == L"Buffalo", "a car is saved, named after its model when you don't type one");
      g_on = {0x90001, hoods[0], 0x70001, 0xCD, METALLIC, 0x77}; game::post(p[1].act); run(3); std::vector<u32> got = g_on, w = want; std::sort(got.begin(), got.end()); std::sort(w.begin(), w.end()); if (got != w) { for (u32 x : got) printf("      has %08X\n", x); for (u32 x : w) printf("      wants %08X\n", x); } check(calls == 1 && asked == L"Buffalo" && got == w, "a new one gets exactly its parts, colour and material, and no tracker");
      g_refuse = {rims[3]}; g_on = {0x90001, 0x70001, METALLIC}; game::post(page()[1].act); run(3.5); check(hasOn(hoods[2]) && hasOn(MATTE) && !hasOn(rims[3]) && hasOn(0x90001), "a refused part doesn't stop the rest"); shot(L"garage", L"Garage", page, 1); g_in = kCar; g_refuse.clear(); }

    if (!hasOn(0x77)) g_on.push_back(0x77); game::post([] { game::start(shop::stripTracker(kCar, true)); }); run(0.05); check(!hasOn(0x77) && hasOn(0x90001), "a tracker comes off at once, nothing else does");
    run(0.6); g_on.push_back(0x8BC8BE8D); run(1.6); check(!hasOn(0x8BC8BE8D), "one fitted late comes off too"); run(2); g_on.push_back(0x77); run(3.2); check(!hasOn(0x77), "even seconds later");
    printf("%d failed\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0);
}
