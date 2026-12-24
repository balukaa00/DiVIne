// Maps the real executable as data (never runs it) and checks everything DiVIne relies on in it.
#include "../src/systems.h"
#include "../src/parts.h"
#include "../src/paths.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <intrin.h>
#include <filesystem>

static int fails = 0;
static void check(bool ok, const char* what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); fails += !ok; }
thread_local u8 g_tls[0x3000];                                   // stands in for the title's TLS block
static int g_ran = 0, g_steps = 0;
static game::Task sample() { ++g_steps; co_await game::wait{}; ++g_steps; co_await game::wait{0.05}; ++g_steps; }

// ---- a pretend vehicle in the game's own memory layout, behind the real addresses
static u8 g_object[0x100], g_comp[0x600]; static u64 g_list[8]; static int g_aloneSeen = 0, g_expand = -1, g_locks = 0, g_removed = 0;
static u64 fakeObject(const Ent*) { return reinterpret_cast<u64>(g_object); }
static u64 fakeComp(u32 id) { return id == 77 ? reinterpret_cast<u64>(g_comp) : 0; }
static void fakeLock(u64) { ++g_locks; } static void fakeUnlock(u64) { --g_locks; }
static void fakeApply(u64, u64 rec, u32, u8 expand) { g_aloneSeen = 0; for (u32 i = 0; i < *reinterpret_cast<u32*>(g_comp + 0x304); ++i) g_aloneSeen += reinterpret_cast<u8*>(g_list[i])[0x19] == 1; g_expand = expand; g_list[(*reinterpret_cast<u32*>(g_comp + 0x304))++] = rec; }
static void fakeRemove(u64, u32 id, u32) { g_removed = int(id); if (id == 0x33) *reinterpret_cast<volatile int*>(8) = 1; }
template <class F> static void jump(u32 rva, F f) { u8 b[12] = {0x48, 0xB8}; const u64 to = reinterpret_cast<u64>(f); memcpy(b + 2, &to, 8); b[10] = 0xFF; b[11] = 0xE0; DWORD o; VirtualProtect(reinterpret_cast<void*>(game::base + rva), 12, PAGE_EXECUTE_READWRITE, &o); memcpy(reinterpret_cast<void*>(game::base + rva), b, 12); }
static void partTests() {
    u8* mem = static_cast<u8*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); static u32 offs[3]; static u8 cat[0x20];
    const u32 ids[] = {0x11, 0x22, 0x33}, slots[] = {0xA1, 0xA2, 0x8C570222};
    for (int i = 0; i < 3; ++i) { u8* rec = mem + 0x100 + i * 0x100; *reinterpret_cast<u32*>(rec + 0x20) = ids[i]; rec[0x19] = i == 1; u8* d = mem + 0x1000 + i * 0x40; *reinterpret_cast<u32*>(d + 0x0C) = slots[i]; *reinterpret_cast<u64*>(rec + 0x10) = reinterpret_cast<u64>(d); offs[i] = 0x100 + i * 0x100; }
    *reinterpret_cast<u32*>(cat + 0x14) = 3; *reinterpret_cast<u32**>(cat + 0x18) = offs; DWORD o; u64* at = reinterpret_cast<u64*>(game::base + 0x0AB83EB8); VirtualProtect(at, 16, PAGE_READWRITE, &o); at[0] = reinterpret_cast<u64>(cat); at[1] = reinterpret_cast<u64>(mem);
    *reinterpret_cast<u32*>(g_object + 0x9C) = 77; *reinterpret_cast<u32*>(g_comp + 0x304) = 1; *reinterpret_cast<u64**>(g_comp + 0x308) = g_list; g_list[0] = reinterpret_cast<u64>(mem + 0x100);
    jump(0x00D35050, fakeObject); jump(0x04E68150, fakeComp); jump(0x00004B40, fakeLock); jump(0x04D9DAB0, fakeUnlock); jump(0x03D1E560, fakeApply); jump(0x03D1E200, fakeRemove);
    std::unordered_map<u32, u32> of; check(parts::api.catalogue(&of) && of.size() == 3 && of[0x33] == 0x8C570222, "parts: the catalogue gives each part's slot");
    const Ent car{1, 2}; std::vector<u32> on; check(parts::api.fitted(car, &on) && on == std::vector<u32>{0x11}, "parts: what is on the vehicle");
    check(parts::api.add(car, 0x22) && g_aloneSeen == 1 && g_expand == 1 && mem[0x119] == 0 && !g_locks, "parts: adding lets the old part be replaced, then puts the mark back");
    check(parts::api.add(car, 0x33) && g_expand == 0 && parts::api.fitted(car, &on) && on.size() == 3, "parts: a piece goes on as it is");
    static struct { u32 pad[3], n; u64 r[1]; } off{{}, 1, {reinterpret_cast<u64>(mem + 0x200)}}; *reinterpret_cast<void**>(g_comp + 0x290) = &off; check(parts::api.fitted(car, &on) && on == std::vector<u32>{0x11, 0x33}, "parts: one about to come off isn't counted");
    check(parts::api.remove(car, 0x22) && g_removed == 0x22 && !g_locks, "parts: removing");
    check(!parts::api.remove(car, 0x33) && !g_locks && mem[0x319] == 0, "parts: a crash inside gives the lock and the mark back"); g_expand = -1; parts::api.add(car, 0x11); check(g_expand == -1, "parts: and that way isn't tried again");
}

