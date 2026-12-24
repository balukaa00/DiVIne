// The list and the way items are given are Kerosene's (MIT): the game's own purchase transaction, without a price, so whatever lands is
// kept in the save. The game also counts collectables it has seen you find; a given one is counted there once, never twice.
#include "items.h"
#include "morph.h"
#include "systems.h"
#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <unordered_map>
using namespace game;

namespace {
constexpr u64 N_ME = 0x6471F11FF69D8A77, N_INV = 0x5C09919CEC2DCB5D, N_COUNT = 0x0368842118780FA2, N_KIND = 0xE5A161098DA2AD0D, N_FOUND = 0xB2C37E9607C2C225, N_FIND = 0x0C793668C159D1A9;
constexpr double kPause = 0.6; constexpr int kBatch = 25;        // the pace the wardrobe uses; faster crashed the game for Kerosene
struct Thing { u32 id; std::wstring cat, group, name, hint; };
struct Cat { std::wstring name; const wchar_t* hint; wchar_t icon; bool bulk; int all = 0; };
std::vector<Thing> g_all; std::vector<Cat> g_cats; std::unordered_map<u32, size_t> g_at; std::vector<u32> g_ids;   // fixed after init; g_ids: g_all's, then what others track
std::unique_ptr<std::atomic<int>[]> g_have; std::unique_ptr<std::atomic<bool>[]> g_found;   // by g_ids
std::atomic<double> g_wanted{-10}; std::atomic<bool> g_known{false}, g_giving{false}, g_stop{false}, g_mine{true}; std::atomic<int> g_done{0}, g_todo{0};
size_t g_next = 0; double g_round = -10; int g_inv = -1;
OptI amount("item_amount", 0); OptB missingOnly("item_missing", false), countFound("item_found", true);
const int kAmounts[] = {1, 2, 5, 10, 25};

const Cat kCats[] = {
    {L"Trading cards", L"Every STAKS card, by who is on it.", 0xE8C7, true}, {L"Treasures and relics", L"Relics, doubloons, meteorites and the rest.", 0xE735, true}, {L"Magazines and comics", L"", 0xE82D, true}, {L"Books and movies", L"", 0xE8F1, true},
    {L"Notes, photos and letters", L"What people left lying around.", 0xE70B, true}, {L"Memberships and passes", L"Gyms, clubs, tickets and permits.", 0xE779, true}, {L"Valuables and watches", L"Jewellery, phones and other things to sell.", 0xE8EC, true}, {L"Food and drink", L"", 0xEC32, true},
    {L"Health and boosts", L"Health kits, adrenaline and smokes.", 0xE95E, true}, {L"Tools and lures", L"Lockpicks, jammers, the parachute and fishing lures.", 0xE90F, true}, {L"Contraband and cash", L"", 0xE8C7, true}, {L"Supplies and salvage", L"Paint, fuel and car batteries.", 0xE7B8, true},
    {L"Hunting", L"Animals as you'd carry them after a hunt, to sell.", 0xE7E6, false}, {L"Story items", L"What missions hand you. Outside their mission they may do nothing or confuse it, so back up your save first.", 0xE7C1, false}, {L"Hidden and unused", L"In the game's files without a name. They may do nothing.", 0xE890, false},
};
int inventory() { if (morph::away()) return -1; const Ent p = call<Ent>(N_ME); return p ? call<int>(N_INV, p) : -1; }
bool counted() { return handler(N_KIND) && handler(N_FOUND) && handler(N_FIND); }
int foundOf(u32 id) { return counted() && call<u32>(N_KIND, id) ? call<int>(N_FOUND, id) : -1; }   // -1: not something the game counts
int haveOf(int inv, u32 id) { return std::max(0, call<int>(N_COUNT, inv, id, false)); }
void look(int inv, size_t i) { g_have[i] = haveOf(inv, g_ids[i]); g_found[i] = foundOf(g_ids[i]) > 0; }
bool gotAt(size_t i) { return g_have[i] > 0 || g_found[i]; }

struct Want { u32 id; int n; };
Task giveTask(std::vector<Want> todo, std::wstring what) {       // one after the other, checked against the game's own count
    struct Off { ~Off() { g_giving = false; } } off; const bool many = todo.size() > 1; int landed = 0, refused = 0; const char* bad = nullptr; std::wstring last;
    g_todo = int(todo.size()); g_done = 0;
    if (many) toast(L"Getting " + std::to_wstring(todo.size()) + L" items, about " + std::to_wstring(int(double(todo.size()) / kBatch * (kPause + 0.1)) + 1) + L" seconds. You can keep playing");
    const Ent me = call<Ent>(N_ME);
    for (size_t at = 0; at < todo.size() && !bad && !g_stop;) {
        const int inv = inventory(); if (inv == -1) { bad = morph::away() ? "You're somebody else right now" : "Only Jason and Lucia keep items"; break; }
        if (!(call<Ent>(N_ME) == me)) { bad = "Stopped: the character changed"; break; }
        std::vector<u32> batch; std::vector<std::pair<Want, int>> was; const size_t end = many ? std::min(todo.size(), at + kBatch) : at + 1;
        for (; at < end; ++at) { was.push_back({todo[at], haveOf(inv, todo[at].id)}); for (int k = 0; k < std::min(todo[at].n, kBatch); ++k) batch.push_back(todo[at].id); }
        int added = 0, full = 0; bool fatal = false; const char* e = sys::addItems(me, batch.data(), int(batch.size()), &added, &full, &fatal);
        if (e) { logf("items: %s", e); if (fatal || !many) { bad = e; break; } }
        for (double t0 = nowSec(); nowSec() - t0 < kPause;) { co_await wait{}; if (!many && haveOf(inv, was[0].first.id) > was[0].second) break; }
        for (int again = 0; again < 2; ++again) {
            std::vector<std::pair<Want, int>> left; for (auto& w : was) if (haveOf(inv, w.first.id) > w.second) { ++landed; if (countFound && foundOf(w.first.id) == 0) call(N_FIND, w.first.id, 1); } else left.push_back(w);
            was = std::move(left); if (was.empty() || again || !(call<Ent>(N_ME) == me)) break;
            for (auto& w : was) if (const auto it = g_at.find(w.first.id); it != g_at.end() && g_all[it->second].cat == L"Tools and lures") sys::giveItem(me, w.first.id, w.first.n);   // tools live with the weapons
            co_await wait{many ? 0.3 : kPause};
        }
        refused += int(was.size()); for (auto& w : was) if (last.empty()) if (const auto it = g_at.find(w.first.id); it != g_at.end()) last = g_all[it->second].name;
        g_done = int(at);
    }
    g_round = -10; g_next = 0;
    logf("items: %zu asked for, %d landed, %d not%s%s", todo.size(), landed, refused, bad ? ", " : "", bad ? bad : "");
    if (bad) toast(widen(bad) + (landed ? L". " + std::to_wstring(landed) + L" are yours" : L""));
    else if (!many) toast(landed ? what + L" is yours" : L"You can't carry " + (haveOf(g_inv, todo[0].id) ? L"any more of " : std::wstring()) + what);
    else toast((g_stop ? L"Stopped. " : L"") + std::to_wstring(landed) + L" items are yours" + (refused ? L", " + std::to_wstring(refused) + L" didn't fit" : L""));
}
void give(std::vector<Want> w, std::wstring what) {              // script thread
    if (w.empty()) return toast(L"You have all of them"); if (g_giving.exchange(true)) return toast(L"Still getting the last ones"); g_stop = false; g_inv = inventory(); start(giveTask(std::move(w), std::move(what)));
}
std::wstring status(size_t i) { const int n = g_have[i]; return n > 1 ? L"Have " + std::to_wstring(n) : n ? L"Have it" : g_found[i] ? L"Found" : L""; }
Item thing(size_t i) {
    const Thing& t = g_all[i]; Item r = action(t.name, [i] { give({{g_all[i].id, kAmounts[std::clamp(int(amount), 0, 4)]}}, g_all[i].name); }, t.hint); wchar_t b[16]; swprintf_s(b, L"item:%08X", t.id); r.id = b; r.icon = 0xE719;
    for (auto& c : g_cats) if (c.name == t.cat) { r.icon = c.icon; if (!c.bulk && r.hint.empty()) r.hint = c.hint; } if (const auto s = status(i); !s.empty()) r.value = [s] { return s; }; return r;
}
bool shows(size_t i) { return !missingOnly || !gotAt(i); }
template <class F> void bulk(Items& o, const wchar_t* label, F mine) {
    if (g_giving) { Item s = action(L"Stop", {}); s.local = [] { g_stop = true; }; s.icon = 0xE711; s.value = [] { return std::to_wstring(int(g_done)) + L" of " + std::to_wstring(int(g_todo)); }; o.push_back(s); return; }
    int n = 0; for (size_t i = 0; i < g_all.size(); ++i) n += mine(i) && !gotAt(i); if (!n || !g_known) return;
    Item a = action(label, [mine] { std::vector<Want> w; for (size_t i = 0; i < g_all.size(); ++i) if (mine(i) && !gotAt(i)) w.push_back({g_all[i].id, 1}); give(std::move(w), L""); }, L"One of each that you don't have yet. They stay in your save."); a.confirm = true; a.icon = 0xE8B3; a.value = [n] { return std::to_wstring(n); }; o.push_back(a);
}
Items groupPage(const std::wstring& cat, const std::wstring& group) {
    items::need(); Items o; for (size_t i = 0; i < g_all.size(); ++i) if (g_all[i].cat == cat && g_all[i].group == group && shows(i)) o.push_back(thing(i));
    if (o.empty()) o.push_back(info(L"You have all of these", L"", L"Only what's missing is shown. You can change that on the Items page.")); return o;
}
Items catPage(const Cat& c) {
    items::need(); Items o; if (c.bulk) bulk(o, L"Get what I'm missing", [name = c.name](size_t i) { return g_all[i].cat == name; });
    std::map<std::wstring, std::pair<int, int>> size; for (size_t i = 0; i < g_all.size(); ++i) if (g_all[i].cat == c.name) { auto& s = size[g_all[i].group]; ++s.second; s.first += gotAt(i); }
    std::wstring last; const size_t head = o.size();
    for (size_t i = 0; i < g_all.size(); ++i) { const Thing& t = g_all[i]; if (t.cat != c.name) continue;
        const auto n = size[t.group]; if (t.group.empty() || n.second == 1) { if (shows(i)) o.push_back(thing(i)); continue; }
        if (t.group == last) continue; last = t.group; if (missingOnly && n.first == n.second) continue;
        Item l = link(t.group, [cat = c.name, g = t.group] { return groupPage(cat, g); }); l.icon = c.icon; l.value = [n] { return std::to_wstring(n.first) + L" of " + std::to_wstring(n.second); }; o.push_back(l); }
    if (o.size() == head) o.push_back(info(L"You have all of these", L"", L"Only what's missing is shown. You can change that on the Items page.")); return o;
}
}  // namespace

