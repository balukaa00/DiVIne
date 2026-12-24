// The spots are GTAVIMap's (jeanropke), as GTA6Help publishes them. That a marker needs a style the map draws, a pointer to be removed and
// a modifier for its colour was found by VISE and ViceHook (MIT). The game has room for only so many, so just the nearest are put up.
#include "markers.h"
#include "items.h"
#include "paths.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
using namespace game;

namespace markers { OptB on("markers", false); }
namespace {
constexpr u64 N_ADD = 0x09692FFDAAB262AC, N_REMOVE = 0xB8555AB50D3C3625, N_EXISTS_BLIP = 0xBF7F4C4E327D05E8, N_MODIFY = 0x40E921D099D2C9B5;
constexpr u32 kDot = 0xFAAB68A9;                                 // BLIP_STYLE_FRIENDLY: a small dot
constexpr u32 Red = 0x4A03AC42, Green = 0x0493C56C, Light = 0xBAA4FFB4, Yellow = 0x020EAFA0, Gold = 0x1AD05544, Orange = 0x5496DDC0, Purple = 0x3B249995, Pink = 0x550E9B04, White = 0x3E772F40, Grey = 0x4BDC0561;
struct Kind_ { const wchar_t* name; const wchar_t* colour; u32 modifier; int rgb; bool pickup; OptB show; int all = 0; };   // pickup: being there on foot is as good as having it
Kind_ kKinds[] = {
    {L"Trading cards", L"Yellow", Yellow, 0xFFD464, true, {"map_cards", true}}, {L"Meteorites", L"Purple", Purple, 0xAA81DE, true, {"map_meteorites", true}}, {L"Luxury watches", L"White", White, 0xFFFFFF, true, {"map_watches", true}}, {L"Doubloons", L"Gold", Gold, 0xFAB708, true, {"map_doubloons", true}},
    {L"Cocaine flamingos", L"Pink", Pink, 0xFF74A6, true, {"map_flamingos", true}}, {L"Hidden packages", L"Red", Red, 0xD8303A, true, {"map_packages", true}}, {L"Yellow loot boxes", L"Yellow", Yellow, 0xFFD464, true, {"map_loot", true}}, {L"SCOOP containers", L"Light blue", Light, 0x5DD5F0, true, {"map_scoop", false}},
    {L"Magazines, books and comics", L"Green", Green, 0x49AC59, true, {"map_reading", true}}, {L"Style magazines", L"Green", Green, 0x49AC59, true, {"map_style", true}}, {L"Tattoo magazines", L"Green", Green, 0x49AC59, true, {"map_tattoo", true}}, {L"Book swaps", L"Green", Green, 0x49AC59, false, {"map_swaps", false}},
    {L"Kenton's relics", L"Gold", Gold, 0xFAB708, true, {"map_relics", true}}, {L"Kenton dive sites", L"Light blue", Light, 0x5DD5F0, false, {"map_dives", false}}, {L"Underwater discoveries", L"Light blue", Light, 0x5DD5F0, false, {"map_underwater", false}}, {L"Messages in bottles", L"Light blue", Light, 0x5DD5F0, true, {"map_bottles", true}},
    {L"Clothing pickups", L"White", White, 0xFFFFFF, true, {"map_clothing", true}}, {L"Unique weapons", L"Red", Red, 0xD8303A, true, {"map_weapons", true}}, {L"Unique playlists", L"Pink", Pink, 0xFF74A6, true, {"map_playlists", true}}, {L"Ahol street art", L"Orange", Orange, 0xAB5215, false, {"map_ahol", false}},
    {L"1010 murals", L"Orange", Orange, 0xAB5215, false, {"map_murals", false}}, {L"WAiNK scans", L"Light blue", Light, 0x5DD5F0, false, {"map_waink", false}}, {L"Kirk's effigies", L"Orange", Orange, 0xAB5215, false, {"map_effigies", false}}, {L"Kitty Litter labs", L"Red", Red, 0xD8303A, false, {"map_labs", false}},
    {L"Meditation spots", L"Purple", Purple, 0xAA81DE, false, {"map_meditation", false}}, {L"Rare animals", L"Green", Green, 0x49AC59, false, {"map_animals", false}}, {L"Easter eggs", L"Purple", Purple, 0xAA81DE, false, {"map_eggs", false}}, {L"Stunt jumps", L"Orange", Orange, 0xAB5215, false, {"map_stunts", false}},
    {L"Under the bridges", L"Grey", Grey, 0x888888, false, {"map_bridges", false}}, {L"BASE jumps", L"Orange", Orange, 0xAB5215, false, {"map_base", false}}, {L"Knife flights", L"Grey", Grey, 0x888888, false, {"map_knife", false}}, {L"Drone races", L"Light blue", Light, 0x5DD5F0, false, {"map_drones", false}},
    {L"Safes", L"Gold", Gold, 0xFAB708, false, {"map_safes", false}}, {L"Towable ATMs", L"Green", Green, 0x49AC59, false, {"map_atms", false}},
};
struct Spot { int kind; std::wstring name, area; float x, y; u32 item; }; std::vector<Spot> g_spots;   // fixed after init
std::unique_ptr<std::atomic<bool>[]> g_done;                     // by g_spots: ticked off
OptI most("map_most", 1); OptB hideGot("map_hide", true), autoTick("map_visited", true); const int kMost[] = {25, 50, 100, 200};
std::map<size_t, int> g_up; double g_next = -10; bool g_told = false; size_t g_near = ~size_t(0); double g_nearSince = 0;   // script thread; g_up: spot -> marker
std::atomic<int> g_shown{0}; std::mutex g_file; markers::Go g_go;

bool finished(size_t i) { return g_done[i] || (g_spots[i].item && items::got(g_spots[i].item)); }
bool wanted(size_t i) { return kKinds[g_spots[i].kind].show && !(hideGot && finished(i)); }
float apart(const Spot& s, float x, float y) { return hypotf(s.x - x, s.y - y); }
std::vector<size_t> nearest(float x, float y, size_t n, bool all = false) {
    std::vector<std::pair<float, size_t>> v; for (size_t i = 0; i < g_spots.size(); ++i) if (all || wanted(i)) v.push_back({apart(g_spots[i], x, y), i});
    n = std::min(n, v.size()); std::partial_sort(v.begin(), v.begin() + n, v.end()); std::vector<size_t> o; for (size_t k = 0; k < n; ++k) o.push_back(v[k].second); return o;
}
void save() {
    std::lock_guard l(g_file); const std::wstring path = g_data + L"\\found.txt", fresh = path + L".new";
    { std::ofstream f(fresh, std::ios::trunc | std::ios::binary); for (size_t i = 0; i < g_spots.size(); ++i) if (g_done[i]) f << narrow(kKinds[g_spots[i].kind].name) << '|' << g_spots[i].x << '|' << g_spots[i].y << "\r\n"; f.flush(); if (!f) return; }
    MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
void load() {
    std::ifstream f(g_data + L"\\found.txt", std::ios::binary); std::map<std::tuple<std::wstring, int, int>, std::vector<size_t>> at; for (size_t i = 0; i < g_spots.size(); ++i) at[{kKinds[g_spots[i].kind].name, int(g_spots[i].x), int(g_spots[i].y)}].push_back(i);
    for (std::string l; std::getline(f, l);) { const size_t a = l.find('|'), b = l.find('|', a + 1); if (a == std::string::npos || b == std::string::npos) continue; for (size_t i : at[{widen(l.substr(0, a)), atoi(&l[a + 1]), atoi(&l[b + 1])}]) g_done[i] = true; }
}
bool remove(int id) { alignas(16) u64 cell[2]{u32(id), 0}; call(N_REMOVE, static_cast<void*>(cell)); return !u32(cell[0]); }
void clear() { for (auto& [i, id] : g_up) if (call<bool>(N_EXISTS_BLIP, id)) remove(id); g_up.clear(); g_shown = 0; }
void refresh(V3 at) {
    const auto want = nearest(at.x, at.y, size_t(kMost[std::clamp(int(most), 0, 3)])); const std::set<size_t> keep(want.begin(), want.end());
    for (auto it = g_up.begin(); it != g_up.end();) { const bool there = call<bool>(N_EXISTS_BLIP, it->second); if (there && keep.count(it->first)) { ++it; continue; } if (there) remove(it->second); it = g_up.erase(it); }   // loading a save takes them all away
    int fresh = 0;
    for (size_t i : want) { if (g_up.count(i)) continue; if (++fresh > 25) { g_next = 0; break; }                                       // the rest next frame
        const Spot& s = g_spots[i]; const int id = call<int>(N_ADD, kDot, V3{s.x, s.y, at.z}); if (!id) { if (!g_told) { g_told = true; logf("markers: the game had room for %zu", g_up.size()); } break; }
        call<bool>(N_MODIFY, id, kKinds[s.kind].modifier); g_up[i] = id; }
    g_shown = int(g_up.size());
}
std::wstring distance(float m) { wchar_t b[24]; if (optMph) { const float mi = m / 1609.344f; if (mi < 0.1f) swprintf_s(b, L"%.0f ft", m * 3.28084f); else swprintf_s(b, L"%.1f mi", mi); } else if (m < 1000) swprintf_s(b, L"%.0f m", m); else swprintf_s(b, L"%.1f km", m / 1000); return b; }
Items spotPage(size_t i) {
    const Spot& s = g_spots[i]; Items o; Item go = action(L"Go there", [i] { g_go(g_spots[i].x, g_spots[i].y, g_spots[i].name); }, L"Puts you on the ground at this spot. It can be on a roof above you or in a room below."); go.icon = 0xE819; o.push_back(go);
    if (s.item) { Item get; if (wchar_t b[16]; swprintf_s(b, L"item:%08X", s.item), items::row(b, get)) { get.label = L"Just give it to me"; o.push_back(get); } }
    Item d = action(g_done[i] ? L"I don't have this one" : L"I have this one", {}, L"Ticks it off, or back on. Kept in DiVIne\\found.txt."); d.icon = 0xE73E; d.local = [i] { g_done[i] = !g_done[i]; save(); }; if (finished(i)) d.value = [] { return std::wstring(L"Done"); }; o.push_back(d);
    o.push_back(info(L"Kind", kKinds[s.kind].name)); if (!s.area.empty()) o.push_back(info(L"Area", s.area)); return o;
}
Items nearPage() {
    items::need(); const Telemetry t = telemetry(); if (!t.valid) return {info(L"You need to be in the game for that", L"")};
    Items o; for (size_t i : nearest(t.x, t.y, 40)) { const Spot& s = g_spots[i]; const std::wstring kind = kKinds[s.kind].name; Item r = link(s.name, [i] { return spotPage(i); }, s.name.find(kind) == 0 ? L"" : kind + (s.area.empty() ? L"" : L", " + s.area)); r.rgb = kKinds[s.kind].rgb; r.value = [d = distance(apart(s, t.x, t.y))] { return d; }; o.push_back(r); }
    if (o.empty()) o.push_back(info(L"Nothing left to find", L"", L"Turn on more kinds under What to show.")); return o;
}
Items kindsPage() {
    items::need(); std::vector<int> done(std::size(kKinds)); for (size_t i = 0; i < g_spots.size(); ++i) done[g_spots[i].kind] += finished(i);
    bool any = false; for (auto& k : kKinds) any |= k.show; Item all = action(any ? L"Show none" : L"Show everything", {}); all.icon = any ? 0xE711 : 0xE8B3; all.local = [any] { for (auto& k : kKinds) k.show = !any; saveOptions(); }; Items o{all};
    for (size_t k = 0; k < std::size(kKinds); ++k) { Item t; t.kind = Kind::Toggle; t.label = kKinds[k].name; t.on = &kKinds[k].show; t.rgb = kKinds[k].rgb; t.hint = std::to_wstring(kKinds[k].all) + L" of them, " + std::to_wstring(done[k]) + L" done. " + kKinds[k].colour + L" on the map."; o.push_back(t); }
    return o;
}
}  // namespace

namespace markers {
void init(Go go) {
    g_go = std::move(go); std::istringstream in(resourceText(110)); std::vector<u32> ids;
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back(); std::vector<std::string> f; size_t a = 0; for (size_t b; (b = l.find('|', a)) != std::string::npos; a = b + 1) f.push_back(l.substr(a, b - a)); f.push_back(l.substr(a)); if (f.size() != 6) continue;
        const std::wstring kind = widen(f[0]); const auto k = std::find_if(std::begin(kKinds), std::end(kKinds), [&](auto& x) { return kind == x.name; }); if (k == std::end(kKinds)) { logf("markers: unknown kind %s", f[0].c_str()); continue; }
        ++k->all; const u32 id = u32(strtoul(f[5].c_str(), nullptr, 16)); if (id) ids.push_back(id); g_spots.push_back({int(k - kKinds), widen(f[1]), widen(f[2]), float(atof(f[3].c_str())), float(atof(f[4].c_str())), id});
    }
    g_done = std::make_unique<std::atomic<bool>[]>(g_spots.size()); items::track(ids); load(); logf("markers: %zu spots, %zu known by item", g_spots.size(), ids.size());
}
void tick(double t, V3 at, bool onFoot) {
    if (!on) { if (!g_up.empty()) clear(); g_near = ~size_t(0); return; }
    items::need(); if (t < g_next) return; g_next = t + 0.5; static double last = -10; static bool ready = false;
    if (autoTick && onFoot) {                                    // two looks in a row within reach of the same one
        size_t here = ~size_t(0); float best = 3; for (size_t i = 0; i < g_spots.size(); ++i) if (const auto& k = kKinds[g_spots[i].kind]; k.pickup && k.show && !g_spots[i].item && !g_done[i]) if (const float d = apart(g_spots[i], at.x, at.y); d < best) { best = d; here = i; }
        if (here == ~size_t(0) || here != g_near) { g_near = here; g_nearSince = t; } else if (t - g_nearSince >= 1.5) { g_done[here] = true; g_near = ~size_t(0); save(); last = -10; toast(std::wstring(L"Ticked off: ") + kKinds[g_spots[here].kind].name); }
    }
    if (hideGot && !items::known() && t - last < 4 && !ready) return;
    ready = items::known(); if (t - last >= 1.5) { last = t; refresh(at); if (g_next == 0) last = -10; }
}
Items page() {
    items::need(); size_t left = 0; for (size_t i = 0; i < g_spots.size(); ++i) left += wanted(i);
    Item show; show.kind = Kind::Toggle; show.label = L"Show them on the map"; show.on = &on; show.icon = 0xE81D; show.hint = L"Coloured dots on the map and minimap, nearest first. They move on as you do.";
    Item n; n.kind = Kind::Choice; n.label = L"How many at once"; n.pick = &most; for (int m : kMost) n.options.push_back(std::to_wstring(m)); n.icon = 0xE8EF; n.hint = L"The nearest ones. Go lower if the game's own markers go missing.";
    Item hide; hide.kind = Kind::Toggle; hide.label = L"Hide the ones I have"; hide.on = &hideGot; hide.icon = 0xE73E; hide.hint = L"Cards, relics and most magazines are checked in your save. The rest have to be ticked off.";
    Item tick; tick.kind = Kind::Toggle; tick.label = L"Tick off where I've been"; tick.on = &autoTick; tick.icon = 0xE805; tick.hint = L"Stand on one for a second or two and it counts as done, for things you pick up. Works while they're on the map.";
    Item near_ = link(L"Nearest to you", nearPage, L"The closest ones, with how far they are. Go there, or tick them off."); near_.icon = 0xE707; near_.value = [left] { return std::to_wstring(left) + L" left"; };
    Item what = link(L"What to show", kindsPage, L"Cards, meteorites, watches, stunt jumps, safes and more."); what.icon = 0xE71C;
    Item forget = action(L"Forget what I've ticked off", {}, L"For a new save. Things the game itself keeps track of aren't affected."); forget.confirm = true; forget.icon = 0xE72C; forget.local = [] { for (size_t i = 0; i < g_spots.size(); ++i) g_done[i] = false; save(); toast(L"Starting over"); };
    return {show, near_, what, n, hide, tick, forget};
}
}  // namespace markers