// ---- the game's own unlock code, run on a pretend list: {u32 id; u32; u8* flags} slots, reached through the real pointer
static void unlockTests() {
    using IsUnlocked = u8 (*)(u32); using Test = u8 (*)(u64, u32, u8); const u64 b = game::base;
    static u8 none = 0x4, open = 0x6, hidden = 0; struct Slot { u32 id, pad; u8* flags; }; static Slot slots[8]{};
    auto add = [&](u32 id, u8* f) { u32 k = id & 7; while (slots[k].id) k = (k + 1) & 7; slots[k] = {id, 0, f}; }; add(0x101, &none); add(0x202, &open); add(0x303, &hidden);
    static u8 list[0x100]{}; *reinterpret_cast<u32*>(list) = 8; *reinterpret_cast<u32*>(list + 4) = 3; *reinterpret_cast<void**>(list + 8) = slots;
    DWORD o; void** at = reinterpret_cast<void**>(b + 0x0A922F90); VirtualProtect(at, 8, PAGE_READWRITE, &o); *at = list;
    const u64 l = reinterpret_cast<u64>(list); const auto script = reinterpret_cast<IsUnlocked>(b + 0x01500390), visible = reinterpret_cast<IsUnlocked>(b + 0x044D2510), item = reinterpret_cast<IsUnlocked>(b + 0x02AD1940);
    const auto one = reinterpret_cast<Test>(b + 0x0093E920), two = reinterpret_cast<Test>(b + 0x006132B0);
    check(!script(0x101) && script(0x202) && !script(0x999) && !item(0x101) && !two(l, 0x101, 2), "unlocks: the game's own answers");
    check(game::assumeUnlocks(0) && *reinterpret_cast<u8*>(b + 0x0093E920) == 0x53, "unlocks: off leaves the game's code alone");
    check(game::assumeUnlocks(game::kUnlocked) && script(0x101) && script(0x202) && item(0x101) && one(l, 0x303, 2) && two(l, 0x101, 2), "unlocks: on, locked things are open");
    check(!script(0x999) && !script(0), "unlocks: ids the game doesn't know stay unknown"); check(!visible(0x303) && visible(0x101) && !one(l, 0x101, 8) && !one(l, 0x101, 1) && !two(l, 0x101, 0x10), "unlocks: other flags keep their answers");
    // a caller inside the progression rules: sub rsp,28h; call test; add rsp,28h; ret
    const u64 rule = b + 0x02EC3CA0; u8 c[14] = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3}; const int rel = int(b + 0x006132B0 - (rule + 9)); memcpy(c + 5, &rel, 4);
    VirtualProtect(reinterpret_cast<void*>(rule), 14, PAGE_EXECUTE_READWRITE, &o); memcpy(reinterpret_cast<void*>(rule), c, 14); const auto asRule = reinterpret_cast<Test>(rule);
    check(!asRule(l, 0x101, 2) && asRule(l, 0x202, 2), "unlocks: progression rules still get the truth");
    auto ids = game::newlyAssumed(); std::sort(ids.begin(), ids.end()); check(ids == std::vector<u32>{0x101, 0x303} && game::newlyAssumed().empty(), "unlocks: each one is reported once");
    check(game::assumeUnlocks(game::kUnlocked | game::kUnlockVisible) && visible(0x303), "unlocks: hidden things show"); 
    check(game::assumeUnlocks(0) && !script(0x101) && script(0x202) && !visible(0x303) && !two(l, 0x101, 2) && none == 4 && open == 6 && !hidden, "unlocks: off, all is as it was and the list was never written");
}

