// Strength, cardio and focus live in a record the phone's Fitness app shows, one for Jason and one for Lucia, inside the memory the
// story's scripts run in. How it is found and what goes with a level (body, statistic, maximum health and stamina) is Kerosene's
// research (Daniel210191, codeApe-7, Syarx), checked there in game. Every write first checks the bytes it replaces.
#include "body.h"
#include "morph.h"
#include "systems.h"
#include <algorithm>
#include <memory>
#include <mutex>
#include <thread>
using namespace game;

namespace {
constexpr u64 N_CHAR_ID = 0x0CDE8ACB5D22736D, N_RANK = 0x5BEA2E0B99571F5A, N_SET_RANK = 0xC9441974E6FA0BD7, N_PED_RANK = 0xD6FBF21F5B371DC1, N_SET_PED_RANK = 0xA2B82B1AA25ED1FD, N_WHO = 0xE14D40F7F7B2B95D;
constexpr u64 N_STAT_VALID = 0xE368BC003B701E68, N_STAT_GET = 0x37FD10C1898043D5, N_STAT_SET = 0x6A19A1115B220A20;
constexpr u64 N_ADD_TIME = 0x88FE2CC95483DAE3, N_HOUR = 0x3D4E6E6637D30DF7, N_MINUTE = 0x47DC2440B1E9DDCE, N_AUTOSAVE = 0xC558FB942845F764, N_WANTED = 0xF6740262543ACD06, N_SET_HEALTH = 0x742054EA53D89812, N_MAX_HEALTH = 0x92E8F3C3EA28A89F;
constexpr u32 kArena = 0x0ABCE178, kArenaSize = 0x0ABCE1B0, kMapType = 0x0ABC4750, kWho[2] = {0x072B3FF4, 0xD058819F}, kScope[2] = {0x25350E5C, 0xB3634B85};
enum { Strength, Cardio, Focus }; const wchar_t* const kSkill[] = {L"Strength", L"Cardio", L"Focus"}; const wchar_t* const kName[] = {L"Jason", L"Lucia"};
int top(int who, int skill) { return who == 1 && skill == Strength ? 4 : 3; }   // Lucia has one special build above the rest

struct Value { int level = 0, points = 0, workouts = 0; };
struct Record { u32 who; int body, weight, weightPoints; float change; Value strength, cardio; int focus, focusPoints, stamp; }; static_assert(sizeof(Record) == 56 && offsetof(Record, strength) == 20 && offsetof(Record, focus) == 44);
struct Header { u64 type; u32 count, capacity; u64 stride, flags, descriptor; }; struct Entry { u64 bucket, key, owner; }; struct Owner { u8 a[12]; u32 who, index, scope; u8 b[56]; u64 physique; }; static_assert(offsetof(Owner, physique) == 0x50);
struct Arena { u64 at = 0, size = 0, type = 0; bool has(u64 p, size_t n) const { return p >= at && n <= size && p - at <= size - n; } bool operator==(const Arena&) const = default; };
Arena arenaNow() { Arena a{rd<u64>(base + kArena), rd<u64>(base + kArenaSize), base + kMapType}; if (!a.at || a.size < 4096 || a.size > 64 << 20) a = {}; return a; }
template <class T> bool get(const Arena& a, u64 p, T* out) { return !(p & 3) && a.has(p, sizeof(T)) && peek(p, out, sizeof(T)); }
bool fine(int who, int skill, const Value& v) { return v.level >= 0 && v.level <= top(who, skill) && v.points >= 0 && v.workouts >= 0 && v.workouts <= 3; }
struct Spot { u64 map = 0; u32 slot = 0; };
u64 resolve(const Arena& a, Spot s, int who, Record* r) {        // where the record is, 0 when the chain doesn't hold
    Header h; Entry e; Owner o; if (!s.map || !get(a, s.map, &h) || h.type != a.type || h.stride != sizeof(Entry) || !h.count || h.count > h.capacity || h.capacity > 256 || s.slot >= h.capacity) return 0;
    if (!get(a, s.map + sizeof h + s.slot * sizeof e, &e) || e.key != kWho[who] || !get(a, e.owner, &o) || o.who != kWho[who] || o.index != u32(who) || o.scope != kScope[who] || !get(a, o.physique + 8, r) || r->who != kWho[who]) return 0;
    return fine(who, Strength, r->strength) && fine(who, Cardio, r->cardio) && fine(who, Focus, {r->focus, r->focusPoints}) && r->weight >= 0 && r->weight <= 3 && r->body >= 0 && r->body <= 19 ? o.physique + 8 : 0;
}
struct Search { Arena a; std::vector<Spot> found[2]; std::atomic<bool> done{false}; };
void searchAway(std::shared_ptr<Search> s) {                     // reads up to 64 MB, so not on the game's thread
    std::thread([s] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); std::vector<u64> b(0x2000); const double t = nowSec();
        for (u64 at = s->a.at; at < s->a.at + s->a.size; at += 0x10000) {
            const size_t n = size_t(std::min<u64>(0x10000, s->a.at + s->a.size - at)) & ~7ull; if (!peek(at, b.data(), n)) continue;
            for (size_t i = 0; i < n / 8; ++i) if (b[i] == s->a.type) {
                Header h; const u64 m = at + i * 8; if (!get(s->a, m, &h) || h.stride != sizeof(Entry) || !h.count || h.count > h.capacity || h.capacity > 256) continue;
                for (u32 k = 0; k < h.capacity; ++k) { Entry e; if (!get(s->a, m + sizeof h + k * sizeof e, &e)) break; for (int w = 0; w < 2; ++w) if (e.key == kWho[w] && s->found[w].size() < 64) s->found[w].push_back({m, k}); }
            }
        }
        logf("fitness: searched %llu KB in %.2f s, %zu and %zu to look at", static_cast<unsigned long long>(s->a.size >> 10), nowSec() - t, s->found[0].size(), s->found[1].size()); s->done = true;
    }).detach();
}