namespace items {
void init() {
    for (auto& c : kCats) g_cats.push_back(c);
    std::istringstream in(resourceText(109));
    for (std::string l; std::getline(in, l);) { if (!l.empty() && l.back() == '\r') l.pop_back(); std::vector<std::string> f; size_t a = 0; for (size_t b; (b = l.find('|', a)) != std::string::npos; a = b + 1) f.push_back(l.substr(a, b - a)); f.push_back(l.substr(a)); if (f.size() != 5) continue; g_all.push_back({u32(strtoul(f[0].c_str(), nullptr, 16)), widen(f[1]), widen(f[2]), widen(f[3]), widen(f[4])}); }
    for (size_t i = 0; i < g_all.size(); ++i) { g_at.emplace(g_all[i].id, i); g_ids.push_back(g_all[i].id); for (auto& c : g_cats) c.all += c.name == g_all[i].cat; }
    track({}); logf("items: %zu", g_all.size());
}
void track(const std::vector<u32>& more) {
    for (u32 id : more) if (g_at.emplace(id, g_ids.size()).second) g_ids.push_back(id);
    g_have = std::make_unique<std::atomic<int>[]>(g_ids.size()); g_found = std::make_unique<std::atomic<bool>[]>(g_ids.size());
}
void need() { g_wanted = nowSec(); }
bool known() { return g_known; }
bool got(u32 id) { const auto it = g_at.find(id); return it != g_at.end() && gotAt(it->second); }
void tick(double t, Ent) {                                       // the whole list is thousands of questions, so a few each frame, all of it every few seconds
    if (t - g_wanted > 3 || (g_next == 0 && t - g_round < 4)) return;
    if (g_next == 0) { g_round = t; g_inv = inventory(); g_mine = g_inv != -1; if (g_inv == -1) return; }
    if (g_next && inventory() != g_inv) { g_next = 0; g_round = -10; return; }   // somebody else: start over
    for (int n = 0; n < 60 && g_next < g_ids.size(); ++n) look(g_inv, g_next++);
    if (g_next >= g_ids.size()) { g_next = 0; g_known = true; }
}
Items page() {
    need(); Items o; if (!g_mine) o.push_back(info(L"No inventory right now", L"", L"Only Jason and Lucia keep items. Switch back to one of them first."));
    { Item a; a.kind = Kind::Choice; a.label = L"Amount"; a.pick = &amount; for (int n : kAmounts) a.options.push_back(std::to_wstring(n)); a.hint = L"How many you get at once. Only some things stack, like food."; a.icon = 0xE8EF; o.push_back(a); }
    { Item m; m.kind = Kind::Toggle; m.label = L"Only show what's missing"; m.on = &missingOnly; m.icon = 0xE71C; o.push_back(m); }
    { Item m; m.kind = Kind::Toggle; m.label = L"Count as found"; m.on = &countFound; m.icon = 0xE8FB; m.hint = L"Collectables you get here also count as found, as if you had picked them up."; o.push_back(m); }
    if (g_giving) bulk(o, L"", [](size_t) { return false; });
    std::map<std::wstring, int> mine; for (size_t i = 0; i < g_all.size(); ++i) mine[g_all[i].cat] += gotAt(i);
    for (auto& c : g_cats) { Item l = link(c.name, [c] { return catPage(c); }, c.hint); l.icon = c.icon; l.value = [n = mine[c.name], all = c.all] { return g_known ? std::to_wstring(n) + L" of " + std::to_wstring(all) : std::to_wstring(all); }; o.push_back(l); }
    return o;
}
bool row(const std::wstring& id, Item& out) { if (id.compare(0, 5, L"item:")) return false; const auto it = g_at.find(u32(wcstoul(id.c_str() + 5, nullptr, 16))); if (it == g_at.end() || it->second >= g_all.size()) return false; need(); out = thing(it->second); return true; }
void each(const std::function<void(const std::wstring&, const std::wstring&, std::function<Item()>)>& f) { need(); for (size_t i = 0; i < g_all.size(); ++i) f(g_all[i].name, g_all[i].cat + L" " + g_all[i].group, [i] { return thing(i); }); }
}  // namespace items