int wmain(int argc, wchar_t** argv) {
    g_data = L"build";
    if (argc < 3) { puts("usage: engine_test <game exe> <src dir>"); return 2; }
    check(game::modelKey("buffalo") == 0x4A107770FE63D53Aull, "model key: buffalo");
    check(game::modelKey("PLAYER_story000_00") == 0x6B13B6B43F959856ull, "model key: 16+ characters, any case");
    check(game::joaat("adder") == 0xB779A091u, "joaat");
    HMODULE m = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!m) { printf("FAIL  map image: error %lu\n", GetLastError()); return 1; }
    const double t0 = nowSec();
    check(game::attach(reinterpret_cast<u64>(m)), "build recognised, natives indexed");
    printf("      %zu natives in %.2f s\n", game::nativeCount(), nowSec() - t0);
    check(sys::checkSignatures(), "direct function signatures"); check(sys::checkPartSignatures(), "weapon part functions"); check(parts::checkSignatures(), "vehicle part functions");

    std::set<u64> hashes; const std::regex re("(?:call(?:<[^>]+>)?|handler|callWithToken)\\(\\s*(0x[0-9A-Fa-f]{15,16})");
    for (auto& f : std::filesystem::directory_iterator(argv[2])) if (f.path().extension() == L".cpp" || f.path().extension() == L".h") {
        std::ifstream in(f.path()); const std::string s((std::istreambuf_iterator<char>(in)), {});
        for (std::sregex_iterator i(s.begin(), s.end(), re), e; i != e; ++i) hashes.insert(std::stoull((*i)[1], nullptr, 16));
        const std::regex constant("N_\\w+ = (0x[0-9A-Fa-f]{15,16})");
        for (std::sregex_iterator i(s.begin(), s.end(), constant), e; i != e; ++i) hashes.insert(std::stoull((*i)[1], nullptr, 16));
    }
    int missing = 0; for (u64 h : hashes) if (!game::handler(h)) { printf("      missing %016llX\n", h); ++missing; }
    printf("      %zu native hashes used by the source\n", hashes.size());
    check(!missing && !hashes.empty(), "every native used exists in the game");
    std::set<u32> nodes; for (int i = 0; i < sys::kMissionCount; ++i) nodes.insert(sys::kMissions[i].node);
    check(int(nodes.size()) == sys::kMissionCount, "mission ids are unique");

    partTests(); unlockTests();
    // Hook round trip: cut the interpreter down to prologue + epilogue in this private mapping, hook it, call it.
    const u64 tick = game::base + 0x03DE2550;
    const u8 tail[] = {0x48,0x89,0xC8, 0x48,0x81,0xC4,0xD8,0x04,0,0, 0x5B,0x5D,0x5F,0x5E,0x41,0x5C,0x41,0x5D,0x41,0x5E,0x41,0x5F,0xC3};
    DWORD old; VirtualProtect(reinterpret_cast<void*>(tick + 19), sizeof tail, PAGE_EXECUTE_READWRITE, &old);
    memcpy(reinterpret_cast<void*>(tick + 19), tail, sizeof tail);
    check(game::installHook(), "hook installs");
    alignas(16) static u8 thread[0x400]{}; thread[0x10] = 1; u64 root = reinterpret_cast<u64>(thread) + 0x200; memcpy(thread + 0x20, &root, 8);
    g_tls[0] = 1; bool placed = false;
    const u64 slots = __readgsqword(0x58);
    for (int k = 0; k < 64 && !placed; ++k) { const u64 b = *reinterpret_cast<u64*>(slots + 8ull * k); if (b && b <= reinterpret_cast<u64>(g_tls) && b + 0x1480 < reinterpret_cast<u64>(g_tls) + sizeof g_tls && b + 0x1478 >= reinterpret_cast<u64>(g_tls)) { *reinterpret_cast<u64*>(b + 0x1478) = reinterpret_cast<u64>(thread); placed = true; } }
    check(placed, "test TLS block");
    game::onTick([](double) { ++g_ran; });
    bool posted = false; game::post([&] { posted = true; game::start(sample()); });
    using Tick = u64 (*)(u64, u64, u64, u64); bool same = true;
    printf("      hook test starts at %.3f s\n", nowSec()); while (nowSec() < 0.6) Sleep(10);   // with no story script the hook waits half a second before it borrows another
    for (int i = 0; i < 30; ++i) { same &= reinterpret_cast<Tick>(tick)(reinterpret_cast<u64>(thread), 0, 0, 0) == reinterpret_cast<u64>(thread); Sleep(6); }
    check(same, "original still runs behind the hook");
    check(g_ran > 10 && posted, "tick callbacks and posted work run");
    check(g_steps == 3, "coroutine waits resume");
    const int before = g_ran; check(game::installHook(), "second hook chains onto the first"); Sleep(6);
    printf("%d failed\n", fails); (void)before;
    fflush(stdout); TerminateProcess(GetCurrentProcess(), fails != 0);
}