// ---- script thread
struct Lead { bool known = false; Value v[3]; int health = -1, stamina = -1; };
std::mutex g_lock; Lead g_lead[2]; std::atomic<double> g_want{-10}; std::atomic<bool> g_searching{false}; std::atomic<int> g_misses{0};
Arena g_arena; Spot g_spot[2]; std::shared_ptr<Search> g_search; double g_retry = 0; int g_best[2][3] = {{-1, -1, -1}, {-1, -1, -1}}; Ent g_me; bool g_resting = false;
OptB keepFit("fitness_keep", false), saveAfter("rest_save", true);

int idOf(int who) { return handler(N_CHAR_ID) && handler(N_RANK) && handler(N_SET_RANK) ? call<int>(N_CHAR_ID, kWho[who]) : -1; }
int rank(int id, int which) { const int v = call<int>(N_RANK, id, which); return v >= 0 && v <= 1000 ? v : -1; }
void setRank(int who, int id, int which, int v) {                // for the character, and for the body you're in, which only reads it when it's made
    if (rank(id, which) != v) call(N_SET_RANK, id, which, v);
    if (g_me && call<u32>(N_WHO, g_me) == kWho[who] && call<int>(N_PED_RANK, g_me, which) != v) call(N_SET_PED_RANK, g_me, which, v);
}
bool swapIn(u64 at, const void* was, const void* next, size_t n) { u8 now[16]; return n <= sizeof now && peek(at, now, n) && !memcmp(now, was, n) && poke(at, next, n); }
Value valueOf(const Record& r, int skill) { return skill == Strength ? r.strength : skill == Cardio ? r.cardio : Value{r.focus, r.focusPoints, 0}; }
bool setLevel(int who, int skill, int level) {
    Record r; if (!(arenaNow() == g_arena) || level < 0 || level > top(who, skill)) return false; const u64 at = resolve(g_arena, g_spot[who], who, &r); if (!at) return false;
    const Value old = valueOf(r, skill), now{level, 0, 0}; if (old.level == level) return true;
    const size_t n = skill == Focus ? 8 : 12; const u64 field = at + (skill == Strength ? offsetof(Record, strength) : skill == Cardio ? offsetof(Record, cardio) : offsetof(Record, focus));
    if (!swapIn(field, &old, &now, n)) return false;
    if (skill == Strength) { const int shape = std::min(16, 4 * level + r.weight); if (shape != r.body && !swapIn(at + offsetof(Record, body), &r.body, &shape, 4)) { swapIn(field, &now, &old, n); return false; } }
    alignas(16) u32 stat[4]{0x29BF0DEE, skill == Strength ? 0xBA36579A : skill == Cardio ? 0x151FA137 : 0xE391E9E5, kScope[who], ~0u}; alignas(16) i64 had[2]{-1};
    if (call<bool>(N_STAT_VALID, static_cast<void*>(stat)) && call<bool>(N_STAT_GET, static_cast<void*>(stat), static_cast<void*>(had)) && int(had[0]) != level) call<bool>(N_STAT_SET, static_cast<void*>(stat), level);
    if (const int id = skill == Focus ? -1 : idOf(who); id >= 0) {
        if (skill == Strength) { const int look[5] = {40, 60, 80, who ? 90 : 100, 100}; if (const int m = rank(id, 29); m >= 0 && m <= 100) setRank(who, id, 29, look[level]); }
        const int which = skill == Strength ? 30 : 31, steps = std::min(level, 3) - std::min(old.level, 3), had2 = rank(id, which); if (steps && had2 > 0) setRank(who, id, which, std::clamp(had2 + steps * 10, 1, 1000));   // what the game gives or takes for each level
    }
    logf("fitness: %ls %ls %d -> %d", kName[who], kSkill[skill], old.level + 1, level + 1); g_best[who][skill] = level; return true;
}
void set(int who, int from, int to, int level) {                 // level -1: the highest
    bool ok = true; for (int s = from; s <= to; ++s) ok &= setLevel(who, s, level < 0 ? 3 : level);
    const std::wstring n = kName[who]; toast(!ok ? L"That couldn't be changed right now" : from != to ? n + L" is in top shape" : n + L"'s " + (from == Strength ? L"strength" : from == Cardio ? L"cardio" : L"focus") + L" is level " + std::to_wstring(level + 1));
    g_want = nowSec();
}
void look(double t) {
    const Arena a = arenaNow(); if (!(a == g_arena)) { g_arena = a; g_spot[0] = g_spot[1] = {}; g_retry = 0; g_misses = 0; for (auto& w : g_best) for (int& v : w) v = -1; }   // another save has been loaded
    if (g_search && g_search->done) {
        if (g_search->a == g_arena) { bool all = true; for (int w = 0; w < 2; ++w) { Record r; u64 one = 0; bool two = false; Spot s; for (Spot c : g_search->found[w]) if (const u64 at = resolve(g_arena, c, w, &r)) { two |= one && one != at; one = at; s = c; } if (one && !two) g_spot[w] = s; all &= one && !two; } g_misses = all ? 0 : g_misses + 1; }
        g_retry = t + std::min(30, 2 << std::min(4, int(g_misses))); g_search = nullptr; g_searching = false;
    }
    bool need = false; for (int w = 0; w < 2; ++w) {
        Record r; Lead l; l.known = resolve(g_arena, g_spot[w], w, &r) != 0; need |= !l.known;
        if (l.known) {
            for (int s = 0; s < 3; ++s) { l.v[s] = valueOf(r, s); int& best = g_best[w][s]; if (!keepFit) best = -1; else if (l.v[s].level >= best) best = l.v[s].level; else if (setLevel(w, s, best)) l.v[s] = {best, 0, 0}; }
            if (const int id = idOf(w); id >= 0) l.health = rank(id, 30), l.stamina = rank(id, 31);
        }
        std::lock_guard g(g_lock); g_lead[w] = l;
    }
    if (need && g_arena.at && !g_search && t >= g_retry) { g_search = std::make_shared<Search>(); g_search->a = g_arena; g_searching = true; searchAway(g_search); }
}

