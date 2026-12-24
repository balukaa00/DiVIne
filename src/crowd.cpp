// The people around you are given an ordinary task each, one the game itself uses. Whoever was told something is let go again when
// the mode ends, a mission starts or they are far away. Running away and brawling work the way Kerosene does them; the rest use the
// same natives as GTA V, which this version still has.
#include "crowd.h"
#include "systems.h"
#include <algorithm>
#include <cmath>
#include <random>
using namespace game;

namespace crowd {
namespace {
constexpr u64 N_NEARBY = 0x8173B594DC070A03, N_EXISTS = 0xD1F0E9882BD42914, N_COORDS = 0x6C660BB25792A0F9, N_HUMAN = 0x566D8862467FF9E2, N_PLAYER = 0x73934974EDACB3CB, N_DEAD = 0x18AFB44582A4E077, N_IN_CAR = 0xE2DA35F466854298;
constexpr u64 N_BLOCK = 0x9268240B607556B2, N_CLEAR = 0xE9500D321E10C3ED, N_ALL_FLEE = 0xD0E214F52A3E6759, N_HANDS_UP = 0x865806EF0D154CE6, N_COWER = 0x716F71EAC14E0161, N_SCENARIO = 0xEDD6EAB0ADB4ABC9, N_FOLLOW = 0xCA847381CFB51BD1, N_FIGHT = 0xF8453B7B0E991B7B, N_FIGHTING = 0x9959D871B7A60E03;
constexpr float kReach = 45, kForget = 80; constexpr size_t kMost = 24; constexpr double kAgain = 20;
constexpr u32 kDances[] = {0xA9227024, 0x4C47DFD6, 0x24B4D1A8, 0x2D4B22B4, 0x77B9DB1C, 0x562CB17D, 0x7801796B, 0x6BDDE801, 0xC3ED327F, 0xE163006E, 0xB99AA242, 0xAF92DD46, 0x431C74E2, 0x7785B0CE};   // standing, for women and men alike
struct Told { Ent who; double again = 0; bool armed = false; };
std::vector<Told> g_told; int g_now = Off; Ent g_me;
std::mt19937 g_rng{std::random_device{}()};

bool there(Ent e) { return e && call<bool>(N_EXISTS, e); }
float away(Ent e, V3 c) { const V3 p = call<V3>(N_COORDS, e, false); return sqrtf((p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y) + (p.z - c.z) * (p.z - c.z)); }
void letGo(const Told& t) { if (there(t.who)) { call(N_BLOCK, t.who, false); call(N_CLEAR, t.who, true, false); } }
void letAllGo() { for (auto& t : g_told) letGo(t); g_told.clear(); }
void listOf(Ent of, std::vector<Ent>* out) {                       // the game's own list of who a person knows is around: {.., count at +0x10, people from +0x28}
    alignas(16) u64 b[8]{}; call(N_NEARBY, of, static_cast<void*>(b), -1); const u64 n = b[0] ? rd<u64>(b[0] + 0x10) : 0; if (!n || n > 512) return;
    std::vector<Ent> l(n); if (peek(b[0] + 0x28, l.data(), n * 16)) out->insert(out->end(), l.begin(), l.end());
}
std::vector<Ent> around(Ent me, V3 at, const std::vector<Ent>& leave) {
    std::vector<Ent> seen, good; listOf(me, &seen); const size_t first = std::min<size_t>(seen.size(), 6); for (size_t i = 0; i < first; ++i) if (there(seen[i])) listOf(Ent(seen[i]), &seen);   // your own list is short; theirs reach further
    for (Ent e : seen) {
        if (good.size() >= kMost) break; if (!e || e == me || std::find(good.begin(), good.end(), e) != good.end() || std::find(leave.begin(), leave.end(), e) != leave.end()) continue;
        if (!there(e) || !call<bool>(N_HUMAN, e) || call<bool>(N_PLAYER, e) || call<bool>(N_DEAD, e) || call<bool>(N_IN_CAR, e, false, false, false) || away(e, at) > kReach) continue;
        good.push_back(e);
    }
    return good;
}
void tell(Told& t, const std::vector<Ent>& all, Ent me, u32 gun) {
    const Ent e = t.who; auto someone = [&] { std::vector<Ent> o; for (Ent x : all) if (!(x == e)) o.push_back(x); return o.empty() ? Ent{} : o[g_rng() % o.size()]; };
    if (g_now == Brawl || g_now == Riot) {
        const Ent foe = someone(); if (!foe) return; if (g_now == Riot && gun && !t.armed) { sys::giveItem(e, gun, 120); t.armed = true; }
        if (!call<bool>(N_FIGHTING, e, foe)) call(N_FIGHT, e, foe, 0u, 0, 0, 0); return;
    }
    if (g_now == HandsUp) call(N_HANDS_UP, e, int(kAgain * 1000) + 5000, me, -1, 0);
    else if (g_now == Cower) call(N_COWER, e, int(kAgain * 1000) + 5000, me, 0);
    else if (g_now == Dance) { call(N_CLEAR, e, true, false); call(N_SCENARIO, e, kDances[g_rng() % std::size(kDances)], -1, true, 0u, -1.f, false); }
    else if (g_now == Follow) { const float a = float(g_rng() % 628) / 100, r = 2.5f + float(g_rng() % 30) / 10; call(N_FOLLOW, e, me, V3{cosf(a) * r, sinf(a) * r, 0}, 3.f, -1, 1.5f, true, false, false, false, false); }
}
}  // namespace
std::atomic<int> mode{Off};
const std::vector<std::wstring>& names() { static const std::vector<std::wstring> n{L"Normal", L"Run away", L"Hands up", L"Cower", L"Dance", L"Follow you", L"Brawl", L"Riot"}; return n; }
void tick(double t, Ent me, const std::vector<Ent>& leave, u32 gun) {
    int want = mode; if (want < Off || want > Riot) want = Off; if (want && sys::missionActive()) want = Off;   // a mission's people have their own part to play
    if (want != g_now || !(me == g_me)) { letAllGo(); g_now = want; g_me = me; }
    if (!g_now) return;
    if (g_now == Run) { call(N_ALL_FLEE, me); return; }          // holds for one frame
    static double next = 0; if (t < next) return; next = t + 1;
    const V3 at = call<V3>(N_COORDS, me, false);
    std::erase_if(g_told, [&](const Told& p) { if (!there(p.who) || call<bool>(N_DEAD, p.who)) return true; if (away(p.who, at) < kForget) return false; letGo(p); return true; });
    const auto all = around(me, at, leave);
    for (Ent e : all) if (g_told.size() < kMost && std::none_of(g_told.begin(), g_told.end(), [&](auto& p) { return p.who == e; })) { call(N_BLOCK, e, true); g_told.push_back({e}); }
    std::vector<Ent> everyone; for (auto& p : g_told) everyone.push_back(p.who);
    for (auto& p : g_told) if (t >= p.again) { p.again = t + (g_now >= Brawl ? 4 : kAgain); tell(p, everyone, me, gun); }
}
}  // namespace crowd
