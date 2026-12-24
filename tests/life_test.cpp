// Runs the trainer's real tick on a pretend player, car, wallet and police record. The game file is only mapped as data,
// and every native the source names is replaced by a stand-in in that private copy.
#include "../src/dress.h"
#include "../src/menu.h"
#include "../src/paths.h"
#include "../src/record.h"
#include "../src/shortcuts.h"
#include "../src/systems.h"
#include "../src/ui.h"
#include "../src/morph.h"
#include "../src/items.h"
#include "../src/markers.h"
#include "../src/theme.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <objbase.h>
#include <regex>
#include <set>
#include <intrin.h>
extern HMODULE g_module;
static int bad = 0; static void check(bool ok, const char* n) { printf("%s  %s\n", ok ? "PASS" : "FAIL", n); bad += !ok; if (IsDebuggerPresent() || GetEnvironmentVariableW(L"FLUSH", nullptr, 0)) fflush(stdout); if (bad > 5) { puts("stopped: too many failures"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); } }
thread_local u8 g_tls[0x3000];

static const Ent kMe{11, 12}, kCar{21, 22}, kStreet{31, 32};
struct Car { int locks = 2; bool key = true, immobile = true, wired = true, alarm = true, taken = false; float level = 10, least = 0; };
static std::map<u64, Car> g_cars; static Ent g_in{}, g_entering{}; static bool g_near = false; static u64 g_model = 100;
static std::map<u32, float> g_score; static std::map<u32, int> g_cond; static int g_sets = 0, g_records = 0, g_witness = 0, g_stars = 0; static bool g_ignoreSets = false;
static std::set<u64> g_unknown;
struct Ctx { u64* a; u64* r; int n; };
// ---- a pretend inventory: root > two characters > a wardrobe each. Ids are {kind, number}; the slot search turns their halves.
struct Closet { std::vector<u32> has; std::set<u32> worn; }; static Closet g_closets[2]; static int g_who = 0; static u32 g_noPlace = 0; static bool g_drop = false; static int g_refuse = 0, g_crash = 0, g_commits = 0, g_most = 0, g_wrong = 0, g_twice = 0, g_deleted = 0, g_freed = 0; static double g_lastCommit = 0, g_tightest = 99;
static void fillRec(void* out, u64 kind, u64 n, u32 item, u64 pk, u64 pn, u32 kids) { u8* b = static_cast<u8*>(out); memset(b, 0, 64); memcpy(b, &kind, 8); memcpy(b + 8, &n, 8); memcpy(b + 0x10, &item, 4); memcpy(b + 0x14, &pk, 8); memcpy(b + 0x1C, &pn, 8); memcpy(b + 0x38, &kids, 4); }
static bool node(const u64* g, void* out) {
    if (g[0] == 0x1000) return fillRec(out, 0x1000, 1, 1, 0, 0, 3), true; if (g[0] == 0x2000) return fillRec(out, 0x2000, g[1], 0x4F31C2D3, 0x1000, 1, 2), true;
    if (g[0] == 0x3000) return fillRec(out, 0x3000, g[1], 0x350BCC77, 0x2000, g[1], u32(g_closets[g[1] - 1].has.size())), true; return false;
}
struct Tx { void** vt; u8 pad[0x164]; u32 count; std::vector<std::pair<u32, u64>> in; }; static_assert(offsetof(Tx, count) == 0x16C); static u8 g_heapSlots[6 * 0x38];
static void fDelete(Tx* t, u32) { ++g_deleted; delete t; } static void* g_vt[4] = {nullptr, nullptr, nullptr, reinterpret_cast<void*>(fDelete)};
static u64 fNewTx(u64, u32, u8, u32) { Tx* t = new Tx{}; t->vt = g_vt; return reinterpret_cast<u64>(t); }
struct Slots { u32 capacity, count; u8* data; };
static u8 fSlots(u64, u32 item, i64, Slots* s, void*, void*) {   // a bag first, then both wardrobes, this character's last, in a buffer of the game's own
    if (g_crash && !--g_crash) *reinterpret_cast<volatile int*>(8) = 1;
    memset(g_heapSlots, 0, sizeof g_heapSlots); auto put = [&](int k, u64 a, u64 b, i64 fits, u32 type) { const u64 id[2]{_rotl64(a, 32), _rotl64(b, 32)}; memcpy(g_heapSlots + k * 0x38, id, 16); memcpy(g_heapSlots + k * 0x38 + 0x20, &fits, 8); memcpy(g_heapSlots + k * 0x38 + 0x30, &type, 4); };
    put(0, 0x9000, 7, 5, 70); put(1, 0x3000, u64(2 - g_who), 9, 71); put(2, 0x3000, u64(g_who + 1), item == g_noPlace ? 0 : 9, 72); s->count = 3; s->data = g_heapSlots; return 1;
}
static void fFree(void* p) { g_freed += p == g_heapSlots; }
struct Change { u32 item; u64 owner; }; static void fMake(Change* c, u32 item, i64 n, const u8* slot, u32 type, u8, u32, const u8*, u64, u8) { u64 id[2]; memcpy(id, slot, 16); g_wrong += n != 1 || type != 72 || id[0] != _rotl64(0x3000, 32); *c = {item, _rotl64(id[1], 32)}; }
static void fAddChange(Tx* t, Change* c, u8) { t->in.push_back({c->item, c->owner}); ++t->count; } static void fFreeChange(void*) {}
static void fCommit(u64, u32* id, Tx** t) {
    const double now = nowSec(); g_tightest = std::min(g_tightest, now - g_lastCommit); g_lastCommit = now; ++g_commits; g_most = std::max(g_most, int((*t)->count));
    if (g_refuse) --g_refuse; else { *id = 77; if (!g_drop) for (auto& [i, o] : (*t)->in) { auto& h = g_closets[o - 1].has; g_twice += std::find(h.begin(), h.end(), i) != h.end(); h.push_back(i); } } delete *t;
}
// ---- a pretend body (and its double): pieces load slowly, a rebuild lands late and brings the wardrobe's own hair back
extern u8 g_entity[]; struct Bit { u32 item, kind; bool operator==(const Bit&) const = default; }; using Bits = std::vector<Bit>;
struct Body { Bits on, next; double lands = 0; }; static Body g_body[2]; static std::map<u32, u32> g_kindOf; static std::map<u32, int> g_asked; static std::set<u32> g_noKey, g_noLoad; static Bits g_record; static u32 g_ownHair = 0x4A1; static int g_builds = 0, g_fills = 0, g_keeps = 0, g_doubles = 0, g_mirror = 0; static bool g_putBack = false, g_bare = false, g_stale = false; static u32 g_held = 0;
static u32 K(const char* n) { return game::joaat(n); }
static u64 fEntity(const Ent* e) { return reinterpret_cast<u64>(g_entity + (e->a == 71 ? 0x400 : 0)); }
static void land(Body& b) { if (b.lands && nowSec() >= b.lands) { b.on = b.next; b.lands = 0; } }
static u64 fLook(u32 ecs) {                                      // the game's layout: blocks of three entries
    static struct Def { u8 pad[0x50]; u32 item, kind; } defs[512]; static u8 blocks[180][3 * 0x28]; static u8 look[0x168 + 180 * 8]; Body& b = g_body[ecs == 6]; land(b); const u32 n = u32(b.on.size()); memcpy(look + 0x160, &n, 4);
    for (u32 i = 0; i < n; ++i) { defs[i].item = b.on[i].item; defs[i].kind = b.on[i].kind; const u64 d = reinterpret_cast<u64>(&defs[i]), k = reinterpret_cast<u64>(blocks[i / 3]); memcpy(blocks[i / 3] + (i % 3) * 0x28, &d, 8); memcpy(look + 0x168 + i / 3 * 8, &k, 8); }
    return reinterpret_cast<u64>(look);
}
static std::vector<u32> g_list; static int g_listFor = 0; static u64 fNewList(u32* l, u8*, u8) { *l = 0x10003; g_list.clear(); return 1; } static u8 fTie(u64 p, u32) { g_listFor = p != reinterpret_cast<u64>(g_entity); return 1; } static u64 fFill(u32, u64, const u32* ref, u64, u64, u32) { ++g_fills; g_list.push_back(ref[0]); return 1; }
static const Bits kPerson{{0, 0x378AD10C}, {0, 0x34596CE1}, {0, 0x4E347DC1}, {0x77, 0xABCD}};
static u8 fBuild(u32, u8, const void* const* done, const void*) {
    const u32* b = static_cast<const u32*>(done[0]); if (b[1] != 0x10003 || b[0] != (0x60000u | u32(g_listFor))) return 0; ++g_builds; Body& to = g_body[g_listFor]; to.next = kPerson; if (g_bare) to.next.pop_back(), to.next.pop_back(); g_bare = false; to.lands = nowSec() + 0.35;
    for (u32 i : g_list) if (i == 0x8806044F) { to.next.push_back({0xB1, K("stubble")}); to.next.push_back({0xB2, K("mustache")}); } else if (g_kindOf.count(i) && g_kindOf[i] != K("hair")) to.next.push_back({i, g_kindOf[i]});
    if (!g_listFor) to.next.push_back({g_ownHair, K("hair")}); return 1;
}
static u8* fKey(u8* k, u32 item, u32, u32 pack) { memset(k, 0, 16); if (g_noKey.count(item)) return k; memcpy(k, &item, 4); memcpy(k + 4, &pack, 4); return k; }
static u8 fLoaded(const u8* k) { u32 i; memcpy(&i, k, 4); return g_asked[i] >= 1 && !g_noLoad.count(i); } static void* fLoad(u8* o, const u8* k, u32, const float*, const void*, const void*) { u32 i; memcpy(&i, k, 4); ++g_asked[i]; memcpy(o, k, 16); return o; }
static void fOff(u32 ecs, u32 item, u32) { Body& b = g_body[ecs == 6]; land(b); std::erase_if(b.on, [&](auto& x) { return x.item == item; }); } static void fOffKinds(u64 p, const u64* s, void*, u8 f) { Body& b = g_body[p != reinterpret_cast<u64>(g_entity)]; const u32* k = reinterpret_cast<const u32*>(s[0]); if (f == 0x1D) std::erase_if(b.on, [&](auto& x) { return std::find(k, k + u32(s[1]), x.kind) != k + u32(s[1]); }); }
static void fSpawn(u64 key, V3 at, float, sys::Done done) { ++g_doubles; g_body[1].on = kPerson; done(key == 100 && at.z < -20 ? Ent{71, 72} : Ent{}, nullptr); }
struct Person { bool there = true, second = false, dog = false, blocked = false; float x = 0; u64 doing = 0, at = 0; }; static std::map<u64, Person> g_people; static int g_strays = 0, g_flee = 0, g_clock = 0, g_steps = 0, g_saves = 0, g_noSave = 0, g_healed = 0; static bool g_seen = false, g_gone = false; static std::map<u64, bool> g_quiet; static std::map<u64, std::map<int, int>> g_rank; static std::map<int, int> g_pedRank; static std::map<u32, int> g_stat;
static float f32(u64 v) { float f; memcpy(&f, &v, 4); return f; }
static bool (*g_extra)(Ctx*, u64) = nullptr;
static void native(Ctx* c, u64 hash) {
    if (g_extra && g_extra(c, hash)) return;
    u64* a = c->a; auto ent = [&](Ent e) { memcpy(c->r, &e, 16); }; auto num = [&](float f) { memcpy(c->r, &f, 4); }; Car* car = g_cars.count(a[0]) ? &g_cars[a[0]] : nullptr;
    switch (hash) {
        case 0x33E80177B03DA5B6: { const u32 i = u32(a[2]); Body& b = g_body[a[0] == 71]; land(b); c->r[0] = 1; if (i == g_ownHair || i == 0xB1 || i == 0xB2 || g_kindOf.count(i)) b.on.push_back({i, i == g_ownHair ? K("hair") : i == 0xB1 ? K("stubble") : i == 0xB2 ? K("mustache") : g_kindOf[i]}); return; }
        case 0x7AD89F2F8CBCEE1D: { const u64* g = reinterpret_cast<u64*>(a[1]); if (g[0] == 0x4000) { auto& w = g_closets[g_who].worn; if (a[2]) w.insert(g_closets[g_who].has[g[1]]); else w.erase(g_closets[g_who].has[g[1]]); } c->r[0] = 1; return; }
        case 0x8213FCAC2369AA2B: c->r[0] = g_held; return; case 0x12E2F421D207632D: g_held = u32(a[1]); return;
        case 0x622A2E49ED7C4747: c->r[0] = 1; return; case 0x42E65B68B32C7387: g_doubles -= reinterpret_cast<u64*>(a[0])[0] == 71; return;
        case 0x191BF9A5317725A0: c->r[0] = 0x0F17; return; case 0xF3C87E2F9F2FF6B1: c->r[0] = 0x20004; ++g_mirror; return; case 0x8D7FC24751107432: --g_mirror; return; case 0xC4A66B60B1AB2291: case 0x01905CE10F8F2159: c->r[0] = a[0] == kMe.a; return;
        case 0xFE3B247C095DE5E5: c->r[0] = a[0] == (g_who ? 0xD058819F : 0x072B3FF4) && (a[2] == 0x0F17 || a[2] == 0x3DB5F65A); if (a[2] == 0x0F17) { ++g_keeps; Body& b = g_body[0]; const Bits old = std::exchange(g_record, b.on); if (g_putBack) { g_putBack = false; b.next = old; b.lands = nowSec() + 0.3; } } return;
        // ---- the crowd, witnesses, fitness and the clock
        case 0x8173B594DC070A03: { static u64 l[2][64]; u64* b = l[a[0] == kMe.a ? 0 : 1]; int n = 0; for (auto& [id, p] : g_people) if (p.there && (a[0] == kMe.a ? !p.second : p.second)) { b[5 + n * 2] = id; b[6 + n * 2] = id + 1; ++n; } b[2] = n; reinterpret_cast<u64*>(a[2])[0] = reinterpret_cast<u64>(b); return; }
        case 0x6C660BB25792A0F9: if (g_people.count(a[0])) num(g_people[a[0]].x); return;
        case 0x566D8862467FF9E2: c->r[0] = g_people.count(a[0]) && !g_people[a[0]].dog; return; case 0x73934974EDACB3CB: return;
        case 0x9268240B607556B2: if (g_people.count(a[0])) g_people[a[0]].blocked = a[2]; else ++g_strays; return; case 0xE9500D321E10C3ED: if (g_people.count(a[0])) g_people[a[0]].doing = 0; return;
        case 0xD0E214F52A3E6759: ++g_flee; return; case 0x865806EF0D154CE6: case 0x716F71EAC14E0161: case 0xEDD6EAB0ADB4ABC9: case 0xCA847381CFB51BD1: case 0xF8453B7B0E991B7B: if (g_people.count(a[0])) { auto& p = g_people[a[0]]; p.doing = hash; p.at = a[2]; } else ++g_strays; return;
        case 0x69669A8B7D0EE1ED: g_quiet[a[0]] = a[2]; return; case 0xD7790B74961E7E88: c->r[0] = g_seen; return;
        case 0x0CDE8ACB5D22736D: c->r[0] = u32(a[0]) == 0xD058819F ? 1 : 0; return; case 0x5BEA2E0B99571F5A: c->r[0] = g_rank[a[0]][int(a[1])]; return; case 0xC9441974E6FA0BD7: g_rank[a[0]][int(a[1])] = int(a[2]); return;
        case 0xD6FBF21F5B371DC1: c->r[0] = 1; return; case 0xA2B82B1AA25ED1FD: g_pedRank[int(a[2])] = int(a[3]); return;
        case 0xE368BC003B701E68: c->r[0] = 1; return; case 0x37FD10C1898043D5: *reinterpret_cast<i64*>(a[1]) = 99; c->r[0] = 1; return; case 0x6A19A1115B220A20: g_stat[reinterpret_cast<u32*>(a[0])[1]] = int(a[1]); c->r[0] = 1; return;
        case 0x88FE2CC95483DAE3: g_clock += int(a[0]) * 60 + int(a[1]); ++g_steps; return; case 0x3D4E6E6637D30DF7: c->r[0] = g_clock / 60 % 24; return; case 0x47DC2440B1E9DDCE: c->r[0] = g_clock % 60; return;
        case 0xC558FB942845F764: ++g_saves; c->r[0] = g_saves > g_noSave; return; case 0x742054EA53D89812: g_healed = int(a[2]); return; case 0x92E8F3C3EA28A89F: c->r[0] = 180; return;
        case 0x5C09919CEC2DCB5D: c->r[0] = 3; return;
        case 0xE14D40F7F7B2B95D: c->r[0] = g_who ? 0xD058819F : 0x1234; return;
        case 0xE7A37576779202C1: { u64* o = reinterpret_cast<u64*>(a[4]); o[0] = 0x3000; o[1] = 2; c->r[0] = 1; return; }
        case 0x3B546F7668FF1710: c->r[0] = node(reinterpret_cast<u64*>(a[1]), reinterpret_cast<void*>(a[2])); return;
        case 0xD4C7C4BB3265B7A0: { const u64* g = reinterpret_cast<u64*>(a[1]); void* o = reinterpret_cast<void*>(a[3]); const u32 i = u32(a[2]); c->r[0] = 1;
            if (g[0] == 0x1000) { const u64 k[2]{0x2000, i}; i ? void(node(k, o)) : fillRec(o, 0x5000, 1, 0x77, 0x1000, 1, 0); } else if (g[0] == 0x2000) { const u64 k[2]{0x3000, g[1]}; i ? void(node(k, o)) : fillRec(o, 0x5000, 2, 0x78, 0x2000, g[1], 0); }
            else if (g[0] == 0x3000 && i < g_closets[g[1] - 1].has.size()) fillRec(o, 0x4000, i, g_closets[g[1] - 1].has[i], 0x3000, g[1], 0), static_cast<u8*>(o)[0x28] = g_closets[g[1] - 1].worn.count(g_closets[g[1] - 1].has[i]); else c->r[0] = 0; return; }
        case 0x6471F11FF69D8A77: return ent(kMe);
        case 0xD1F0E9882BD42914: c->r[0] = (a[0] == kMe.a && !g_gone) || a[0] == 71 || g_people.count(a[0]) || g_cars.count(a[0]); return;
        case 0xE2DA35F466854298: c->r[0] = bool(g_in); return;
        case 0xE5D157829F6B52FE: return ent(g_in);
        case 0x6DEF2C9A2589560C: c->r[0] = g_model; return;
        case 0x61E3F9C208A4F29D: g_in = {a[2], a[3]}; g_entering = {}; return;
        case 0x27C85A0306D96E51: return ent(g_entering);
        case 0xC9BAE7E4AD0BA2FC: return ent(g_near && f32(a[2]) == 8 && !a[3] && a[4] == 127 ? kStreet : Ent{});
        case 0x355B131B1FAD3E4E: c->r[0] = car && !car->taken && int(a[2]) == -1; return;
        case 0xF8A2AA2669087595: if (car) car->locks = int(a[2]); return;
        case 0xE0EF4FFB6A7C23C7: if (car) car->key = a[2]; return;
        case 0xEF7185CF3B34C7C6: if (car) car->immobile = a[2]; return;
        case 0xE645C63385285F13: if (car) car->wired = a[2]; return;
        case 0xAF1B44ADE11A2AB3: if (car) car->alarm = a[2]; return;
        case 0x9D3825FF88C2ACF0: if (car) { *reinterpret_cast<float*>(a[2]) = 50; *reinterpret_cast<float*>(a[3]) = car->level; } return;
        case 0x27AF2B2CB362AC7B: if (car) car->level = 50 * f32(a[2]); return;
        case 0x6B5AE56CDDA2D72A: if (car) { car->least = f32(a[2]); car->level = std::max(car->level, 50 * car->least); } return;
        case 0xDBC5FD94E329B1B7: return num(g_score[u32(a[0])]);
        case 0x4FA3A918D3A62600: ++g_sets; if (!g_ignoreSets) g_score[u32(a[0])] = f32(a[1]); return;
        case 0x6FD083FFCF8D1155: { const float s = g_score[u32(a[0])]; c->r[0] = s > -11 ? 7 : s > -41 ? 5 : s > -71 ? 4 : 2; return; }
        case 0x8E7E5529D775CC9F: c->r[0] = u32(g_cond[u32(a[0])]); return;
        case 0xB99BA0E3611EFFBB: ++g_sets; if (!g_ignoreSets) g_cond[u32(a[0])] = int(a[1]); return;
        case 0xDE5E897C76041647: g_records |= a[0] == kMe.a ? a[2] ? 1 : 2 : 4; return;
        case 0x18C604751D80CE34: g_witness += a[0] == kMe.a && !a[2]; return;
        case 0x6D738559B1B46693: g_stars = 0; return;
        case 0xF6740262543ACD06: c->r[0] = g_stars; return;
    }
}
// ---- the wallet, behind the game's own addresses
u8 g_entity[0x800]; static u8 g_info[0x100], g_inv[0x400]; static i64 g_cash = 5000, g_bank = 90000;
static u64 fInv(u32) { return reinterpret_cast<u64>(g_inv); } static u32 fReady(u32, u64) { return 1; } static i64 fCash() { return g_cash; } static i64 fBank() { return g_bank; }
static void fPay(u64, u32* tx, u32, i64 n, u32, const u8*) { if (g_cash + n <= 20000) { g_cash += n; *tx = 77; } }
static void code(u64 at, const void* b, size_t n) { DWORD o; VirtualProtect(reinterpret_cast<void*>(at), n, PAGE_EXECUTE_READWRITE, &o); memcpy(reinterpret_cast<void*>(at), b, n); }
template <class F> static void jump(u32 rva, F f) { u8 b[12] = {0x48, 0xB8}; const u64 to = reinterpret_cast<u64>(f); memcpy(b + 2, &to, 8); b[10] = 0xFF; b[11] = 0xE0; code(game::base + rva, b, 12); }