// ---- resting
Task saveTask() {
    if (morph::away()) { toast(L"Saving waits until you're Jason or Lucia again"); co_return; }
    if (sys::missionActive()) { toast(L"The game can't save during a mission"); co_return; }
    if (!handler(N_AUTOSAVE)) { toast(L"Saving isn't available"); co_return; }
    for (const double t = nowSec(); nowSec() - t < 10;) { if (sys::missionActive()) break; if (call<bool>(N_AUTOSAVE)) { logf("rest: autosave asked for"); toast(L"The game is saving"); co_return; } co_await wait{0.5}; }
    toast(L"The game doesn't want to save right now");
}
Task restTask(int minutes) {
    if (g_resting) { toast(L"Already resting"); co_return; } if (sys::missionActive()) { toast(L"Not during a mission"); co_return; } if (call<int>(N_WANTED, g_me) > 0) { toast(L"Lose the police first"); co_return; }
    g_resting = true; struct Off { ~Off() { g_resting = false; } } off; const Ent me = g_me; const int steps = 50; int gone = 0;
    for (int i = 1; i <= steps; ++i) {                           // the sky moves along with it
        const int to = minutes * i / steps, by = to - gone; if (by > 0) call(N_ADD_TIME, by / 60, by % 60, 0); gone = to; co_await wait{0.05};
        if (!(g_me == me) || sys::missionActive()) { toast(L"Woken up"); co_return; }
    }
    call(N_SET_HEALTH, me, call<int>(N_MAX_HEALTH, me, false), Ent{}, false, false); wchar_t b[48]; swprintf_s(b, L"Rested. It's %02d:%02d", call<int>(N_HOUR), call<int>(N_MINUTE)); toast(b);
    if (saveAfter) { co_await wait{1.5}; start(saveTask()); }
}
}  // namespace

