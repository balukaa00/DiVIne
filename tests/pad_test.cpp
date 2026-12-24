// The controller reader against report bytes, a real pad if one is plugged in, and the game's own GameInput import.
#include "../src/game.h"
#include "../src/pad.h"
#include "../src/paths.h"
#include <cstdio>
#include <thread>
#include <cmath>
static int fails = 0, g_feeds = 0; static uint32_t g_hide = 0;
static void check(bool ok, const char* w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); fails += !ok; }
void padFeed(const pad::State&, double) { ++g_feeds; }
uint32_t padHidden() { return g_hide; }
struct Raw { u32 b; float a[6]; };
static ULONG WINAPI count(void*) { return 1; }
static bool WINAPI rawPad(void*, Raw* o) { *o = {pad::A | pad::Start | pad::Left, {0.5f, 0, -1, 1, 0, 0}}; return true; }
static void* g_readVt[25]; static void* g_inVt[22]; static void** g_reading = g_readVt; static void** g_input = g_inVt;
static HRESULT WINAPI current(void*, u32 kind, void*, void** out) { *out = kind == 0x40000 ? &g_reading : nullptr; return *out ? S_OK : E_FAIL; }
static HRESULT WINAPI create(void** out) { *out = &g_input; return S_OK; }
int wmain(int argc, wchar_t** argv) {
    using namespace pad; g_data = L"build"; State s; u8 r[78]{};
    auto rest = [&](int st) { memset(r, 0, sizeof r); for (int k = 0; k < 4; ++k) r[st + k] = 128; };
    rest(1); r[0] = 1; r[8] = 0x06; r[9] = 0x02; check(parseSony(true, false, r, 64, &s) && s.buttons == (Left | R1), "DualSense USB: left + R1");
    r[8] = 0x28; r[9] = 0; r[2] = 0; check(parseSony(true, false, r, 64, &s) && s.buttons == A && s.ly > 0.99f && fabsf(s.lx) < 0.01f, "DualSense USB: Cross, stick up");
    rest(2); r[0] = 0x31; r[9] = 0x06; r[10] = 0x02; check(parseSony(true, true, r, 78, &s) && s.buttons == (Left | R1), "DualSense Bluetooth, full report");
    rest(1); r[0] = 1; r[5] = 0x46; r[6] = 0x02; check(parseSony(true, true, r, 78, &s) && s.buttons == (Left | R1 | B), "DualSense Bluetooth, short report");
    check(parseSony(false, false, r, 64, &s) && s.buttons == (Left | R1 | B), "DualShock 4 USB");
    rest(3); r[0] = 0x11; r[7] = 0x88; r[8] = 0x01; check(parseSony(false, true, r, 78, &s) && s.buttons == (Y | L1), "DualShock 4 Bluetooth"); check(!parseSony(true, false, r, 64, &s), "other reports are ignored");
    std::thread(pad::thread).detach(); Sleep(1500); s = now();
    if (!s.connected) puts("SKIP  no controller plugged in");
    else {
        const int a = g_feeds; Sleep(1000); printf("      %d reports a second, buttons %X, left stick %.2f %.2f, %s\n", g_feeds - a, s.buttons, s.lx, s.ly, s.playstation ? "PlayStation" : "XInput");
        check(g_feeds - a >= 40, "real controller: reports keep coming"); check(!s.buttons && fabsf(s.lx) < 0.25f && fabsf(s.ly) < 0.25f, "real controller: reads as at rest (hands off it)");
        const HMODULE m = argc > 1 ? LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES) : nullptr; game::base = reinterpret_cast<u64>(m); check(m != nullptr, "game image mapped");
        if (m) {
            for (auto& v : g_readVt) v = reinterpret_cast<void*>(&count); for (auto& v : g_inVt) v = reinterpret_cast<void*>(&count); g_readVt[22] = reinterpret_cast<void*>(&rawPad); g_inVt[4] = reinterpret_cast<void*>(&current);
            void** iat = reinterpret_cast<void**>(game::base + reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(game::base + 0x06791DD4)->FirstThunk); DWORD old; VirtualProtect(iat, 8, PAGE_READWRITE, &old); *iat = reinterpret_cast<void*>(&create);   // what a runner does, in this private copy
            keepFromGame(); check(filtering(), "filter goes in through the game's GameInput import");
            auto ask = [&] { Raw o{}; reinterpret_cast<bool(WINAPI*)(void*, Raw*)>(g_readVt[22])(&g_reading, &o); return o; };
            check(ask().b == (A | Start | Left), "menu closed: the game sees everything"); g_hide = A | Left; const Raw o = ask(); check(o.b == Start && o.a[0] == 0.5f && o.a[3] == 1, "menu open: its buttons are gone, triggers and sticks stay");
        }
    }
    fflush(stdout); TerminateProcess(GetCurrentProcess(), fails);
}
