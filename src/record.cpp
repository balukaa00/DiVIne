// Criminal Profile and heat methods: Kerosene (MIT), checked in the game by its authors. See licenses\NOTICE.md.
#include "record.h"
#include <psapi.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <thread>
using namespace game;

namespace {
constexpr u64 N_SCORE = 0xDBC5FD94E329B1B7, N_SET_SCORE = 0x4FA3A918D3A62600, N_PROFILE = 0x6FD083FFCF8D1155, N_CONDITION = 0x8E7E5529D775CC9F, N_SET_CONDITION = 0xB99BA0E3611EFFBB;
constexpr u64 N_CLEAR_RECORD = 0xDE5E897C76041647, N_FORGET_WITNESSES = 0x18C604751D80CE34, N_WANTED_CLEAR = 0x6D738559B1B46693, N_NO_REPORTS = 0x69669A8B7D0EE1ED, N_WITNESSES = 0xD7790B74961E7E88, N_EXISTS = 0xD1F0E9882BD42914;

// ------------------------------------------------------------------ profiles
OptB lockJason("profile_lock_jason", false), lockLucia("profile_lock_lucia", false);
OptF keepJason("profile_score_jason", 0), keepLucia("profile_score_lucia", 0);
OptI condJason("profile_condition_jason", -1), condLucia("profile_condition_lucia", -1);   // -1: nothing kept yet
struct Who { const wchar_t* name; u32 key; OptB* lock; OptF* score; OptI* condition; };
const Who kWho[2] = {{L"Jason", 0x257E5BAC, &lockJason, &keepJason, &condJason}, {L"Lucia", 0x2FE5AF54, &lockLucia, &keepLucia, &condLucia}};
struct Profile { const wchar_t* name; float score; int level; const wchar_t* hint; };
constexpr int kLost = 4, kLostCondition = 3;                     // Irredeemable is a condition on top of the score
const Profile kProfiles[5] = {{L"Professional", 0, 7, L"Clean, careful jobs. Scores above -11."}, {L"Hardened", -26, 5, L"Scores from -41 to -11."}, {L"Violent", -56, 4, L"Scores from -71 to -41."}, {L"Psycho", -85, 2, L"Scores below -71."}, {L"Irredeemable", 0, 0, L"Set apart from the score. Picking another profile removes it."}};

struct Now { bool known = false; float score = 0; int profile = 0, condition = 0; };
std::mutex g_lock; Now g_now[2]; std::atomic<double> g_want{-10};

Now read(int who) {                                              // script thread
    Now n; if (!handler(N_SCORE) || !handler(N_PROFILE) || !handler(N_CONDITION)) return n;
    const u32 k = kWho[who].key; n.score = call<float>(N_SCORE, k); n.condition = call<int>(N_CONDITION, k);
    if (!std::isfinite(n.score) || n.score < -1000 || n.score > 1000) return n;
    n.known = true;
    if (n.condition == kLostCondition) { n.profile = kLost; return n; }
    const int level = call<int>(N_PROFILE, k);
    for (int i = 0; i < 4; ++i) if (kProfiles[i].level == level) { n.profile = i; return n; }
    n.profile = n.score > -11 ? 0 : n.score > -41 ? 1 : n.score > -71 ? 2 : 3; return n;
}
void publish(int who, const Now& n) { std::lock_guard l(g_lock); g_now[who] = n; }
void keep(int who, const Now& n) { if (n.known) { *kWho[who].score = n.score; *kWho[who].condition = n.condition; saveOptions(); } }
void setProfile(int who, int p, float score) {                   // p < 0: just the score
    const Who& w = kWho[who]; const Now before = read(who);
    if (!before.known) return toast(L"The game didn't give " + std::wstring(w.name) + L"'s profile. Try again in free roam");
    if (p == kLost) call(N_SET_CONDITION, w.key, kLostCondition);
    else { if (before.condition) call(N_SET_CONDITION, w.key, 0); call(N_SET_SCORE, w.key, std::clamp(score, -100.f, 10.f)); }
    const Now n = read(who); publish(who, n); if (*w.lock) keep(who, n);
    logf("profile: %s %.1f/%d -> %.1f/%d", narrow(w.name).c_str(), before.score, before.condition, n.score, n.condition);
    const bool took = n.known && (p >= 0 ? n.profile == p : fabsf(n.score - score) < 0.6f && n.condition != kLostCondition);
    toast(took ? std::wstring(w.name) + L" is now " + kProfiles[n.profile].name : std::wstring(L"The game kept ") + w.name + L"'s profile as it was");
}
std::wstring text(const Now& n) { return n.known ? std::wstring(kProfiles[n.profile].name) + L", " + std::to_wstring(int(std::lround(n.score))) : L"\u2013"; }
Items profilePage(int who) {
    g_want = nowSec(); Now n; { std::lock_guard l(g_lock); n = g_now[who]; } const Who& w = kWho[who];
    Items o{info(L"Right now", text(n), L"The profile the game shows, and its score from -100 to 10.")};
    for (int i = 0; i < 5; ++i) { Item r = action(kProfiles[i].name, [who, i] { setProfile(who, i, kProfiles[i].score); }, kProfiles[i].hint); r.value = [on = n.known && n.profile == i] { return on ? std::wstring(L"Now") : L""; }; static const wchar_t icons[] = {0xE8D7, 0xEA18, 0xE945, 0xECAD, 0xE711}; r.icon = icons[i]; o.push_back(r); }
    o.push_back(input(L"Set exact score\u2026", [who](const std::wstring& s) {
        std::wstring t = s; for (auto& c : t) if (c == 0x2212 || c == 0x2013) c = L'-';
        wchar_t* end = nullptr; const float v = wcstof(t.c_str(), &end); if (end == t.c_str() || *end || !(v >= -100 && v <= 10)) return toast(L"Type a number from -100 to 10");
        post([=] { setProfile(who, -1, v); }); }, L"-100 is the most violent, 10 the most professional."));
    Item lock; lock.kind = Kind::Toggle; lock.label = std::wstring(L"Lock ") + w.name + L"'s profile"; lock.on = w.lock; lock.icon = 0xE72E; lock.hint = L"What you do in the game stops changing it.";
    lock.local = [who] { *kWho[who].condition = -1; };           // whatever it is at the next tick is what gets kept
    o.push_back(lock); return o;
}

// ------------------------------------------------------------------ the police search ("heat")
// record: +0x00 a small count, 1 / +0x10 hair, face, hat, glasses / +0x30 clothes / +0x70 the vehicle seen / +0xC0 two counts / +0xD0 heat level, tag
constexpr u32 kTiers[6] = {0xDCE6E966, 0xB846A9F9, 0x79899614, 0x622EEB4E, 0x5D81EFFB, 0x9326A70C}, kTag = 0x6B1418B5; constexpr size_t kTier = 0xD0, kSize = 0xD8;
bool isTier(u32 v) { return std::find(std::begin(kTiers), std::end(kTiers), v) != std::end(kTiers); }
bool swapIf(u64 at, u32 was, u32 to) { __try { return u32(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at), LONG(to), LONG(was))) == was; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
int scan(u64 p, size_t n, u32* hits, int most) {                 // offsets of a heat level followed by its tag
    int k = 0;
    __try { const u32* d = reinterpret_cast<const u32*>(p); for (size_t i = 0; i + 1 < n / 4 && k < most; i += 2) if (d[i + 1] == kTag && isTier(d[i])) hits[k++] = u32(i * 4); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return k;
}
std::atomic<bool> g_busy{false};
struct Result { std::vector<record::Found> found; std::atomic<bool> done{false}; };
void searchAway(std::shared_ptr<Result> r) {
    std::thread([r] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); const double t = nowSec();
        r->found = record::search(0x10000, 0x200000000);         // below 8 GB, where every record has been
        logf("heat: %zu records in %.1f s", r->found.size(), nowSec() - t); r->done = true;
    }).detach();
}
Task heatTask(bool looksOnly, int tries, std::wstring good) {    // the game can start the search a moment after the stars go, so a wipe looks more than once
    if (g_busy.exchange(true)) { toast(L"Still working on the last one"); co_return; }
    struct Off { ~Off() { g_busy = false; } } off; int hit = 0;
    for (int i = 0; i < tries && !hit; ++i) {
        if (i) co_await wait{1.5};
        auto r = std::make_shared<Result>(); searchAway(r); while (!r->done) co_await wait{0.05};
        for (auto& f : r->found) hit += looksOnly ? record::clearLooks(f.at) : record::clearHeat(f.at);
    }
    toast(!good.empty() ? good : !hit ? L"The police aren't searching for you" : looksOnly ? L"The police forgot what you look like" : L"The police gave up the search");
}
void forgetRecord(Ent me) { call(N_CLEAR_RECORD, me, true); call(N_CLEAR_RECORD, me, false); }   // the game keeps two; the flag picks one
void forgetWitnesses(Ent me) { call(N_FORGET_WITNESSES, me, 0, true); }                          // everyone alive drops what they know about you
Ent g_me;
OptI witnesses("witnesses", 0); enum { AsUsual, HalfMinute, TwoMinutes, NeverCall };
void tickWitnesses(double t, Ent me) {                           // the game has a mark on each person: "nobody reports this one". It comes off once the wait is over
    static Ent held; static double next = 0, since = -1, last = 0;
    if (held && !(held == me)) { if (call<bool>(N_EXISTS, held)) call(N_NO_REPORTS, held, false); held = {}; since = -1; }   // switched character
    if (witnesses == AsUsual) { if (held) { call(N_NO_REPORTS, held, false); held = {}; } since = -1; return; }
    if (t < next) return; next = t + 0.25;
    if (call<bool>(N_WITNESSES, me)) { last = t; if (since < 0) since = t; } else if (since >= 0 && t - last > 5) since = -1;   // nobody left who saw anything: the next time starts over
    call(N_NO_REPORTS, me, witnesses == NeverCall || since < 0 || t - since < (witnesses == HalfMinute ? 30 : 120)); held = me;
}
void withMe(void (*f)(Ent), const wchar_t* done) { if (!g_me) return toast(L"That works once you're in the game"); f(g_me); toast(done); }
}  // namespace