namespace body {
Items fitnessPage() {
    g_want = nowSec(); Lead l[2]; { std::lock_guard g(g_lock); l[0] = g_lead[0]; l[1] = g_lead[1]; } Items o;
    if (!l[0].known && !l[1].known) return {info(g_misses ? L"Not found yet" : L"Reading\u2026", L"", L"It shows up once your story has loaded. The first time can take a few seconds.")};
    for (int w = 0; w < 2; ++w) {
        if (!l[w].known) { o.push_back(info(kName[w], L"Not in the story yet")); continue; }
        Item i = link(kName[w], [w] {
            g_want = nowSec(); Lead l; { std::lock_guard g(g_lock); l = g_lead[w]; } if (!l.known) return Items{info(L"Reading\u2026", L"")}; Items p;
            for (int s = 0; s < 3; ++s) {
                const int now = l.v[s].level, most = top(w, s);
                Item k = link(kSkill[s], [w, s] {
                    g_want = nowSec(); Lead l; { std::lock_guard g(g_lock); l = g_lead[w]; } Items q; if (!l.known) return q;
                    for (int n = 0; n <= top(w, s); ++n) { Item a = action(L"Level " + std::to_wstring(n + 1), [w, s, n] { set(w, s, s, n); }, n == 4 ? L"Lucia's special build." : s == Strength ? L"Changes the body too. You may only see that after switching character or loading." : L""); a.icon = n == l.v[s].level ? 0xE73E : 0xE945; if (n == l.v[s].level) a.value = [] { return std::wstring(L"Now"); }; q.push_back(a); }
                    return q; }, s == Strength ? L"Each level adds a little health too." : s == Cardio ? L"Each level adds a little stamina too." : L"");
                k.icon = s == Strength ? 0xE945 : s == Cardio ? 0xE805 : 0xE7B3; k.value = [now, most] { return std::to_wstring(now + 1) + L" of " + std::to_wstring(most + 1); }; p.push_back(k);
            }
            Item m = action(L"Top shape", [w] { set(w, Strength, Focus, -1); }, L"Level 4 in all three."); m.icon = 0xE74A; p.push_back(m);
            if (l.health > 0) { Item h = info(L"Maximum health", std::to_wstring(l.health)); h.icon = 0xE95E; p.push_back(h); } if (l.stamina > 0) { Item h = info(L"Maximum stamina", std::to_wstring(l.stamina)); h.icon = 0xE945; p.push_back(h); }
            return p; }, L"The levels in the phone's Fitness app. Changes are written to your save.");
        i.icon = 0xE77B; i.value = [v = l[w]] { return std::to_wstring(v.v[0].level + 1) + L" / " + std::to_wstring(v.v[1].level + 1) + L" / " + std::to_wstring(v.v[2].level + 1); }; o.push_back(i);
    }
    { Item k; k.kind = Kind::Toggle; k.label = L"Never get out of shape"; k.on = &keepFit; k.icon = 0xE72E; k.hint = L"Levels can still go up, but they don't drop when you skip training."; o.push_back(k); }
    return o;
}
Items restPage() {
    auto until = [](int hour) { return [hour] { const int now = call<int>(N_HOUR) * 60 + call<int>(N_MINUTE); int m = (hour * 60 - now + 1440) % 1440; start(restTask(m ? m : 1440)); }; };
    auto one = [](std::wstring l, wchar_t icon, std::function<void()> f, std::wstring h = L"") { Item i = action(l, f, h); i.icon = icon; return i; };
    Items o{one(L"Sleep until morning", 0xE706, until(7), L"Skips to 07:00 and heals you, wherever you are."), one(L"Sleep until evening", 0xE708, until(20), L"Skips to 20:00 and heals you.")};
    for (int h : {1, 3, 8}) o.push_back(one(h == 1 ? L"Rest for an hour" : L"Rest for " + std::to_wstring(h) + L" hours", 0xE823, [h] { start(restTask(h * 60)); }));
    { Item k; k.kind = Kind::Toggle; k.label = L"Save after resting"; k.on = &saveAfter; k.icon = 0xE74E; k.hint = L"Asks the game for its own autosave, in the autosave slot."; o.push_back(k); }
    o.push_back(one(L"Save now", 0xE74E, [] { start(saveTask()); }, L"The game's own autosave, wherever you are. It replaces the last autosave.")); return o;
}
void tick(double t, Ent me) {
    static double last = 0; if (t - last > 0.7) { g_spot[0] = g_spot[1] = {}; g_retry = 0; for (auto& w : g_best) for (int& v : w) v = -1; } last = t;   // the player was gone: maybe another save, whose levels are its own
    g_me = me; static double next = 0; if (t < next) return;
    const bool open = t - g_want < 1.5; if (!open && !keepFit && !g_search) return;
    next = t + (open ? 0.25 : 2); look(t);
}
}  // namespace body