// ---- a pretend weapon locker, other bodies and the game's own saves
namespace cat { using ::u8; using ::u16; using ::u32;
#include "../src/guncatalog.inc"
}
struct Nd { u32 item, slot; bool on; std::array<u64, 2> up; }; static std::map<std::array<u64, 2>, Nd> g_tree; static u64 g_nextNode = 1; static std::set<u32> g_carry; static u32 g_hand = 0, g_gunHead = 0; static int g_adds = 0, g_badAdds = 0, g_newGuns = 0, g_selects = 0; static bool g_lose = false, g_noPart = false;
static Ent g_body2 = kMe; static std::set<u64> g_bodies, g_hidden, g_frozen; static u64 g_nextBody = 501; static int g_story = 0, g_auto = 0; static bool g_deadNow = false, g_noSwitch = false; static std::map<u32, int> g_foundW; static bool g_spawnFails = false;
static const cat::WmWeapon* wm(u32 w) { for (auto& g : cat::kWmWeapons) if (g.weapon == w) return &g; return nullptr; }
static std::array<u64, 2> grow(std::array<u64, 2> up, u32 item, u32 slot, bool on) { std::array<u64, 2> id{0x6000, g_nextNode++}; g_tree[id] = {item, slot, on, up}; return id; }
static std::vector<std::array<u64, 2>> kidsOf(std::array<u64, 2> up) { std::vector<std::array<u64, 2>> o; for (auto& [id, n] : g_tree) if (n.up == up) o.push_back(id); return o; }
static void fell(std::array<u64, 2> id) { for (auto& k : kidsOf(id)) fell(k); g_tree.erase(id); }
static const std::array<u64, 2> kLockerId{0x6000, 0};
static std::array<u64, 2> gunNode(u32 w) { for (auto& k : kidsOf(kLockerId)) if (g_tree[k].item == w) return k; return {}; }
static void newGun(u32 w) { g_carry.insert(w); if (gunNode(w)[0]) return; ++g_newGuns; const auto g = grow(kLockerId, w, 0x7A78C04D, true); if (auto* c = wm(w)) if (c->basePart) grow(g, c->basePart, c->baseSlot, true); }
static int kindOf(u32 w) { return w & 1 ? 3 : 2; }
static bool fKeep(Ent, u32 w) { if (g_lose) return false; int n = 0; for (u32 x : g_carry) n += kindOf(x) == kindOf(w); if (n >= 2) return false; newGun(w); return true; }
static bool fSwap(Ent, u32 w) { if (g_lose) return false; for (u32 x : g_carry) if (kindOf(x) == kindOf(w)) { g_carry.erase(x); fell(gunNode(x)); break; } newGun(w); return true; }
static int fOffers(Ent, u32, u32 slot, sys::Offer* o, int) { u64 gun[2]{0x9999, 1}; memcpy(o[0].owner, gun, 16); o[0].slot = slot; o[0].fits = 99; for (auto& k : kidsOf(kLockerId)) for (auto& b : kidsOf(k)) if (g_tree[k].item == g_gunHead) { memcpy(o[1].owner, b.data(), 16); o[1].slot = slot; o[1].fits = 1; return 2; } return 1; }
static sys::PartAdd fAddPart(Ent, int, u32 item, const u64* owner, u32 slot) {
    ++g_adds; if (g_noPart) return sys::PartAdd::NoSlot; const std::array<u64, 2> up{owner[0], owner[1]}; const auto it = g_tree.find(up); if (it == g_tree.end()) { ++g_badAdds; return sys::PartAdd::NoSlot; }
    const cat::WmWeapon* g = wm(g_tree[it->second.up].item); bool known = false, finish = false; if (g) for (int i = 0; i < g->count; ++i) if (const auto& x = cat::kWmSlots[g->first + i]; x.slot == slot) known = true, finish = x.finish; if (!known) { ++g_badAdds; return sys::PartAdd::NoSlot; }
    for (auto& k : kidsOf(up)) if (g_tree[k].slot == slot && finish) return sys::PartAdd::Refused; grow(up, item, slot, false); return sys::PartAdd::Ok;
}
static int fClass(u32 w) { return kindOf(w); }
static void fBodies(u64, V3, float, sys::Done done) { if (g_spawnFails) return done({}, "no"); const u64 k = g_nextBody++; g_bodies.insert(k); g_hidden.insert(k); done(Ent{k, k}, nullptr); }
static bool extra(Ctx* c, u64 hash) {
    u64* a = c->a; auto id = [&](int i) { const u64* g = reinterpret_cast<u64*>(a[i]); return std::array<u64, 2>{g[0], g[1]}; };
    auto rec = [&](std::array<u64, 2> k, void* o) { const auto it = g_tree.find(k); if (it == g_tree.end()) return false; const Nd& n = it->second; fillRec(o, k[0], k[1], n.item, n.up[0], n.up[1], u32(kidsOf(k).size())); memcpy(static_cast<u8*>(o) + 0x24, &n.slot, 4); static_cast<u8*>(o)[0x28] = n.on; return true; };
    switch (hash) {
        case 0x3B546F7668FF1710: { const auto k = id(1); void* o = reinterpret_cast<void*>(a[2]); if (k[0] == 0x6000) { c->r[0] = rec(k, o); return true; } if (k[0] == 0x2000) { fillRec(o, 0x2000, k[1], 0x4F31C2D3, 0x1000, 1, k[1] == 1 ? 3 : 2); c->r[0] = 1; return true; } return false; }
        case 0xD4C7C4BB3265B7A0: { const auto k = id(1); void* o = reinterpret_cast<void*>(a[3]); const u32 i = u32(a[2]); if (k[0] == 0x2000 && k[1] == 1 && i == 2) { c->r[0] = rec(kLockerId, o); return true; } if (k[0] != 0x6000) return false; const auto l = kidsOf(k); c->r[0] = i < l.size() && rec(l[i], o); return true; }
        case 0x7AD89F2F8CBCEE1D: { const auto k = id(1); if (k[0] != 0x6000) return false; if (g_tree.count(k)) g_tree[k].on = u8(a[2]); c->r[0] = 1; return true; }
        case 0x465FE2ABC5781BB4: *reinterpret_cast<u32*>(a[2]) = g_hand; c->r[0] = 1; return true; case 0xAB6883F352096D4D: g_hand = u32(a[2]); ++g_selects; return true;
        case 0x2BD74AAD0D65E791: c->r[0] = g_carry.count(u32(a[2])); return true; case 0xA30CCB4C6C838EE9: c->r[0] = 1; return true;
        case 0xEA2BB98924C11E6C: for (u32 x : std::set<u32>(g_carry)) if (kindOf(x) == int(a[2])) { g_carry.erase(x); fell(gunNode(x)); break; } return true;
        case 0x6E7EEB7AAE3C48EA: { const auto k = id(2); if (g_tree.count(k)) { g_carry.erase(g_tree[k].item); fell(k); } c->r[0] = 1; return true; }
        // bodies
        case 0x6471F11FF69D8A77: memcpy(c->r, &g_body2, 16); return true; case 0xE14D40F7F7B2B95D: c->r[0] = a[0] == kMe.a ? 0x072B3FF4 : 0; return true;
        case 0xD1F0E9882BD42914: if (a[0] != kMe.a) { c->r[0] = g_bodies.count(a[0]) != 0; return true; } return false;
        case 0x0AB768C90340657C: if (!g_noSwitch) g_body2 = {a[1 + 0], a[2]}; if (!g_noSwitch) memcpy(&g_body2, &a[1], 16); c->r[0] = !g_noSwitch; return true;
        case 0x37B27ED0E86B4B03: a[2] ? void(g_hidden.erase(a[0])) : void(g_hidden.insert(a[0])); return true; case 0x294E68AB82610485: a[2] ? void(g_frozen.insert(a[0])) : void(g_frozen.erase(a[0])); return true;
        case 0x42E65B68B32C7387: g_bodies.erase(reinterpret_cast<u64*>(a[0])[0]); return true; case 0xF848F103C6D37271: case 0x292E82253C0F6216: c->r[0] = 1; return true; case 0x18AFB44582A4E077: c->r[0] = g_deadNow && a[0] == g_body2.a; return true;
        case 0xC558FB942845F764: ++g_auto; c->r[0] = 1; return true; case 0x25B9A814D864F969: ++g_story; c->r[0] = 1; return true;
        // the list of collectables
        case 0xE5A161098DA2AD0D: c->r[0] = 5; return true; case 0xB2C37E9607C2C225: c->r[0] = g_foundW[u32(a[0])]; return true; case 0x0C793668C159D1A9: g_foundW[u32(a[0])] += int(a[1]); return true;
    }
    return false;
}
static LONG WINAPI died(EXCEPTION_POINTERS* e) { const u64 at = u64(e->ExceptionRecord->ExceptionAddress); printf("FAIL  crashed: %08lX at exe+%llX game+%llX\n", e->ExceptionRecord->ExceptionCode, at - u64(GetModuleHandleW(nullptr)), at - game::base); const u64* sp = reinterpret_cast<u64*>(e->ContextRecord->Rsp); const u64 me = u64(GetModuleHandleW(nullptr)); for (int i = 0, n = 0; i < 400 && n < 12; ++i) if (sp[i] > me && sp[i] < me + 0x300000) { printf("      %llX\n", sp[i] - me); ++n; } fflush(stdout); TerminateProcess(GetCurrentProcess(), 9); return 0; }
// ---- pockets and the map
static std::map<u32, int> g_bag, g_seen2; static std::set<u32> g_tracked, g_tooBig; static V3 g_at; static bool g_fine = true; static size_t g_room = 9999; struct Blip { V3 at; u32 colour = 0; }; static std::map<int, Blip> g_blips; static int g_nextBlip = 256, g_badBlips = 0;
static u8 fBagSlots(u64, u32 item, i64, Slots* s, void*, void*) { memset(g_heapSlots, 0, sizeof g_heapSlots); const u64 id[2]{1, 2}; const i64 fits = g_tooBig.count(item) ? 0 : 1; const u32 type = 70; memcpy(g_heapSlots, id, 16); memcpy(g_heapSlots + 0x20, &fits, 8); memcpy(g_heapSlots + 0x30, &type, 4); s->count = 1; s->data = g_heapSlots; return 1; }
static void fBagMake(Change* c, u32 item, i64 n, const u8*, u32 type, u8, u32, const u8*, u64, u8) { g_wrong += n != 1 || type != 70; *c = {item, 0}; }
static void fBagCommit(u64, u32* id, Tx** t) { ++g_commits; g_most = std::max(g_most, int((*t)->count)); *id = 77; for (auto& [i, o] : (*t)->in) ++g_bag[i]; delete *t; }
static bool pockets(Ctx* c, u64 hash) {
    u64* a = c->a; auto v3 = [&](int i) { V3 v; memcpy(&v, a + i, 16); return v; };
    switch (hash) {
        case 0x6C660BB25792A0F9: if (a[0] != kMe.a) return false; memcpy(c->r, &g_at, 16); return true;
        case 0x0368842118780FA2: c->r[0] = a[0] == 3 && g_bag.count(u32(a[1])) ? g_bag[u32(a[1])] : 0; return true;
        case 0xE5A161098DA2AD0D: c->r[0] = g_tracked.count(u32(a[0])); return true; case 0xB2C37E9607C2C225: c->r[0] = g_seen2.count(u32(a[0])) ? g_seen2[u32(a[0])] : 0; return true; case 0x0C793668C159D1A9: g_seen2[u32(a[0])] += int(a[1]); return true;
        case 0x09692FFDAAB262AC: g_fine &= u32(a[0]) == 0xFAAB68A9; if (g_blips.size() >= g_room) { c->r[0] = 0; return true; } c->r[0] = g_nextBlip; g_blips[g_nextBlip] = {v3(1)}; g_nextBlip += 256; return true;
        case 0xBF7F4C4E327D05E8: c->r[0] = g_blips.count(int(a[0])); return true; case 0x40E921D099D2C9B5: if (g_blips.count(int(a[0]))) g_blips[int(a[0])].colour = u32(a[1]); else ++g_badBlips; c->r[0] = 1; return true;
        case 0xB8555AB50D3C3625: { u32* id = reinterpret_cast<u32*>(a[0]); g_badBlips += !g_blips.erase(int(*id)); *id = 0; return true; }
    } return false;
}
int wmain(int argc, wchar_t** argv) { SetUnhandledExceptionFilter(died);
    if (argc < 4) { puts("usage: life_test <game exe> <src dir> <data dir>"); return 2; }
    setvbuf(stdout, nullptr, _IOFBF, 1 << 16); CoInitializeEx(nullptr, COINIT_MULTITHREADED); g_module = GetModuleHandleW(nullptr); g_data = argv[3]; std::filesystem::create_directories(g_data); DeleteFileW((g_data + L"\\DiVIne.ini").c_str()); DeleteFileW((g_data + L"\\shortcuts.txt").c_str());
    g_cars[kCar.a] = {}; g_cars[kStreet.a] = {}; const u32 J = game::joaat("jason"), L = game::joaat("lucia"); g_score[J] = -20; g_score[L] = 3; check(J == 0x257E5BAC && L == 0x2FE5AF54, "the two characters' keys");

    // police search records, laid out as in the game, and one that only looks like it
    u8* mem = static_cast<u8*>(VirtualAlloc(reinterpret_cast<void*>(0x20000000), 0x200000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); if (!mem) mem = static_cast<u8*>(VirtualAlloc(nullptr, 0x200000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    auto put = [&](size_t at, u32 v) { memcpy(mem + at, &v, 4); }; auto get = [&](size_t at) { u32 v; memcpy(&v, mem + at, 4); return v; };
    auto heat = [&](size_t at, u32 tier) { put(at, 1); put(at + 4, 1); for (size_t o = 0x10; o < 0x40; o += 4) put(at + o, 0xAA0000 + u32(o)); put(at + 0x70, 0xBEEF); put(at + 0xC0, 7); put(at + 0xC4, 7); put(at + 0xD0, tier); put(at + 0xD4, 0x6B1418B5); };
    heat(0x3000, 0x79899614); heat(0x10FC0, 0xDCE6E966); heat(0x150000, 0xDCE6E966); put(0x150004, 9);
    const u64 at = reinterpret_cast<u64>(mem); { const auto f = record::search(at, at + 0x200000); check(f.size() == 2 && f[0].at == at + 0x3000 && f[1].at == at + 0x10FC0, "the search finds real records, also across a page edge, and not a lookalike"); }
    check(record::clearLooks(at + 0x3000) && !get(0x3010) && !get(0x3038) && get(0x303C) && !get(0x3070) && get(0x30D0) == 0x79899614, "forgetting your looks leaves the search itself running");
    check(!record::clearHeat(at + 0x150000) && get(0x1500D0) == 0xDCE6E966 && !record::clearHeat(8), "a lookalike and a bad address are never written");

    DeleteFileW((g_data + L"\\outfits.txt").c_str()); initFeatures();
    HMODULE m = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES); if (!m || !game::attach(reinterpret_cast<u64>(m)) || !sys::checkSignatures() || !dress::ok()) { puts("FAIL  map image"); return 1; }
    int swapped = 0; { std::set<u64> hashes; const std::regex any("0x[0-9A-Fa-f]{16}"); for (auto& f : std::filesystem::directory_iterator(argv[2])) if (f.path().extension() == L".cpp") { std::ifstream in(f.path()); const std::string s((std::istreambuf_iterator<char>(in)), {}); for (std::sregex_iterator i(s.begin(), s.end(), any), e; i != e; ++i) hashes.insert(std::stoull(i->str(), nullptr, 16)); }
        for (u64 h : hashes) if (const u64 to = game::handler(h)) { u8 b[22] = {0x48, 0xBA}; memcpy(b + 2, &h, 8); b[10] = 0x48; b[11] = 0xB8; const u64 f = reinterpret_cast<u64>(&native); memcpy(b + 12, &f, 8); b[20] = 0xFF; b[21] = 0xE0;
            if (h == 0xC558FB942845F764 || h == 0x25B9A814D864F969) { u8 k[34] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x83, 0xC4, 0x28, 0x5F, 0x5E}; memcpy(k + 12, b, 22); code(to, k, 34); } else code(to, b, 22); ++swapped; } }
    printf("      %d natives replaced\n", swapped);
    { const u64 info = reinterpret_cast<u64>(g_info); *reinterpret_cast<u32*>(g_info + 0x9C) = 5; code(game::base + 0x0AB56E38, &info, 8); } jump(0x050AB0D0, fInv); jump(0x00129270, fReady); jump(0x00B7C9E0, fCash); jump(0x00B7C910, fBank); jump(0x011FC930, fPay);
    const u64 tick = game::base + 0x03DE2550; const u8 tail[] = {0x48,0x89,0xC8, 0x48,0x81,0xC4,0xD8,0x04,0,0, 0x5B,0x5D,0x5F,0x5E,0x41,0x5C,0x41,0x5D,0x41,0x5E,0x41,0x5F,0xC3}; code(tick + 19, tail, sizeof tail); game::installHook();
    alignas(16) static u8 thread[0x400]{}; thread[0x10] = 1; u64 root = reinterpret_cast<u64>(thread) + 0x200; memcpy(thread + 0x20, &root, 8); g_tls[0] = 1;
    const u64 slots = __readgsqword(0x58); bool placed = false;
    for (int k = 0; k < 64 && !placed; ++k) { const u64 b = *reinterpret_cast<u64*>(slots + 8ull * k); if (b && b <= reinterpret_cast<u64>(g_tls) && b + 0x1480 < reinterpret_cast<u64>(g_tls) + sizeof g_tls && b + 0x1478 >= reinterpret_cast<u64>(g_tls)) { *reinterpret_cast<u64*>(b + 0x1478) = reinterpret_cast<u64>(thread); placed = true; } }
    auto run = [&](double s) { const double t = nowSec(); while (nowSec() - t < s) { reinterpret_cast<u64 (*)(u64, u64, u64, u64)>(tick)(reinterpret_cast<u64>(thread), 0, 0, 0); Sleep(4); } };
    auto until = [&](auto f, double most = 4) { const double t = nowSec(); while (nowSec() - t < most) { if (f()) return true; run(0.03); } return bool(f()); };
    auto row = [&](const wchar_t* id) { Item i; if (!findItem(id, i)) printf("      no row %ls\n", id); return i; };
    auto use = [&](const wchar_t* id) { const Item i = row(id); if (i.kind == Kind::Toggle) *i.on = !*i.on; if (i.local) i.local(); if (i.act) game::post(i.act); };
    run(0.7); check(telemetry().valid, "the tick sees the player");

    if (argc > 4 && argv[4][0] == L'o') {
    // ---- owning more clothes
    { jump(0x0526E340, fEntity); jump(0x02EC2410, fNewTx); jump(0x008F8C70, fSlots); jump(0x02EBA520, fMake); jump(0x015A4F20, fAddChange); jump(0x00BFE920, fFreeChange); jump(0x00DAABA0, fCommit); jump(0x04D9C130, fFree);
      *reinterpret_cast<u32*>(g_entity + 0x9C) = 5; *reinterpret_cast<u64*>(g_inv + 0x198) = 0x4242; g_closets[0].has = {0x28B9713F, 0x5A25A67E, 0xABCDEF01}; g_closets[1].has = {0xF31883A7};
      Item link = row(L"Wardrobe > Own more clothes"); auto page = [&] { return link.page(); }; auto find = [&](const Items& p, const std::wstring& l) { for (auto& i : p) if (i.label == l) return i; return Item{}; }; auto go = [&](std::function<void()> f) { game::post(f); run(0.06); }; auto idle = [&] { return find(page(), L"Stop adding").label.empty(); };
      page(); check(until([&] { return page().size() > 20; }), "the wardrobe is read"); Items p = page(); check(p[0].label == L"Jason owns" && p[0].value() == L"1 of 2735" && p[1].label == L"Add everything" && p[1].confirm && p[1].value() == L"2734", "Jason's pieces are counted, and adding everything asks first"); uiSnapshotPage(g_data + L"\\closet.png", 2, L"Own more clothes", page, 1);
      Item kindA; int size = 0; for (auto& i : p) if (i.kind == Kind::Link) { const int n = _wtoi(i.value().substr(i.value().rfind(L' ') + 1).c_str()); if (n > 105 && n < 200 && (!size || n < size)) { size = n; kindA = i; } } check(size > 0, "a kind to add");
      std::vector<std::wstring> names; for (auto& i : kindA.page()) if (i.icon == 0xE710 && !i.confirm) names.push_back(i.label);
      Item one = kindA.page()[1]; go(one.act); check(until([&] { return g_closets[0].has.size() == 4 && idle(); }), "one piece goes into the wardrobe"); page(); check(find(kindA.page(), one.label).kind == Kind::Info && find(kindA.page(), one.label).value() == L"Owned", "and is shown as owned");
      g_commits = g_most = 0; g_tightest = 99; g_lastCommit = 0; go(kindA.page()[0].act); run(0.4); check(!idle(), "it can be stopped while it runs"); go(kindA.page()[0].act ? kindA.page()[0].act : [] {});
      check(until([&] { return idle(); }, 12) && g_closets[0].has.size() == size_t(3 + size), "all of one kind"); const int need = (size - 1 + 24) / 25; check(g_commits == need && g_most == 25 && g_tightest > 0.55, "25 at a time, 0.6 s apart");
      check(!g_wrong && !g_twice && g_closets[1].has.size() == 1 && g_freed > 0, "only into Jason's own wardrobe, never twice"); page(); check(kindA.page()[0].label == L"Nothing left to add", "nothing left of that kind");
      p = page(); Item kindB; for (auto& i : p) if (i.kind == Kind::Link && i.label != kindA.label && _wtoi(i.value().substr(i.value().rfind(L' ') + 1).c_str()) > 150) { kindB = i; break; }
      size_t was = g_closets[0].has.size(); go(kindB.page()[0].act); run(0.9); find(page(), L"Stop adding").local(); check(until([&] { return idle(); }) && g_closets[0].has.size() > was && g_closets[0].has.size() <= was + 75, "stopping keeps what's in");
      was = g_closets[0].has.size(); g_refuse = 1; { page(); auto acts = kindB.page(); Item x; for (auto& i : acts) if (i.kind == Kind::Action && !i.confirm) { x = i; break; } go(x.act); } check(until([&] { return idle(); }, 6) && g_closets[0].has.size() == was + 1, "a refused transaction is tried again");
      g_drop = true; g_commits = 0; page(); go(kindB.page()[0].act); check(until([&] { return idle(); }, 9) && g_commits == 4, "it gives up early when the game isn't keeping them"); g_drop = false;
      was = g_closets[0].has.size(); page(); go(kindB.page()[0].act); run(0.3); g_who = 1; check(until([&] { return idle(); }, 9), "a switch of character while adding"); check(g_closets[1].has.size() == 1, "nothing for him lands in her wardrobe"); 
      run(2.1); page(); check(until([&] { p = page(); return p.size() > 1 && p[0].label == L"Lucia owns" && p[0].value() == L"0 of 3061"; }), "Lucia has her own list");
      g_crash = 3; for (auto& i : p) if (i.kind == Kind::Link) { go(i.page()[0].act); break; } check(until([&] { return idle(); }, 5) && g_closets[1].has.size() == 1, "a crash inside the game's code is caught"); g_commits = 0; page(); for (auto& i : page()) if (i.kind == Kind::Link) { go(i.page()[0].act); break; } run(0.5); until([&] { return idle(); }, 5); check(!g_commits, "and it stays off after that"); g_who = 0; }

    }
    if (argc > 4 && argv[4][0] == L'm') {
      jump(0x0526E340, fEntity); jump(0x02EC2410, fNewTx); jump(0x008F8C70, fBagSlots); jump(0x02EBA520, fBagMake); jump(0x015A4F20, fAddChange); jump(0x00BFE920, fFreeChange); jump(0x00DAABA0, fBagCommit); jump(0x04D9C130, fFree); *reinterpret_cast<u32*>(g_entity + 0x9C) = 5; *reinterpret_cast<u64*>(g_inv + 0x198) = 0x4242; g_extra = pockets;
      auto find = [](const Items& p, const std::wstring& l) { for (auto& i : p) if (i.label == l) return i; printf("      no row %ls\n", l.c_str()); return Item{}; }; auto go = [&](const Item& i) { if (i.act) game::post(i.act); run(0.05); }; auto page = [&] { return row(L"Player > Items").page(); };
      // items
      const u32 aimie = 0x7D0A7B4B; g_tracked = {aimie}; page(); check(until([&] { page(); return items::known(); }), "what you have is read"); check(find(page(), L"Trading cards").value() == L"0 of 513", "no cards yet"); auto cards = [&] { return find(page(), L"Trading cards").page(); };
      uiSnapshotPage(g_data + L"\\items.png", 1, L"Items", page, 3); Item card = find(find(cards(), L"Aimie").page(), L"Aimie - Deep Red"); check(card.id == L"item:7D0A7B4B" && !card.value, "a card, by who is on it"); go(card); check(until([&] { return g_bag[aimie] == 1 && g_seen2[aimie] == 1; }), "Enter puts it in your pocket and counts it as found");
      Item again; check(findItem(L"item:7D0A7B4B", again) && until([&] { page(); findItem(L"item:7D0A7B4B", again); return again.value && again.value() == L"Have it"; }, 8), "it can be a favourite, and shows you have it"); run(1); go(again); run(1); check(g_bag[aimie] == 2 && g_seen2[aimie] == 1, "a second one isn't counted as found twice"); check(until([&] { page(); return find(find(cards(), L"Aimie").page(), L"Aimie - Deep Red").value() == L"Have 2"; }, 8), "and is counted");
      { Item food = find(page(), L"Food and drink").page()[1]; *find(page(), L"Amount").pick = 4; const u32 id = u32(wcstoul(food.id.c_str() + 5, nullptr, 16)); go(food); check(until([&] { return g_bag[id] == 25; }), "25 snacks at once"); *find(page(), L"Amount").pick = 0; run(1); }
      { Items b = searchAll(L"aimie pink"); check(!b.empty() && b[0].label == L"Aimie - Pink", "search finds items"); const u32 big = 0xFC687176; g_tooBig = {big}; const int c0 = g_bag[aimie]; go(b[0]); run(1.6); check(!g_bag.count(big) && g_bag[aimie] == c0, "one that doesn't fit isn't given"); }
      { g_commits = g_most = 0; Item all = cards()[0]; check(all.confirm && all.value() == L"512", "everything missing in one go asks first"); go(all); run(0.3); Item stop = find(cards(), L"Stop"); check(!!stop.local, "and can be stopped"); check(until([&] { return g_bag.size() > 500; }, 25), "all the others arrive"); run(1.6); int twice = 0; for (auto& [i, n] : g_bag) twice += n > 1; check(g_most == 25 && g_commits >= 20 && !g_wrong && twice == 2, "25 at a time, none twice"); }
      check(until([&] { page(); return find(page(), L"Trading cards").value() == L"512 of 513"; }, 9), "and are counted, except the one that didn't fit"); *find(page(), L"Only show what's missing").on = true; { const Items c = cards(); check(c.size() == 2 && c[1].label == L"Aimie", "only what's missing is left"); } *find(page(), L"Only show what's missing").on = false; check(find(page(), L"Hunting").page()[0].confirm == false && find(page(), L"Story items").page()[0].confirm == false, "no give-all for hunts and mission items");
      // the map
      g_bag.clear(); g_seen2.clear(); g_at = {-4090, 1260, 30}; auto map = [&] { return row(L"Teleport > Collectables on the map").page(); }; run(5); page(); run(1); check(g_blips.empty(), "no markers until you ask"); *find(map(), L"Show them on the map").on = true; check(until([&] { return g_blips.size() == 50; }, 8) && g_fine, "the 50 nearest are on the map");
      auto at = [&](float x, float y) { return std::any_of(g_blips.begin(), g_blips.end(), [&](auto& b) { return b.second.at.x == x && b.second.at.y == y; }); }; check(at(-4096, 1263), "the card beside you is one of them"); check(std::all_of(g_blips.begin(), g_blips.end(), [](auto& b) { return b.second.colour != 0; }), "each in its kind's colour"); uiSnapshotPage(g_data + L"\\map.png", 6, L"Collectables on the map", map, 1);
      auto nearby = [&] { return find(map(), L"Nearest to you").page(); }; check(until([&] { return nearby()[0].label == L"Aimie - Deep Red"; }), "it is the nearest one in the list"); uiSnapshotPage(g_data + L"\\near.png", 6, L"Nearest to you", nearby, 0); g_bag[aimie] = 1; check(until([&] { map(); return !at(-4096, 1263) && g_blips.size() == 50; }, 9), "once you have it, it's gone and the next one takes its place");
      g_at = {1700, 700, 5}; check(until([&] { return g_blips.size() == 50 && std::all_of(g_blips.begin(), g_blips.end(), [](auto& b) { return b.second.at.x > -1500; }); }, 8), "they move on with you"); *find(map(), L"How many at once").pick = 3; check(until([&] { return g_blips.size() == 200; }, 8), "200 when asked"); *find(map(), L"How many at once").pick = 0; check(until([&] { return g_blips.size() == 25; }, 8) && !g_badBlips, "back to 25");
      g_blips.clear(); check(until([&] { return g_blips.size() == 25; }, 6) && !g_badBlips, "loading a save takes them away: they come back"); g_room = 10; g_blips.clear(); run(4); check(g_blips.size() == 10, "a full map isn't a problem"); g_room = 9999; until([&] { return g_blips.size() == 25; }, 5);
      auto kinds = [&] { return find(map(), L"What to show").page(); }; kinds()[0].local(); check(until([] { return g_blips.empty(); }, 5), "Show none"); *find(kinds(), L"Meteorites").on = true; check(until([] { return g_blips.size() == 25; }, 5) && std::all_of(g_blips.begin(), g_blips.end(), [](auto& b) { return b.second.colour == 0x3B249995; }), "only meteorites"); uiSnapshotPage(g_data + L"\\kinds.png", 6, L"What to show", kinds, 2);
      { const V3 m = g_blips.begin()->second.at; g_at = {m.x + 1, m.y, 9}; check(until([&] { return !at(m.x, m.y); }, 7), "standing on one ticks it off"); g_at = {m.x + 60, m.y, 9}; run(2.2); check(!at(m.x, m.y), "and it stays off"); std::ifstream f(g_data + L"\\found.txt"); std::string l; std::getline(f, l); check(l.rfind("Meteorites|", 0) == 0, "kept in found.txt"); f.close();
        Item forget = find(map(), L"Forget what I've ticked off"); check(forget.confirm, "forgetting asks first"); forget.local(); check(until([&] { return at(m.x, m.y); }, 5), "and brings it back"); Item spot = nearby()[0]; find(spot.page(), L"I have this one").local(); check(until([&] { return nearby()[0].label != spot.label || nearby()[0].value() != spot.value(); }, 3), "one can be ticked off by hand"); }
      *find(map(), L"Show them on the map").on = false; check(until([] { return g_blips.empty(); }, 3) && !g_badBlips, "off: all gone"); Item nope; check(findItem(L"Teleport > Collectables on the map > Show them on the map", nope) && nope.kind == Kind::Toggle, "the switch can have a hotkey"); g_extra = nullptr;
      // themes
      Item th = row(L"Settings > Theme"); auto themes = [&] { return th.page(); }; auto pick = [&](const wchar_t* n) { find(themes(), n).local(); }; pick(L"DiVIne"); const auto plain = theme::now(); check(plain.back == 0x090909 && plain.text == 0xFFFFFF && plain.mark == 0xFFFFFF && !plain.ink && theme::name() == L"DiVIne", "the usual look is unchanged");
      find(themes(), L"Vice").hover(); check(theme::now().mark == 0xFF5FA8 && theme::name() == L"DiVIne", "a selected theme is shown before it's chosen"); theme::frame(); check(theme::now() == plain, "and gone when you move on");
      int bad2 = 0; for (auto& i : themes()) if (i.local && i.hover) { i.local(); const auto c = theme::now(); bad2 += theme::contrast(c.back, c.text) < 7 || theme::contrast(c.ink, c.mark) < 4.5 || c.outline || theme::contrast(c.back, c.mark) < 3 || theme::name() != i.label; uiSnapshotPage(g_data + L"\\theme_" + i.label + L".png", 8, L"Theme", themes, 3); } check(!bad2, "every theme can be read");
      Item make = find(themes(), L"Make your own"); auto own = [&] { return make.page(); }; pick(L"DiVIne"); find(own(), L"Background").page()[0].text(L"#123456"); check(theme::now().back == 0x123456 && theme::name() == L"Your own", "a typed colour"); find(own(), L"Background").page()[0].text(L"blue"); check(theme::now().back == 0x123456, "nonsense changes nothing");
      { Items c = find(own(), L"Highlight").page(); *c[1].num = 10; *c[2].num = 200; *c[3].num = 30; c[1].local(); check(theme::now().mark == 0x0AC81E, "the red, green and blue sliders"); } find(own(), L"Text").page()[0].text(L"#123457"); check(theme::contrast(theme::now().back, theme::now().text) > 7, "text can't disappear into the background"); find(own(), L"Highlight").page()[0].text(L"123456"); check(theme::now().outline, "nor can the highlight");
      find(own(), L"Highlight").page()[0].text(L"#f80"); Items keep = find(own(), L"Save and my themes").page(); keep[0].text(L"Orange night"); check(theme::name() == L"Orange night" && find(themes(), L"Orange night").value() == L"In use", "saved under a name"); uiSnapshotPage(g_data + L"\\make.png", 8, L"Make your own", own, 2); uiSnapshotPage(g_data + L"\\colour.png", 8, L"Highlight", [&] { return find(own(), L"Highlight").page(); }, 6); pick(L"DiVIne"); pick(L"Orange night"); check(theme::now().mark == 0xFF8800, "and picked again"); saveOptions(); pick(L"DiVIne"); optSide = 0; 
      { std::ifstream f(g_data + L"\\themes.txt"); std::string l; std::getline(f, l); check(l.rfind("Orange night|123456,123457,FF8800,95,0", 0) == 0, "kept in themes.txt"); }
      printf("%d failed\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0);
    }
    if (argc > 4 && argv[4][0] == L'g') {
      g_closets[0].has = {0x28B9713F}; g_closets[1].has = {0xF31883A7}; g_tree[kLockerId] = {0x7A2BBA25, 0, false, {0x2000, 1}}; g_extra = extra; auto over = [](auto f, auto to) { u8 b[12] = {0x48, 0xB8}; const u64 t = reinterpret_cast<u64>(to); memcpy(b + 2, &t, 8); b[10] = 0xFF; b[11] = 0xE0; code(reinterpret_cast<u64>(f), b, 12); };
      over(&sys::addPart, fAddPart); over(&sys::partOffers, fOffers); over(&sys::giveItemKeep, fKeep); over(&sys::giveItemSwap, fSwap); over(&sys::carryClass, fClass); over(&sys::spawnPed, fBodies);
      std::map<u32, std::wstring> names; { std::ifstream f(std::filesystem::path(argv[2]) / L".." / L"data" / L"weapons.txt"); for (std::string l; std::getline(f, l);) { while (!l.empty() && l.back() == '\r') l.pop_back(); if (l.size() > 11) names[u32(strtoul(l.c_str(), nullptr, 16))] = widen(l.substr(11)); } }
      // a gun with plain parts to choose from and a colour to give it
      const cat::WmWeapon* G = nullptr; int part = -1, paint = -1; std::vector<u32> others; for (auto& g : cat::kWmWeapons) { if (!names.count(g.weapon)) continue; int p = -1, f = -1; for (int i = 0; i < g.count; ++i) { const auto& x = cat::kWmSlots[g.first + i]; if (!x.finish && x.palette < 0 && x.count >= 3 && x.slot != g.baseSlot && p < 0) p = g.first + i; if (x.finish && x.palette >= 0 && cat::kWmPalettes[x.palette].count > 3 && f < 0) f = g.first + i; } if (!G && p >= 0 && f >= 0 && g.basePart) G = &g, part = p, paint = f; else others.push_back(g.weapon); }
      check(G != nullptr, "a gun to work on"); g_gunHead = G->weapon; printf("      %ls\n", names[G->weapon].c_str()); newGun(G->weapon); g_hand = G->weapon;
      Item shop = row(L"Weapons > Gun workshop"); auto find = [](const Items& p, const std::wstring& l) { for (auto& i : p) if (i.label == l) return i; return Item{}; }; auto page = [&] { return shop.page(); }; auto gun = [&] { page(); const Item g = find(page(), names[G->weapon]); return g.page ? g.page() : Items{}; }; page();
      check(until([&] { return gun().size() > 3; }) && page()[0].value() == L"In your hand" && !page()[0].picture.empty(), "the gun in your hand is listed, with its picture"); uiSnapshotPage(g_data + L"\\guns.png", 4, names[G->weapon], gun, 0);
      auto on = [&](u32 slot) { std::vector<u32> o; const auto n = gunNode(G->weapon); if (n[0]) for (auto& b : kidsOf(n)) for (auto& k : kidsOf(b)) if (g_tree[k].slot == slot && g_tree[k].on) o.push_back(g_tree[k].item); return o; };
      const auto& PS = cat::kWmSlots[part]; const auto& FS = cat::kWmSlots[paint]; auto pageWith = [&](u32 slot) { const auto& x = slot == PS.slot ? PS : FS; const std::string k = cat::kWmKinds[x.kind]; const std::wstring region = widen(k.substr(0, k.find('|'))), aspect = widen(k.substr(k.find('|') + 1)); auto same = [](std::wstring a, std::wstring b) { for (auto& ch : a) ch = towlower(ch); for (auto& ch : b) ch = towlower(ch); return a == b; };
          for (auto& i : gun()) if (i.page) { if (same(i.label, x.finish ? region : aspect)) { Items p = i.page(); if (x.finish) for (auto& q : p) if (q.page && same(q.label, aspect)) return q.page(); return p; } } return Items{}; };
      auto idle = [&] { run(0.05); return until([&] { game::post([] {}); return true; }) ; }; auto tap = [&](const Item& i) { game::post(i.act); run(0.1); };
      Items ways = pageWith(PS.slot); check(ways.size() >= 3 && std::count_if(ways.begin(), ways.end(), [](auto& w) { return w.value && w.value() == L"Fitted"; }) == 1, "a slot lists its parts and marks the one that's on");
      Item pick, pick2; for (auto& w : ways) if (!w.value && w.label != L"None") { if (!pick.act) pick = w; else if (!pick2.act) pick2 = w; } g_selects = 0; tap(pick); check(until([&] { return on(PS.slot).size() == 1; }) && !g_badAdds, "a part goes onto the gun's body, not anywhere else"); check(until([&] { return g_selects == 2 && g_hand == G->weapon; }), "and the gun is drawn again with it"); const u32 first = on(PS.slot)[0];
      run(0.8); tap(pick2); check(until([&] { const auto o = on(PS.slot); return o.size() == 1 && o[0] != first; }), "another part in the same place takes the first one off"); run(1.2); const int adds = g_adds; tap(pick); check(until([&] { const auto o = on(PS.slot); return o.size() == 1 && o[0] == first; }) && g_adds == adds, "going back uses the part that's already there"); run(1.2);
      ways = pageWith(FS.slot); check(ways.size() >= 4, "camo and colours have their page"); Item c1 = ways[1], c2 = ways[2]; tap(c1); check(until([&] { return on(FS.slot).size() == 1; }), "a colour goes on"); const u32 colour = on(FS.slot)[0]; run(1.2); const int made = g_newGuns;
      tap(c2); check(until([&] { const auto o = on(FS.slot); return o.size() == 1 && o[0] != colour; }, 8), "and changes, on a new copy of the gun"); run(1); check(g_newGuns == made + 1 && g_carry.count(G->weapon) && on(PS.slot) == std::vector<u32>{first} && g_hand == G->weapon, "that has the same parts and is back in your hand"); idle();
      // loadouts
      row(L"Weapons > Saved loadouts"); for (auto& i : row(L"Weapons > Saved loadouts").page()) if (i.kind == Kind::Input || i.label.find(L"Save what") == 0) { i.text(L"Heist"); break; } run(1.5); auto kept = [&] { return find(row(L"Weapons > Saved loadouts").page(), L"Heist"); }; check(kept().act && kept().value() == L"1 weapon", "what you carry is saved as a loadout");
      const u32 colour2 = on(FS.slot)[0]; for (u32 x : std::set<u32>(g_carry)) { g_carry.erase(x); fell(gunNode(x)); } int same = 0; for (u32 o : others) if (kindOf(o) == kindOf(G->weapon) && same < 2) { newGun(o); ++same; } g_hand = others[0]; check(same == 2 && !g_carry.count(G->weapon), "other guns fill its places");
      tap(kept()); check(until([&] { return on(FS.slot) == std::vector<u32>{colour2} && on(PS.slot) == std::vector<u32>{first}; }, 10), "the loadout comes back with its parts and colour"); check(until([&] { return g_hand == G->weapon; }) && g_carry.size() == 1, "in your hand, and what isn't part of it is gone"); run(1.2);
      { Item back = find(gun(), L"Back to standard"); tap(back); check(back.confirm && until([&] { return on(FS.slot).empty() && (on(PS.slot).empty() || on(PS.slot)[0] != first); }, 8), "back to standard takes everything off"); run(1.2); }
      { tap(pageWith(FS.slot)[1]); until([&] { return on(FS.slot).size() == 1; }); run(1.2); g_lose = true; tap(pageWith(FS.slot)[2]); run(4.5); g_lose = false; check(!g_carry.count(G->weapon), "a gun the game doesn't give back"); newGun(G->weapon); run(1); tap(pageWith(PS.slot)[1]); run(1); check(!on(PS.slot).empty() || !kidsOf(gunNode(G->weapon)).empty(), "doesn't jam the workshop"); }
      check(!g_badAdds, "nothing was ever put in a wrong place");

      // ---- being somebody else
      auto beast = [&](const wchar_t* l) { return row((std::wstring(L"Player > Play as someone else > ") + l).c_str()); }; auto save = [&](u64 h, u64 op) { u64 args[4]{op}, ret[4]{}; Ctx c{args, ret, h == 0xC558FB942845F764 ? 0 : 1}; reinterpret_cast<void (*)(Ctx*)>(game::handler(h))(&c); return ret[0] == 1; };
      const u64 mf = game::base + 0x03E95DE0; auto mission = [&](u8 v) { int rel; memcpy(&rel, reinterpret_cast<void*>(mf + 2), 4); code(mf + 6 + rel, &v, 1); }; auto self = [&] { return g_body2 == kMe && !g_hidden.count(kMe.a) && !g_frozen.count(kMe.a) && !morph::away(); };
      uiSnapshotPage(g_data + L"\\morph.png", 1, L"Play as someone else", row(L"Player > Play as someone else").page, 0);
      g_spawnFails = true; tap(beast(L"Random animal")); run(0.4); check(self() && save(0xC558FB942845F764, 0) && g_auto == 1, "a body the game won't make changes nothing, and saves go on"); g_spawnFails = false; g_noSwitch = true; tap(beast(L"Random animal")); run(2.2); check(self() && g_bodies.empty(), "nor does a switch it won't make"); g_noSwitch = false;
      g_in = kCar; tap(beast(L"Random animal")); run(0.4); check(self(), "not from inside a vehicle"); g_in = {}; mission(1); tap(beast(L"Random animal")); run(0.4); check(self(), "not during a mission"); mission(0);
      tap(beast(L"Random animal")); check(until([&] { return !(g_body2 == kMe) && morph::away(); }) && g_hidden.count(kMe.a) && g_frozen.count(kMe.a) && !g_hidden.count(g_body2.a), "you're an animal, and Jason waits out of sight"); const int autos = g_auto;
      check(save(0xC558FB942845F764, 0) && save(0x25B9A814D864F969, 1) && g_auto == autos && !g_story, "the game's saves are held back meanwhile"); save(0x25B9A814D864F969, 7); check(g_story == 1, "any other request goes through");
      { const Items p = row(L"Player > Play as someone else").page(); check(p[0].label == L"Back to Jason" && p[1].value().size() > 1, "the page offers the way back"); shop.page(); until([&] { return shop.page()[0].kind == Kind::Info; }, 2); check(shop.page()[0].kind == Kind::Info, "his guns aren't touched while you're away"); }
      const Ent was = g_body2; tap(beast(L"Random person")); check(until([&] { return !(g_body2 == was) && !(g_body2 == kMe); }) && g_bodies.size() == 1, "from one straight into another, and the last one goes"); run(0.3);
      use(L"play:back"); check(until(self) && g_bodies.empty(), "back to Jason, nobody left behind"); check(until([&] { return g_auto == autos + 1; }, 6), "and the save that waited is made"); run(1.5); check(g_auto == autos + 1, "once");
      tap(beast(L"Random animal")); until([&] { return morph::away(); }); g_deadNow = true; run(0.4); check(morph::away(), "dying as an animal"); g_deadNow = false; check(until(self, 6), "brings you back afterwards"); run(0.4);
      tap(beast(L"Random animal")); until([&] { return morph::away(); }); mission(1); check(until(self, 6), "a mission starts: you're yourself again"); mission(0); run(0.3);
      tap(beast(L"Random animal")); until([&] { return morph::away(); }); g_body2 = kMe; check(until(self) && until([&] { return g_bodies.empty(); }), "the game switches back by itself: tidied up"); const int now = g_auto; save(0xC558FB942845F764, 0); check(g_auto == now + 1, "and saves work as before");

      // ---- the collectable watches
      jump(0x0526E340, fEntity); jump(0x02EC2410, fNewTx); jump(0x008F8C70, fSlots); jump(0x02EBA520, fMake); jump(0x015A4F20, fAddChange); jump(0x00BFE920, fFreeChange); jump(0x00DAABA0, fCommit); jump(0x04D9C130, fFree); *reinterpret_cast<u32*>(g_entity + 0x9C) = 5; *reinterpret_cast<u64*>(g_inv + 0x198) = 0x4242;
      g_closets[0].has = {0x28B9713F, 0xDDAA75D6}; g_closets[1].has = {0xF31883A7}; g_foundW[0xDDAA75D6] = 1; use(L"Story > Unlocks > Unlock everything"); check(until([&] { return g_closets[0].has.size() == 19; }, 12), "Unlock everything puts all 18 of Jason's watches in his wardrobe"); check(until([&] { return g_foundW.size() == 18; }, 6) && std::all_of(g_foundW.begin(), g_foundW.end(), [](auto& f) { return f.second == 1; }), "each counts as found, once");
      check(g_closets[1].has.size() == 1 && !g_twice && !g_wrong, "Lucia's wardrobe isn't touched and nothing is added twice"); const int c0 = g_commits; use(L"Story > Unlocks > Unlock everything"); run(0.2); use(L"Story > Unlocks > Unlock everything"); run(6); check(g_commits == c0 && g_closets[0].has.size() == 19, "a second time adds nothing"); use(L"Story > Unlocks > Unlock everything"); run(0.2);
      g_extra = nullptr;
    }
    // ---- people, the clock and the body
    if (argc > 4 && argv[4][0] == L'n') {
      auto value = [&](const wchar_t* id) { return row(id).value(); }; const u64 mf = game::base + 0x03E95DE0; auto mission = [&](u8 v) { int rel; memcpy(&rel, reinterpret_cast<void*>(mf + 2), 4); code(mf + 6 + rel, &v, 1); };
      const u64 HANDS = 0x865806EF0D154CE6, DANCE = 0xEDD6EAB0ADB4ABC9, FIGHT = 0xF8453B7B0E991B7B, FOLLOW = 0xCA847381CFB51BD1, COWER = 0x716F71EAC14E0161; auto& P = g_people; P[101] = {}; P[103] = {}; P[105].second = true; P[107].dog = true; P[109].x = 60;
      auto all = [&](u64 what) { return P[101].doing == what && P[103].doing == what && P[105].doing == what; }; auto free = [&] { return std::all_of(P.begin(), P.end(), [](auto& p) { return !p.second.doing && !p.second.blocked; }); }; auto& crowd = *row(L"People > People around you").pick;
      run(1.2); check(free() && !g_flee, "a normal crowd is left alone"); crowd = 2; check(until([&] { return all(HANDS); }) && P[101].blocked && !P[107].doing && !P[109].doing, "hands up: people near you, also ones only others know about, but no dogs or people far away");
      crowd = 4; check(until([&] { return all(DANCE); }), "dance"); crowd = 3; check(until([&] { return all(COWER); }), "cower"); crowd = 5; check(until([&] { return all(FOLLOW); }), "follow you");
      crowd = 6; check(until([&] { return all(FIGHT); }) && P[101].at != 101 && P[103].at != 103 && P[105].at != 105 && P[101].at != kMe.a, "a brawl: everyone against someone else, not you");
      mission(1); check(until(free), "a mission starts: everyone is let go"); mission(0); check(until([&] { return all(FIGHT); }), "and it goes on afterwards"); P[103].x = 200; check(until([&] { return !P[103].doing && !P[103].blocked; }), "someone far away is let go"); P[103].x = 0;
      crowd = 1; run(0.3); check(free() && g_flee > 8, "running away holds every frame"); crowd = 0; const int f = g_flee; run(0.3); check(g_flee == f && free() && !g_strays, "normal again, and nobody else was touched");

      auto& calls = *row(L"Criminal record > Witnesses call the police").pick; run(0.4); check(!g_quiet.count(kMe.a), "witnesses as usual: nothing is touched"); calls = 3; check(until([&] { return g_quiet[kMe.a]; }), "never: reports are held back"); g_seen = true; run(0.6); check(g_quiet[kMe.a], "also once someone has seen you");
      calls = 0; check(until([&] { return !g_quiet[kMe.a]; }), "as usual again"); g_seen = false; calls = 1; run(0.6); check(g_quiet[kMe.a], "after 30 seconds: held back at first");

      // the story's memory: a map from each character to an owner, to a physique; a second map that only looks like it
      static u8* ar = static_cast<u8*>(VirtualAlloc(nullptr, 0x400000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); const u64 A = reinterpret_cast<u64>(ar), T = game::base + 0x0ABC4750; auto w8 = [&](size_t o, u64 v) { memcpy(ar + o, &v, 8); }; auto w4 = [&](size_t o, u32 v) { memcpy(ar + o, &v, 4); }; auto r4 = [&](size_t o) { int v; memcpy(&v, ar + o, 4); return v; };
      const size_t map = 0x2FFF0, phys[2] = {0x310000, 0x320000}; const u32 key[2] = {0x072B3FF4, 0xD058819F}, scope[2] = {0x25350E5C, 0xB3634B85}; w8(map, T); w4(map + 8, 2); w4(map + 12, 4); w8(map + 16, 24); w8(0x1000, T); w4(0x1008, 1); w4(0x100C, 4); w8(0x1010, 24); w8(0x1028 + 8, key[0]); w8(0x1028 + 16, A + 0x5000);
      for (int k = 0; k < 2; ++k) { const size_t e = map + 40 + (k + 1) * 24, ow = 0x300000 + k * 0x100, r = phys[k] + 8; w8(e + 8, key[k]); w8(e + 16, A + ow); w4(ow + 12, key[k]); w4(ow + 16, k); w4(ow + 20, scope[k]); w8(ow + 0x50, A + phys[k]); w4(r, key[k]); w4(r + 4, 4 * 1 + 2); w4(r + 8, 2); w4(r + 20, 1); w4(r + 24, 55); w4(r + 28, 2); w4(r + 32, 0); w4(r + 44, 3); g_rank[k] = {{29, 60}, {30, 110}, {31, 100}}; }
      Item fit = row(L"Player > Body and fitness"); fit.page(); run(0.4); check(fit.page().size() == 1 && fit.page()[0].kind == Kind::Info, "no story loaded: it says so"); const u64 size = 0x400000; code(game::base + 0x0ABCE1B0, &size, 8); code(game::base + 0x0ABCE178, &A, 8);
      auto sub = [&](std::initializer_list<const wchar_t*> path) { Items p = fit.page(); for (auto l : path) { Items n; for (auto& i : p) if (i.label == l && i.page) n = i.page(); p = n; } return p; }; auto val = [&](Items p, const wchar_t* l) { for (auto& i : p) if (i.label == l && i.value) return i.value(); return std::wstring(); }; auto tap = [&](Items p, const wchar_t* l) { for (auto& i : p) if (i.label == l && i.act) { game::post(i.act); run(0.05); return true; } return false; };
      check(until([&] { return val(fit.page(), L"Jason") == L"2 / 1 / 4" && val(fit.page(), L"Lucia") == L"2 / 1 / 4"; }, 8), "both fitness records are found, the lookalike isn't taken for one"); uiSnapshotPage(g_data + L"\\fit.png", 1, L"Jason", [&] { return sub({L"Jason"}); }, 0); uiSnapshotPage(g_data + L"\\rest.png", 1, L"Rest", row(L"Player > Rest").page, 0); uiSnapshotPage(g_data + L"\\people.png", 5, L"People", row(L"World > People").page, 2);
      const size_t j = phys[0] + 8, l = phys[1] + 8; check(tap(sub({L"Jason", L"Strength"}), L"Level 4") && r4(j + 20) == 3 && !r4(j + 24) && !r4(j + 28) && r4(j + 4) == 14 && r4(l + 20) == 1, "Jason's strength: level and body type, not Lucia's"); check(g_rank[0][30] == 130 && g_rank[0][29] == 100 && g_rank[0][31] == 100 && g_stat[0xBA36579A] == 3, "with the health, muscle and statistic that belong to it");
      check(tap(sub({L"Lucia", L"Strength"}), L"Level 5") && r4(l + 20) == 4 && r4(l + 4) == 16 && g_rank[1][30] == 130, "Lucia's special build adds no more health than level 4"); check(sub({L"Jason", L"Strength"}).size() == 4, "Jason doesn't have it"); tap(sub({L"Jason", L"Strength"}), L"Level 1"); check(g_rank[0][30] == 100 && r4(j + 4) == 2, "going down takes it back");
      check(tap(sub({L"Jason"}), L"Top shape") && r4(j + 20) == 3 && r4(j + 32) == 3 && r4(j + 44) == 3, "Top shape"); use(L"Player > Body and fitness > Never get out of shape"); until([&] { fit.page(); return false; }, 0.5); w4(j + 32, 1); check(until([&] { return r4(j + 32) == 3; }, 5), "never out of shape: a lost level comes back"); use(L"Player > Body and fitness > Never get out of shape"); run(0.3); fit.page(); run(0.3); w4(j + 32, 1); until([&] { fit.page(); return false; }, 0.8); check(r4(j + 32) == 1, "off: the game decides");
      use(L"Player > Body and fitness > Never get out of shape"); w4(j + 32, 3); until([&] { fit.page(); return false; }, 0.8); g_gone = true; run(1); w4(j + 32, 0); g_gone = false; until([&] { fit.page(); return false; }, 3); check(!r4(j + 32) && val(fit.page(), L"Jason") == L"4 / 1 / 4", "loading an older save keeps that save's levels"); use(L"Player > Body and fitness > Never get out of shape"); w4(j + 32, 1); until([&] { fit.page(); return false; }, 0.5);
      w4(0x300000 + 12, 5); tap(sub({L"Jason"}), L"Top shape"); check(r4(j + 32) == 1, "a record that moved is never written"); w4(0x300000 + 12, key[0]);

      g_clock = 22 * 60 + 15; g_noSave = 2; use(L"Player > Rest > Sleep until morning"); check(until([&] { return g_clock == (24 + 7) * 60; }, 8) && until([&] { return g_healed == 180; }) && g_steps > 20, "sleep until morning: the clock runs to 07:00 and you're healed"); check(until([&] { return g_saves == 3; }, 6), "then the game saves, once it lets itself"); run(1); check(g_saves == 3, "and only once");
      use(L"Player > Rest > Save after resting"); g_clock = 600; use(L"Player > Rest > Rest for 3 hours"); use(L"Player > Rest > Rest for 3 hours"); run(4.5); check(g_clock == 780 && g_saves == 3, "three hours, not twice, and no save when that's off"); g_stars = 2; use(L"Player > Rest > Rest for an hour"); run(0.4); check(g_clock == 780, "not with the police after you"); g_stars = 0; mission(1); use(L"Player > Rest > Rest for an hour"); use(L"Player > Rest > Save now"); run(0.5); check(g_clock == 780 && g_saves == 3, "nothing during a mission"); mission(0);
      g_seen = true; run(1); check(g_quiet[kMe.a], "witnesses wait"); check(until([&] { return !g_quiet[kMe.a]; }, 32), "then they call"); g_seen = false; check(until([&] { return g_quiet[kMe.a]; }, 8), "and the next time starts over");
    }

    // ---- putting things on
    if (argc > 4 && (argv[4][0] == L'w' || argv[4][0] == L'f')) { auto id = [](const char* h) { return u32(strtoul(h, nullptr, 16)); }; const u32 tee = id("5A25A67E"), tee2 = id("31747345"), pants = id("9D58B3A0"), cap = id("ED843525"), hairA = id("B54C9127"), beard = id("8806044F"), tatA = id("964E87C0"), tatB = id("FE99D855"), tatC = id("DA40D3D4"), shoes = id("32EDDEE1"), dress = id("D3A6F89B"), herPants = id("0161CA1E"), makeup = id("D7286217");
      jump(0x0526E340, fEntity); *reinterpret_cast<u32*>(g_entity + 0x9C) = 5; jump(0x00FE83B0, fLook); jump(0x01AD8D40, fNewList); jump(0x01AD8A60, fTie); jump(0x02772770, fFill); jump(0x027993D0, fBuild); jump(0x01A67930, fKey); jump(0x019E4DD0, fLoaded); jump(0x007A0E80, fLoad); jump(0x019E50C0, fOff); jump(0x027AB720, fOffKinds);
      { u8 b[12] = {0x48, 0xB8}; const u64 to = reinterpret_cast<u64>(&fSpawn); memcpy(b + 2, &to, 8); b[10] = 0xFF; b[11] = 0xE0; code(reinterpret_cast<u64>(&sys::spawnPed), b, 12); }
      static u8 model[0x300]; model[0x264] = 1; static u32 handles[2] = {0x60000, 0x60001}; static u8 pool[0x40]; { const u64 e = reinterpret_cast<u64>(g_entity), h = reinterpret_cast<u64>(handles), md = reinterpret_cast<u64>(model), pl = reinterpret_cast<u64>(pool); const u32 z = 0x400, two = 6; memcpy(pool, &e, 8); memcpy(pool + 8, &z, 4); memcpy(pool + 0x28, &h, 8); code(game::base + 0x0ABB6918, &pl, 8); for (int i = 0; i < 2; ++i) memcpy(g_entity + i * 0x400 + 0x20, &md, 8); memcpy(g_entity + 0x49C, &two, 4); }
      const char* kinds[43] = {"tshirts", "shirts", "sweatshirts", "hoodies", "jackets", "vests", "bras", "swimsuit", "dress", "costume", "pants", "shorts", "skirts", "undies", "cycling", "shoes", "socks", "hats", "helmets", "masks", "shades", "headphones", "necklaces", "watches", "bracelets", "rings", "gloves", "handbags", "armortorso", "costume", "x", "hair", "haircolorx", "x", "x", "x", "makeupx", "fingernails", "tattoox", "piercings", "x", "x", "x"};
      { std::ifstream f(std::filesystem::path(argv[2]) / L".." / L"data" / L"clothes.txt"); for (std::string l; std::getline(f, l);) if (const int part = atoi(&l[11]); part != 33) g_kindOf[u32(strtoul(l.c_str(), nullptr, 16))] = K(kinds[part]); }
      const Bits start = [&] { Bits b = kPerson; for (u32 i : {tee, pants}) b.push_back({i, g_kindOf[i]}); b.push_back({g_ownHair, K("hair")}); return b; }(); g_body[0].on = g_record = start; g_closets[0] = {{0x28B9713F, tee, pants, tee2}, {tee, pants}}; g_closets[1] = {{0xF31883A7}, {}};
      auto on = [&](u32 i) { land(g_body[0]); return std::count_if(g_body[0].on.begin(), g_body[0].on.end(), [&](auto& x) { return x.item == i; }) == 1; }; auto off = [&](u32 i) { land(g_body[0]); return std::none_of(g_body[0].on.begin(), g_body[0].on.end(), [&](auto& x) { return x.item == i; }); };
      Item link = row(L"Wardrobe > Put something on"); auto page = [&] { return link.page(); }; page(); check(until([&] { return page().size() > 25; }), "the page for putting things on"); run(0.2); page(); run(0.2);
      { const Items p = page(); check(p[0].label == L"Jason is wearing" && p[0].value() == L"2" && p[1].kind == Kind::Toggle && p[2].label == L"T-Shirts, Tanks & Long Sleeve Tops", "what he has on is counted, and shirts come first"); }
      uiSnapshotPage(g_data + L"\\wear.png", 2, L"Put something on", page, 0);
      std::string text; { std::ifstream f(std::filesystem::path(argv[2]) / L".." / L"data" / L"clothes.txt"); text.assign((std::istreambuf_iterator<char>(f)), {}); }
      auto pick = [&](u32 item) { char h[12]; snprintf(h, sizeof h, "%08X|", item); const size_t a = text.find(h), e = text.find('\n', a), n = text.rfind('|', e), g = text.rfind('|', n - 1); const std::wstring group = widen(text.substr(g + 1, n - g - 1)), name = widen(text.substr(n + 1, e - n - 1)); run(0.1); page(); for (auto& i : page()) if (i.label == group) for (auto& x : i.page()) if (x.label == name) { if (x.act) game::post(x.act); run(0.05); return x; } printf("      no row %ls / %ls\n", group.c_str(), name.c_str()); return Item{}; };
      auto logged = [&](const char* w) { std::ifstream f(g_data + L"\\DiVIne.log"); const std::string t((std::istreambuf_iterator<char>(f)), {}); size_t n = 0; for (size_t a = t.find(w); a != std::string::npos; a = t.find(w, a + 1)) ++n; return n; };
      if (argv[4][0] == L'f') {
        Item of = row(L"Wardrobe > Saved outfits"); auto act = [&](const wchar_t* l) { for (auto& i : of.page()) if (i.label == l && i.act) { game::post(i.act); run(0.05); return true; } return false; }; auto manage = [&](const wchar_t* n) { for (auto& i : of.page()) if (i.label == L"Rename, replace or delete") for (auto& k : i.page()) if (k.label == n) return k.page(); return Items{}; }; const u32 mine = g_ownHair;
        std::error_code ec; check(of.page().size() == 2, "no outfits at first"); g_body[0].on.push_back({0xB1, K("stubble")}); g_body[0].on.push_back({tatC, g_kindOf[tatC]}); of.page()[0].text(L"Street | one"); run(0.1); check(of.page().size() == 3 && of.page()[1].label == L"Street   one" && of.page()[1].value() == L"Jason", "an outfit is saved under its name");
        const Bits street = g_body[0].on; of.page()[0].text(L"street   ONE"); run(0.1); check(of.page().size() == 4 && of.page()[2].label == L"street   ONE 2", "the same name doesn't overwrite it"); manage(L"street   ONE 2")[0].text(L"Spare"); check(of.page()[2].label == L"Spare", "renamed");
        g_body[0].on = kPerson; for (u32 i : {tee2, shoes, cap, tatA, hairA}) g_body[0].on.push_back({i, g_kindOf[i]}); g_body[0].on.push_back({0x55, K("holstersleg")}); g_closets[0].worn = {tee2}; g_ownHair = hairA; g_kindOf[mine] = K("hair"); const int keeps = g_keeps;
        act(L"Street   one"); check(until([&] { return on(tee) && on(pants) && on(tatC) && on(mine) && on(0xB1); }, 9) && until([&] { return off(tee2) && off(shoes) && off(cap) && off(tatA) && off(hairA) && off(0x55); }), "the whole outfit comes back, hair, beard and tattoo too, and nothing else stays"); check(g_builds == 1 && g_closets[0].worn == std::set<u32>{tee, pants}, "with one rebuild, and the wardrobe agrees");
        check(until([&] { return g_keeps > keeps && logged("kept for the save") == 1; }, 9), "kept for the save"); const int b = g_builds; act(L"Street   one"); run(1.5); check(g_builds == b, "already on: nothing happens");
        g_body[0].on = kPerson; for (u32 i : {tee2, shoes}) g_body[0].on.push_back({i, g_kindOf[i]}); g_body[0].on.push_back({mine, K("hair")}); g_ownHair = mine; g_bare = true; act(L"Spare"); check(until([&] { return logged("incomplete, going back") == 1; }, 6) && until([&] { return on(tee2) && on(shoes) && on(mine) && off(tee) && g_body[0].on[1].kind == K("basetops"); }, 8), "one that leaves a hole is undone"); run(3);
        manage(L"Spare")[1].act ? game::post(manage(L"Spare")[1].act) : void(); run(0.2); { std::ifstream f(g_data + L"\\outfits.txt"); const std::string t((std::istreambuf_iterator<char>(f)), {}); check(t.find("Spare|1|") != std::string::npos && t.find("31747345", t.find("Spare")) != std::string::npos, "replaced with what's on now, in outfits.txt"); }
        { Item found; check(findItem(L"Wardrobe > Saved outfits > Spare", found) && found.act, "a hotkey finds it"); } { const int n = g_builds; const u64 f = game::base + 0x03E95DE0; int rel; memcpy(&rel, reinterpret_cast<void*>(f + 2), 4); u8 one = 1, zero = 0; code(f + 6 + rel, &one, 1); act(L"Street   one"); run(1); check(g_builds == n, "not during a mission"); code(f + 6 + rel, &zero, 1); g_who = 1; act(L"Street   one"); run(1); check(g_builds == n, "Lucia can't put on Jason's"); g_who = 0; }
        uiSnapshotPage(g_data + L"\\outfits.png", 2, L"Saved outfits", of.page, 1); manage(L"Spare")[2].local(); check(of.page().size() == 3, "deleted"); printf("%d failed\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0);
      }
      g_held = 0x99; pick(tee2); check(until([&] { return on(tee2) && off(tee); }) && on(pants) && on(g_ownHair) && g_builds == 1 && !g_held, "another shirt: one rebuild, everything else stays"); check(g_closets[0].worn == std::set<u32>{tee2, pants}, "and the wardrobe agrees");
      g_putBack = true; check(until([&] { return g_keeps == 2; }, 9) && until([&] { return logged("kept for the save") == 1; }) && on(tee2) && off(tee), "it's kept for the save, also when the game first puts the old look back"); check(!g_mirror, "nothing left behind by saving");
      const int keeps = g_keeps; pick(cap); check(until([&] { return on(cap); }), "a cap he doesn't own"); check(g_closets[0].has.size() == 4, "wearing it doesn't add it to the wardrobe"); pick(tatA); check(until([&] { return on(tatA); }), "a tattoo"); pick(tatC); check(until([&] { return on(tatC); }) && on(tatA), "a second one adds up"); pick(tatB); check(until([&] { return on(tatB) && off(tatA); }) && on(tatC), "the same one in another style takes its place");
      const Item noRow = pick(pants); check(!noRow.act && noRow.kind == Kind::Info, "trousers can only be swapped"); pick(cap); check(until([&] { return off(cap); }) && on(tee2) && on(tatC), "a cap comes off again"); check(g_keeps == keeps, "while you're trying things on, nothing is saved yet");
      pick(hairA); const int builds = g_builds; check(until([&] { return on(hairA) && off(g_ownHair); }) && g_builds == builds, "a hairstyle goes on without a rebuild"); pick(shoes); check(until([&] { return on(shoes) && on(hairA); }, 7) && until([&] { return on(hairA) && off(g_ownHair); }), "and survives one");
      pick(beard); check(until([&] { return on(0xB1) && on(0xB2); }, 8) && !g_doubles, "a beard, learned from a double that is removed again"); for (auto& i : page()) if (i.label == L"Beards") game::post(i.page()[0].act); check(until([&] { return off(0xB1) && off(0xB2); }), "a shave");
      g_noLoad.insert(id("ED843525")); g_kindOf.erase(cap); pick(cap); run(0.2); check(until([&] { return logged("ED843525 by build: NOT done") == 1; }, 12) && on(tee2) && on(hairA), "a piece that never loads changes nothing else");
      g_bare = true; pick(tee); check(until([&] { return logged("incomplete") == 1; }, 6) && until([&] { land(g_body[0]); return on(tee2) && g_body[0].on[1].kind == K("basetops"); }, 5), "a body with a hole in it is put back"); run(2.6);
      { const u64 f = game::base + 0x03E95DE0; int rel; memcpy(&rel, reinterpret_cast<void*>(f + 2), 4); u8 one = 1, zero = 0; code(f + 6 + rel, &one, 1); const int b = g_builds, k = g_keeps; pick(tee); check(until([&] { return on(tee) && off(tee2); }) && g_builds == b, "during a mission nothing is rebuilt"); run(4); check(g_keeps == k, "or saved"); code(f + 6 + rel, &zero, 1); }
      g_who = 1; g_body[0].on = kPerson; for (u32 i : {dress, u32(g_ownHair)}) g_body[0].on.push_back({i, i == dress ? K("dress") : K("hair")}); run(2.2); page(); until([&] { const Items p = page(); return !p.empty() && p[0].label == L"Lucia is wearing"; }); run(1.1); page(); run(0.2);
      pick(herPants); check(until([&] { land(g_body[0]); return on(herPants) && off(dress) && std::any_of(g_body[0].on.begin(), g_body[0].on.end(), [&](auto& x) { return x.kind == K("tshirts"); }); }, 6), "trousers over a dress: a top goes on too"); pick(makeup); check(until([&] { return on(makeup); }), "makeup");
      { bool his = false; for (auto& i : page()) his |= i.label == L"Beards"; check(!his, "no beards for Lucia"); } g_who = 0; }
    if (argc > 4) { printf("%d failed\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0); }

    // ---- Criminal Profile
    auto value = [&](const wchar_t* id) { return row(id).value(); };
    check(until([&] { return value(L"Criminal record > Jason's profile") == L"Hardened, -20" && value(L"Criminal record > Lucia's profile") == L"Professional, 3"; }), "both profiles are read");
    use(L"Criminal record > Jason's profile > Psycho"); check(until([&] { return g_score[J] == -85; }) && g_score[L] == 3, "Psycho sets Jason only");
    use(L"Criminal record > Jason's profile > Irredeemable"); check(until([&] { return g_cond[J] == 3; }) && g_score[J] == -85, "Irredeemable keeps the score");
    use(L"Criminal record > Jason's profile > Violent"); check(until([&] { return g_score[J] == -56; }) && !g_cond[J], "another profile removes it");
    const Item exact = row(L"Criminal record > Lucia's profile > Set exact score\u2026"); g_sets = 0; exact.text(L"abc"); exact.text(L"11"); exact.text(L"-101"); exact.text(L""); run(0.1); check(!g_sets, "a bad score is turned down"); exact.text(L"-42.5"); check(until([&] { return g_score[L] == -42.5f; }), "an exact score is set");
    use(L"Criminal record > Lucia's profile > Lock Lucia's profile"); run(1.3); check(g_score[L] == -42.5f, "locking keeps what is there"); g_score[L] = -90; g_cond[L] = 3; g_score[J] = -1; check(until([&] { return g_score[L] == -42.5f && !g_cond[L]; }) && g_score[J] == -1, "the lock undoes the game's changes, for Lucia only");
    use(L"Criminal record > Lucia's profile > Hardened"); until([&] { return g_score[L] == -26; }); run(1.3); check(g_score[L] == -26, "your own change moves the lock with it");
    { std::ifstream f(g_data + L"\\DiVIne.ini"); const std::string t((std::istreambuf_iterator<char>(f)), {}); check(t.find("profile_lock_lucia=1") != std::string::npos && t.find("profile_score_lucia=-26") != std::string::npos && t.find("profile_lock_jason=0") != std::string::npos, "and it is saved"); }
    use(L"Criminal record > Lucia's profile > Lock Lucia's profile"); g_score[L] = 5; run(1.3); check(g_score[L] == 5, "unlocked, the game is free again");
    g_ignoreSets = true; use(L"Criminal record > Jason's profile > Psycho"); run(0.1); check(g_score[J] == -1, "a change the game ignores"); g_ignoreSets = false;

    // ---- police records
    use(L"Criminal record > Clear crime record"); run(0.1); check(g_records == 3 && !g_witness, "both crime records go"); use(L"Criminal record > Make witnesses forget"); run(0.1); check(g_witness == 1, "witnesses forget");
    g_stars = 3; g_records = 0; const double t0 = nowSec(); use(L"Criminal record > Wipe everything"); check(until([&] { return !get(0x30D0) && !get(0x11090); }, 20) && !g_stars && g_records == 3 && g_witness == 2, "Wipe everything: stars, search, record and witnesses"); printf("      search took %.1f s\n", nowSec() - t0);
    check(get(0x1500D0) == 0xDCE6E966, "and nothing else in memory changed");

    // ---- cars
    Car& street = g_cars[kStreet.a]; Car& mine = g_cars[kCar.a]; g_near = true; run(0.4); check(street.locks == 2 && street.key, "off: cars stay locked"); use(L"Vehicles > No keys needed"); check(until([&] { return street.locks == 1 && !street.key && !street.immobile && !street.wired && !street.alarm; }), "No keys needed: the car beside you is open before you touch it");
    g_entering = kStreet; run(0.2); check(!g_in, "you still get in yourself"); g_near = false; use(L"Vehicles > No keys needed"); use(L"Vehicles > Instant entry"); street.taken = true; run(1.2); check(!g_in, "Instant entry leaves an occupied seat alone"); street.taken = false; check(until([&] { return g_in == kStreet; }), "Instant entry puts you behind the wheel"); use(L"Vehicles > Instant entry");
    run(0.1); street.level = 10; use(L"Vehicles > Refuel"); check(until([&] { return street.level == 50; }), "Refuel fills the tank"); street.level = 20; use(L"Vehicles > Infinite fuel"); check(until([&] { return street.least == 1 && street.level == 50; }), "Infinite fuel holds it full");
    g_menuOpen = true; run(0.3); check(value(L"Vehicles > Refuel") == L"100%", "the row shows the level"); g_menuOpen = false;
    g_in = kCar; check(until([&] { return mine.least == 1 && street.least == 0; }), "changing cars moves it along"); use(L"Vehicles > Infinite fuel"); check(until([&] { return mine.least == 0; }), "switching off gives the tank back");
    use(L"Vehicles > Unlock this vehicle"); run(0.1); check(mine.locks == 1 && !mine.key, "Unlock this vehicle"); g_in = {};

    // ---- unlocks, through the menu
    { static u8 f = 4; struct Slot { u32 id, pad; u8* flags; }; static Slot s[2]{{0x500, 0, &f}, {}}; static u8 list[0x100]{}; *reinterpret_cast<u32*>(list) = 2; *reinterpret_cast<u32*>(list + 4) = 1; *reinterpret_cast<void**>(list + 8) = s;
      const u8 ret = 0xC3; code(game::base + 0x4B40, &ret, 1); code(game::base + 0x04D9DAB0, &ret, 1); const u64 l = reinterpret_cast<u64>(list); auto open = [&] { return reinterpret_cast<u8 (*)(u64, u32, u8)>(game::base + 0x0093E920)(l, 0x500, 2) != 0; };
      auto opened = [&] { for (auto& i : row(L"Story > Unlocks").page()) if (i.label == L"Opened so far") return i.value(); return std::wstring(); }; check(!open(), "locked at first"); use(L"Extras > Unlock everything"); check(until(open) && until([&] { return opened() == L"1"; }), "Unlock everything opens it and counts it");
      use(L"Extras > Unlock everything"); check(until([&] { return !open(); }) && f == 4, "switched off, it's locked again"); }

    // ---- what's still locked: names straight from the table, through a part's record, through the item table, through a group
    { std::vector<std::pair<u32, std::string>> p; { std::ifstream f(std::filesystem::path(argv[2]) / L".." / L"data" / L"parts.txt"); for (std::string s; p.size() < 24 && std::getline(f, s);) if (s[0] == 'P') { while (!s.empty() && s.back() == '\r') s.pop_back(); p.push_back({u32(strtoul(&s[2], nullptr, 16)), s.substr(11)}); } }
      check(p.size() == 24, "part names to test with");
      struct Slot { u32 id, pad; u8* flags; }; static Slot sl[128]{}; static u8 shut = 4, open = 6; int used = 0; auto lock = [&](u32 id, bool is) { sl[used++ * 2] = {id, 0, is ? &shut : &open}; };
      lock(0xF776A66C, true); lock(0x51000000, false); lock(0x7EAD0001, true); lock(0x6A000001, true); lock(0x0DECAF00, true); for (u32 i = 0; i < 12; ++i) { lock(0x11110000 + i, true); lock(0x22220000 + i, i != 11); }
      static u8 heap[0x2000]{}, cat[0x20]{}; static u32 offs[12]; static u32 items[13 * 36]{}, group[16]{}, members[3]; auto put = [](u8* at, auto v) { memcpy(at, &v, sizeof v); };
      for (u32 i = 0; i < 12; ++i) { u8* r = heap + 0x100 + i * 0x40; offs[i] = 0x100 + i * 0x40; put(r + 0x20, p[i].first); put(r + 0x28, u32(0x11110000 + i)); put(r + 0x2C, u32(0x0DECAF00));   // +2C: the same number everywhere
          u32* t = items + i * 36; t[0] = 0x22220000 + i; t[5] = 0x7A5E4819; t[10] = p[12 + i].first; }
      items[12 * 36] = 0x7EAD0001; items[12 * 36 + 5] = 0xC38FD3EF; members[0] = 0x999; members[1] = p[0].first; members[2] = 0x998; group[0] = 0x6A000001; group[3] = 3; { const u64 m = reinterpret_cast<u64>(members); memcpy(&group[4], &m, 8); }
      static u8 list[16]; put(list, u32(128)); put(list + 4, u32(used)); put(list + 8, reinterpret_cast<u64>(sl)); put(cat + 0x14, u32(12)); put(cat + 0x18, reinterpret_cast<u64>(offs));
      auto global = [&](u32 rva, auto v) { code(game::base + rva, &v, sizeof v); }; Item link = row(L"Extras > What's still locked");
      global(0x0A922F90, u64(0)); link.page(); run(0.3); check(link.page().size() == 1 && link.page()[0].kind == Kind::Info && link.value().empty(), "no list yet: it says so");
      global(0x0A922F90, reinterpret_cast<u64>(list)); global(0x0AB83EB8, reinterpret_cast<u64>(cat)); global(0x0AB83EC0, reinterpret_cast<u64>(heap)); global(0x07BD5BE8, reinterpret_cast<u64>(items)); global(0x07BD5BF0, u16(13)); global(0x07BD5A40, reinterpret_cast<u64>(group)); global(0x07BD5A48, u16(1));
      run(2.2); link.page(); check(until([&] { return link.value() == L"27"; }), "every locked one is counted, open ones aren't");
      std::map<std::wstring, std::map<std::wstring, std::wstring>> all; for (auto& g : link.page()) if (g.kind == Kind::Link) for (auto& r : g.page()) all[g.label][r.label] = r.value();
      check(all[L"Tattoos"].size() == 1 && all[L"Tattoos"][L"Together Forever (Jason)"] == L"$190", "a tattoo by name, with its price");
      std::set<std::wstring> vp; for (auto& [n, v] : all[L"Vehicle parts"]) vp.insert(n); int hit = 0; for (int i = 0; i < 23; ++i) hit += int(vp.count(widen(p[i].second)));
      check(hit == 23 && vp.count(widen(p[0].second) + L" and 2 more"), "vehicle parts through their records, the item table and a group");
      check(all[L"No name yet"].count(L"0DECAF00") && all[L"Weapon parts, no name"].count(L"7EAD0001"), "a number shared by everything isn't taken for a name, and the rest are sorted by kind");
      std::ifstream f(g_data + L"\\locked.txt"); const std::string t((std::istreambuf_iterator<char>(f)), {}); check(t.find("Still locked: 27 of 29") == 0 && t.find("Together Forever (Jason)  $190") != std::string::npos, "locked.txt says the same"); check(shut == 4 && open == 6, "nothing was written to the list"); 
      global(0x0A922F90, u64(0)); }

    // ---- the wallet
    g_cash = 5000; use(L"Money > Keep wallet topped up"); run(5.5); check(g_cash == 5000, "topping up changes nothing by itself"); g_cash = 3200; check(until([] { return g_cash == 5000; }), "spent money comes back"); g_cash = 8000; run(1.3); g_cash = 7500; check(until([] { return g_cash == 8000; }), "earned money counts from then on");
    g_model = 200; g_cash = 40; run(5.5); check(g_cash == 40, "the other character's wallet isn't touched"); g_model = 100; g_cash = 7900; run(2); check(g_cash == 7900, "and it waits after a switch"); check(until([] { return g_cash == 8000; }), "then goes on");
    use(L"Money > Keep wallet topped up"); run(1.2); g_cash = 10; run(1.5); check(g_cash == 10, "off: spending is spending");
    { Item off; for (auto& i : sections().back().build()) if (i.label == L"Turn everything off") off = i; use(L"Vehicles > Infinite fuel"); use(L"Criminal record > Jason's profile > Lock Jason's profile"); off.local(); check(!*row(L"Vehicles > Infinite fuel").on && !*row(L"Criminal record > Jason's profile > Lock Jason's profile").on, "Turn everything off covers the new switches"); }
    printf("%d failed\n", bad); fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0);
}