namespace record {
bool isRecord(u64 at, u32* tier) {
    u32 b[kSize / 4]; if (at < 0x10000 || (at & 7) || !game::peek(at, b, sizeof b)) return false;
    const u32 a = b[0xC0 / 4], c = b[0xC4 / 4];
    if (b[1] != 1 || !b[0] || b[0] > 255 || !c || c > a || a > 255 || b[kTier / 4 + 1] != kTag || !isTier(b[kTier / 4])) return false;
    if (tier) *tier = b[kTier / 4]; return true;
}
std::vector<Found> search(u64 from, u64 to) {                    // only memory the game is using: reading the rest would make Windows load it
    std::vector<Found> out; std::vector<PSAPI_WORKING_SET_EX_INFORMATION> ws(1024); u32 hits[64]; MEMORY_BASIC_INFORMATION m;
    for (u64 at = from & ~0xFFFull; at < to && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof m); ) {
        const u64 end = reinterpret_cast<u64>(m.BaseAddress) + m.RegionSize; if (end <= at) break;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && (m.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) && !(m.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)))
            for (u64 p = at; p < std::min(end, to); ) {
                const size_t n = size_t(std::min<u64>(1024, (std::min(end, to) - p + 0xFFF) / 0x1000));
                for (size_t i = 0; i < n; ++i) ws[i].VirtualAddress = reinterpret_cast<void*>(p + i * 0x1000), ws[i].VirtualAttributes.Flags = 0;
                const bool ok = QueryWorkingSetEx(GetCurrentProcess(), ws.data(), DWORD(n * sizeof ws[0]));
                for (size_t i = 0, j; ok && i < n; i = j) {
                    for (j = i + 1; j < n && j - i < 16 && ws[j].VirtualAttributes.Valid == ws[i].VirtualAttributes.Valid; ++j) {}
                    if (!ws[i].VirtualAttributes.Valid) continue;
                    const u64 a = p + i * 0x1000; const int k = scan(a, (j - i) * 0x1000, hits, 64);
                    for (int h = 0; h < k; ++h) { u32 t; const u64 r = a + hits[h] - kTier; if (isRecord(r, &t)) out.push_back({r, t}); if (out.size() >= 64) return out; }
                }
                p += n * 0x1000;
            }
        at = end;
    }
    return out;
}
bool clearHeat(u64 at) { u32 t; return isRecord(at, &t) && swapIf(at + kTier, t, 0); }
bool clearLooks(u64 at) {
    if (!isRecord(at)) return false;
    for (auto [a, b] : {std::pair<u64, u64>{0x10, 0x3C}, {0x70, 0x78}}) for (u64 o = a; o < b; o += 4) if (const u32 v = rd<u32>(at + o)) swapIf(at + o, v, 0);
    return true;
}
Items page() {
    g_want = nowSec(); Now n[2]; { std::lock_guard l(g_lock); n[0] = g_now[0]; n[1] = g_now[1]; } Items o;
    for (int i = 0; i < 2; ++i) { Item r = link(std::wstring(kWho[i].name) + L"'s profile", [i] { return profilePage(i); }, L"The Criminal Profile from the pause menu. Changes are written to your save."); r.value = [t = text(n[i])] { return t; }; r.icon = 0xE77B; o.push_back(r); }
    o.push_back(action(L"Wipe everything", [] { if (!g_me) return toast(L"That works once you're in the game"); call(N_WANTED_CLEAR, g_me); forgetRecord(g_me); forgetWitnesses(g_me); toast(L"Wiping\u2026"); start(heatTask(false, 3, L"Clean slate")); }, L"Stars, the police search, your crime record and every witness, in one go."));
    o.push_back(action(L"Call off the search", [] { start(heatTask(false, 1, L"")); }, L"Ends the search that goes on after the stars are gone. Takes a few seconds."));
    o.push_back(action(L"Forget my description", [] { start(heatTask(true, 1, L"")); }, L"The search goes on, but without your face, clothes or vehicle."));
    { Item w; w.kind = Kind::Choice; w.label = L"Witnesses call the police"; w.pick = &witnesses; w.options = {L"As usual", L"After 30 seconds", L"After 2 minutes", L"Never"}; w.icon = 0xE717; w.hint = L"How long you have before someone who saw you makes the call. Police who see it themselves still react."; o.push_back(w); }
    o.push_back(action(L"Make witnesses forget", [] { withMe(forgetWitnesses, L"Nobody saw anything"); }, L"Everyone nearby forgets what they saw you do."));
    o.push_back(action(L"Clear crime record", [] { withMe(forgetRecord, L"Crime record cleared"); }, L"Drops the crimes the game has on file for you."));
    return o;
}
void locksOff() { witnesses = 0; lockJason = false; lockLucia = false; }
void tick(double t, Ent player) {
    g_me = player; tickWitnesses(t, player); static double nextRead = 0, nextLock = 0;
    if (t >= nextRead && t - g_want < 1.5) { nextRead = t + 0.25; for (int i = 0; i < 2; ++i) publish(i, read(i)); }
    if (t < nextLock) return;
    nextLock = t + 1;
    for (int i = 0; i < 2; ++i) if (*kWho[i].lock) {
        const Now n = read(i); if (!n.known) continue;
        if (*kWho[i].condition < 0) { keep(i, n); continue; }
        if (n.condition != *kWho[i].condition) call(N_SET_CONDITION, kWho[i].key, int(*kWho[i].condition));
        if (fabsf(n.score - *kWho[i].score) >= 0.5f) call(N_SET_SCORE, kWho[i].key, std::clamp(float(*kWho[i].score), -100.f, 10.f));
    }
}
}  // namespace record
